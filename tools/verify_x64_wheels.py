#!/usr/bin/env python3
"""Compare generated wheel and HUD packets and their Vulkan draws in the S-8 disc replay."""
import argparse
import json
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops
from verify_x64_replay import CLOSE, GDB_SETUP, REACH, SIZE, fixed_ticks, graphics_ini, run_game

# Interventions affect one wheel draw in a disposable replay. The other draws
# supply the same body, depth, road and lighting on each visit to the frame.
MODES = ('race', 'near', 'no-shadow', 'cold', 'hot', 'no-tread-blur', 'no-blur', 'mid', 'hexagon', 'cylinder')
TICKS = (180, 245, 420)
SETUP = r"""
python
import hashlib, json, struct
from pathlib import Path
def expr(s): return gdb.parse_and_eval(s)
def val(s): return int(expr(s))
def call(s): gdb.execute("call (void)" + s)
def mem(addr, length): return bytes(gdb.selected_inferior().read_memory(addr, length))
meters = []
class Meter(gdb.Breakpoint):
    def stop(self):
        address = val("this")
        if address not in meters:
            meters.append(address)
        return False
meter_break = Meter("RaceRoundMeter::buildScale", internal=True)
def packet(address):
    # Compare all VIF payload and part metadata; addresses vary with the arena.
    saved, _, mode, scale, count, nv, nt = struct.unpack('<IIBBHHH', mem(address, 16))
    assert 0 < count < 128
    parts = []
    for i in range(count):
        data, qwc, shader = struct.unpack('<IHH', mem(address + 16 + 8*i, 8))
        if saved:
            data += address - saved
        assert qwc and data % 4 == 0
        parts.append([qwc, shader, hashlib.sha256(mem(data, qwc*16)).hexdigest()])
    return [mode, scale, nv, nt, parts]
end
tbreak RaceCarModel::setupTires
python reach("RaceCarModel::setupTires","run")
set $car=this
finish
python
wheels = []
for index in range(4):
    w = f"$car->tires[{index}]"
    def real(field): return float(expr(f"{w}.{field}"))
    gear = "$car->state->params.gear"
    width, radius, profile = [float(expr(f"{gear}.{field}[{index//2}]"))
                              for field in ("tyreWidth","tyreRadius","tyreSidewall")]
    assert abs(real("rim")-(radius-0.75*profile)) < 1e-6
    assert real("width") == width and abs(real("outer")-radius) < 1e-6
    levels = []
    for level in range(3):
        p = f"{w}.packets[{level}]"
        assert val(p+".built") and val(p+".nseg") == (18,12,8)[level]
        packets = {}
        for field in ("packetOut","packetIn","packetShadow","discPacket","caliperPacket"):
            address = val(p+"."+field)
            if address:
                packets[field] = packet(address)
        assert ('packetShadow' in packets) == (level == 0)
        assert ('discPacket' in packets) == (level < 2)
        assert ('caliperPacket' in packets) == (level < 2 and val(w+".caliper") >= 0)
        levels.append(packets)
    wheels.append([width,radius,profile,real("pcPushRace"),levels])
assert wheels[0][:4] == wheels[1][:4] and wheels[2][:4] == wheels[3][:4]
Path("wheels.json").write_text(json.dumps(wheels))
if mode == "race":
    # Compare the production mesh's occupied radial bins at both detail levels.
    # GDB describes compact EE pointers as native on x64. Read the field's
    # four bytes explicitly, just as the game does.
    gdb.execute("set $rimModel=(ModelSet*)(uintptr_t)*(unsigned int*)&$car->tires[0].wheelFile->model")
    profiles = []
    for lod in (0,1):
        gdb.execute(f"set $rings=(PcRadial*)pc_radial_wheel($rimModel,0,{lod})")
        present = mem(val("&$rings->hasBack[0]"),64)
        assert any(present)
        depths = mem(val("&$rings->back[0]"),64*4)
        profiles.append([sum(present),hashlib.sha256(present+depths).hexdigest()])
    w = "$car->tires[0]"
    offset = float(expr(w+".discOffset"))
    push = float(expr(w+".pcPushRace"))
    # The stock wheel clears. Move the disc toward the spokes and exercise
    # the positive correction, then restore the axle before the race draw.
    expr(f"{w}.discOffset={offset-0.1}")
    call(w+".pcFitBrake((WheelFile2*)0)")
    adjusted = float(expr(w+".pcPushRace"))
    expr(f"{w}.discOffset={offset}")
    call(w+".pcFitBrake((WheelFile2*)0)")
    assert adjusted > push and float(expr(w+".pcPushRace")) == push
    Path('clearance.json').write_text(json.dumps([profiles,push,adjusted]))

end
tbreak RacePS2Base::drawCars
python reach("RacePS2Base::drawCars","continue")
# The render thread may first reach drawCars at different simulation ticks.
# Recorder::frames is one-based for the first displayed input in S-8.
set $input=this->virtual_26(0x100)
set $cursor=&$input->rec.rec.frames
set $target=(unsigned int*)calloc(4,4)
set $before=(unsigned char*)calloc(640*448,4)
set $after=(unsigned char*)calloc(640*448,4)
python
meter_break.delete()
assert len(meters) >= 2
dials = []
faces = {}
for m in meters:
    meter = f"((RaceRoundMeter*){m})"
    address = val(meter+"->dialPacket")
    if address:
        scale = float(expr(meter+"->scale"))
        step = float(expr(meter+"->scaleStep"))
        faces[scale,step] = m
        dials.append([scale,step,packet(address)])
assert len(dials) >= 2
Path('meters.json').write_text(json.dumps(dials))
def read(buffer):
    call(f"pglr_readback($base,10,0,0,0,640,448,{buffer},0,0,0)")
def dump(name, buffer):
    gdb.execute(f"dump binary memory {name}.rgba {buffer} {buffer}+640*448*4")
def completed(buffer):
    gdb.execute(f"tbreak gt3vk::GsRenderer::readback if command.dst=={buffer}")
    reach("gt3vk::GsRenderer::readback","continue")
    gdb.execute("finish")
end
"""

FRAME = r"""
tbreak RacePS2Base::drawCars if *$cursor=={tick}+1
python reach("RacePS2Base::drawCars","continue")
call (void)gfx_get_draw_buffer($target,$target+1,(int*)$target+2,(int*)$target+3)
set $base=$target[0]>>6
python assert val("$target[2]")==640 and val("$target[3]")==448
tbreak RaceCarModel::drawTires
python reach("RaceCarModel::drawTires","continue")
python
assert val("*$cursor") == {tick}+1 and val("this") == val("$car")
assert val("blur") == 1
read("$before")
if mode == "race":
    draws = []
    class WheelDraw(gdb.Breakpoint):
        def stop(self):
            draws.append([val("this->owner->position"),val("this->callback.lod"),val("blurPasses"),
                          float(expr("spinRad")),float(expr("blur")),float(expr("glow"))])
            return False
    class Cylinder(gdb.Breakpoint):
        def stop(self):
            draws.append([val("this->position"),3])
            return False
    probes = [WheelDraw("RaceTirePacket::draw",internal=True),
              Cylinder("RaceTireModel::drawCylinder",internal=True)]
    gdb.execute("finish")
    for probe in probes: probe.delete()
    Path("draws-{tick}.json").write_text(json.dumps(draws))

else:
    lod = {{"mid":1,"hexagon":2,"cylinder":3}}.get(mode,0)
    if mode == "no-shadow":
        for i in range(4):
            gdb.execute(f"set $shadow{{i}}=$car->tires[{{i}}].packets[0].packetShadow")
            gdb.execute(f"set $car->tires[{{i}}].packets[0].packetShadow=0")
    if mode == "no-tread-blur":
        tread = "$car->tires[0].tireFile->flags"
        flags = val(tread)
        assert flags & 1
        expr(f"{{tread}} = {{flags & ~1}}")
    saved_heat = {{}}
    if mode == "hot":
        for i in range(4):
            for field in (f"st.wheel[{{i}}].brakeHeat",f"wheelBrakeHeatPrev[{{i}}]"):
                saved_heat[field] = float(expr(f"$car->state->{{field}}"))
                expr(f"$car->state->{{field}}=1.0f")
    call(f"$car->drawTires({{0 if mode=='no-blur' else 1}},{{'0.0f' if mode=='cold' else 'scale'}},t,{{lod}})")
    if mode == "no-shadow":
        for i in range(4):
            gdb.execute(f"set $car->tires[{{i}}].packets[0].packetShadow=$shadow{{i}}")
    if mode == "no-tread-blur":
        expr(f"{{tread}} = {{flags}}")
    for field, value in saved_heat.items():
        expr(f"$car->state->{{field}}={{value}}")
    gdb.execute("return")
read("$after")
completed("$after")
dump("before-{tick}", "$before")
dump("after-{tick}", "$after")
end
"""

# Redraw the race's speed and RPM scale packets alone, so a panel image or
# needle cannot mask missing marks. Cycle both embedded buffers and their colors.
HUD = r"""
python
buffers = {}
unit_states = ("mph", "metric") if any(step == 10 for _, step in faces) else ("metric", "mph")
for state in ("original", "recolored", "restored", *unit_states, "mapped", "embedded"):
    gdb.execute("tbreak gfx_post_antialias")
    reach("gfx_post_antialias","continue")
    gdb.execute("set $base=fbWordAddr>>6")
    call("gfx_set_draw_buffer(fbWordAddr,0,640,448)")
    call("gfx_set_draw_area(0,0,640,448)")
    call("gfx_color_mask(1,1,1,1)")
    call("gs_set_clear_color(0x80000000)")
    call("gs_clear_buffers(1)")
    call("gfx_set_field_mode(PGL_FIELD_FRAME)")
    call("gs_set_scanmask_mode(0)")
    for cap in ("CPU_LIGHTING","CULL_FACE","FLAG27","COLOR_MATERIAL","FLAG24","SCALE"):
        call(f"gfx_disable(PGL_CAP_{cap})")
    call("gfx_reset_texture_state_spr()")
    call("race_display_setup_2d()")
    call("pgl_matrix_mode(PGL_MTX_PROJECTION)")
    call("vu0_load_identity_regs()")
    call("pgl_ortho(0,640,448,0,-1,1)")
    call("pgl_matrix_mode(PGL_MTX_MODELVIEW)")
    if state == "original":
        colors = {}
    for i, ((scale, step), m) in enumerate(faces.items()):
        meter = f"((RaceRoundMeter*){m})"
        if state == "mapped":
            # Put both VIF slots outside the EE arena and feed the new model
            # through the actual Vulkan draw. Linux mmap returns page alignment.
            high = val("sizeof(void*)") == 8
            hint = 0x100000000 if high else 0
            mapped = val(f"(void*)mmap((void*){hint},(size_t)0x3000,3,0x22,-1,0)")
            assert mapped > 0 and mapped != (1 << (8*val("sizeof(void*)"))) - 1
            assert not high or mapped > 0xffffffff
            buffers[m] = (mapped, [val(f"{meter}->dialBuf[{j}]") for j in range(2)])
            for j in range(2):
                expr(f"{meter}->dialBuf[{j}]=(void*){mapped+j*0x1800}")
            call(meter+"->updateScale()")
        elif state == "embedded":
            _, slots = buffers[m]
            for j, slot in enumerate(slots):
                expr(f"{meter}->dialBuf[{j}]=(void*){slot}")
            call(meter+"->updateScale()")
        if step in (5, 10) and state in unit_states:
            speedometer = f"((RaceOnboardSpeedmeter*){m})"
            mph = int(state == "mph")
            full_scale = scale if state == unit_states[-1] else (200.0 if mph else 320.0)
            call(f"{speedometer}->setupScale({mph},{full_scale}f)")
            call(meter+"->updateScale()")
            assert val(meter+"->scaleStep") == (5 if mph else 10)
        for j in range(2):
            field = f"{meter}->scaleColor[{j}]"
            if state == "original":
                colors[m,j] = val(field)
            elif state == "recolored":
                expr(f"{field} = {(0x8000ff40,0x80ff0040)[j]}U")
            elif state == "restored":
                expr(f"{field} = {colors[m,j]}U")
        call("vu0_load_identity_regs()")
        call(f"pgl_translate({160+i*320},224,0)")
        call("vu0_scale(95,95,1)")
        call(meter+"->draw_scale()")
    read("$after")
    completed("$after")
    dump("hud-"+state,"$after")
for mapped, _ in buffers.values():
    assert val(f"(int)munmap((void*){mapped},(size_t)0x3000)") == 0
end
"""


def capture(binary, disc, folder, mode, replay='demo/L0S0008'):
    commands = GDB_SETUP + fixed_ticks(1) + REACH + f'python mode = {mode!r}\n' + SETUP
    commands += ''.join(FRAME.format(tick=t) for t in TICKS)
    if mode == 'race':
        commands += HUD
    run_game(binary, disc, folder, graphics_ini('normal'), commands + CLOSE,
             ['--test-replay', replay], 120)


def compare_pair(folder, filename):
    a, b = [(folder / label / filename).read_bytes() for label in ('reference', 'candidate')]
    if a != b:
        raise RuntimeError(f'{folder.name}/{filename} differs between builds')
    return a


def pixels(a, b):
    diff = ImageChops.difference(a.convert('RGB'), b.convert('RGB'))
    red, green, blue = diff.split()
    mask = ImageChops.lighter(ImageChops.lighter(red, green), blue)
    return diff.width * diff.height - mask.histogram()[0]


def compare_hud(folder, keep, meters):
    images = {}
    for state in ('original', 'recolored', 'restored', 'metric', 'mph', 'mapped', 'embedded'):
        data = compare_pair(folder, f'hud-{state}.rgba')
        images[state] = Image.frombytes('RGBA', SIZE, data)
    original = images['original']
    speed_steps = {step for _, step, _ in meters if step in (5, 10)}
    if len(speed_steps) != 1:
        raise RuntimeError(f'Unexpected speedometer steps {speed_steps}')
    original_unit, other_unit = ('metric', 'mph') if 10 in speed_steps else ('mph', 'metric')
    if any(original.tobytes() != images[state].tobytes()
           for state in ('restored', original_unit, 'mapped', 'embedded')):
        raise RuntimeError('Rebuilding the original dial scales changed the framebuffer')
    half = SIZE[0] // 2
    left, right = (0, 0, half, SIZE[1]), (half, 0, *SIZE)
    for rect in (left, right):
        if pixels(original.crop(rect), images['recolored'].crop(rect)) < 100:
            raise RuntimeError('Recoloring the dial produced too few visible marks')
    alternate = images[other_unit]
    if pixels(original.crop(left), alternate.crop(left)) or pixels(original.crop(right), alternate.crop(right)) < 100:
        raise RuntimeError('Switching speed units did not replace just the speed scale')
    if keep:
        original.convert('RGB').save(folder.parent / 'meter-scales.png')
    print(f'{pixels(original, images["recolored"])} recolored HUD pixels, '
          f'{pixels(original, alternate)} changed by switching speed units')


def compare(root, keep=False, release='us-v1.10'):
    frames = {}
    for mode in MODES:
        folder = root / mode
        wheels = json.loads(compare_pair(folder, 'wheels.json'))
        meters = json.loads(compare_pair(folder, 'meters.json'))
        for tick in TICKS:
            for stage in ('before', 'after'):
                data = compare_pair(folder, f'{stage}-{tick}.rgba')
                frames[mode, tick, stage] = Image.frombytes('RGBA', SIZE, data)
            if not pixels(frames[mode, tick, 'before'], frames[mode, tick, 'after']):
                raise RuntimeError(f'{mode}: no wheel contribution at tick {tick}')
        if mode == 'race':
            radial, stock, shifted = json.loads(compare_pair(folder, 'clearance.json'))
            counts = [count for count, digest in radial]
            print(f'Front wheel profile bins {counts}, brake corrections {stock*1000:.2f} and {shifted*1000:.2f} mm')
            levels = set()
            for tick in TICKS:
                draws = json.loads(compare_pair(folder, f'draws-{tick}.json'))
                levels.update(draw[1] for draw in draws)
                blur_draws = [draw for draw in draws if len(draw) > 2 and draw[2] == 16]
                # On the PAL recording the car has nearly stopped at the last checkpoint.
                expect_spin = release != 'pal-v1.00' or tick != 420
                if not blur_draws or any(abs(draw[4]) > 0.01 for draw in blur_draws) != expect_spin:
                    raise RuntimeError(f'Unexpected wheel motion blur at tick {tick}')
            if len(levels) < 2:
                raise RuntimeError('Automatic wheel detail did not change across the three views')
            count = sum(len(level) for wheel in wheels for level in wheel[-1])
            print(f'{count} wheel packets, {len(meters)} dial packets, automatic wheel detail levels {sorted(levels)}')
            compare_hud(folder, keep, meters)
    for mode in MODES[2:]:
        differences = []
        for tick in TICKS:
            if pixels(frames['near', tick, 'before'], frames[mode, tick, 'before']):
                raise RuntimeError(f'{mode}: scene already differed before the wheels at tick {tick}')
            differences.append(pixels(frames['near', tick, 'after'], frames[mode, tick, 'after']))
        if mode == 'hot':
            for tick in TICKS:
                cool = frames['near', tick, 'after'].convert('RGB')
                hot = frames['hot', tick, 'after'].convert('RGB')
                if ImageChops.subtract(cool,hot).getbbox():
                    raise RuntimeError(f'Heating the brakes darkened pixels at tick {tick}')
        if not any(differences):
            raise RuntimeError(f'{mode} changed no wheel pixels')
        print(f'{mode}: {differences} changed RGB pixels at ticks {TICKS}')
    if keep:
        frames['hot', 420, 'after'].convert('RGB').save(root / 'hot-wheel.png')
    if not any(pixels(frames['no-blur', t, 'after'], frames['no-tread-blur', t, 'after']) for t in TICKS):
        raise RuntimeError('Wheel face blur changed no pixels with tread blur disabled')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('install', type=Path, help='directory containing the disc-image install marker')
    parser.add_argument('--release', choices=('us-v1.10', 'pal-v1.00'), default='us-v1.10')
    parser.add_argument('--reference', type=Path, required=True, help='reference gt3pc_vk executable')
    parser.add_argument('--candidate', type=Path, default=Path('build/linux-x64-game/bin/gt3pc_vk'))
    parser.add_argument('--output', type=Path, help='keep framebuffers and logs in a new directory')
    args = parser.parse_args()
    replay = 'demo/L0S0008_p' if args.release == 'pal-v1.00' else 'demo/L0S0008'
    with TemporaryDirectory(prefix='gt3-wheels-') as temp:
        disc = Path(temp) / 'disc'
        disc.mkdir()
        copyfile(args.install / 'gt3pc_install.txt', disc / 'gt3pc_install.txt')
        output = args.output.resolve() if args.output else Path(temp) / 'captures'
        output.mkdir(parents=True)
        for mode in MODES:
            for label, binary in [('reference', args.reference), ('candidate', args.candidate)]:
                print(f'Capturing {mode} on {label} ...', flush=True)
                capture(binary.resolve(), disc, output / mode / label, mode, replay)
        compare(output, bool(args.output), args.release)


if __name__ == '__main__':
    main()
