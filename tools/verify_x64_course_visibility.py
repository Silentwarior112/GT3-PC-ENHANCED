#!/usr/bin/env python3
"""Check the native course visibility modes on the PAL Midfield and wet S-5 replays."""
import argparse
from pathlib import Path

from verify_x64_replay import CLOSE, GDB_SETUP, REACH, RECORDING, run_game


CHECK = r"""
tbreak pc_vision_parts
python reach("pc_vision_parts", "continue")
set $grid=v
set $clip=farClip
python
import struct

def records(address, fmt, count):
    size = struct.calcsize(fmt) * count
    data = gdb.selected_inferior().read_memory(address, size)
    return list(struct.iter_unpack(fmt, data))

def part_ids(address):
    count, = records(address, '<H', 1)[0]
    return [part for part, in records(address + 2, '<H', count)]

# These addresses are relocated 32-bit fields in the course, even on x64.
grid = int(gdb.parse_and_eval('$grid'))
count, points = records(grid + 0x30, '<II', 1)[0]
locations = records(points, '<Ifff', count)
groups = {parts: part_ids(parts) for parts, x, y, z in locations}
all_parts = set().union(*groups.values())
if not all_parts or len(groups) < 2:
    raise gdb.GdbError('expected multiple visibility lists')

for normal, distance in [(True, 100), (False, 100), (True, 200), (False, 300), (True, 100)]:
    gdb.execute('call (void)settings::set_lod_enabled(%d)' % normal)
    gdb.execute('call (void)settings::set_render_distance(%d)' % distance)
    sizes = []
    for _, x, y, z in locations:
        position = ','.join(format(axis, '.9g') for axis in (x, y, z))
        nearest = int(gdb.parse_and_eval('vision_nearest($grid,%s)' % position))
        local_ptr, cx, cy, cz = records(nearest, '<Ifff', 1)[0]
        local = groups[local_ptr]
        actual = part_ids(int(gdb.parse_and_eval('pc_vision_parts($grid,%s,$clip)' % position)))
        if not normal:
            expected = all_parts
        elif distance == 100:
            expected = set(local)
        else:
            radius = float(gdb.parse_and_eval('$clip')) * (distance / 100 - 1)
            expected = set().union(*(groups[p] for p, px, py, pz in locations
                if (px - cx)**2 + (py - cy)**2 + (pz - cz)**2 <= radius**2))
        if set(actual) != expected or len(actual) != len(expected) or actual[len(actual)-len(local):] != local:
            raise gdb.GdbError('wrong visibility selection or local order at %s' % position)
        sizes.append(len(actual))
    print('VISIBILITY', 'Normal' if normal else 'Always Best', distance, count, len(all_parts),
          min(sizes), max(sizes), flush=True)
end
call (void)settings::set_lod_enabled(false)
tbreak course_draw if v==$grid
python reach("course_draw", "continue")
tbreak course_draw_parts
python reach("course_draw_parts", "continue")
python
submitted = part_ids(int(gdb.parse_and_eval('parts')))
if set(submitted) != all_parts or len(submitted) != len(all_parts):
    raise gdb.GdbError('main course draw omitted or repeated a scenery part')
print('SUBMITTED', count, len(submitted), flush=True)
end
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('install', type=Path, help='PAL disc installation')
    parser.add_argument('output', type=Path, help='new directory for the test profiles and logs')
    parser.add_argument('--binary', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    args = parser.parse_args()
    for replay, points, parts in [('AT010001_p', 30, 592), ('L0S0005_p', 42, 274)]:
        folder = args.output.resolve() / replay
        folder.mkdir(parents=True, exist_ok=False)
        log = run_game(args.binary.resolve(), args.install.resolve(), folder,
                       '[Graphics]\nRenderScale=25\n', GDB_SETUP + REACH + RECORDING + CHECK + CLOSE,
                       ['--test-replay', 'demo/' + replay], 120)
        results = [line for line in log.splitlines() if line.startswith('VISIBILITY ')]
        if len(results) != 5 or f'SUBMITTED {points} {parts}' not in log.splitlines():
            raise RuntimeError(f'{replay} did not finish all visibility checks')
        print(replay, *results, sep='\n')


if __name__ == '__main__':
    main()
