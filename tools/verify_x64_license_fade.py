#!/usr/bin/env python3
"""Check the PAL B-7 countdown on Vulkan with FSR off and at Quality (KMS, GDB and NumPy)."""
import argparse
import os
from pathlib import Path
import re

import numpy as np

from verify_x64_replay import CLOSE, GDB_SETUP, REACH, fixed_ticks, run_game


CUTS = (180, 120, 60)
TICKS = [cut - elapsed for cut in CUTS for elapsed in (0, 1, 2, 12)] + [0]

# Start the normal license event and select Start in its short menu.
START = '''
tbreak *_Z18memorycard_warningv
python reach("memorycard_warning", "run")
set $status=getGameStatus()
set {char[8]}$status->menu.event="L0B0007"
set $pc=(void*)_Z17main_license_testv
tbreak *_Z22run_short_menu_licenseP15ShortMenuParamsP13ShortMenuArgsP11RacePS2BasePKcS6_i
python reach("run_short_menu_license", "continue")
return (int)6
set $w=640
set $h=224
set $sz=$w*$h*4
set $mem=(char*)calloc(3,$sz)
'''

# Queue reads of the previous display buffer, the incoming scene, and the
# blended picture. All three execute in order on the real game command list.
SAMPLE = r'''
tbreak RacePS2Base::drawAfterimage if this->org->countDown=={tick}
python reach("RacePS2Base::drawAfterimage","continue")
printf "COUNTDOWN %d %.9f %dx%d\n",this->org->countDown,this->afterimage,buf->width,buf->height
set $base=buf->addr>>6
set $old=g_002F4230.frame.buf[1-g_002F4230.frame.cur].addr>>6
call (void)pglr_readback($old,10,0,0,0,$w,$h,$mem,0,0,0)
call (void)pglr_readback($base,10,0,0,0,$w,$h,$mem+$sz,0,0,0)
finish
call (void)pglr_readback($base,10,0,0,0,$w,$h,$mem+$sz*2,0,0,0)
tbreak gt3vk::GsRenderer::readback if command.dst==$mem+$sz*2
python reach("gt3vk::GsRenderer::readback","continue")
finish
dump binary memory {tick}.rgba $mem $mem+$sz*3
'''


def check(folder, log):
    fades = {int(t): float(a) for t, a in re.findall(r'^COUNTDOWN (\d+) ([\d.]+) 640x224$', log, re.M)}
    if set(fades) != set(TICKS):
        raise ValueError('Missing B-7 countdown samples')
    maximum = np.zeros(3)
    for tick in TICKS:
        rgb = np.fromfile(folder / f'{tick}.rgba', np.uint8).reshape(3, 224, 640, 4)[..., :3]
        if tick == 0:
            if fades[tick] != 0 or not np.array_equal(rgb[1], rgb[2]):
                raise ValueError('The fade continued into the race')
            continue
        # A GS sprite samples half a texel off the raw readback grid.
        # Average 8x8 patches before comparing the three channels separately.
        previous, incoming, shown = rgb.reshape(3, 28, 8, 80, 8, 3).mean(axis=(2, 4))
        if tick in CUTS:
            outgoing = previous
        weight = int(fades[tick]**3 * 128) / 128
        if weight < 0.4:
            raise ValueError(f'Missing camera fade at tick {tick}')
        error = np.abs(shown - (incoming + weight * (outgoing - incoming))).mean(axis=(0, 1))
        if error.max() > 3:
            raise ValueError(f'Tick {tick} mean RGB error {error.round(2)}')
        maximum = np.maximum(maximum, error)
    return maximum


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path)
    parser.add_argument('output', type=Path, help='new capture directory')
    parser.add_argument('--binary', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    args = parser.parse_args()
    os.environ['SDL_AUDIO_DRIVER'] = 'dummy'
    commands = GDB_SETUP + fixed_ticks(1) + REACH + START + ''.join(SAMPLE.format(tick=t) for t in TICKS) + CLOSE
    for mode in ('off', 'quality'):
        folder = args.output.resolve() / mode
        folder.mkdir(parents=True)
        ini = ('[Display]\nWidth=3840\nHeight=2160\nRefresh=120\nGameClockSync=ntsc\n'
               f'[Graphics]\nFSR4={mode}\nReflectionDetail=full\nReflectionResolution=full\n')
        log = run_game(args.binary.resolve(), args.disc.resolve(), folder, ini, commands, [], 180)
        active = 'Vulkan FSR 4.1.2:' in log
        if 'database/paramdb_eu.db' not in log or active != (mode == 'quality') or 'Vulkan FSR 4.1.2 disabled' in log:
            raise ValueError(f'Unexpected disc or FSR state in {folder / "run.log"}')
        print(f'{mode}: three B-7 cuts, maximum mean RGB error {check(folder, log).round(2)}', flush=True)


if __name__ == '__main__':
    main()
