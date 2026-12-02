#!/usr/bin/env python3
"""Compare PAL S-5's native and FSR 4.1.2 displayed frames across its first cut."""
import argparse
import os
import re
from pathlib import Path

from verify_x64_replay import CLOSE, GDB_SETUP, REACH, RECORDING, S5_EVENTS, fixed_ticks, run_game

TICKS = (47, 301, 302, 303)
WIDTH, HEIGHT = 1280, 720


def capture(binary, disc, folder, mode):
    folder.mkdir(parents=True)
    commands = GDB_SETUP + fixed_ticks(1) + REACH + S5_EVENTS + RECORDING
    for tick in TICKS:
        # The exact function entry avoids stopping a previous PNG writer's lambda.
        commands += f"""
tbreak RacePS2Base::drawView if s_tickNo-$firstShot=={tick}
python reach("RacePS2Base::drawView","continue")
set $sampled=1
call (void)screenshot::request()
tbreak *_ZN10screenshot4saveEOSt6vectorIhSaIhEEii
python reach("screenshot::save","continue")
printf "OUTPUT {tick} %d %d\\n",w,h
set $pixels=rgba._M_impl._M_start
dump binary memory frame-{tick}.rgba $pixels $pixels+w*h*4
"""
    ini = (f'[Display]\nWidth={WIDTH}\nHeight={HEIGHT}\nRefresh=60\nGameClockSync=ntsc\n'
           f'[Graphics]\nRenderScale=100\nVSync=1\nReflectionResolution=full\nFSR4={mode}\n')
    log = run_game(binary, disc, folder, ini, commands + CLOSE, ['--test-replay', 'demo/L0S0005_p'], 150)
    if 'DIRECTOR 302 ' not in log:
        raise RuntimeError('The expected replay cut did not occur')
    for tick in TICKS:
        if f'OUTPUT {tick} {WIDTH} {HEIGHT}' not in log:
            raise RuntimeError(f'Unexpected capture size at tick {tick}')
    if mode == 'quality' and not re.search(r'Vulkan FSR 4\.1\.2: 854x480 to 1280x720', log):
        raise RuntimeError('The requested FSR provider did not render the race view')


def main():
    from PIL import Image, ImageChops, ImageStat
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path, help='PAL v1.00 disc install')
    parser.add_argument('output', type=Path, help='new capture directory')
    parser.add_argument('--binary', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    args = parser.parse_args()
    output = args.output.resolve()
    os.environ['SDL_AUDIO_DRIVER'] = 'dummy'
    for mode in ('off', 'quality'):
        capture(args.binary.resolve(), args.disc.resolve(), output / mode, mode)
    for tick in TICKS:
        def read(mode):
            data = (output / mode / f'frame-{tick}.rgba').read_bytes()
            return Image.frombytes('RGBA', (WIDTH, HEIGHT), data).convert('RGB')
        native, fsr = read('off'), read('quality')
        difference = ImageStat.Stat(ImageChops.difference(native, fsr)).mean
        flipped = ImageStat.Stat(ImageChops.difference(native, fsr.transpose(Image.Transpose.FLIP_TOP_BOTTOM))).mean
        if not 0 < sum(difference) / 3 < 20 or sum(difference) >= sum(flipped):
            raise RuntimeError(f'Unexpected FSR picture at tick {tick}: mean RGB difference {difference}')
        print(f'PAL S-5 tick {tick}, mean RGB difference {sum(difference) / 3:.2f}/255')


if __name__ == '__main__':
    main()
