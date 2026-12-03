#!/usr/bin/env python3
"""Compare native disc loader, mixer and movie decoder outputs between two builds on a retail GT3.VOL."""
import argparse
import csv
import hashlib
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

from gt3vol import Volume


def require(value, message):
    if not value:
        raise RuntimeError(message)


def run(bin_dir, tool, args, work):
    return subprocess.run([bin_dir / tool, *map(str, args)], cwd=work, check=True,
                          stdout=subprocess.PIPE, text=True).stdout


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def check_realtime(disk, traces):
    magic, version, texts, count, stride = struct.unpack_from('<4s4I', disk)
    require(magic == b'MLTX' and version == 2 and count and stride and
            20 + 8 * count <= texts and texts + 7 * stride == len(disk), 'invalid realtime text table')
    name_words = [20 + 8 * i for i in range(count)]
    for word in name_words:
        name, offset = struct.unpack_from('<II', disk, word)
        require(20 + 8 * count <= name < texts and disk.find(b'\0', name, texts) >= 0,
                'invalid realtime name')
        for lang in range(7):
            block = texts + lang * stride
            require(offset < stride and disk.find(b'\0', block + offset, block + stride) >= 0,
                    'invalid realtime translation')
    for trace in traces:
        address, size, checksum = trace.split()[-3:]
        expected = bytearray(disk)
        for word in [8, *name_words]:
            relative, = struct.unpack_from('<I', disk, word)
            struct.pack_into('<I', expected, word, int(address, 16) + relative)
        result = 14695981039346656037
        for value in expected:
            result = ((result ^ value) * 1099511628211) & 0xffffffffffffffff
        require(len(expected) == int(size) and result == int(checksum, 16), 'realtime relocation differs')
    print(f'realtime: {count} indexed keys across 7 language blocks match the disc')


def compare_wav(files, rate, expected_frames=None):
    require(digest(files[0]) == digest(files[1]), f'{files[0].name}: PCM differs')
    with wave.open(str(files[0]), 'rb') as wav:
        frames = wav.getnframes()
        require((wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) == (rate, 2, 2),
                f'{files[0].name}: unexpected PCM format')
        require(frames > 0 and (expected_frames is None or frames == expected_frames),
                f'{files[0].name}: unexpected sample count {frames}')
        require(any(any(block) for block in iter(lambda: wav.readframes(32768), b'')),
                f'{files[0].name}: silent')
    print(f'{files[0].name}: {frames} matching stereo frames at {rate} Hz')


def verify(vol_path, bins, work, release='us-v1.10'):
    vol = Volume(vol_path)
    pal = release == 'pal-v1.00'
    course_region = 'UK' if pal else 'US'
    names = [p for p, _, typ, *_ in vol.walk() if typ != 1]
    inputs = work / 'inputs'
    outputs = [work / 'reference', work / 'candidate']
    for d in outputs:
        d.mkdir()

    def extract(name):
        dest = inputs / name
        require(dest.resolve().is_relative_to(inputs), f'invalid volume path {name}')
        if not dest.exists():
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(vol.read(name))
        return dest

    groups = {
        # The game loads the full-size directory. The texture checker also decodes
        # the older, 32-byte directory in the disc's unused image packs.
        'imgs': [n for n in names if n.endswith(('/display.imgs', '/arcade_menu.imgs'))],
        'prize': [n for n in names if n.endswith('.prm')],
        'logger': [n for n in names if n.startswith('logger/')],
        'mbl': [n for n in names if n.endswith('.mbl')],
        'pmb': ['menu/BR/arcade1.pmb', 'menu/FR/arcade1.pmb' if pal else 'menu/US/arcade1.pmb'],
        'gcf-header': [n for n in names if n.endswith('.gcf')],
        'realtime': ['text/realtime.dat'],
        'font': ['font/system.fnt', 'font/menu.fnt'], 'kanji': ['font/system.kf'],
        'ads-inf': ['bgm/ads.inf'], 'music-inf': ['music/music.inf'], 'se-inf': ['sound/se.inf'],
        'car': ['cars/day/am0006', 'cars/night/am0006'],
        'course': [f'courses/{course_region}/route5_dry', f'courses/{course_region}/tahitimaze'],
    }
    for kind, group in groups.items():
        require(group, f'no {kind} files')
        for name in group:
            extract(name)
        traces = [run(b, 'disc_layout_test', [kind, *group], inputs).splitlines() for b in bins]
        require(len(traces[0]) == 2 * len(group) and traces[0] == traces[1], f'{kind}: relocation differs')
        if kind == 'realtime':
            check_realtime((inputs / group[0]).read_bytes(), traces[0])
        if kind == 'mbl':
            expanded = sum(int(line.split()[-2]) > (inputs / name).stat().st_size
                           for name, line in zip(group, traces[0][::2]))
            require(expanded == 19, f'expected 19 expanded menu files, got {expanded}')
        print(f'{kind}: {len(group)} files match at both addresses')

    def sound(name, args, seconds):
        logs = [run(b, 'sndgame', args, d) for b, d in zip(bins, outputs)]
        status = [[line for line in log.splitlines() if 'pdibgm_' in line] for log in logs]
        require(status[0] == status[1], f'{name}: stream positions differ')
        compare_wav([d / name for d in outputs], 48000, int(seconds * 48000))
        return status[0]

    sound('engine.wav', ['engine', extract('sound/engine/10024'), 'engine.wav', 8], 8.5)
    sound('music.wav', ['music', extract('music/music.ins'), extract('music/music.seq'),
                        0, 'music.wav', 12], 12)
    _, _, lsn, size, _ = vol.lookup('bgm/i_race_e02.ads' if pal else 'bgm/i_race_a01.ads')
    ads = ['ads', vol_path, lsn, size]
    end = sound('ads.wav', [*ads, 'ads.wav', 60, '--pause', '2,4'], 60)
    loop = sound('loop.wav', [*ads, 'loop.wav', 60, '--loop'], 60)
    require(any('ended 1' in s for s in end) and any('pdibgm_resume' in s for s in end),
            'ADS did not resume and reach end')
    paused = [int(s.split(' pos ')[1].split()[0]) for s in end if ' pos ' in s]
    require(len(paused) >= 3 and 0 <= paused[1] - paused[0] <= 2048 and paused[2] > paused[1] + 80000,
            'ADS playhead did not hold during pause and advance after resume')
    # After wrapping, its position decreases while the same stream stays active.
    positions = [int(s.split(' pos ')[1].split()[0]) for s in loop if ' pos ' in s]
    require(any(b < a for a, b in zip(positions, positions[1:])) and
            all('ended 1' not in s for s in loop), 'ADS did not loop')

    opening_audio = 9558528 if pal else 9952768
    movies = [('opening', 1, 1800, 4, 5479 if pal else 6796, 5163 if pal else 3995),
              ('menu_bg2', 2, 120, 3, 300 if pal else 360, 6482 if pal else 5509)]
    for name, loops, every, count, per_pass, first_pts in movies:
        stream = extract(f'stream/{name}.pss')
        args = ['decode', stream, '--loop', loops, '--timing', f'{name}.csv',
                '--out', name, '--every', every, '--count', count]
        if loops == 1:
            args += ['--wav', 'opening.wav']
        for b, d in zip(bins, outputs):
            log = run(b, 'pssdump', args, d)
            require('errors 0, concealed mbs 0, unsupported 0, skipped pictures 0' in log and
                    '0 resync bytes, 0 errors' in log, f'{name}: decoder reported errors')
        trace = [d / f'{name}.csv' for d in outputs]
        require(digest(trace[0]) == digest(trace[1]), f'{name}: video/audio timeline differs')
        with trace[0].open() as f:
            rows = list(csv.DictReader(f))
        timestamps = [int(r['display_us']) for r in rows]
        audio_frames = [int(r['audio_frames']) for r in rows]
        require(len(rows) == per_pass * loops and
                all(int(r['frame']) == i and int(r['loop']) == i // per_pass for i, r in enumerate(rows)),
                f'{name}: incomplete timeline')
        require(int(rows[0]['pts90k']) == first_pts and timestamps[0] == 0 and
                all(a < b for a, b in zip(timestamps, timestamps[1:])), f'{name}: invalid display timestamps')
        if pal:
            require(all(t == i * 40000 for i, t in enumerate(timestamps)), f'{name}: PAL cadence differs')
        require(audio_frames == sorted(audio_frames) and audio_frames[-1] == (opening_audio if loops == 1 else 0),
                f'{name}: invalid audio timeline')
        captures = [{p.name: digest(p) for p in (d / name).glob('*.png')} for d in outputs]
        require(len(captures[0]) == count and captures[0] == captures[1], f'{name}: pictures differ')
        if loops == 1:
            compare_wav([d / 'opening.wav' for d in outputs], 44100, opening_audio)
        print(f'{name}: {len(rows)} frame timestamps, {loops} pass(es), {count} decoded pictures match')


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('volume', type=Path)
    ap.add_argument('--release', choices=('us-v1.10', 'pal-v1.00'), default='us-v1.10')
    ap.add_argument('--reference', type=Path, required=True, help='reference bin directory with disc_layout_test, sndgame and pssdump')
    ap.add_argument('--candidate', type=Path, default=Path('build/linux-x64-game/bin'))
    args = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix='gt3-disc-') as temp:
        verify(args.volume.resolve(), [args.reference.resolve(), args.candidate.resolve()], Path(temp), args.release)
