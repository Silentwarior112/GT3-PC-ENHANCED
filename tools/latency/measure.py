#!/usr/bin/env python3
"""Measure a virtual pad press to a visible Arcade response in the primary Linux KMS framebuffer."""
import argparse
from contextlib import contextmanager
import csv
import ctypes as C
import math
from pathlib import Path
import random
import socket
import statistics
import struct
import subprocess
import tempfile
import time

import numpy as np


MODE_COLUMNS = ('output_width', 'output_height', 'output_millihz', 'vrr_enabled')


class Screen:
    def __init__(self, library, pid, crtc):
        self.lib = C.CDLL(str(library.resolve()), use_errno=True)
        self.lib.open_display.argtypes = [C.c_int, C.c_int, C.c_uint, C.POINTER(C.c_int), C.POINTER(C.c_int)]
        self.lib.read_pixels.argtypes = [C.c_int, C.c_int, C.c_int, C.c_int, C.c_void_p, C.c_bool]
        self.lib.output_mode.argtypes = [C.POINTER(C.c_int)]
        self.lib.vblank_sample.argtypes = [C.POINTER(C.c_uint64), C.POINTER(C.c_uint64)]
        width, height = C.c_int(), C.c_int()
        for fd in Path(f'/proc/{pid}/fd').iterdir():
            try:
                card = fd.readlink()
            except FileNotFoundError:
                continue
            if card.parent != Path('/dev/dri') or not card.name.startswith('card'):
                continue
            result = self.lib.open_display(pid, int(fd.name), crtc, C.byref(width), C.byref(height))
            if result == 1:
                self.width, self.height = width.value, height.value
                self.region(0, 0, self.width, self.height)
                return
            if result == -1:
                raise OSError(C.get_errno(), 'Could not duplicate the KMS descriptor or open its render node')
            if result < 0:
                raise RuntimeError('Could not import the primary framebuffer. Check the CRTC and SDR output format.')
        raise RuntimeError('The selected process has no active primary framebuffer on this CRTC')

    def region(self, x, y, width, height):
        self.box = tuple(map(int, (x, y, width, height)))
        self.rgba = np.empty((height, width, 4), dtype='uint8')

    def read(self, force=False):
        result = self.lib.read_pixels(*self.box, self.rgba.ctypes.data, force)
        if result < 0:
            raise RuntimeError('The primary framebuffer could not be read')
        return result == 1

    def mode(self):
        values = (C.c_int * 4)()
        if self.lib.output_mode(values) < 0:
            raise RuntimeError('Could not read the active output mode')
        return tuple(values)

    def vblank(self):
        seq, stamp = C.c_uint64(), C.c_uint64()
        if self.lib.vblank_sample(C.byref(seq), C.byref(stamp)) == 0:
            return seq.value, stamp.value


class Pad:
    def __init__(self, server, client):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.sock.settimeout(1)
        self.sock.bind(str(client))
        self.sock.connect(str(server))

    def button(self, index, down):
        self.sock.send(bytes([index, down]))
        ns, = struct.unpack('=Q', self.sock.recv(8))
        if not ns:
            raise RuntimeError('SDL rejected the virtual button change')
        return ns


def observe(screen, changed, start):
    while time.monotonic_ns() - start < 750_000_000:
        if screen.read():
            seen = time.monotonic_ns()
            if changed():
                return seen
        time.sleep(.0008)
    raise RuntimeError('No visible response within 750 ms. Check the scene, bindings and selected output.')


def menu_trials(screen, pad, count, rng):
    # Single Race and Time Trial have gold text when selected. Use the 4:3 menu area.
    width = min(screen.width, round(screen.height * 4 / 3))
    x = (screen.width - width) // 2 + int(width * .27)
    y = int(screen.height * .18)
    screen.region(x, y, int(width * .24), int(screen.height * .18))
    lines = [(int(screen.height * a) - y, int(screen.height * b) - y)
             for a, b in ((.187, .249), (.280, .345))]

    def selected(row, settled=False):
        amounts = []
        for top, bottom in lines:
            r, g, b = screen.rgba[top:bottom, :, :3].transpose(2, 0, 1)
            amounts.append(np.count_nonzero((r > 150) & (g > 70) & (g < .90 * r) & (b < .60 * g)))
        other = amounts[1 - row]
        # Other screens can have gold artwork in both bands. A settled
        # Arcade list has grey text on the unselected line.
        return amounts[row] > other + 60 and (not settled or other < amounts[row] * .10)

    for i in range(count):
        time.sleep(rng.uniform(.20, .30))
        target = 1 - i % 2
        screen.read(force=True)
        if not selected(1 - target, settled=True):
            raise RuntimeError('Expected the previous Arcade selection. Start with Single Race highlighted.')
        button = 12 if target else 11  # SDL D-pad Down / Up
        start = pad.button(button, True)
        try:
            seen = observe(screen, lambda: selected(target), start)
        finally:
            pad.button(button, False)
        yield button, start, seen


def red_mask(pixels):
    r, g, b = pixels[:, :, :3].transpose(2, 0, 1)
    return (r > 55) & (g < .48 * r) & (b < .48 * r)


def idle_needle(screen):
    # On the default bumper HUD the idle tach needle is the long red horizontal
    # stroke to the right of the speedometer. Calibrate separately for each HUD.
    screen.read(force=True)
    h, w = screen.height, screen.width
    mask = red_mask(screen.rgba)
    mask[:, :int(w * .49)] = False
    mask[:, int(w * .89):] = False
    best = (0, 0, 0)
    for y in range(int(h * .84), int(h * .96)):
        line = mask[y]
        starts = np.flatnonzero(line & ~np.roll(line, 1))
        ends = np.flatnonzero(line & ~np.roll(line, -1))
        for left, right in zip(starts, ends):
            if right - left > best[0]:
                best = (right - left, left, y)
    span, left, y = map(int, best)
    if span < h * .05:
        raise RuntimeError('No idle tach needle found. Stop the car in bumper view with the full HUD.')
    height = max(3, round(h / 180))
    screen.region(left + span // 6, y - height // 2, span // 2, height)
    print('Idle needle region (x, y, width, height)', screen.box, flush=True)


def throttle_trials(screen, pad, count, rng):
    def red():
        return np.count_nonzero(red_mask(screen.rgba))

    pad.button(2, True)  # brake held throughout, car stationary
    try:
        time.sleep(2)
        idle_needle(screen)
        screen.read(force=True)
        baseline = red()
        if baseline <= screen.box[2]:
            raise RuntimeError('Insufficient red pixels in the idle needle')
        for _ in range(count):
            time.sleep(rng.uniform(.75, 1.05))
            deadline = time.monotonic() + 3
            screen.read(force=True)
            while red() < .85 * baseline:
                if time.monotonic() >= deadline:
                    raise RuntimeError('Engine did not return to idle')
                time.sleep(.01)
                screen.read(force=True)
            idle = red()
            start = pad.button(0, True)  # accelerator
            try:
                seen = observe(screen, lambda: red() < idle / 2, start)
            finally:
                pad.button(0, False)
            yield 0, start, seen
    finally:
        pad.button(2, False)


def latency_stats(times):
    return statistics.median(times), sorted(times)[math.ceil(.95 * len(times)) - 1]


def reference_stats(path, scene, count):
    with path.open(newline='') as source:
        rows = list(csv.DictReader(source))
    buttons = [12 if i % 2 == 0 else 11 for i in range(count)] if scene == 'menu' else [0] * count
    if [int(row['button']) for row in rows] != buttons:
        raise ValueError('Reference must have the same scene and number of completed trials')
    times = [(int(row['observed_monotonic_ns']) - int(row['input_monotonic_ns'])) / 1e6 for row in rows]
    if min(times) <= 0:
        raise ValueError('Reference contains an invalid input or observation timestamp')
    if not all(column in rows[0] for column in MODE_COLUMNS):
        raise ValueError('Reference CSV lacks the measured KMS mode. Capture a new reference.')
    modes = {tuple(int(row[column]) for column in MODE_COLUMNS) for row in rows}
    if len(modes) != 1:
        raise ValueError('Reference output mode changed during the run')
    return modes.pop(), latency_stats(times)


@contextmanager
def kms_owner(args):
    if args.owner is not None:
        yield args.owner
        return
    if not args.launch:
        raise ValueError('--launch needs a game or compositor command')
    process = subprocess.Popen(args.launch)
    try:
        input('Press Enter here when the game is ready in the requested scene. ')
        if process.poll() is not None:
            raise RuntimeError('The KMS process exited before the measurement')
        yield process.pid
    finally:
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scene', choices=('menu', 'throttle'))
    owner = parser.add_mutually_exclusive_group(required=True)
    owner.add_argument('--owner', type=int, help='PID of the game or compositor driving KMS')
    owner.add_argument('--launch', nargs=argparse.REMAINDER, help='start the DRM owner as a child and wait for Enter')
    parser.add_argument('--crtc', type=int, required=True, help='active CRTC ID from modetest -p')
    parser.add_argument('--pad', type=Path, required=True, help='OT3_TEST_PAD socket in the game process')
    parser.add_argument('--reader', type=Path, required=True, help='path to the compiled kms_pixels.so')
    parser.add_argument('--csv', type=Path, required=True, help='new file for per-press measurements')
    parser.add_argument('--reference', type=Path, help='require lower median and p95 than this matching PCSX2 CSV')
    parser.add_argument('--trials', type=int)
    args = parser.parse_args()
    count = args.trials if args.trials is not None else (32 if args.scene == 'menu' else 24)
    if count < 1:
        parser.error('--trials must be positive')
    reference = reference_stats(args.reference, args.scene, count) if args.reference else None
    test = menu_trials if args.scene == 'menu' else throttle_trials
    rng = random.Random(197 if args.scene == 'menu' else 239)
    times = []
    with kms_owner(args) as pid, tempfile.TemporaryDirectory() as directory, args.csv.open('x', newline='') as output:
        screen = Screen(args.reader, pid, args.crtc)
        mode = screen.mode()
        print(f'Observing {screen.width}×{screen.height} primary framebuffer on CRTC {args.crtc}, '
              f'output {mode[0]}×{mode[1]} at {mode[2]/1000:g} Hz, VRR_ENABLED={mode[3]}', flush=True)
        if reference and mode != reference[0]:
            raise SystemExit(f'Output mode or VRR differs from the reference: {mode} vs {reference[0]}')
        pad = Pad(args.pad, Path(directory) / 'client.sock')
        writer = csv.writer(output)
        writer.writerow(('trial', 'button', 'input_monotonic_ns', 'observed_monotonic_ns', 'latency_ms', *MODE_COLUMNS))
        begin = screen.vblank()
        try:
            for i, (button, start, seen) in enumerate(test(screen, pad, count, rng), 1):
                ms = (seen - start) / 1e6
                times.append(ms)
                writer.writerow((i, button, start, seen, f'{ms:.3f}', *mode))
                output.flush()
        finally:
            pad.sock.close()
        if screen.mode() != mode:
            raise SystemExit('Output mode changed during the run')
        end = screen.vblank()
        if begin and end and end[1] > begin[1]:
            print(f'Mean KMS vblank rate {(end[0]-begin[0])*1e9/(end[1]-begin[1]):.2f} Hz')
    median, p95 = latency_stats(times)
    print(f'{count} presses, median {median:.2f} ms, p95 {p95:.2f} ms')
    if reference:
        ref_median, ref_p95 = reference[1]
        print(f'Reference median {ref_median:.2f} ms, p95 {ref_p95:.2f} ms')
        if median >= ref_median or p95 >= ref_p95:
            raise SystemExit('Standalone must beat the reference on both median and p95')


if __name__ == '__main__':
    main()
