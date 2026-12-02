#!/usr/bin/env python3
"""Check PAL rally dust at fixed and intermediate ticks on the Linux Vulkan renderer."""
import argparse
import os
from pathlib import Path
from tempfile import TemporaryDirectory

import verify_x64_replay as replay


TICKS = (210, 220)
INI = ('[Display]\nWidth=640\nHeight=480\nRefresh=60\nGameClockSync=ntsc\n'
       '[Graphics]\nRenderScale=100\nVSync=1\nReflectionResolution=normal\n')


def capture(binary, disc, folder, lag):
    commands = replay.GDB_SETUP + replay.fixed_ticks(1) + replay.REACH + replay.S5_EVENTS + replay.RECORDING
    for tick in TICKS:
        commands += f'''
tbreak RaceSmoke::render if s_tickNo==$firstShot+{tick}
python reach("RaceSmoke::render","continue")
set $sampled=1
set $sm=this
up
set $w=buf->width
set $h=buf->height
set $size=$w*$h*4
set $base=buf->addr>>6
set $bw=($w+63)>>6
down
set $savedLag=g_pcViewLag
set variable g_pcViewLag={lag}
set $a=(char*)calloc(1,$size)
set $b=(char*)calloc(1,$size)
call (void)pglr_readback($base,$bw,0,0,0,$w,$h,$a,0,0,0)
finish
set variable g_pcViewLag=$savedLag
dump binary memory strips-{tick}.bin $sm->pkStart $sm->pkCur
python
# Compare the live particles only. Unused slots can contain allocator bytes.
with open("particles-{tick}.bin", "wb") as f:
    index = int(gdb.parse_and_eval("$sm->activeHead"))
    seen = set()
    while index >= 0:
        if index in seen or index >= 1024:
            raise RuntimeError("invalid active smoke list")
        seen.add(index)
        p = gdb.parse_and_eval("$sm->particles") + index
        f.write(index.to_bytes(2, "little"))
        f.write(gdb.selected_inferior().read_memory(int(p), p.type.target().sizeof))
        index = int(p.dereference()["next"])
end
call (void)pglr_readback($base,$bw,0,0,0,$w,$h,$b,0,0,0)
tbreak gt3vk::GsRenderer::readback if command.dst==$b
python reach("gt3vk::GsRenderer::readback","continue")
finish
dump binary memory before-{tick}.rgba $a $a+$size
dump binary memory after-{tick}.rgba $b $b+$size
call (void)free($a)
call (void)free($b)
'''
    replay.run_game(binary, disc, folder, INI, commands + replay.CLOSE, ['--test-replay', 'demo/L0R0002_p'], 120)


def verify(fixed, half, baseline=None):
    for tick in TICKS:
        for name, same in [('particles', True), ('before', True), ('strips', False), ('after', False)]:
            ext = 'rgba' if name in ('before', 'after') else 'bin'
            file = f'{name}-{tick}.{ext}'
            a = (fixed / file).read_bytes()
            b = (half / file).read_bytes()
            if not a or not b or (a == b) != same:
                raise ValueError(f'Unexpected result for {file} at half a tick')
            if baseline and name == 'strips' and a != (baseline / file).read_bytes():
                raise ValueError(f'Fixed-tick particle packet changed at tick {tick}')
        print(f'R-2 tick {tick}: same simulation and incoming scene, distinct dust geometry and rendered pixels')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path, help='installed PAL game data')
    parser.add_argument('--binary', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    parser.add_argument('--baseline', type=Path, help='compare fixed-tick packets against this earlier game build')
    args = parser.parse_args()
    os.environ['SDL_AUDIO_DRIVER'] = 'dummy'
    with TemporaryDirectory(prefix='ot3-rally-') as temp:
        root = Path(temp)
        for label, lag in [('fixed', 0), ('half', 0.5)]:
            capture(args.binary.resolve(), args.disc.resolve(), root / label, lag)
        baseline = None
        if args.baseline:
            baseline = root / 'baseline'
            capture(args.baseline.resolve(), args.disc.resolve(), baseline, 0)
        verify(root / 'fixed', root / 'half', baseline)


if __name__ == '__main__':
    main()
