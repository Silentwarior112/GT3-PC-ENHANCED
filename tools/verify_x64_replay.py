#!/usr/bin/env python3
"""Native replay probes and the S-5 comparison against PCSX2 software."""
import hashlib
import os
import re
import subprocess

from PIL import Image, ImageChops


TICKS = (47, 301, 302, 303, 662, 663, 664)
CUTS = (302, 663)
SIZE = (640, 448)
DETAILS = ('normal', 'half', 'full')

# The game's replay cameras seed themselves from the CPU cycle counter. Fix that
# input and control simulation ticks per draw on both machines, in GDB only.
GDB_SETUP = r"""
set pagination off
set confirm off
set print thread-events off
set debuginfod enabled off
handle SIGUSR1 nostop noprint pass
handle SIGUSR2 nostop noprint pass
"""


def fixed_ticks(count):
    return f"""
break gfx_perf_counter0
commands
silent
return (unsigned long long)12345
continue
end
break pc_frame_ticks
commands
silent
return (int){count}
continue
end
"""


S5_EVENTS = r"""
set $sampled=0
python
# Use race time. The render thread may tick during the loading screen.
class Cut(gdb.Breakpoint):
    def stop(self):
        tick = int(gdb.parse_and_eval("s_tickNo"))
        camera = int(gdb.newest_frame().read_var("camera"))
        if not int(gdb.convenience_variable("sampled")):
            gdb.set_convenience_variable("firstShot", gdb.Value(tick))
        tick -= int(gdb.convenience_variable("firstShot"))
        print("DIRECTOR", tick, camera, flush=True)
        return False
Cut("F_0020EE50", internal=True)
end
"""

REACH = r"""
python
def reach(function, command):
    gdb.execute(command)
    # A breakpoint command list that forces a return on another game thread
    # can yield to the command file before the requested breakpoint is reached.
    while gdb.newest_frame().name() != function:
        gdb.execute("continue")
end
"""

RECORDING = r"""
tbreak RaceReplayInformation::createRace
python reach("RaceReplayInformation::createRace", "run")
printf "RECORDING %s %llx %d\n",this->blk->raceName,this->blk->courseCode,this->blk->carCount
"""

# Queue the reads on either side of the real wet-road pass in the game's GS
# command list. Also capture the scene after cars, lamps and particles, before antialiasing.
WET_FRAME = r"""
tbreak RacePS2Base::drawReflections if s_tickNo==$firstShot+{tick}
python reach("RacePS2Base::drawReflections", "continue")
set $sampled=1
set $view=&s_views[0]
printf "VIEW %u %u %u %d %p %d %d\n",s_tickNo-$firstShot,$view->tick-$firstShot,$view->shot.cutSerial,$view->have,$view->shot.camera,screen->width,screen->height
{view_probe}
set $w=screen->width
set $h=screen->height
set $sz=$w*$h*4
set $base=screen->addr>>6
set $width=($w+63)>>6
set $a=(char*) calloc(1,$sz)
set $b=(char*) calloc(1,$sz)
call (void)pglr_readback($base,$width,0,0,0,$w,$h,$a,0,0,0)
finish
call (void)pglr_readback($base,$width,0,0,0,$w,$h,$b,0,0,0)
tbreak gfx_post_antialias
python reach("gfx_post_antialias", "continue")
set $c=(char*) calloc(1,$sz)
call (void)pglr_readback($base,$width,0,0,0,$w,$h,$c,0,0,0)
set $last=$c
{extra_reads}
tbreak gt3vk::GsRenderer::readback if command.dst==$last
python reach("gt3vk::GsRenderer::readback", "continue")
finish
dump binary memory before-{tick}.rgba $a $a+$sz
dump binary memory after-{tick}.rgba $b $b+$sz
dump binary memory scene-{tick}.rgba $c $c+$sz
{extra_dumps}
call (void)free($c)
call (void)free($a)
call (void)free($b)
"""


def wet_frame(tick, view_probe='', extra_reads='', extra_dumps=''):
    return WET_FRAME.format(tick=tick, view_probe=view_probe, extra_reads=extra_reads, extra_dumps=extra_dumps)


def run_game(binary, disc, folder, ini, commands, args, seconds, *, validation=True):
    shared = folder / 'shared'
    shared.mkdir(parents=True)
    (shared / 'gt3pc.ini').write_text(ini)
    (folder / 'capture.gdb').write_text(commands)
    env = dict(os.environ, XDG_DATA_HOME=str(folder / 'data'), XDG_CONFIG_HOME=str(folder / 'config'),
               XDG_CACHE_HOME=str(folder / 'cache'), GT3PC_VULKAN_VALIDATION='1' if validation else '0')
    with (folder / 'run.log').open('w') as log:
        cmd = ['gdb', '-nx', '-batch', '-x', 'capture.gdb', '--args', binary, '--data', disc,
               '--shared', shared, '--new-game', '--run-for', str(seconds), *args]
        process = subprocess.run(cmd, cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=seconds+30)
    log = (folder / 'run.log').read_text(errors='replace')
    if process.returncode or 'exited normally' not in log or 'Vulkan validation:' in log:
        raise RuntimeError(f'{binary}: game or Vulkan check failed\n{log[-2400:]}')
    return log


CLOSE = 'call (int)PostMessageW(0,16,0,0)\ncontinue\n'


def graphics_ini(detail, render_scale=25):
    return (f'[Graphics]\nRenderScale={render_scale}\nVSync=1\nReflectionResolution={detail}\n'
            '[Display]\nGameClockSync=ntsc\n')


def check_reflection_setting(detail, log):
    resolutions = re.findall(r'^settings: road reflection resolution (\w+)$', log, re.M)
    if 'settings: road reflection detail original' not in log or resolutions != ([] if detail == 'normal' else [detail]):
        raise RuntimeError(f'expected {detail} road reflection resolution, got {resolutions}')


def capture(binary, disc, folder, detail, replay='demo/L0S0005', ticks=TICKS, cuts=CUTS):
    commands = GDB_SETUP + fixed_ticks(1) + REACH + S5_EVENTS + RECORDING
    commands += ''.join(wet_frame(t) for t in ticks) + CLOSE
    log = run_game(binary, disc, folder, graphics_ini(detail), commands, ['--test-replay', replay], 180)
    check_reflection_setting(detail, log)
    return check_s5_trace(log, binary, ticks, cuts)


def check_s5_trace(log, binary, ticks=TICKS, cuts=CUTS):
    if 'RECORDING RaceLicense 99396febd32b5 1' not in log:
        raise RuntimeError(f'{binary}: playback or Vulkan check failed\n{log[-2400:]}')
    eye = re.search(r'^PC: cockpit camera: (head 1 at .*)$', log, re.M)
    if not eye:
        raise RuntimeError(f'{binary}: replay car cockpit geometry missing')
    views = {}
    for match in re.finditer(r'^VIEW (\d+) (\d+) (\d+) (\d+) (0x\w+) (\d+) (\d+)$', log, re.M):
        tick, view_tick, serial, history, camera, w, h = (int(x, 0) for x in match.groups())
        if view_tick != tick or (w, h) != SIZE or history != (1 if tick in cuts else 2):
            raise RuntimeError(f'{binary}: unexpected main view at tick {tick}: {match.group()}')
        views[tick] = (serial, camera)
    if tuple(views) != ticks:
        raise RuntimeError(f'{binary}: missing replay views, got {tuple(views)}')
    requests = [(int(t), int(c)) for t, c in re.findall(r'^DIRECTOR (\d+) (-?\d+)$', log, re.M)
                if ticks[0] <= int(t) <= ticks[-1]]
    if requests != [(t, 1) for t in cuts]:
        raise RuntimeError(f'{binary}: unexpected director requests {requests}')
    for t in cuts:
        if views[t][0] == views[t - 1][0] or views[t] != views[t + 1]:
            raise RuntimeError(f'{binary}: wrong shot identity at tick {t}')
    if len(cuts) == 2 and views[cuts[1]][1] != views[cuts[1] - 1][1]:
        raise RuntimeError(f'{binary}: second cut did not reuse the director camera')
    return eye.group(1)


def compare(output, keep, ticks=TICKS):
    signature = []
    for tick in ticks:
        samples = []
        for stage in ('before', 'after', 'scene'):
            name = f'{stage}-{tick}'
            a, b = [(output / label / f'{name}.rgba').read_bytes() for label in ('reference', 'candidate')]
            if len(a) != SIZE[0] * SIZE[1] * 4 or a != b:
                raise RuntimeError(f'{name}: reference and candidate GS buffers differ or are incomplete')
            image = Image.frombytes('RGBA', SIZE, a).convert('RGB')
            if keep:
                image.save(output / f'{name}.png')
            samples.append(image)
        diff = ImageChops.difference(samples[0], samples[1])
        if samples[1].tobytes() == samples[2].tobytes():
            raise RuntimeError(f'tick {tick}: cars and effects produced no change')
        box = diff.getbbox()
        bands = diff.split()
        mask = ImageChops.lighter(ImageChops.lighter(bands[0], bands[1]), bands[2])
        changed = SIZE[0] * SIZE[1] - mask.histogram()[0]
        lower = mask.crop((0, SIZE[1] // 2, *SIZE))
        pavement = lower.width * lower.height - lower.histogram()[0]
        if pavement < 1000:
            raise RuntimeError(f'tick {tick}: unexpected wet-road contribution ({changed} pixels, bounds {box})')
        signature.append(hashlib.sha256(samples[1].tobytes()).digest())
        print(f'{output.name} tick {tick}: all three RGBA buffers match, {changed} changed RGB pixels', flush=True)
    return tuple(signature)


if __name__ == '__main__':
    from verify_pcsx2_replay import main
    main()
