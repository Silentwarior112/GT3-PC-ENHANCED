#!/usr/bin/env python3
"""Compare two native builds’ camera and cross-fade internals on reverse Route 5 Wet (US v1.10)."""
import argparse
from pathlib import Path
import re
from shutil import copyfile
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops, ImageStat
from verify_x64_replay import (CLOSE, DETAILS, GDB_SETUP, REACH, RECORDING, check_reflection_setting, compare,
                               fixed_ticks, graphics_ini, run_game, wet_frame)


COURSE = '35e57f96febd32b8'  # r_route5
PRESSES = {60: 0x1000, 120: 0x1000, 200: 0x1000, 260: 0x4000}
REPLAY = 'demo/pc_reverse_test'

# Finish the live recorder at a simulation boundary. The memory-card serializer
# writes the header, car slots, player input stream and checksum into game memory.
RECORD = r"""
tbreak RacePS2Base::drawReflections if this->org->courseCode==0x35e57f96febd32b8 && ((RaceArcade *)this)->input.rec.rec.frames>=750
python reach("RacePS2Base::drawReflections", "run")
set $race=(RaceArcade *)this
call $race->input.rec.rec.stop()
set $data=(unsigned char*)pc_memalign(64,0x80000)
set $end=(unsigned char*)g_00353248.serialize($data)
printf "SAVED %llx %d %u\n",$race->org->courseCode,$race->org->entries->count,$race->input.rec.rec.frames
python
if not 64 < int(gdb.parse_and_eval("$end-$data")) <= 0x80000:
    raise gdb.GdbError("Invalid serialized replay size")
end
dump binary memory recording.bin $data $end
"""

# Inject one raw D-pad press before the game's pad mapping and edge detection.
# The race director selects the next watchable entry by rank.
EVENTS = f"""
python
presses = {PRESSES!r}
""" + r"""
def value(expr):
    return int(gdb.parse_and_eval(expr))

class Pad(gdb.Breakpoint):
    def stop(self):
        tick = value("s_tickNo-$firstShot")
        if tick in presses and value("this->port") == 0 and value("this->replayMode") == 1:
            gdb.parse_and_eval(f"this->curButtons.raw[0] |= {presses[tick]}")
        return False

class Target(gdb.Breakpoint):
    def stop(self):
        print("TARGET", value("s_tickNo-$firstShot"), value("target"), flush=True)
        return False

class Fade(gdb.Breakpoint):
    def stop(self):
        print("CAPTURE", value("s_tickNo-$firstShot"), flush=True)
        return False

Pad("RaceInput::emulatePressure", internal=True)
Target("F_0020EE28", internal=True)
Fade("RacePS2Base::captureAfterimage", internal=True)
end
"""

TARGET = r"""
set $camera=(CameraView*)$view->key
printf "FOLLOW %u %d %d %d\n",s_tickNo-$firstShot,$camera->request.target,$camera->targetInfo.index[0],$camera->targetInfo.car[0]->number
"""
# The presentation buffer is CT24. Its spare high byte holds a saved color
# plane, whose channel depends on which framebuffer is current. Read RGB24
# here and all four bytes of the separate CT32 wet-road buffers.
FADE = r"""
tbreak RacePS2Base::drawAfterimage
python reach("RacePS2Base::drawAfterimage", "continue")
printf "FADE %u %.7f %d %d\n",s_tickNo-$firstShot,this->afterimage,buf->width,buf->height
set $fb=buf->addr>>6
set $fw=buf->width
set $fh=buf->height
set $pitch=($fw+63)>>6
set $fadeBytes=$fw*$fh*3
set $d=(char*)calloc(1,$fadeBytes)
set $e=(char*)calloc(1,$fadeBytes)
call (void)pglr_readback($fb,$pitch,1,0,0,$fw,$fh,$d,0,0,0)
finish
call (void)pglr_readback($fb,$pitch,1,0,0,$fw,$fh,$e,0,0,0)
set $last=$e
"""
DUMP_FADE = r"""
dump binary memory unfaded-{tick}.rgb $d $d+$fadeBytes
dump binary memory faded-{tick}.rgb $e $e+$fadeBytes
call (void)free($d)
call (void)free($e)
"""


# On a cut, sample the actual previous presentation buffer (including the HUD)
# before the game splits it into RGB planes in the unused high bytes of VRAM.
PREVIOUS = r"""
set $previous=&g_002F4230.frame.buf[1-g_002F4230.frame.cur]
set $previousBytes=$previous->width*$previous->height*3
set $previousPixels=(char*)calloc(1,$previousBytes)
call (void)pglr_readback($previous->addr>>6,($previous->width+63)>>6,1,0,0,$previous->width,$previous->height,$previousPixels,0,0,0)
"""
DUMP_PREVIOUS = r"""
dump binary memory previous-{tick}.rgb $previousPixels $previousPixels+$previousBytes
call (void)free($previousPixels)
"""


def record(binary, disc, folder):
    keys = ['3:Return', '6:Return', '9:Return', *(f'{i}:Z' for i in range(12, 120))]
    config = '[Debug]\nCourseForcer=on\nForcedCourse=r_route5\n' + graphics_ini('normal')
    log = run_game(binary, disc, folder, config, GDB_SETUP + REACH + RECORD + CLOSE,
                   ['--test-keys', ','.join(keys)], 125)
    saved = re.search(rf'^SAVED {COURSE} 4 (\d+)$', log, re.M)
    if not saved or int(saved[1]) < 750:
        raise RuntimeError('Arcade did not record the expected four-car reverse race')
    return folder / 'recording.bin'


def capture(binary, disc, folder, detail, step, ticks):
    commands = GDB_SETUP + fixed_ticks(step) + REACH + RECORDING + r"""
tbreak RacePS2Base::drawReflections
python reach("RacePS2Base::drawReflections", "continue")
set $firstShot=s_tickNo
printf "RACE %llx %d\n",this->org->courseCode,this->org->entries->count
""" + EVENTS
    for tick in ticks:
        cut = tick - step in PRESSES
        reads = (PREVIOUS if cut else '') + FADE
        dumps = (DUMP_PREVIOUS if cut else '') + DUMP_FADE
        commands += wet_frame(tick, TARGET, reads, dumps.format(tick=tick))
    log = run_game(binary, disc, folder, graphics_ini(detail), commands + CLOSE, ['--test-replay', REPLAY], 180)
    check_reflection_setting(detail, log)
    return check_replay(log, binary, step, ticks)


def check_replay(log, binary, step, ticks):
    if f'RECORDING RaceArcade {COURSE} 4' not in log or f'RACE {COURSE} 4' not in log:
        raise RuntimeError(f'{binary}: wrong race or course')
    switches = {int(t): int(car) for t, car in re.findall(r'^TARGET (\d+) (\d+)$', log, re.M)}
    captures = [int(t) for t in re.findall(r'^CAPTURE (\d+)$', log, re.M)]
    views = {}
    for match in re.finditer(r'^VIEW (\d+) (\d+) (\d+) (\d+) \S+ (\d+) (\d+)$', log, re.M):
        tick, view_tick, serial, history, w, h = map(int, match.groups())
        if tick != view_tick or (w, h) != (640, 448):
            raise RuntimeError(f'{binary}: wrong main view at tick {tick}')
        views[tick] = serial, history
    targets = {int(t): tuple(map(int, ids.split())) for t, ids in re.findall(r'^FOLLOW (\d+) ([\d ]+)$', log, re.M)}
    fades = {int(t): (float(a), int(w), int(h)) for t, a, w, h in
             re.findall(r'^FADE (\d+) ([\d.]+) (\d+) (\d+)$', log, re.M)}
    if set(targets) != set(ticks) or set(views) != set(ticks) or set(fades) != set(ticks):
        raise RuntimeError(f'{binary}: missing rendered frames')
    if [t for t in captures if 0 < t <= max(PRESSES) + 2 * step] != [p + step for p in PRESSES]:
        raise RuntimeError(f'{binary}: unexpected captures during the four target changes: {captures}')
    selected = {targets[48][0]}
    for press in PRESSES:
        event = press + 1
        drawn = press + step
        new = switches.get(event)
        if new is None or targets[press][0] == new or targets[drawn] != (new, new, new):
            raise RuntimeError(f'{binary}: the main view failed to follow the requested car at tick {event}')
        serial, history = views[drawn]
        if serial == views[press][0] or history != 1 or views[drawn + step] != (serial, 2):
            raise RuntimeError(f'{binary}: lost or repeated camera cut / cross-fade at tick {drawn}')
        if abs(fades[drawn][0] - (1 - step / 60)) > 0.00001:
            raise RuntimeError(f'{binary}: fade age at tick {drawn} is {fades[drawn][0]}')
        selected.add(new)
    if selected != set(range(4)):
        raise RuntimeError(f'{binary}: expected to follow all four cars, saw {selected}')
    return views, targets, fades


def compare_presentation(folder, stage, tick, size):
    images = []
    for label in ('reference', 'candidate'):
        path = folder / label / f'{stage}-{tick}.rgb'
        data = path.read_bytes()
        if len(data) != size[0] * size[1] * 3:
            raise RuntimeError(f'{path}: incomplete RGB readback')
        images.append(Image.frombytes('RGB', size, data))
    diff = ImageChops.difference(*images)
    r, g, b = diff.split()
    mask = ImageChops.lighter(ImageChops.lighter(r, g), b)
    pixels = mask.width * mask.height
    changed = pixels - mask.histogram()[0]
    # A single lens-flare pixel rounds one level differently after the scene
    # pass. Keep the bound per readback; the RGBA road and scene checks are exact.
    if changed > 1 or mask.getextrema()[1] > 1:
        raise RuntimeError(f'{folder.name} {stage}-{tick}: {changed} presented pixels differ, '
                           f'largest channel error {mask.getextrema()[1]}')
    if changed:
        print(f'{folder.name} {stage}-{tick}: one-level RGB differences in {changed} of {pixels} pixels', flush=True)
    return images[1], changed


def verify_fades(folder, targets, fades, step, keep):
    exact = 0
    readbacks = 0
    for tick, (strength, w, h) in fades.items():
        incoming, changed = compare_presentation(folder, 'unfaded', tick, (w, h))
        shown, changed_shown = compare_presentation(folder, 'faded', tick, (w, h))
        exact += (changed == 0) + (changed_shown == 0)
        readbacks += 2
        if keep:
            shown.save(folder / f'faded-{tick}.png')
        same = ImageChops.difference(incoming, shown).getbbox() is None
        if (strength > 0.05 and same) or (strength == 0 and not same):
            raise RuntimeError(f'{folder.name} tick {tick}: unexpected composite at fade strength {strength}')
        if tick - step in PRESSES:
            previous, changed = compare_presentation(folder, 'previous', tick, (w, h))
            exact += changed == 0
            readbacks += 1
            # On the first presentation of a one-second fade the outgoing
            # frame still dominates. Check every channel to catch a lost plane.
            separation = ImageStat.Stat(ImageChops.difference(previous, incoming)).mean
            residual = ImageStat.Stat(ImageChops.difference(previous, shown)).mean
            if any(gap < 1 or error >= gap / 2 for gap, error in zip(separation, residual)):
                raise RuntimeError(f'{folder.name} tick {tick}: missing outgoing picture, '
                                   f'per-channel RGB distances before/after blend {separation} / {residual}')
    sequence = [targets[t][0] for t in [48, *(p + step for p in PRESSES)]]
    print(f'{folder.name}: car sequence {sequence}, {exact}/{readbacks} RGB24 readbacks byte-identical',
          flush=True)


def verify(binaries, disc, folder, detail, step, keep):
    ticks = sorted({48, 92, 620, *(tick + delta for tick in PRESSES for delta in (0, step, 2*step))})
    results = [capture(binary, disc, folder / label, detail, step, ticks) for label, binary in binaries]
    if results[0] != results[1]:
        raise RuntimeError('camera history, target cars or fade timers differ between builds')
    compare(folder, keep, ticks)
    _, targets, fades = results[0]
    verify_fades(folder, targets, fades, step, keep)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('install', type=Path, help='US v1.10 disc-image installation')
    parser.add_argument('--reference', type=Path, required=True, help='reference gt3pc_vk executable')
    parser.add_argument('--candidate', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    parser.add_argument('--recording', type=Path, help='reuse recording.bin produced by a previous run')
    parser.add_argument('--detail', choices=DETAILS, default='normal')
    parser.add_argument('--output', type=Path, help='keep the recording, captures and logs in a new directory')
    args = parser.parse_args()
    binaries = [('reference', args.reference.resolve()), ('candidate', args.candidate.resolve())]
    with TemporaryDirectory(prefix='gt3-reverse-') as temp:
        output = args.output.resolve() if args.output else Path(temp) / 'captures'
        output.mkdir(parents=True)
        disc = Path(temp) / 'disc'
        (disc / 'demo').mkdir(parents=True)
        copyfile(args.install / 'gt3pc_install.txt', disc / 'gt3pc_install.txt')
        recording = args.recording or record(args.candidate.resolve(), disc, output / 'live')
        copyfile(recording, disc / REPLAY)
        for step in (1, 2):
            print(f'Comparing {step} simulation tick(s) per draw ...', flush=True)
            verify(binaries, disc, output / f'{args.detail}-{step}', args.detail, step, bool(args.output))


if __name__ == '__main__':
    main()
