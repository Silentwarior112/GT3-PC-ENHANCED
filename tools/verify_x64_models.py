#!/usr/bin/env python3
"""Diagnose differences in CarModel draws between two native Linux builds."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from gt3vol import Volume


CARS = ('cars/day/am0006', 'cars/night/am0006', 'cars/day/ho0022', 'cars/day/li0002')
SCENES = ('rear', 'paint', 'braking', 'no-reflection', 'middle', 'far', 'front', 'animated', 'restored')


def verify(vol, bins, output, inputs, release='us-v1.10'):
    envmap = inputs / 'reflection.img'
    envmap.write_bytes(vol.read('race/reflection.img'))
    # The US animated car is absent from the PAL release. Exercise a PAL-only body there.
    regional_car = 'cars/day/ma1111' if release == 'pal-v1.00' else 'cars/day/la0008'
    for name in (*CARS, regional_car):
        car = inputs / name.rsplit('/', 1)[1]
        car.write_bytes(vol.read(name))
        results = []
        for label, binary in bins:
            folder = output / label / name
            result = subprocess.run([binary, car, envmap, folder], text=True, stdout=subprocess.PIPE,
                                    env={**os.environ, 'GT3PC_VULKAN_VALIDATION': '1'}, check=True)
            if 'validation errors=0 warnings=0' not in result.stdout:
                raise RuntimeError(f'{label} {name}: Vulkan validation failed')
            values = {scene: (int(packets), int(pixels)) for scene, packets, pixels in
                      re.findall(r'^(\S+) packets=(\d+) changed_pixels=(\d+)$', result.stdout, re.M)}
            if set(values) != set(SCENES) or any(packets <= 0 for packets, _ in values.values()):
                raise RuntimeError(f'{label} {name}: incomplete game draw')
            hashes = {}
            for scene in SCENES:
                with (folder / f'{scene}.png').open('rb') as f:
                    hashes[scene] = hashlib.file_digest(f, 'sha256').digest()
            changes = {'braking', 'no-reflection', 'middle', 'far', 'front'}
            if car.name in ('am0006', 'ho0022'):
                changes.add('paint')
            if car.name == 'la0008':
                changes.add('animated')
            for scene, (_, pixels) in values.items():
                if (pixels > 0) != (scene in changes) or (hashes[scene] != hashes['rear']) != (scene in changes):
                    raise RuntimeError(f'{label} {name}: unexpected {scene} result ({pixels} pixels)')
            results.append((values, hashes))
        if results[0] != results[1]:
            raise RuntimeError(f'{name}: the two builds disagree on images or packet counts')
        print(f'{name}: all {len(SCENES)} captures match')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('volume', type=Path)
    parser.add_argument('--release', choices=('us-v1.10', 'pal-v1.00'), default='us-v1.10')
    parser.add_argument('--reference', type=Path, required=True, help='reference model_draw_test executable')
    parser.add_argument('--candidate', type=Path, default=Path('build/linux-x64-game/bin/model_draw_test'))
    parser.add_argument('--output', type=Path, help='keep PNG captures under this directory')
    args = parser.parse_args()
    with TemporaryDirectory(prefix='gt3-model-') as temp:
        verify(Volume(args.volume), [('reference', args.reference.resolve()), ('candidate', args.candidate.resolve())],
               args.output.resolve() if args.output else Path(temp) / 'captures', Path(temp), args.release)
