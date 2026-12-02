#include "engine/pgl/native/vif_model.h"
#include "game/race/display/T160_race_meters.h"
#include <cstdio>
#include <cstring>

// Use the ordinary process stack. This places the dial and its packets above
// 4 GiB on x64, independently of the low arena used for disc records.
int main()
{
    RaceRoundMeter meter;
    meter.setScaleColor(0x80706050, 0x400000ff);
    const auto start = reinterpret_cast<uintptr_t>(meter.dialData);
    if (sizeof(uintptr_t) > 4 && start <= UINT32_MAX) {
        std::fprintf(stderr, "Expected the x64 meter on a native high-address stack\n");
        return 1;
    }
    alignas(16) u32 words[8]{};
    T160_fill_words(words, 7, 0x80808080);
    for (unsigned i = 0; i < 8; ++i)
        if (words[i] != (i < 7 ? 0x80808080u : 0))
            return 1;
    for (int rebuild = 0; rebuild < 3; ++rebuild) {
        int slot = rebuild % 2;
        auto buffer = reinterpret_cast<uintptr_t>(meter.dialBuf[slot]);
        if (buffer != ((start + 15) & ~uintptr_t(15)) + slot * 0x1800) {
            std::fprintf(stderr, "Dial buffer %d lost its native address\n", slot);
            return 1;
        }
        // At two segments per mark, twelve marks cross a VIF block boundary.
        int marks = rebuild == 1 ? 8 : 12;
        meter.setScale(float(marks));
        meter.setScaleLine(0.03f, 0.75f, 1.0f);
        meter.setRedZone(5);
        meter.updateScale();
        gt3vif::ModelView view;
        if (meter.dialIndex != slot || !view.open(meter.dialPacket, {}))
            return 1;
        const auto limit = reinterpret_cast<uintptr_t>(meter.dialPacket);
        if (limit < buffer || limit + view.tableBytes() > start + sizeof(meter.dialData) ||
            limit + view.tableBytes() > buffer + 0x1800)
            return 1;
        if (limit > UINT32_MAX && view.packet({view.header().self, 1, 0}))
            return 1;  // The generated VIF payload ends at the header.
        for (int i = 0; i < view.header().nParts; ++i) {
            auto part = view.part(i);
            auto data = reinterpret_cast<uintptr_t>(view.packet(part));
            if (data < buffer || data >= limit || part.qwc * 16u > limit - data)
                return 1;
        }
        gt3vif::Mesh mesh;
        if (!gt3vif::decodeModel(view, mesh) || !mesh.warnings.empty() ||
            mesh.triangleCount() != unsigned(4 * marks))
            return 1;
        for (size_t i = 0; i < mesh.indices.size(); ++i) {
            const auto &v = mesh.vertices.at(mesh.indices[i]);
            const auto mark = i / 12;  // four triangles per mark
            const u32 color = meter.pcBuiltColor[mark >= 5];
            if (std::memcmp(v.rgba, &color, sizeof(color)) != 0)
                return 1;
        }
    }
    return 0;
}
