#!/usr/bin/env python3
"""Check FSR's live input images with the PAL S-5 replay, GDB, NumPy and Pillow."""
import argparse
import os
from pathlib import Path

import numpy as np

from verify_x64_replay import CLOSE, GDB_SETUP, REACH, RECORDING, fixed_ticks, run_game


def capture(binary, disc, folder, scale):
    folder.mkdir(parents=True)
    # Every phase of Quality's 18-frame jitter cycle, a lateral camera move,
    # a pan, and the first replay director cut.
    samples = [*range(10, 44), *range(300, 307)]
    (folder / 'samples.txt').write_text('\n'.join(map(str, samples)))
    os.environ['GT3PC_FSR_CAMERA_TRACE'] = str(folder)
    os.environ['SDL_AUDIO_DRIVER'] = 'dummy'
    commands = GDB_SETUP + fixed_ticks(1) + REACH + RECORDING
    def draw_after(count):
        return f'''
tbreak RacePS2Base::drawView
ignore $bpnum {count - 1}
python reach("RacePS2Base::drawView", "continue")
'''
    commands += draw_after(5) + 'call (void)debug_camera::key()\n'
    commands += draw_after(32) + '''
set $cam=&'pc_debugcam.cpp'::s
set $cam->eye[0]+=(0.15*$cam->base[0]/$cam->len[0])
set $cam->eye[2]+=(0.15*$cam->base[8]/$cam->len[0])
set $cam->eye[1]+=0.08
'''
    commands += draw_after(3) + 'set $cam->yaw+=0.06\n'
    commands += draw_after(4) + 'call (void)debug_camera::key()\n'
    commands += draw_after(266) + CLOSE
    ini = (f'[Display]\nWidth=1280\nHeight=720\nRefresh=120\nGameClockSync=ntsc\n'
           f'[Graphics]\nFSR4=quality\nVSync=1\nRenderScale={scale}\nReflectionResolution=full\n'
           '[Debug]\nCameraGround=0\n')
    log = run_game(binary, disc, folder, ini, commands, ['--test-replay', 'demo/L0S0005_p'], 160)
    if 'FSR input checker enabled' not in log or 'FSR input checker [' in log or 'Vulkan FSR 4.1.2:' not in log:
        raise RuntimeError(f'FSR provider or input checker failed. See {folder / "run.log"}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--scale', type=int, default=100)
    parser.add_argument('--binary', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    args = parser.parse_args()
    capture(args.binary.resolve(), args.disc.resolve(), args.output.resolve(), args.scale)


if __name__ == '__main__':
    main()
