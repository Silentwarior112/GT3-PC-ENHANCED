// Inspect the body, front wheel and rear wheel before race startup is available.
#include "models.h"
#include "../model/model_pose.h"
#include "game/car/model/car_file_view.h"
#include "game/car/model/brake_file_view.h"
#include "game/car/model/brake_geometry.h"
#include "game/car/model/tire_geometry.h"
#include "engine/pgl/native/gs_tex1.h"
#include "engine/pgl/vulkan/gs.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>

namespace {
using namespace gt3::tool;
namespace gs = pgl::gs;
constexpr unsigned width = 640, height = 448, colorBlock = 0x1000;

template<class T> T &add(pglr::CmdList &list, pglr::CmdType type)
{
    auto *cmd = static_cast<T *>(list.add(type, sizeof(T)));
    *cmd = {};
    return *cmd;
}

void frame_state(pglr::CmdList &list)
{
    add<pglr::CmdTarget>(list, pglr::CMD_TARGET) = {colorBlock, width / 64, 0, width, height, 0, 0};
    auto &regs = add<pglr::CmdRegs>(list, pglr::CMD_REGS);
    regs.mask = ((1ull << gs::REG_COUNT) - 1) | (((1ull << gs::GEN_COUNT) - 1) << 32);
    regs.reg[gs::REG_FRAME] = (colorBlock / 32) | (uint64_t(width / 64) << 16);
    regs.reg[gs::REG_SCISSOR] = (uint64_t(width - 1) << 16) | (uint64_t(height - 1) << 48);
    regs.reg[gs::REG_ZBUF] = 0x2800 / 32;
    regs.reg[gs::REG_TEST] = (1ull << 16) | (1ull << 17); // clear color and depth, ALWAYS
    regs.gen[gs::GEN_PRMODECONT] = regs.gen[gs::GEN_COLCLAMP] = 1;
    regs.gen[gs::GEN_TEXA] = 0x8000000080ull;

    using pgl::prim::GsVertex;
    auto *sprite = static_cast<pglr::CmdPrim *>(list.add(pglr::CMD_PRIM, sizeof(pglr::CmdPrim) + 2 * sizeof(GsVertex)));
    *sprite = {pgl::prim::PRIM_SPRITE, 0, 2};
    auto *v = reinterpret_cast<GsVertex *>(sprite + 1);
    v[0] = {0, 0, 0, 255, 0x80303030, 0, 0, false};
    v[1] = {width * 16, height * 16, 0, 255, 0x80303030, 0, 0, true};
    auto &depth = add<pglr::CmdRegs>(list, pglr::CMD_REGS);
    depth.mask = 1ull << gs::REG_TEST;
    depth.reg[gs::REG_TEST] = (1ull << 16) | (2ull << 17); // GEQUAL
}

void texture_regs(pglr::CmdList &list, const gstex::TexRegs &texture)
{
    auto &regs = add<pglr::CmdRegs>(list, pglr::CMD_REGS);
    regs.mask = (1ull << gs::REG_TEX0) | (1ull << gs::REG_TEX1) | (1ull << gs::REG_CLAMP) |
                (1ull << gs::REG_MIPTBP1) | (1ull << gs::REG_MIPTBP2);
    // DECAL makes the texture visible independently of the race lighting.
    regs.reg[gs::REG_TEX0] = (texture.tex0 & ~((3ull << 35) | (7ull << 61))) | (1ull << 35) | (1ull << 61);
    regs.reg[gs::REG_TEX1] = texture.tex1;
    regs.reg[gs::REG_CLAMP] = texture.clamp;
    regs.reg[gs::REG_MIPTBP1] = texture.miptbp1;
    regs.reg[gs::REG_MIPTBP2] = texture.miptbp2;
}

struct Camera {
    PglrVu1 vu{};
    Mat view{};
};

Camera camera(int position, bool mirror = false, float spinDegrees = 0)
{
    Camera result;
    const bool wheel = position >= 0;
    Mat view = mul(rotation(wheel ? -64 : 57, 0, 1, 0), rotation(-12, 1, 0, 0));
    if (wheel)
        view = mul(rotation((position & 1) ? spinDegrees : -spinDegrees, 1, 0, 0), view);
    const float scale = wheel ? 66.0f : 91.0f;
    PglrVu1 &vu = result.vu;
    vu.prog = 0x320;
    vu.viewScale[0] = scale;
    vu.viewScale[1] = -scale;
    vu.viewScale[2] = -1e8f;
    vu.viewCenter[0] = wheel ? 527 : 213;
    vu.viewCenter[1] = wheel ? (position / 2 ? 326 : 120) : 275;
    vu.viewCenter[2] = 2147483648.0f;
    vu.viewCenter[3] = 255;
    for (float &limit : vu.limits) limit = 1e6f;
    // Keep the orthographic clip volume large enough for the car in metres.
    if (mirror)
        for (float &v : view.m[2]) v = -v;
    for (unsigned row = 0; row < 4; ++row) {
        for (unsigned col = 0; col < 3; ++col)
            view.m[row][col] *= 0.25f;
    }
    vu.viewScale[0] *= 4;
    vu.viewScale[1] *= 4;

    result.view = view;
    return result;
}

void record_set(pglr::CmdList &list, gt3::ModelSetView set, const Camera &camera, int wheelPart = -1, int variation = -1)
{
    PoseOptions pose;
    std::vector<DrawCall> calls;
    Interp interp(pose, calls, 0, set);
    const bool wheel = wheelPart >= 0;
    interp.runPart(wheel ? wheelPart : 0);
    if (interp.unknownOps || calls.empty())
        throw std::runtime_error("Car part has no supported draw stream");

    auto vu = camera.vu;
    const uint8_t *lastImage = nullptr;
    int lastVariation = -1;
    gstex::Tex1Set textures;
    size_t draws = 0, bindings = 0;
    for (const auto &call : calls) {
        const auto *packet = set.packet(call.packet);
        gt3vif::ModelView model;
        if (!model.open(packet, set.file))
            throw std::runtime_error("Invalid car VIF packet");
        // The environment passes need the race reflection texture.
        if (gt3vif::modeLighting(model.header().mode) == gt3vif::LMODE_ENVMTX ||
            gt3vif::modeLighting(model.header().mode) == gt3vif::LMODE_ENVMAP)
            continue;
        const Mat m = mul(call.mtx, camera.view);
        std::memcpy(vu.m, m.m, sizeof(vu.m));
        for (unsigned part = 0; part < model.header().nParts; ++part) {
            unsigned tex = model.part(part).tex & 0x1ff;
            int slot = call.texTable;
            const bool externalFace = tex == 0x1ff;
            if (externalFace) {
                // T449 drawWheelTexture places the still face's first
                // register block in slot 1 of the external texture table.
                if (!wheel || call.externalTexture != 1)
                    continue;
                slot = 1;
                tex = 1;
            }
            if (tex) {
                // At full detail T449 takes the external face from the first
                // LOD of this axle. The other ModelSet draws use LOD zero.
                const int textureLod = set.nTexSets() ? (externalFace ? 3 * wheelPart : 0) : -1;
                const auto *image = slot < 0 ? nullptr : set.texture(slot, textureLod);
                if (!image)
                    throw std::runtime_error("Missing car texture set");
                // T447 changes the base table's CLUT. T449 also applies the
                // wheel variation to the external face it selects.
                int selected = wheel && (externalFace || image == set.texture(slot)) ? variation : -1;
                if (image != lastImage || selected != lastVariation) {
                    if (!gstex::tex1_parse(set.file.data, set.file.size, image - set.file.data, textures) ||
                        !list.addTex1(image, textures.vramBase, set.file))
                        throw std::runtime_error("Invalid car texture set");
                    gstex::tex1_select_variation(textures, selected);
                    lastImage = image;
                    lastVariation = selected;
                }
                if (tex > textures.tex.size())
                    throw std::runtime_error("Car part refers to a missing texture");
                texture_regs(list, textures.tex[tex - 1]);
                ++bindings;
            }
            auto &draw = add<pglr::CmdModel>(list, pglr::CMD_MODEL);
            draw.vu = vu;
            draw.file = set.file;
            draw.part.model = packet;
            draw.part.part = part;
            draw.part.morphWeight = call.morphWeight;
            draw.part.lightProg = 0x04e;
            draw.part.colorScale = draw.part.alphaScale = 128;
            draw.part.primMask = gt3vif::PRIM_FGE | gt3vif::PRIM_ABE;
            ++draws;
        }
    }
    if (!bindings || !draws)
        throw std::runtime_error("Car part produced no textured draws");
    std::fprintf(stderr, "%s: %zu VIF part draws, %zu texture bindings\n", wheel ? "wheel" : "body", draws, bindings);
}

gstex::Tex1Set upload(pglr::CmdList &list, gt3::AssetView file, const uint8_t *image)
{
    gstex::Tex1Set textures;
    if (!image || !gstex::tex1_parse(file.data, file.size, image - file.data, textures) ||
        textures.tex.empty() || !list.addTex1(image, textures.vramBase, file))
        throw std::runtime_error("Invalid wheel texture file");
    return textures;
}

void alpha_test(pglr::CmdList &list, int reference, bool blendCaliper = false)
{
    auto &state = add<pglr::CmdRegs>(list, pglr::CMD_REGS);
    state.mask = 1ull << gs::REG_TEST;
    state.reg[gs::REG_TEST] = (1ull << 16) | (2ull << 17);
    if (reference >= 0)
        state.reg[gs::REG_TEST] |= 1 | (6u << 1) | (unsigned(reference) << 4); // GREATER
    if (blendCaliper) {
        state.reg[gs::REG_TEST] |= 1u << 12; // FB_ONLY on alpha failure
        state.mask |= 1ull << gs::REG_ALPHA;
        state.reg[gs::REG_ALPHA] = 0x44; // (Cs - Cd) * As + Cd
    }
}

template<class Build>
void record_strips(pglr::CmdList &list, const Camera &camera, int mode, Build build,
                   const float *positions = nullptr, const gstex::TexRegs *tread = nullptr)
{
    TStripBuilder sb;
    build(sb);
    auto storage = std::make_shared<std::vector<uint8_t>>(sb.endMeasure());
    sb.begin(storage->data());
    build(sb);
    const auto *model = sb.finishRelative(mode, 0);
    auto file = list.retainFile(storage);
    if (sb.getCurrentAddress() != file.data + file.size)
        throw std::runtime_error("Generated wheel packet size mismatch");
    PglrModelPart part{};
    part.model = model;
    part.lightProg = 0x04e;
    part.colorScale = part.alphaScale = 128;
    part.primMask = gt3vif::PRIM_FGE;
    part.preXyz = positions;
    part.preXyzCount = positions ? 4 : 0;
    gt3vif::ModelView packets;
    if (!packets.open(model, file))
        throw std::runtime_error("Invalid generated wheel model");
    for (part.part = 0; part.part < model->nParts; ++part.part) {
        const unsigned shader = packets.part(part.part).tex;
        if (shader) {
            if (shader != TIRE_SHADER_TREAD || !tread)
                throw std::runtime_error("Unknown generated wheel shader");
            auto texture = *tread;
            // T462's tread callback repeats S and clamps T across the tire.
            texture.clamp = (texture.clamp & ~15ull) | 4;
            texture_regs(list, texture);
        }
        auto &draw = list.addModel(part);
        draw.vu = camera.vu;
        std::memcpy(draw.vu.m, camera.view.m, sizeof(draw.vu.m));
        draw.file = file;
    }
}

void record_brakes(pglr::CmdList &list, const Camera &camera, const TireGeometry &tire,
                   const CarAxleSpec &axle, gt3::AssetView file, float spinRad)
{
    const gt3::BrakeFileView brakes(file);
    const auto image = brakes.texture();
    const auto textures = upload(list, image, image.data);
    const BrakeGeometry brake{tire.width, tire.rim, axle.discRadius, axle.discOffset, 0, axle.caliperAngleDegrees * 0.017453292f,
                              bool(tire.position & 1) != tire.mirrored};
    float positions[12];
    size_t slot;
    if (!brakes.disc(axle.discNumber, slot) || slot >= textures.tex.size())
        throw std::runtime_error("Missing axle brake disc");
    brake.discPositions(spinRad, positions);
    texture_regs(list, textures.tex[slot]);
    alpha_test(list, 0x40);
    record_strips(list, camera, 1, [&](TStripBuilder &sb) {
        sb.setShader(TIRE_SHADER_NONE);
        sb.setPrim(PRIM_TRISTRIP | PRIM_IIP | PRIM_TME | PRIM_FGE);
        BrakeGeometry::buildDisc(&sb, brake.flipped);
    }, positions);
    if (axle.caliperNumber >= 2) {
        BrakeCaliper shape;
        if (!brakes.caliper(axle.caliperNumber, slot, shape) || slot >= textures.tex.size())
            throw std::runtime_error("Missing axle brake caliper");
        brake.caliperPositions(spinRad, shape, positions);
        texture_regs(list, textures.tex[slot]);
        alpha_test(list, 0x7f, true);
        record_strips(list, camera, 1, [&](TStripBuilder &sb) {
            sb.setShader(TIRE_SHADER_NONE);
            sb.setPrim(PRIM_TRISTRIP | PRIM_IIP | PRIM_TME | PRIM_FGE | PRIM_ABE);
            BrakeGeometry::buildCaliper(&sb, brake.flipped);
        }, positions);
    }
}

void record_wheel(pglr::CmdList &list, const gt3::CarFileView &asset, int position, gt3::AssetView brakes, float spinDegrees)
{
    auto wheel = asset.wheelFile(), tread = asset.tireFile();
    const auto *rim = gt3::CarFileView::wheelModel(wheel);
    if (!rim || !gt3::CarFileView::treadTexture(tread))
        throw std::runtime_error("Expected embedded wheel and tread");
    const unsigned flags = rd32(wheel.data + 0x10);
    // TireModelBase's default profile. Race profiles come from the drivetrain database.
    constexpr float width = TireGeometry::defaultWidth, radius = TireGeometry::defaultRim;
    constexpr float outer = width * TireGeometry::defaultAspect + radius;
    const TireGeometry tire{width, radius, outer, 2 * std::sqrt(outer * outer + width * width * 0.25f),
                            position, bool((flags & 4) && (position & 1)), bool(rd32(tread.data + 0x14) & 2),
                            rd32(tread.data + 0x10), 18, 1, 1, 0, -0.004f, 0.25f};
    auto view = camera(position, tire.mirrored, spinDegrees);
    // Cull the reversed inner strips where they share the tread surface.
    Camera tireView = view;
    tireView.vu.prog += tire.mirrored ? 0x0a : 0x14;
    TireCircle circle[19];
    TireGeometry::makeCircle(circle, tire.nseg);
    auto textures = upload(list, tread, gt3::CarFileView::treadTexture(tread));
    alpha_test(list, -1);
    record_strips(list, tireView, 1, [&](TStripBuilder &sb) { tire.treadSide(&sb, circle); },
                  nullptr, &textures.tex.front());
    if (brakes.data) {
        CarAxleSpec axle;
        if (!asset.axle(position / 2, axle))
            throw std::runtime_error("Missing GTCI axle record");
        record_brakes(list, view, tire, axle, brakes, spinDegrees * 0.017453292f);
    }
    alpha_test(list, -1);
    record_strips(list, tireView, 0, [&](TStripBuilder &sb) { tire.faces(&sb, circle); });
    alpha_test(list, 0x20);
    int variation = (flags & 8) ? -1 : (flags & 2) ? position & 1 : 0;
    record_set(list, {rim, wheel}, view, (flags & 1) ? position / 2 : 0, variation);
}

void record_car(pglr::CmdList &list, const pglr::CmdList::File &car, const pglr::CmdList::File &brakes, float spinDegrees)
{
    auto bytes = list.retainFile(car);
    gt3::CarFileView asset(bytes);
    if (!asset.hasInfo() || !asset.body())
        throw std::runtime_error("Expected GTCI and a car body");
    frame_state(list);
    record_set(list, {asset.body(), bytes}, camera(-1));
    gt3::AssetView brakeFile = brakes ? list.retainFile(brakes) : gt3::AssetView{};
    record_wheel(list, asset, 0, brakeFile, spinDegrees);
    record_wheel(list, asset, 3, brakeFile, spinDegrees);
}

std::vector<uint8_t> read_file(const char *path)
{
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = f.tellg();
    if (size <= 0 || static_cast<uint64_t>(size) > SIZE_MAX)
        throw std::runtime_error(std::string("Invalid car file: ") + path);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!f.seekg(0).read(reinterpret_cast<char *>(bytes.data()), bytes.size()))
        throw std::runtime_error(std::string("Cannot read car file: ") + path);
    return bytes;
}
}

std::vector<uint8_t> car_reload_test(gt3vk::Context &context, const char *first, const char *second, const char *brakePath, bool &correct)
{
    pglr::CmdList::File brakes;
    if (brakePath) brakes = std::make_shared<const std::vector<uint8_t>>(read_file(brakePath));
    auto a = read_file(first), b = read_file(second);
    std::vector<uint8_t> storage, firstFrame, frame;
    storage.reserve(std::max(a.size(), b.size()));
    const auto *slot = storage.data();
    gt3vk::GsRenderer renderer(context);
    init_model_renderer(renderer);
    correct = true;
    struct Frame { const std::vector<uint8_t> *source; float spin; };
    for (auto [source, spin] : {Frame{&a, 21.5f}, Frame{&a, 0}, Frame{&b, 21.5f}, Frame{&a, 21.5f}}) {
        // Return the allocation to the streaming slot when the last command
        // list releases it. The next load must use the exact same address.
        storage.assign(source->begin(), source->end());
        auto car = std::shared_ptr<std::vector<uint8_t>>(new std::vector<uint8_t>(std::move(storage)),
            [&](auto *p) { storage = std::move(*p); delete p; });
        if (car->data() != slot)
            throw std::runtime_error("Car streaming slot moved");
        pglr::CmdList list;
        record_car(list, car, brakes, spin);
        car.reset();
        context.begin_frame();
        renderer.begin_frame();
        renderer.execute(list);
        list.clear();
        if (storage.data() != slot)
            throw std::runtime_error("Car storage still retained after execution");
        renderer.display(colorBlock);
        frame = context.end_frame(true);
        auto size = context.extent();
        if (frame.size() != size_t(size.width) * size.height * 4)
            throw std::runtime_error("Incomplete car readback");
        enum View { body, front, rear, viewCount };
        std::array<bool, viewCount> changed{};
        std::array<size_t, viewCount> pixels{};
        for (unsigned y = 0; y < size.height; ++y) {
            for (unsigned x = 0; x < size.width; ++x) {
                const size_t offset = (size_t(y) * size.width + x) * 4;
                const auto *p = &frame[offset];
                View view = x < size.width * 2 / 3 ? body : (y < size.height / 2 ? front : rear);
                if (spin == 0 && std::memcmp(p, &firstFrame[offset], 3))
                    changed[view] = true;
                if (std::max({p[0], p[1], p[2]}) > 0x38) // highlight above the gray background
                    ++pixels[view];
            }
        }
        std::fprintf(stderr, "car %s at %.1f degrees: %zu body pixels, %zu front wheel pixels, %zu rear wheel pixels\n",
                     source == &a ? first : second, spin, pixels[body], pixels[front], pixels[rear]);
        correct &= pixels[body] > 100 && pixels[front] > 100 && pixels[rear] > 100;
        if (firstFrame.empty()) firstFrame = frame;
        else if (spin == 0) correct &= !changed[body] && changed[front] && changed[rear];
        else correct &= source == &a ? frame == firstFrame : frame != firstFrame;
    }
    context.wait_idle();
    return frame;
}
