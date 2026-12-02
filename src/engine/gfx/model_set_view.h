#pragma once
#include "engine/pgl/native/vif_model.h"
#include <cstring>
#include <stdexcept>

namespace gt3 {
/* ModelSet "GTM1" (T451_model_set.h) */
struct ModelSetView {
    // The caller has checked the GTM1 header (0x40), or the sprite header
    // (0x2c) when using only entry() for a sprite packet table.
    static uint16_t rd16(const uint8_t *p) { uint16_t v; std::memcpy(&v, p, 2); return v; }
    static uint32_t rd32(const uint8_t *p) { uint32_t v; std::memcpy(&v, p, 4); return v; }

    const uint8_t *m;
    gt3::AssetView file;
    uint16_t nParts() const { return rd16(m + 0x10); }
    uint16_t nPackets() const { return rd16(m + 0x12); }
    uint16_t nMaterials() const { return rd16(m + 0x14); }
    uint16_t nTex() const { return rd16(m + 0x16); }
    uint16_t nTexSets() const { return rd16(m + 0x18); }
    uint16_t nMaterialSets() const { return rd16(m + 0x1A); }
    uint32_t anim() const { return rd32(m + 0x3C); }

    const uint8_t *reference(uint32_t word, size_t bytes) const
    {
        if (word == 0)
            return nullptr;
        const uint8_t *p = file.resolve(m, rd32(m + 4), word, bytes);
        if (!p)
            throw std::runtime_error("ModelSet reference outside file");
        return p;
    }

    const uint8_t *entry(size_t field, unsigned count, unsigned index, size_t bytes) const
    {
        const auto *table = reference(rd32(m + field), count * sizeof(uint32_t));
        return table && index < count ? reference(rd32(table + 4 * index), bytes) : nullptr;
    }

    const uint8_t *part(unsigned i) const { return entry(0x20, nParts(), i, 1); }
    const uint8_t *packet(unsigned i) const { return entry(0x24, nPackets(), i, sizeof(gt3vif::VifModelHeader)); }
    const uint8_t *texture(unsigned slot, int lod = -1) const
    {
        if (lod < 0)
            return entry(0x2c, nTex(), slot, 0x30);
        const auto *table = entry(0x34, nTexSets(), static_cast<unsigned>(lod), nTex() * 4u);
        return table && slot < nTex() ? reference(rd32(table + 4 * slot), 0x30) : nullptr;
    }
};
} // namespace gt3
