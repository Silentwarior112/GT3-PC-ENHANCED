// Reference fingerprints come from T462 and T449 in the i686 game at f9951b0.
// Each begins with a zeroed packet buffer, including its alignment padding.
#include "game/car/model/tire_geometry.h"
#include "game/car/model/brake_geometry.h"
#include "engine/pgl/native/pgl_commands.h"
#include "engine/pgl/native/vif_model.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
bool matches(const void *data, size_t bytes, uint32_t expected)
{
    uint32_t hash = 2166136261u;
    auto *p = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < bytes; ++i)
        hash = (hash ^ p[i]) * 16777619u;
    if (hash == expected)
        return true;
    std::fprintf(stderr, "%zu bytes, expected %08x, got %08x\n", bytes, expected, hash);
    return false;
}

bool check_tire(int nseg, int position, bool mirrored, bool f1, int bevel, int inside,
                int shadow, size_t expectedSize, uint32_t fingerprint)
{
    const float width = 0.235f, rim = 0.21335f, outer = width * 0.3f + rim;
    TireGeometry tire{width, rim, outer, 2 * std::sqrt(outer * outer + width * width * 0.25f),
                      position, mirrored, f1, f1 ? 1u : 4u, nseg, bevel, inside, shadow, -0.004f, 0.25f};
    std::vector<TireCircle> circle(nseg + 1);
    TireGeometry::makeCircle(circle.data(), tire.nseg);
    const auto passes = {&TireGeometry::treadSide, &TireGeometry::faces, &TireGeometry::groundShadow};
    TStripBuilder builder;
    size_t needed = 0;
    for (auto pass : passes) {
        if (!shadow && pass == &TireGeometry::groundShadow) continue;
        (tire.*pass)(&builder, circle.data());
        needed += builder.endMeasure();
    }
    if (needed != expectedSize) return false;
    std::vector<uint8_t> buffer(needed);
    builder.begin(buffer.data());
    for (auto pass : passes) {
        if (!shadow && pass == &TireGeometry::groundShadow) continue;
        (tire.*pass)(&builder, circle.data());
        const auto *h = builder.finishRelative(pass == &TireGeometry::treadSide, 0);
        gt3vif::ModelView model;
        gt3vif::Mesh mesh;
        if (!model.open(h, {buffer.data(), buffer.size()}) || !gt3vif::decodeModel(model, mesh) ||
            !mesh.warnings.empty() || mesh.vertices.size() != h->nVerts || mesh.indices.size() != 3u * h->nPrims)
            return false;
    }
    return builder.getCurrentAddress() == buffer.data() + needed && matches(buffer.data(), needed, fingerprint);
}

bool check_brake(bool flipped, uint32_t packetHash, uint32_t discHash, uint32_t caliperHash)
{
    const BrakeGeometry brake{0.235f, 0.21335f, 0.143f, -0.028f, 0.0125f, -166.0f * 0.017453292f, flipped};
    const BrakeCaliper shape{0.3f, 0.5f, 0.85f, 0};
    alignas(16) std::array<uint8_t, 352> buffer{};
    TStripBuilder builder(buffer.data());
    pglr::CmdList list;
    std::array<float, 12> positions;
    for (bool caliper : {false, true}) {
        builder.setShader(TIRE_SHADER_NONE);
        builder.setPrim(PRIM_TRISTRIP | PRIM_IIP | PRIM_TME | PRIM_FGE | (caliper ? PRIM_ABE : 0));
        if (caliper) {
            brake.caliperPositions(0.375f, shape, positions.data());
            BrakeGeometry::buildCaliper(&builder, flipped);
        } else {
            brake.discPositions(0.375f, positions.data());
            BrakeGeometry::buildDisc(&builder, flipped);
        }
        PglrModelPart part{};
        part.model = builder.finishRelative(1, 0);
        part.preXyz = positions.data();
        part.preXyzCount = 4;
        list.addModel(part);
    }
    positions.fill(-99);
    auto queued = list;
    list.clear();
    for (unsigned i = 0; i < 2; ++i) {
        const auto &cmd = *static_cast<const pglr::CmdModel *>(queued.payload(i));
        gt3vif::ModelView view;
        gt3vif::Mesh mesh;
        gt3vif::DecodeOptions options;
        options.preXyz = cmd.positions();
        options.preXyzCount = cmd.part.preXyzCount;
        if (!view.open(cmd.part.model, {buffer.data(), buffer.size()}) || options.preXyzCount != 4 ||
            !matches(options.preXyz, 12 * sizeof(float), i ? caliperHash : discHash) ||
            !gt3vif::decodeModel(view, mesh, options) || !mesh.warnings.empty() || mesh.vertices.size() != 4)
            return false;
        for (unsigned v = 0; v < 4; ++v) {
            if (std::memcmp(mesh.vertices[v].pos, options.preXyz + 3 * v, 3 * sizeof(float)))
                return false;
        }
    }
    return builder.getCurrentAddress() == buffer.data() + buffer.size() &&
           matches(buffer.data(), buffer.size(), packetHash);
}
}

int main()
{
    return !(check_tire(18, 0, false, false, 1, 1, 1, 6272, 0xb384b0f1) &&
             check_tire(12, 1, true, false, 1, 0, 0, 3008, 0x2610e11a) &&
             check_tire(18, 3, false, true, 1, 1, 1, 9696, 0x672c034b) &&
             check_tire(8, 1, false, false, 0, 0, 0, 1472, 0x2798db94) &&
             check_brake(false, 0xa6f8be65, 0x1057ff95, 0x31183c48) &&
             check_brake(true, 0x53159be5, 0x274cbf95, 0x87aef220));
}
