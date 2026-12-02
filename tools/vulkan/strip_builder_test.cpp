// Exercise the game's T448 writer, including the externally supplied brake XYZ stream.
// x64_port.md records the comparison with PCSX2's scalar VIF unpacker.
#include "game/car/model/T448_strip_builder.h"
#include "engine/pgl/native/vif_model.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace {
constexpr uint16_t prim = gt3vif::PRIM_TRISTRIP | gt3vif::PRIM_IIP | gt3vif::PRIM_TME;

void long_strip(TStripBuilder &sb)
{
    sb.setPrim(prim);
    sb.setShader(2);
    for (int i = 0; i < 130; ++i) {
        float pos[3] = {float(i), float(i & 1), 0};
        float normal[3] = {0, 0, 1};
        float uv[2] = {float(i) / 128, float(i & 1)};
        sb.addVertex(pos, normal, uv, nullptr);
    }
    sb.endStrip();
}

const float brakePos[4][3] = {{0, 1, 1}, {0, -1, 1}, {0, 1, -1}, {0, -1, -1}};

void brake_strip(TStripBuilder &sb)
{
    sb.setPrim(prim);
    sb.setShader(3);
    for (auto &p : brakePos) {
        float normal[3] = {1, 0, 0};
        float uv[2] = {(p[2] + 1) / 2, (1 - p[1]) / 2};
        sb.addVertex(nullptr, normal, uv, nullptr);
    }
    sb.endStrip();
}

bool check_packet(gt3::AssetView file, size_t at, bool brake)
{
    gt3vif::ModelView view;
    gt3vif::DecodeOptions opt;
    if (brake) {
        opt.preXyz = &brakePos[0][0];
        opt.preXyzCount = 4;
    }
    gt3vif::Mesh mesh;
    if (!view.open(file.at(at, 16), file) || !gt3vif::decodeModel(view, mesh, opt) || !mesh.warnings.empty())
        return false;
    const auto &h = view.header();
    const std::vector<uint16_t> lengths = brake ? std::vector<uint16_t>{4} : std::vector<uint16_t>{64, 64, 6};
    if (h.nParts != lengths.size() || mesh.strips != lengths || h.nVerts != (brake ? 4 : 134) ||
        h.nPrims != (brake ? 2 : 128) || mesh.indices.size() != size_t(h.nPrims) * 3 ||
        mesh.vertices.size() != h.nVerts || mesh.batches.size() != h.nParts)
        return false;
    for (unsigned i = 0; i < h.nParts; ++i) {
        auto part = view.part(i);
        const auto *packet = view.packet(part);
        if (!packet || packet >= view.table() || part.tex != (i ? 0 : brake ? 3 : 2) ||
            mesh.batches[i].flags || mesh.batches[i].prim != prim)
            return false;
        for (unsigned j = 0; j < lengths[i]; ++j) {
            const auto &v = mesh.vertices[mesh.batches[i].firstVertex + j];
            unsigned n = 62 * i + j;
            if (brake) {
                if (std::memcmp(v.pos, brakePos[j], sizeof(v.pos)) || v.nrm[0] != 1 ||
                    v.st[0] != (brakePos[j][2] + 1) / 2 || v.st[1] != (1 - brakePos[j][1]) / 2)
                    return false;
            } else if (v.pos[0] != n || v.pos[1] != (n & 1) || v.nrm[2] != 1 ||
                       v.st[0] != n / 128.0f || v.st[1] != (n & 1))
                return false;
        }
    }
    return true;
}
}

int main()
{
    TStripBuilder sb;
    long_strip(sb);
    size_t firstSize = sb.endMeasure();
    brake_strip(sb);
    size_t totalSize = firstSize + sb.endMeasure();
    // Keep both packet boundaries and the destination explicitly quadword-aligned.
    alignas(16) std::array<uint8_t, 8192> bytes{}, copy{};
    if ((totalSize & 15) || totalSize > bytes.size() - 16)
        return 1;
    std::fill(bytes.begin() + totalSize, bytes.end(), 0xa5);
    sb.begin(bytes.data());
    long_strip(sb);
    auto *first = sb.finishRelative(1, 0);
    if (sb.getCurrentAddress() != bytes.data() + firstSize)
        return 1;
    brake_strip(sb);
    auto *second = sb.finishRelative(1, 0);
    if (sb.getCurrentAddress() != bytes.data() + totalSize ||
        !std::all_of(bytes.begin() + totalSize, bytes.end(), [](uint8_t value) { return value == 0xa5; }))
        return 1;
    std::memcpy(copy.data(), bytes.data(), totalSize);
    size_t firstAt = reinterpret_cast<uint8_t *>(first) - bytes.data();
    size_t secondAt = reinterpret_cast<uint8_t *>(second) - bytes.data();
    gt3::AssetView moved{copy.data(), totalSize};
    if (!check_packet(moved, firstAt, false) || !check_packet(moved, secondAt, true)) {
        std::fprintf(stderr, "Generated VIF geometry changed after moving the packets\n");
        return 1;
    }
    return 0;
}
