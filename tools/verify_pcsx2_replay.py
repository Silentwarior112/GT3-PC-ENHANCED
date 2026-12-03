#!/usr/bin/env python3
"""Check the first two S-5 camera cuts on native x64 against a PCSX2 software-renderer recording."""
import argparse
import configparser
from fractions import Fraction
import json
from pathlib import Path
import re
from shutil import copyfile
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops, ImageStat

from verify_x64_replay import (CLOSE, CUTS, GDB_SETUP, REACH, RECORDING, S5_EVENTS, SIZE, TICKS,
                               check_reflection_setting, check_s5_trace, fixed_ticks, graphics_ini,
                               run_game, wet_frame)


# Sample the field after the 3D scene, depth of field, rain, flares and colour correction.
# The HUD and final output scaling are separate. The read runs in the game's GS command list.
FIELD = r"""
tbreak RacePS2Base::drawAfterimage
python reach("RacePS2Base::drawAfterimage", "continue")
set $fb=buf->addr>>6
set $fw=buf->width
set $fh=buf->height
python
if (int(gdb.parse_and_eval("$fw")), int(gdb.parse_and_eval("$fh"))) != (640, 224):
    raise gdb.GdbError("Unexpected S-5 field dimensions")
end
finish
finish
set $bytes=$fw*$fh*3
set $field=(char*)calloc(1,$bytes)
call (void)pglr_readback($fb,($fw+63)>>6,1,0,0,$fw,$fh,$field,0,0,0)
set $last=$field
"""
DUMP = r"""
dump binary memory field-{tick}.rgb $field $field+$bytes
call (void)free($field)
"""
GRID = (80, 56)
# Exclude the screen edges and the replay watermark from shot matching.
MATCH_BOX = (2, 3, 78, 49)
ROAD_BAND = (0, 32, 80, 48)
# Two independent software captures measured at most 11.81/255 in this band.
MAX_ROAD_ERROR = 15.0
# The native field has 224 lines. Allow one field line in the 448-row comparison.
FRAMING_TOLERANCE = 2


def capture_native(binary, install, output):
    disc = output / 'disc'
    disc.mkdir()
    copyfile(install / 'gt3pc_install.txt', disc / 'gt3pc_install.txt')
    folder = output / 'native'
    commands = GDB_SETUP + fixed_ticks(1) + REACH + S5_EVENTS + RECORDING
    commands += ''.join(wet_frame(t, extra_reads=FIELD, extra_dumps=DUMP.format(tick=t)) for t in TICKS)
    ini = graphics_ini('normal', render_scale=100) + 'Width=640\nHeight=480\nRefresh=60\n'
    log = run_game(binary, disc, folder, ini, commands + CLOSE, ['--test-replay', 'demo/L0S0005'], 180)
    if 'KMS 640x480,' not in log:
        raise RuntimeError('The native run needs a 640x480 KMS mode for the original 4:3 view')
    check_reflection_setting('normal', log)
    check_s5_trace(log, binary)
    return {t: Image.frombytes('RGB', (640, 224), (folder / f'field-{t}.rgb').read_bytes()) for t in TICKS}


def check_reference(install, video, profile, log):
    # The video container doesn't record the GS renderer. Use the capture
    # session's profile and log. The graphics API used to present SW is independent.
    before, start, after = log.read_text(errors='replace').partition(f"Starting capturing video to '{video.name}'.")
    during, stop, _ = after.partition(f"Stopped capturing video to '{video.name}'.")
    if not start or not stop:
        raise ValueError(f'{log} does not record a completed capture named {video.name}')
    # A hotkey can switch GS renderers without changing the INI. PCSX2 2.8
    # logs a GS reopen but doesn't identify the new renderer in that message.
    if 'Reopening GS with ' in before.rsplit('Opening GS...', 1)[-1] + during:
        raise ValueError('Ambiguous GS renderer after a reopen. Capture from a fresh boot with Software selected.')
    boots = re.findall(r'ELF changed, active CRC ([\da-f]{8}) \(cdrom0:\\([A-Z]{4}_\d{3}\.\d{2});1\)', before, re.I)
    if not boots:
        raise ValueError('Missing retail disc ELF in the PCSX2 capture log')
    crc, boot = (s.upper() for s in boots[-1])
    versions = re.findall(r'\(SYSTEM\.CNF\) Software version = (\S+)', before)
    marker = (install / 'gt3pc_install.txt').read_text().splitlines()
    if (boot not in ('PBPX_955.03', 'SCUS_971.02') or versions[-1:] != ['1.10']
            or f'boot {boot}' not in marker):
        raise ValueError('The S-5 test needs matching US v1.10 discs in PCSX2 and the native game')

    ini = configparser.ConfigParser(interpolation=None, strict=False)
    with (profile / 'inis' / 'PCSX2.ini').open(encoding='utf-8-sig') as config:
        ini.read_file(config)
    serial = boot.replace('_', '-').replace('.', '')
    overrides = profile / ini.get('Folders', 'GameSettings', fallback='gamesettings')
    for name in (f'{serial}_{crc}.ini', f'{crc}.ini'):
        override = overrides / name
        if override.is_file():
            with override.open(encoding='utf-8-sig') as config:
                ini.read_file(config)
            break
    if ini.get('EmuCore/GS', 'Renderer', fallback='') != '13':
        raise ValueError('Select Software as the PCSX2 GS renderer before capturing the reference')
    print(f'PCSX2 Software, {serial} v1.10, ELF CRC {crc}', flush=True)


def check_video(video):
    process = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries',
                              'stream=width,height,avg_frame_rate', '-of', 'json', video],
                             check=True, capture_output=True, text=True)
    streams = json.loads(process.stdout)['streams']
    if not streams or (streams[0]['width'], streams[0]['height']) != SIZE:
        raise ValueError('Capture the US S-5 demonstration at 640x448')
    if abs(Fraction(streams[0]['avg_frame_rate']) - Fraction(60000, 1001)) > 0.01:
        raise ValueError('Capture one video frame per NTSC field (59.94 Hz)')


def distance(left, right):
    return sum(ImageStat.Stat(ImageChops.difference(left, right)).mean) / 3


def align(video, fields):
    # Match adjacent images on either side of each cut independently. Do not use the
    # expected interval to select frames. A recording may start earlier in the menus.
    anchors = {t: fields[t].resize(GRID, Image.Resampling.BOX).crop(MATCH_BOX)
               for cut in CUTS for t in (cut - 1, cut)}
    best = {cut: (float('inf'), -1) for cut in CUTS}
    jumps = []
    previous = None
    cmd = ['ffmpeg', '-v', 'error', '-i', video, '-map', '0:v:0', '-vf', f'scale={GRID[0]}:{GRID[1]}:flags=area',
           '-fps_mode', 'passthrough', '-pix_fmt', 'rgb24', '-f', 'rawvideo', '-']
    with subprocess.Popen(cmd, stdout=subprocess.PIPE) as process:
        while pixels := process.stdout.read(GRID[0] * GRID[1] * 3):
            current = Image.frombytes('RGB', GRID, pixels).crop(MATCH_BOX)
            frame = len(jumps)
            jumps.append(distance(previous, current) if previous is not None else 0)
            if previous is not None:
                for cut in CUTS:
                    score = distance(previous, anchors[cut - 1]) + distance(current, anchors[cut])
                    if score < best[cut][0]:
                        best[cut] = (score, frame)
            previous = current
        if process.wait():
            raise RuntimeError('FFmpeg could not decode the reference recording')
    frames = []
    for cut in CUTS:
        _, frame = best[cut]
        if (frame < 2 or frame + 1 >= len(jumps)
                or jumps[frame] <= 2 * max(1, jumps[frame - 1], jumps[frame + 1])):
            raise ValueError(f'No distinct reference camera cut matched native tick {cut}')
        frames.append(frame)
    print(f'PCSX2 cut frames {frames[0]} and {frames[1]} of {len(jumps)} (zero-based)', flush=True)
    if frames[1] - frames[0] != CUTS[1] - CUTS[0]:
        raise ValueError(f'PCSX2 interval {frames[1] - frames[0]} differs from native {CUTS[1] - CUTS[0]}')
    return frames[0] - CUTS[0]


def vertical_offset(reference, native):
    # Positive means native scenery is above the reference. Ignore the HUD and frame edges.
    interior = reference.convert('L').crop((64, 80, 576, 352))
    native = native.convert('L')
    def error(dy):
        patch = native.crop((64, 80 - dy, 576, 352 - dy))
        return ImageStat.Stat(ImageChops.difference(interior, patch)).mean[0]
    return min(range(-64, 65), key=error)


def compare(video, fields, output):
    offset = align(video, fields)
    frames = [t + offset for t in TICKS]
    if min(frames) < 0:
        raise ValueError('Start the recording before the opening S-5 shot')
    select = '+'.join(f'eq(n,{frame})' for frame in frames)
    subprocess.run(['ffmpeg', '-v', 'error', '-i', video, '-map', '0:v:0', '-vf', f"select='{select}'",
                    '-fps_mode', 'passthrough', '-frames:v', str(len(frames)), '-start_number', '0',
                    output / 'pcsx2-%d.png'], check=True)
    errors = []
    for index, tick in enumerate(TICKS):
        with Image.open(output / f'pcsx2-{index}.png') as decoded:
            reference = decoded.convert('RGB')
        native = fields[tick]
        shown = native.resize(SIZE, Image.Resampling.BILINEAR)
        pair = Image.new('RGB', (2 * SIZE[0], SIZE[1]))
        pair.paste(reference)
        pair.paste(shown, (SIZE[0], 0))
        pair.save(output / f'pair-{tick}.png')
        band = [im.resize(GRID, Image.Resampling.BOX).crop(ROAD_BAND) for im in (reference, native)]
        error = distance(*band)
        print(f'Tick {tick}, PCSX2 frame {frames[index]}, road-band mean absolute RGB error {error:.2f}/255')
        if error > MAX_ROAD_ERROR:
            errors.append(f'tick {tick} road error {error:.2f}/255 exceeds {MAX_ROAD_ERROR:g}/255')
        if tick in CUTS:
            rows = vertical_offset(reference, shown)
            print(f'  Native picture offset (rows above reference): {rows:+d}')
            if abs(rows) > FRAMING_TOLERANCE:
                errors.append(f'tick {tick} framing {rows:+d} rows exceeds ±{FRAMING_TOLERANCE}')
    if errors:
        raise ValueError('S-5 differs from PCSX2 Software: ' + ', '.join(errors))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('install', type=Path, help='US v1.10 disc installation with gt3pc_install.txt')
    parser.add_argument('video', type=Path, help='PCSX2 recording from before the S-5 demo through its second cut')
    parser.add_argument('--pcsx2-profile', type=Path, help='profile used for capture (default: parent of videos/)')
    parser.add_argument('--pcsx2-log', type=Path, help='log from the capture session (default: profile/logs/emulog.txt)')
    parser.add_argument('--output', type=Path, help='keep captures and comparison images in a new directory')
    parser.add_argument('--binary', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    args = parser.parse_args()
    video = args.video.resolve()
    profile = args.pcsx2_profile or video.parent.parent
    check_reference(args.install, video, profile, args.pcsx2_log or profile / 'logs' / 'emulog.txt')
    check_video(video)
    with TemporaryDirectory(prefix='gt3-pcsx2-') as temp:
        output = args.output.resolve() if args.output else Path(temp) / 'comparison'
        output.mkdir(parents=True)
        fields = capture_native(args.binary.resolve(), args.install, output)
        compare(video, fields, output)


if __name__ == '__main__':
    main()
