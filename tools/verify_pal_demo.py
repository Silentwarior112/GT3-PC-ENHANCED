#!/usr/bin/env python3
"""Compare complete PAL foreground demonstrations to measured PCSX2 Software states."""
import argparse
import math
import re
from pathlib import Path
import tempfile

from verify_x64_replay import CLOSE, GDB_SETUP, run_game


# Positions in metres and raw pad values after the indicated input frame.
# SCES-50294, CRC B590CE04, S-7 menu > Demo in PCSX2 2.8.2 Software.
REFERENCE = {
    100: ((27.962133, 215.850098, 15.611785), 0, 4096, 0),
    600: ((487.732819, 169.030884, 9.959319), 0, 4096, 0),
    750: ((604.394165, 78.294563, 7.706656), 0, 0, 880),
    850: ((618.301453, 22.988586, 7.160377), -4096, 4096, 0),
}

# Digest the four little-endian float words X, Y, Z, yaw after every input.
# Wall checkpoints give the fault, control mode and applied brake.
DEMOS = {
    'S-7': ('L0S0007', 7011, '96d318d9bda6130db1039c452cb0bf7109ad1cf08e0c4a026e586202f7c41897',
            {1100: (0, 0, 0), 1317: (0, 0, 0), 1318: (1, 7, 0), 1319: (1, 7, 1)}),
    'R-1': ('L0R0001', 1293, 'c566160f4315de9c2e6f11b90b18b66efadf990d583b4bb1e3f8ff3424ce5d7a',
            {800: (0, 0, 0), 801: (1, 7, 0), 802: (1, 7, 1), 912: (1, 7, 1), 913: (1, 8, 0)}),
}


def commands(demo):
    event, length, _, wall = DEMOS[demo]
    return GDB_SETUP + r"""
tbreak *memorycard_warning
run
set $status=getGameStatus()
set {char[8]}$status->menu.event="%(event)s"
set $pc=(void*)main_license_test
tbreak qm_demo
continue
tbreak RacePS2Base::virtual_41
continue
python
import hashlib

class Checkpoint(gdb.Breakpoint):
    last = 0
    poses = hashlib.sha256()
    def stop(self):
        car = gdb.parse_and_eval("dc->org->entries->cars[0]->state")
        rec = car["input"]["rec"]["rec"]
        frame = int(rec["frames"])
        if frame != self.last + 1:
            raise gdb.GdbError(f"Expected input {self.last + 1}, got {frame}")
        self.last = frame
        st, pad = car["st"], rec["cur"]
        memory = gdb.selected_inferior().read_memory
        self.poses.update(memory(st["pos"].address, 12))
        self.poses.update(memory(st["yaw"].address, 4))
        if frame in %(wall)r:
            print("WALL", frame, int(st["fault"]), int(st["ctrlMode"]), float(st["brake"]), flush=True)
        if frame == %(length)d:
            print("TRAJECTORY", frame, self.poses.hexdigest(), flush=True)
            self.enabled = False
            return True
        if frame == %(turbo)d:
            # The game's 8x replay control still executes every physics tick.
            gdb.execute("set variable s_replayStep=6")
        if frame not in %(pad)r:
            return False
        print("PAL-S7", frame, *(float(st["pos"][i]) for i in range(3)),
              int(pad["steer"]), int(pad["throttle"]), int(pad["brake"]),
              float(st["brake"]), float(car["dt"]), float(gdb.parse_and_eval("s_batchStep")), flush=True)
        return False
Checkpoint("pc_replay_sync_frame", internal=True)
end
continue
""" % dict(event=event, wall=tuple(wall), length=length, turbo=850 if demo == 'S-7' else 2,
           pad=tuple(REFERENCE) if demo == 'S-7' else ()) + CLOSE


def check(log, demo):
    _, length, expected_hash, expected_wall = DEMOS[demo]
    digest = re.search(rf'^TRAJECTORY {length} ([a-f0-9]{{64}})$', log, re.M)
    if not digest or digest.group(1) != expected_hash:
        raise RuntimeError(f'{demo} trajectory differs from PCSX2 Software: {digest}')
    wall = {int(frame): (int(fault), int(mode), float(brake)) for frame, fault, mode, brake
            in re.findall(r'^WALL (\d+) (\d+) (\d+) ([0-9.]+)$', log, re.M)}
    if wall != expected_wall:
        raise RuntimeError(f'{demo} collision, driver control or brake diverged: {wall}')
    print(f'All {length:,} {demo} positions and headings match PCSX2 Software bit for bit')
    if demo == 'R-1':
        return
    seen = set()
    for line in log.splitlines():
        if not line.startswith('PAL-S7 '):
            continue
        _, frame, x, y, z, steer, throttle, brake, pressure, dt, period = line.split()
        frame = int(frame)
        pos, *pad = REFERENCE[frame]
        distance = math.dist(pos, (float(x), float(y), float(z)))
        print(f'S-7 input {frame}: position error {distance:.4f} m')
        if not distance <= 0.05 or list(map(int, (steer, throttle, brake))) != pad:
            raise RuntimeError(f'PAL car or recorded input diverged at frame {frame}')
        if not all(math.isclose(float(t), 0.020, abs_tol=1e-8) for t in (dt, period)):
            raise RuntimeError(f'Expected 50 Hz physics and playback at frame {frame}')
        expected_pressure = 0.293359369 if frame == 750 else 0.0
        if not math.isclose(float(pressure), expected_pressure, abs_tol=1e-6):
            raise RuntimeError(f'PAL pedal response diverged at frame {frame}')
        seen.add(frame)
    if seen != REFERENCE.keys():
        raise RuntimeError(f'Missing PAL checkpoints {REFERENCE.keys() - seen}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path)
    parser.add_argument('--binary', required=True, type=Path)
    parser.add_argument('--demo', choices=DEMOS, default='S-7')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='gt3-pal-demo-') as temp:
        log = run_game(args.binary.resolve(), args.disc.resolve(), Path(temp),
                       '[Display]\nWidth=640\nHeight=480\nRefresh=60\n[Graphics]\nRenderScale=100\n',
                       commands(args.demo), ['--test-keys', '5:Right,6:Right,7:Z'], 85,
                       validation=args.demo == 'S-7')
        check(log, args.demo)
