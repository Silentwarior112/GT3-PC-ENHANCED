#!/usr/bin/env python3
"""Check the native disc replay viewer's trajectory and natural return against PCSX2 Software."""
import argparse
from pathlib import Path
import re
import shutil
import tempfile

from verify_x64_replay import CLOSE, GDB_SETUP, run_game


# Disc filename, first and last consecutive PCSX2 samples to hash, final input on return.
# SCES-50294 and PBPX-95503 v1.10, foreground Demo in PCSX2 2.8.2 Software.
CASES = {
    'pal_s8': ('L0S0008_p', 1, 4992, 4992, 'bb7cd61ae1502c6e6a37ece744263c8ff165b73cc8a4e7938f10088f88cc0733'),
    'pal_tt1': ('AT010001_p', 4, 2337, 2337, '0fde81f7fac5676616678af59ed27d890e4870a7bf02dad961ab679398eed51a'),
    'us_a1': ('L0A0001', 50, 500, 2896, '4d412882cb31bef17989dbdd3d2b2b294c74e7fd9211e09271a5fd5f62560818'),
    'bundled_tt1': ('AT010001', 147, 1476, 1476, '9b5118aff9486d22b53086451c9877783612e0ae799fa0bdde7777ac852ba368'),
    'bundled_b4': ('L0B0004', 230, 550, 2811, '7caf90c28c4b1dd0b50f25a704824e93e867039006ebec2a17ec3be691b2c0c7'),
    'menu_ia4': ('LIA0004', 1, 2820, 2820, '705a83a9112d542808de998c1642a31a4ad974c80f6c70e43a56aba507451e7e'),
}


def commands(first, last, menu_event=None):
    setup = GDB_SETUP
    if menu_event:
        setup += f"""
tbreak *memorycard_warning
run
set $status=getGameStatus()
set {{char[8]}}$status->menu.event="{menu_event}"
set $pc=(void*)main_license_test
tbreak qm_demo
continue
tbreak RacePS2Base::virtual_41
continue
"""
    return setup + f"""
python
import hashlib
digest = hashlib.sha256()
previous = 0
class Sample(gdb.Breakpoint):
    def stop(self):
        global previous
        car = gdb.parse_and_eval('dc->org->entries->cars[0]->state')
        frame = int(car['input']['rec']['rec']['frames'])
        if frame != previous + 1:
            raise gdb.GdbError(f'Input skipped or repeated at {{frame}}')
        previous = frame
        if frame == 1:
            gdb.execute('set variable s_replayStep=6')
        if {first} <= frame <= {last}:
            st = car['st']
            read = gdb.selected_inferior().read_memory
            digest.update(read(st['pos'].address, 12))
            digest.update(read(st['yaw'].address, 4))
        return False
probe = Sample('pc_replay_sync_frame', internal=True)
end
{'finish' if menu_event else 'run'}
python print('DISC-REPLAY', previous, digest.hexdigest())
""" + ('python probe.enabled=False\n' + CLOSE if menu_event else '')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc', type=Path)
    parser.add_argument('--binary', required=True, type=Path)
    parser.add_argument('--case', required=True, choices=CASES)
    args = parser.parse_args()
    name, first, last, end, digest = CASES[args.case]
    menu = args.case.startswith('menu_')
    with tempfile.TemporaryDirectory(prefix='gt3-disc-replay-') as temp:
        work = Path(temp)
        disc = args.disc.resolve()
        marker = disc / 'gt3pc_install.txt'
        mounted = any(line.startswith('image ') for line in marker.read_text().splitlines())
        if mounted:
            # Read directly from the image even when the installed plain name is a PC recording.
            disc = work / 'disc'
            disc.mkdir()
            shutil.copyfile(marker, disc / marker.name)
        if args.case.startswith('bundled_') or menu:
            if not mounted:
                # Override only the demo in a private copy of the directory layout.
                source = disc
                disc = work / 'disc'
                disc.mkdir()
                for entry in source.iterdir():
                    if entry.name != 'demo':
                        (disc / entry.name).symlink_to(entry)
            (disc / 'demo').mkdir()
            shutil.copyfile(Path(__file__).resolve().parents[1] / 'demo' / name, disc / 'demo' / name)
        keys = ['--test-keys', '5:Right,6:Right,7:Z'] if menu else ['--test-replay', 'demo/' + name]
        log = run_game(args.binary.resolve(), disc, work,
                       '[Display]\nWidth=640\nHeight=480\nRefresh=60\n[Graphics]\nVSync=0\n',
                       commands(first, last, name if menu else None), keys, 80, validation=False)
    if not re.search(rf'^DISC-REPLAY {end} {digest}$', log, re.M) or (not menu and 'game: main returned 0' not in log):
        raise RuntimeError(f'{name} diverged or failed to return at input {end}\n{log[-1700:]}')
    print(f'{name} matched inputs {first} through {last} and returned at input {end}')


if __name__ == '__main__':
    main()
