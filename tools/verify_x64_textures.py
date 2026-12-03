#!/usr/bin/env python3
"""Diagnose differences in retail texture, palette and font decoding between two native builds."""
import argparse
import struct
import subprocess
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops
from gt3vol import Volume
from verify_x64_replay import CLOSE, GDB_SETUP, REACH, fixed_ticks, graphics_ini, run_game

SIZE = (640, 448)
FACES = ('sw_16', 'sw_12', 'sq_9', 'sw_20', 'speed', 'meter', 'odo', 'rank', 'gearr')
BASELINES = (37, 79, 121, 163, 208, 248, 278, 352, 390)
# The four system fonts cover ISO code pages. Three JIS glyphs share the
# same GS upload cell. The last glyph repeats the first after two rewrites.
SETUP = r"""
tbreak RacePS2Base::drawReflections
python reach("RacePS2Base::drawReflections", "run")
# Let the first race picture reach presentation. The switch to the race aspect
# ratio changes the whole-output-pixel advances of replacement-font digits.
tbreak gfx_post_antialias
python reach("gfx_post_antialias", "continue")
set $font=&g_002F1968
set $pixels=(unsigned char*)calloc(640*448,4)
python
def call(expr):
    gdb.execute("call (void)" + expr)
def val(expr):
    return int(gdb.parse_and_eval(expr))
def frame():
    gdb.execute("tbreak gfx_post_antialias")
    reach("gfx_post_antialias","continue")
    gdb.execute("set $fb=fbWordAddr")
    call("gfx_set_draw_buffer($fb,0,640,448)")
    call("gfx_set_draw_area(0,0,640,448)")
    call("gfx_color_mask(1,1,1,1)")
    call("gfx_disable(PGL_CAP_DEPTH_TEST)")
    call("gs_set_clear_color(0x80302010)")
    call("gs_clear_buffers(1)")
def save(name):
    call("pglr_readback($fb>>6,10,0,0,0,640,448,$pixels,0,0,0)")
    gdb.execute("tbreak gt3vk::GsRenderer::readback if command.dst==$pixels")
    reach("gt3vk::GsRenderer::readback","continue")
    gdb.execute("finish")
    gdb.execute(f"dump binary memory {name}.rgba $pixels $pixels+640*448*4")
end
"""

FONT_ATLAS = r"""
python
def draw_fonts(name, palette, explicit_flush):
    frame()
    call("$font->flush()")
    call("$font->setAlign(0)")
    call("$font->setSpacingRaw(0.0f,0.0f)")
    call("$font->setColor((unsigned int)0x80ffffff)")
    for i, face in enumerate(faces):
        # Begin on palette zero first. Re-selecting the same face must pick
        # up a change of palette even when the caller keeps the batch open.
        call(f'$font->select("{face}#0")')
        if explicit_flush:
            call("$font->flush()")
        call(f'$font->select("{face}#{palette}")')
        if gdb.parse_and_eval("(char*)(uintptr_t)*(unsigned int*)$font->face").string() != face:
            raise gdb.GdbError("Missing disc font " + face)
        y = rows[i]
        call(f"$font->setPosRaw(24,{y})")
        call('$font->putString("0123456789")')
        if i < 4:
            call(f"$font->setPosRaw(215,{y})")
            for code in (ord('A'), 0x81e9, 0x82b1, ord('V')):
                call(f"$font->putChar({code})")
            call(f"$font->setPosRaw(304,{y})")
            call("$font->putChar(56)")
            for col, code in enumerate((0xc6fc, 0xcbdc, 0xb8ec, 0xc6fc)):
                call(f"$font->setPosRaw({342+56*col},{y})")
                call(f"$font->putChar({code})")
            call(f"$font->setPosRaw(584,{y})")
            call("$font->putChar(56)")
        call("$font->flush()")
    for col, pal in enumerate((palette, 1-palette, palette)):
        if explicit_flush:
            call("$font->flush()")
        call(f'$font->select("sw_16#{pal}")')
        call(f"$font->setPosRaw({24+160*col},430)")
        call('$font->putString("88")')
    call("$font->flush()")
    save(name)

if not val("$font->kanjiFont"):
    raise gdb.GdbError("Disc kanji font missing")
draw_fonts("font-first", 0, False)
draw_fonts("font-switched", 1, False)
draw_fonts("font-reference", 1, True)
draw_fonts("font-restored", 0, False)
end
"""

# File-relative offsets in the US v1.10 and PAL v1.00 course files.
SETS = (('laguna4', 'laguna', 0x30d040), ('laguna8', 'laguna', 0x3196c0),
        ('route5', 'route5', 0x4be800))
STATES = ('first', 'mid', 'stepped', 'restored')
ROUTE_STATES = ('first', 'held', 'paused', 'released', 'restored')

PALETTES = r"""
python
import struct
from pathlib import Path

def draw_set(name):
    data = Path(name + '.tex1').read_bytes()
    count, regs = struct.unpack_from('<H2xI', data, 20)
    anim, = struct.unpack_from('<I', data, 36)
    channels, table = struct.unpack_from('<H2xI', data, anim)
    entries = [struct.unpack_from('<4H2I', data, table + i*32) for i in range(channels)]
    gdb.execute(f'set $img=(Tex1Image*)pc_memalign(64,{len(data)})')
    base = val('(uintptr_t)$img')
    if not 0 < base <= 0xffffffff - len(data):
        raise gdb.GdbError('texture set outside game arena')
    game = gdb.selected_inferior()
    game.write_memory(base, data)
    call('tex1_relocate($img)')
    gdb.execute(f'set $regs=(GsTexRegs*)((char*)$img+{regs})')

    def render(state):
        if val('g_002F4230.vram.loadTex1($img)') < 0:
            raise gdb.GdbError('no VRAM for ' + name)
        call('tex1_upload_packet($img)')
        for cap in ('ALPHA_TEST', 'DEST_ALPHA', 'FOG'):
            call('gfx_disable(PGL_CAP_' + cap + ')')
        call('gfx_enable(PGL_CAP_BLEND)')
        call('gfx_blend_func(0x44,0.0f)')
        call('pgl_color(0x80808080)')
        for i in range(count):
            tex0, = struct.unpack_from('<Q', data, regs+i*40)
            w, h = 1 << ((tex0>>26)&15), 1 << ((tex0>>30)&15)
            x, y = i%8*80, i//8*72
            call(f'gfx_set_texture_regs($regs+{i})')
            call(f'gs_draw_textured_sprite({x},{y},{x+80},{y+72},0,0,{w},{h})')
        save(name + '-' + state)

    def verify_keys(mid):
        for _, _, colors, _, dest, keys in entries:
            if mid and name == 'laguna8':
                keys += 8   # identical first two keys, interpolate the next pair
            p, q = (struct.unpack_from('<I', data, keys + k)[0] for k in (4,12))
            a, b = data[p:p+4*colors], data[q:q+4*colors]
            expected = bytes((x+y)//2 for x,y in zip(a,b)) if mid else a
            if bytes(game.read_memory(base+dest,4*colors)) != expected:
                raise gdb.GdbError('palette bytes differ from disc keys: ' + name)

    frame()
    call('clut_anim_reset_all($img,-1)')
    verify_keys(False)
    render('first')
    if name != 'route5':
        dt = 0.1 if name == 'laguna4' else 2.5
        frame()
        call(f'clut_anim_pose($img,0,{dt}f)')
        verify_keys(True)
        render('mid')
        frame()
        call(f'clut_anim_step($img,{dt}f,0)')
        call('clut_anim_apply_all($img)')
        verify_keys(True)
        render('stepped')
    else:
        # The first lighting channel holds at its sixth key. Time alone
        # preserves its colours until the game's release operation.
        _, _, colors, _, dest, keys = entries[0]
        def channel():
            return bytes(game.read_memory(base + dest, colors*4))
        def step(dt):
            call(f'clut_anim_step($img,{dt}f,1)')
            call('clut_anim_apply_all($img)')
        frame()
        step(3.2)
        held = channel()
        key, = struct.unpack_from('<I', data, keys+5*8+4)
        if held != data[key:key+4*colors]:
            raise gdb.GdbError('Route 5 did not reach its hold key')
        render('held')
        frame()
        step(0.5)
        if channel() != held:
            raise gdb.GdbError('Route 5 hold changed colours')
        render('paused')
        frame()
        call('clut_anim_release($img,1)')
        step(0.1)
        if channel() == held:
            raise gdb.GdbError('Route 5 channel did not resume')
        render('released')
    frame()
    call('clut_anim_reset_all($img,-1)')
    verify_keys(False)
    render('restored')
for name in set_names:
    draw_set(name)
end
"""


def capture(binary, disc, folder, volume, vector=False, *, release='us-v1.10'):
    folder.mkdir(parents=True)
    sets = () if vector else SETS
    course_region = 'UK' if release == 'pal-v1.00' else 'US'
    for name, course, offset in sets:
        data = volume.read(f'courses/{course_region}/{course}')
        magic, base, size = struct.unpack_from('<4sI4xI', data, offset)
        if magic != b'Tex1' or base != 0 or not 48 <= size <= len(data) - offset:
            raise ValueError(f'{release}/{course}: unexpected Tex1 at {offset:#x}')
        (folder / (name + '.tex1')).write_bytes(data[offset:offset+size])
    commands = GDB_SETUP + fixed_ticks(1) + REACH + SETUP
    commands += f'python faces, rows = {FACES!r}, {BASELINES!r}\n' + FONT_ATLAS
    if sets:
        commands += f'python set_names={[s[0] for s in sets]!r}\n' + PALETTES
    # Close at a game frame boundary after the last synchronous readback.
    commands += 'tbreak gfx_post_antialias\npython reach("gfx_post_antialias","continue")\n'
    commands += CLOSE + 'if $_isvoid($_exitcode)\nbt 24\nend\n'
    replay = 'demo/L0S0005_p' if release == 'pal-v1.00' else 'demo/L0S0005'
    log = run_game(binary, disc, folder, graphics_ini('normal'), commands, ['--test-replay', replay], 240)
    if vector and (any(f'|{face} from ' not in log for face in FACES) or 'vector font: the kanji of' not in log):
        raise ValueError('the game did not load the Latin and Japanese replacement faces')


def different_pixels(a, b):
    bands = ImageChops.difference(a.convert('RGB'), b.convert('RGB')).split()
    mask = ImageChops.lighter(bands[0], ImageChops.lighter(bands[1], bands[2]))
    return mask.width * mask.height - mask.histogram()[0]


def compare(output, keep, bitmap=None):
    def read(name):
        a, b = [(output / label / (name + '.rgba')).read_bytes() for label in ('reference', 'candidate')]
        if len(a) != SIZE[0]*SIZE[1]*4 or a != b:
            raise ValueError(f'{name}: different or incomplete reference and candidate framebuffers')
        im = Image.frombytes('RGBA', SIZE, a)
        if keep:
            im.convert('RGB').save(output / (name + '.png'))
        return im

    def same(a, b, label):
        if a.tobytes() != b.tobytes():
            raise ValueError(label)

    p0, p1, reference, restored = [read('font-' + state)
                                   for state in ('first', 'switched', 'reference', 'restored')]
    same(p1, reference, 'selecting a palette within a batch differs from an explicit flush')
    same(p0, restored, 'restoring the first font palette changed the image')
    for im, other in ((p0,p1), (p1,p0)):
        def sample(frame, x):
            return frame.crop((x, 404, x+40, 437))
        same(sample(im,24), sample(im,344), 'palette changed on return within a line')
        same(sample(im,24), sample(other,184), 'in-line selection disagrees with the initial palette')
        if not different_pixels(sample(im,24), sample(im,184)):
            raise ValueError('in-line palette change produced identical glyphs')
    background = (16, 32, 48)
    for i, face in enumerate(FACES):
        y = BASELINES[i]
        digits = (24, y-15, 104, y+2)
        if not different_pixels(p0.crop(digits), p1.crop(digits)):
            raise ValueError(f'{face}: digits did not change colour')
        for im in (p0, p1):
            def glyph(x):
                return im.crop((x, y-25, x+30, y+6))
            row = im.crop(digits)
            if not different_pixels(row, Image.new('RGB', row.size, background)):
                raise ValueError(f'{face}: empty glyphs')
            if i < 4:
                kanji = [glyph(x) for x in (342, 398, 454, 510)]
                for g in kanji:
                    if not different_pixels(g, Image.new('RGB', g.size, background)):
                        raise ValueError(f'{face}: empty kanji')
                if len({g.tobytes() for g in kanji[:3]}) != 3:
                    raise ValueError(f'{face}: distinct kanji share a glyph')
                same(kanji[0], kanji[3], f'{face}: re-uploading the first kanji changed its pixels')
                same(glyph(304), glyph(584), f'{face}: kanji draw changed the Latin palette')
    print(f'{output.name}: nine faces match in both palettes, {different_pixels(p0,p1)} RGB pixels change.')
    if bitmap is not None:
        for i in range(4):
            y = BASELINES[i]
            for x in (24, 342):
                bounds = (x, y-24, x+30, y+6)
                if not different_pixels(bitmap.crop(bounds), p0.crop(bounds)):
                    raise ValueError(f'{FACES[i]}: replacement reproduced the disc glyphs at x={x}')
        return p0
    for name, _, _ in SETS:
        states = ROUTE_STATES if name == 'route5' else STATES
        frames = {s: read(f'{name}-{s}') for s in states}
        same(frames['first'], frames['restored'], name + ': reset did not restore the texture')
        state = 'released' if name == 'route5' else 'mid'
        changed = different_pixels(frames['first'], frames[state])
        if not changed:
            raise ValueError(f'{name}: animated palette did not affect rendered pixels')
        if name == 'route5':
            same(frames['held'], frames['paused'], name + ': held textures changed')
            if not different_pixels(frames['paused'], frames['released']):
                raise ValueError('Route 5 release produced no visible change')
        else:
            same(frames['mid'], frames['stepped'], name + ': pose disagrees with simulation step')
        print(f'{name}: {len(states)} matching framebuffers, {changed} RGB pixels change at {state}.')
    return p0


def check_packs(volume, texdumps):
    num_packs = num_images = 0
    for name, *_ in volume.walk():
        if not name.endswith('.imgs'):
            continue
        with TemporaryDirectory(prefix='gt3-imgs-') as temp:
            root = Path(temp)
            pack = root / Path(name).name
            data = volume.read(name)
            pack.write_bytes(data)
            count, = struct.unpack_from('<I', data, 8)
            outputs = []
            for label, exe in zip(('reference', 'candidate'), texdumps):
                directory = root / label
                subprocess.run([exe, 'imgs', pack, directory, '--raw-alpha'], check=True,
                               stdout=subprocess.DEVNULL)
                outputs.append({p.name: p for p in directory.glob('*.png')})
            a, b = outputs
            if not count or len(a) != count or a.keys() != b.keys():
                raise ValueError(f'{name}: expected {count} named images, got {len(a)} and {len(b)}')
            for filename in a:
                if a[filename].read_bytes() != b[filename].read_bytes():
                    raise ValueError(f'{name}/{filename}: reference and candidate PNGs differ')
            num_packs += 1
            num_images += count
    if num_packs != 23:
        raise ValueError(f'expected 23 image packs, found {num_packs}')
    print(f'{num_images} named images across {num_packs} game and legacy packs match.', flush=True)


def check_kanji(volume, texdumps):
    # Independent reference from the disc's packed indices, without GS addressing.
    data = volume.read('font/system.kf')
    refs, palettes = struct.unpack_from('<2I', data, 20)
    record, = struct.unpack_from('<I', data, refs)
    start, stride, w, h = struct.unpack_from('<IIHH', data, record+4)
    count, remainder = divmod(len(data)-start, stride)
    if (count, remainder, w, h) != (7318, 0, 22, 22):
        raise ValueError('unexpected kanji font layout')
    swap = bytes(((n & 15) << 4) | (n >> 4) for n in range(256))
    with TemporaryDirectory(prefix='gt3-kanji-') as temp:
        root = Path(temp)
        font = root / 'system.kf'
        font.write_bytes(data)
        for palette in (0, 1):
            sheets = []
            for label, exe in zip(('reference', 'candidate'), texdumps):
                dest = root / label
                subprocess.run([exe, 'kanji', font, dest, '0', '--raw-alpha', '--palette', str(palette)],
                               check=True, stdout=subprocess.DEVNULL)
                sheets.append((dest / f'system_kf_pal{palette}.png').read_bytes())
            if sheets[0] != sheets[1]:
                raise ValueError(f'kanji palette {palette}: glyph sheets differ')
            colors = data[palettes+palette*64:palettes+(palette+1)*64]
            # Pillow's four-bit unpacker takes the high nibble first. GT3 stores the low one first.
            with Image.open(dest / f'system_kf_pal{palette}.png') as sheet:
                for i in range(count):
                    offset = start + i*stride
                    indices = data[offset:offset+w*h//2].translate(swap)
                    glyph = Image.frombytes('P', (w,h), indices, 'raw', 'P;4')
                    glyph.putpalette(colors, 'RGBA')
                    x, y = 1 + i%32*(w+2), 1 + i//32*(h+2)
                    if sheet.crop((x,y,x+w,y+h)).tobytes() != glyph.convert('RGBA').tobytes():
                        raise ValueError(f'kanji glyph {i}, palette {palette}: pixels differ from disc')
    print(f'{count} kanji cells match their packed disc pixels in both palettes.', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('install', type=Path, help='disc-image installation')
    parser.add_argument('volume', type=Path, help='extracted GT3.VOL from the same disc')
    parser.add_argument('--release', choices=('us-v1.10', 'pal-v1.00'), default='us-v1.10')
    parser.add_argument('--reference', type=Path, required=True, help='reference gt3pc_vk executable')
    parser.add_argument('--candidate', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    parser.add_argument('--reference-texdump', type=Path, required=True, help='texdump from the reference build')
    parser.add_argument('--candidate-texdump', type=Path, default=Path('build/linux-x64/bin/texdump'))
    parser.add_argument('--latin-font', type=Path, help='also test this TrueType/OpenType Latin replacement')
    parser.add_argument('--kanji-font', type=Path, help='Japanese replacement to exercise with --latin-font')
    parser.add_argument('--output', type=Path, help='keep buffers and logs in a new directory')
    args = parser.parse_args()
    if bool(args.latin_font) != bool(args.kanji_font):
        parser.error('supply both replacement fonts together')
    with TemporaryDirectory(prefix='gt3-textures-') as tmp:
        root = Path(tmp)
        disc = root / 'disc'
        disc.mkdir()
        copyfile(args.install / 'gt3pc_install.txt', disc / 'gt3pc_install.txt')
        output = args.output.resolve() if args.output else root / 'captures'
        volume = Volume(args.volume)
        texdumps = [args.reference_texdump.resolve(), args.candidate_texdump.resolve()]
        check_packs(volume, texdumps)
        check_kanji(volume, texdumps)
        for label, exe in [('reference', args.reference), ('candidate', args.candidate)]:
            print(f'Drawing disc textures and fonts on {label} ...', flush=True)
            capture(exe.resolve(), disc, output / label, volume, release=args.release)
        bitmap = compare(output, bool(args.output))
        if args.latin_font:
            for folder, name, font in (('system', 'default', args.latin_font), ('menu', 'default', args.latin_font),
                                       ('system', 'kanji', args.kanji_font)):
                dest = disc / 'font' / folder
                dest.mkdir(parents=True, exist_ok=True)
                copyfile(font, dest / (name + font.suffix.lower()))
            for label, exe in [('reference', args.reference), ('candidate', args.candidate)]:
                print(f'Drawing replacement fonts on {label} ...', flush=True)
                capture(exe.resolve(), disc, output / 'vector' / label, volume, vector=True, release=args.release)
            compare(output / 'vector', bool(args.output), bitmap)


if __name__ == '__main__':
    main()
