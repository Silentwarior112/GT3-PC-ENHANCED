#!/usr/bin/env python3
"""Check FSR's live input images with the PAL S-5 replay, GDB and NumPy."""
import argparse
import os
from pathlib import Path

import numpy as np

from verify_x64_replay import CLOSE, GDB_SETUP, REACH, RECORDING, fixed_ticks, run_game


# Read the independent collision mesh from the PAL disc. The cell map names
# exactly which triangles belong to each sector, including shared references.
ROAD_GEOMETRY = '''
python
import struct
from pathlib import Path
def memory(address, size):
    return bytes(gdb.selected_inferior().read_memory(int(address), size))
def disc_ptr(field):
    return struct.unpack("<I", memory(field.address, 4))[0]
def record_at(name, address):
    return gdb.Value(address).cast(gdb.lookup_type(name).pointer()).dereference()
road = record_at("Runway", disc_ptr(gdb.parse_and_eval("this->org->course->data->runway")))
grid = record_at("RunwayCellMap", disc_ptr(road["triMap"]))
count = (int(grid["nx"])-1) * (int(grid["nz"])-1)
cells = struct.unpack(f"<{count}I", memory(disc_ptr(grid["cells"]), count*4))
triangles = set()
for cell in set(cells) - {0}:
    while True:
        n, = struct.unpack("<H", memory(cell, 2))
        if n == 0:
            break
        sector, *indices = struct.unpack(f"<{n+1}H", memory(cell+2, (n+1)*2))
        triangles.update((sector, i) for i in indices)
        cell += (n+2)*2
with Path("road.xyz").open("wb") as output:
    for sector, i in sorted(triangles):
        record = record_at("RunwaySector", disc_ptr(road["sectors"]) + sector*64)
        indices = struct.unpack("<3H", memory(disc_ptr(record["tris"])+16*i, 6))
        for index in indices:
            output.write(memory(disc_ptr(record["verts"])+16*index, 12))
end
'''


def capture(binary, disc, folder, scale):
    folder.mkdir(parents=True)
    # Every phase of Quality's 18-frame jitter cycle, a lateral camera move,
    # a pan, and the first replay director cut.
    samples = [5, 6, *range(10, 28), 36, 37, 39, 40, 44, *range(301, 305)]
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
    commands += draw_after(5) + ROAD_GEOMETRY + 'call (void)debug_camera::key()\n'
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
    messages = ('FSR input checker [', 'FSR_API_DEBUG_ERROR', 'FSR_API_DEBUG_WARNING', 'Vulkan FSR 4.1.2 disabled')
    if 'FSR input checker enabled' not in log or any(word in log for word in messages) or 'Vulkan FSR 4.1.2:' not in log:
        raise RuntimeError(f'FSR provider or input checker failed. See {folder / "run.log"}')


def load_images(folder, frame, row):
    width, height = row[4:6].astype(int)
    shape = (height, width)
    color = np.fromfile(folder / f'{frame}.rgba', np.uint8).reshape(*shape, 4)[..., :3]
    depth = np.fromfile(folder / f'{frame}.depth', '<f4').reshape(shape)
    motion = np.fromfile(folder / f'{frame}.motion', '<f2').reshape(*shape, 2)
    if not np.isfinite(depth).all() or not np.isfinite(motion).all():
        raise ValueError(f'Invalid GPU readback at frame {frame}')
    return color.mean(axis=2, dtype=np.float32), depth, motion.astype(float) * [width, height]


def matrices(row):
    return row[8:24].reshape(4, 4).T, row[24:40].reshape(4, 4).T


def check_road(triangles, current, previous, depth, motion):
    # Intersect pixel rays with the disc collision mesh, independently of the
    # graphics packets and the GPU depth. Sample an unobstructed stretch of road.
    a, b, c = triangles.transpose(1, 0, 2)
    edge1, edge2 = b - a, c - a
    width, height = current[4:6].astype(int)
    view, projection = matrices(current)
    inverse = np.linalg.inv(projection @ view)
    old_view, old_projection = matrices(previous)
    eye = np.linalg.inv(view)[:3, 3]
    offset = eye - a
    cross = np.cross(offset, edge1)
    depth_errors, motion_errors, distances = [], [], []
    for y in np.linspace(.76 * height, .96 * height, 7).astype(int):
        for x in np.linspace(.30 * width, .92 * width, 20).astype(int):
            # Pixel centers and the GS raster offset are both half a physical pixel.
            uv = (np.array([x, y]) - current[6:8]) / [width, height]
            sample = inverse @ [2 * uv[0] - 1, 1 - 2 * uv[1], 0, 1]
            ray = sample[:3] / sample[3] - eye
            p = np.cross(ray, edge2)
            det = np.einsum('ij,ij->i', edge1, p)
            with np.errstate(divide='ignore', invalid='ignore'):
                u = np.einsum('ij,ij->i', offset, p) / det
                v = (cross @ ray) / det
                t = np.einsum('ij,ij->i', edge2, cross) / det
            hits = t[(u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0)]
            if not hits.size:
                continue
            world = np.r_[eye + hits.min() * ray, 1]
            reference_depth = -(view @ world)[2]
            clip_z = (float(depth[y, x]) - current[41]) / current[40]
            measured_depth = projection[2, 3] / (clip_z + projection[2, 2])
            depth_errors.append(abs(measured_depth / reference_depth - 1))
            distances.append(reference_depth)
            before = old_projection @ old_view @ world
            old_uv = before[:2] / before[3] * [.5, -.5] + .5
            reference_motion = (old_uv - uv) * [width, height]
            motion_errors.append(np.linalg.norm(motion[y, x] - reference_motion))
    if len(distances) < 100:
        raise ValueError('Too few independently visible road samples')
    depth_p95 = np.percentile(depth_errors, 95) * 100
    motion_p95 = np.percentile(motion_errors, 95)
    print(f'  {len(distances)} road points at {min(distances):.1f}–{max(distances):.1f} m, '
          f'p95 depth error {depth_p95:.4f}%, p95 motion error {motion_p95:.4f} input pixels')
    if depth_p95 > .1 or motion_p95 > .08:
        raise ValueError('GPU depth or motion disagrees with the disc road geometry')


def check_image_motion(current, previous, old_color, color, depth, motion):
    # Match corners on the barriers, signs and road in both actual color images.
    # The correspondence search never uses the motion vectors or the road mesh.
    from numpy.lib.stride_tricks import sliding_window_view
    gy, gx = np.gradient(color)
    def neighbors(values):
        return sum(np.roll(values, (i, j), (0, 1)) for i in (-2, 0, 2) for j in (-2, 0, 2))
    xx, yy, xy = neighbors(gx * gx), neighbors(gy * gy), neighbors(gx * gy)
    corners = .5 * (xx + yy - np.sqrt((xx - yy)**2 + 4 * xy**2))
    h, w = color.shape
    radius, search, tile = 5, 36, 36
    border = radius + search + 2
    errors = []
    for top in range(border, h - border - tile, tile):
        for left in range(border, w - border - tile, tile):
            window = corners[top:top + tile, left:left + tile]
            dy, dx = np.unravel_index(window.argmax(), window.shape)
            y, x = top + dy, left + dx
            if corners[y, x] < 8 or depth[y, x] <= 0 or (.42*w < x < .67*w and .46*h < y < .80*h):
                continue
            patch = color[y-radius:y+radius+1, x-radius:x+radius+1]
            span = search + radius
            candidates = sliding_window_view(old_color[y-span:y+span+1, x-span:x+span+1], patch.shape)
            costs = np.mean((candidates - patch)**2, axis=(-1, -2))
            iy, ix = np.unravel_index(costs.argmin(), costs.shape)
            if min(iy, ix, 2*search-iy, 2*search-ix) < 1:
                continue
            best = costs[iy, ix]
            other = costs.copy()
            other[max(0, iy-2):iy+3, max(0, ix-2):ix+3] = np.inf
            if best > 60 or best > .7 * other.min():
                continue
            # Fit the local 2D cost surface for the subpixel displacement.
            grad = .5 * np.array([costs[iy, ix+1]-costs[iy, ix-1], costs[iy+1, ix]-costs[iy-1, ix]])
            a = costs[iy, ix+1] + costs[iy, ix-1] - 2*best
            b = costs[iy+1, ix] + costs[iy-1, ix] - 2*best
            c = .25 * (costs[iy+1, ix+1]-costs[iy+1, ix-1]-costs[iy-1, ix+1]+costs[iy-1, ix-1])
            if a*b <= c*c:
                continue
            correction = np.linalg.solve([[a, c], [c, b]], grad)
            if max(abs(correction)) > 1:
                continue
            observed = np.array([ix, iy]) - search - correction
            expected = motion[y, x] + previous[6:8] - current[6:8]
            errors.append(np.linalg.norm(observed - expected))
    if len(errors) < 10 or np.median(errors) > .75:
        raise ValueError(f'Color feature check failed ({len(errors)} matches, errors {errors})')
    print(f'  {len(errors)} image features, median error {np.median(errors):.3f} input pixels')


def verify(folder):
    rows = np.loadtxt(folder / 'camera.tsv')
    if rows.ndim != 2 or len(rows) < 305 or rows.shape[1] != 42:
        raise ValueError('Incomplete FSR camera trace')
    if not np.all(np.diff(rows[:, :2], axis=0) == 1):
        raise ValueError('Missing FSR dispatches')
    stationary = rows[9:27]
    if np.any(stationary[:, 3]) or not np.all(stationary[:, 8:40] == stationary[0, 8:40]):
        raise ValueError('Expected a stationary camera with uninterrupted history')
    if len(np.unique(stationary[:, 6:8], axis=0)) != 18:
        raise ValueError('Missing jitter phases')
    maximum = max(np.max(abs(load_images(folder, int(row[0]), row)[2])) for row in stationary)
    if maximum > .001:
        raise ValueError(f'Stationary camera produced {maximum} input pixels of motion')
    print(f'Stationary camera, 18 jitter phases, maximum motion {maximum:.6f} input pixels')
    triangles = np.fromfile(folder / 'road.xyz', '<f4').reshape(-1, 3, 3).astype(float)
    for frame, name in ((37, 'Translation'), (40, 'Pan')):
        current, previous = rows[frame-1], rows[frame-2]
        old_color, _, _ = load_images(folder, frame-1, previous)
        color, depth, motion = load_images(folder, frame, current)
        if current[3] or np.max(np.abs(motion)) < 1:
            raise ValueError(f'Expected continuous camera motion at frame {frame}')
        print(name)
        check_road(triangles, current, previous, depth, motion)
        check_image_motion(current, previous, old_color, color, depth, motion)
    transitions = np.flatnonzero(np.diff(rows[:, 2])) + 1
    if len(transitions) != 3 or rows[transitions[0], 2] != 0 or transitions[-1] != 302:
        raise ValueError(f'Unexpected director/free-camera transitions: {transitions + 1}')
    for index in transitions:
        if rows[index, 3] != 1 or rows[index+1, 3]:
            raise ValueError(f'Unexpected reset at camera transition {index+1}')
        if np.any(load_images(folder, index+1, rows[index])[2]):
            raise ValueError(f'Stale motion at camera transition {index+1}')
    print('Free-camera entry and exit and the director cut reset exactly on the transition.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--scale', type=int, default=100)
    parser.add_argument('--binary', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    args = parser.parse_args()
    folder = args.output.resolve()
    capture(args.binary.resolve(), args.disc.resolve(), folder, args.scale)
    verify(folder)


if __name__ == '__main__':
    main()
