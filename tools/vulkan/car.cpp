// Record the body and one wheel in separate views so the car file can be
// exercised before the physics, generated tyres and race lighting are ported.
#include "models.h"
#include "../model/model_pose.h"
#include "game/car/model/car_file_view.h"
#include "engine/pgl/native/gs_tex1.h"
#include "engine/pgl/vulkan/gs.h"
#include <algorithm>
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
    v[0] = {0, 0, 0, 255, 0x80000000, 0, 0, false};
    v[1] = {width * 16, height * 16, 0, 255, 0x80000000, 0, 0, true};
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

void record_set(pglr::CmdList &list, gt3::ModelSetView set, bool wheel)
{
    PoseOptions pose;
    std::vector<DrawCall> calls;
    Interp interp(pose, calls, 0, set);
    interp.runPart(0); // the body or wheel at highest detail
    if (interp.unknownOps || calls.empty())
        throw std::runtime_error("Car part has no supported draw stream");

    Mat view = mul(rotation(wheel ? 74 : 57, 0, 1, 0), rotation(-12, 1, 0, 0));
    const float scale = wheel ? 86.0f : 91.0f;
    PglrVu1 vu{};
    vu.prog = 0x320;
    vu.viewScale[0] = scale;
    vu.viewScale[1] = -scale;
    vu.viewScale[2] = -1e8f;
    vu.viewCenter[0] = wheel ? 526 : 213;
    vu.viewCenter[1] = wheel ? 226 : 275;
    vu.viewCenter[2] = 2147483648.0f;
    vu.viewCenter[3] = 255;
    for (float &limit : vu.limits) limit = 1e6f;
    // Keep the orthographic clip volume large enough for the car in metres.
    for (unsigned row = 0; row < 4; ++row) {
        for (unsigned col = 0; col < 3; ++col)
            view.m[row][col] *= 0.25f;
    }
    vu.viewScale[0] *= 4;
    vu.viewScale[1] *= 4;

    const uint8_t *lastImage = nullptr;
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
        const Mat m = mul(call.mtx, view);
        std::memcpy(vu.m, m.m, sizeof(vu.m));
        for (unsigned part = 0; part < model.header().nParts; ++part) {
            unsigned tex = model.part(part).tex & 0x1ff;
            int slot = call.texTable;
            if (tex == 0x1ff) {
                // T449 drawWheelTexture places the still face's first
                // register block in slot 1 of the external texture table.
                if (!wheel || call.externalTexture != 1)
                    continue;
                slot = 1;
                tex = 1;
            }
            if (tex) {
                const auto *image = slot < 0 ? nullptr : set.texture(slot, set.nTexSets() ? 0 : -1);
                if (!image)
                    throw std::runtime_error("Missing car texture set");
                if (image != lastImage) {
                    if (!gstex::tex1_parse(set.file.data, set.file.size, image - set.file.data, textures) ||
                        !list.addTex1(image, textures.vramBase, set.file))
                        throw std::runtime_error("Invalid car texture set");
                    lastImage = image;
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

void record_car(pglr::CmdList &list, const pglr::CmdList::File &car)
{
    auto bytes = list.retainFile(car);
    gt3::CarFileView asset(bytes);
    auto wheel = asset.wheelFile();
    auto *rim = gt3::CarFileView::wheelModel(wheel);
    if (!asset.hasInfo() || !asset.body() || !rim || !gt3::CarFileView::treadTexture(asset.tireFile()))
        throw std::runtime_error("Expected a car with body, wheel and tread");
    frame_state(list);
    record_set(list, {asset.body(), bytes}, false);
    record_set(list, {rim, wheel}, true);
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

std::vector<uint8_t> car_reload_test(gt3vk::Context &context, const char *first, const char *second, bool &correct)
{
    auto a = read_file(first), b = read_file(second);
    std::vector<uint8_t> storage, firstFrame, frame;
    storage.reserve(std::max(a.size(), b.size()));
    const auto *slot = storage.data();
    gt3vk::GsRenderer renderer(context);
    init_model_renderer(renderer);
    correct = true;
    for (const auto *source : {&a, &b, &a}) {
        // Return the allocation to the streaming slot when the last command
        // list releases it. The next load must use the exact same address.
        storage.assign(source->begin(), source->end());
        auto car = std::shared_ptr<std::vector<uint8_t>>(new std::vector<uint8_t>(std::move(storage)),
            [&](auto *p) { storage = std::move(*p); delete p; });
        if (car->data() != slot)
            throw std::runtime_error("Car streaming slot moved");
        pglr::CmdList list;
        record_car(list, car);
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
        // Both views must contain visible geometry on the black clear color.
        size_t bodyPixels = 0, wheelPixels = 0;
        for (unsigned y = 0; y < size.height; ++y) {
            for (unsigned x = 0; x < size.width; ++x) {
                const auto *p = &frame[(size_t(y) * size.width + x) * 4];
                if (std::max({p[0], p[1], p[2]}) > 16)
                    ++(x < size.width * 2 / 3 ? bodyPixels : wheelPixels);
            }
        }
        std::fprintf(stderr, "car %s: %zu body pixels, %zu wheel pixels\n",
                     source == &a ? first : second, bodyPixels, wheelPixels);
        correct &= bodyPixels > 100 && wheelPixels > 100;
        if (firstFrame.empty()) firstFrame = frame;
        else correct &= source == &a ? frame == firstFrame : frame != firstFrame;
    }
    context.wait_idle();
    return frame;
}
