#pragma once
#include <cstdint>

namespace gt3vif {
/* A VifModel in memory (G001_flare.h, 32-bit layout): self, ptr04, mode,
 * scaleFlags, nParts, nVerts, nPrims, then nParts VifPart {data, qwc,
 * tex}.  The data words are addresses once vif_model_relocate has run. */
struct VifModelHeader {
    uint32_t self;
    uint32_t ptr04;
    uint8_t  mode;
    uint8_t  scaleFlags;
    uint16_t nParts;
    uint16_t nVerts;
    uint16_t nPrims;
};
struct VifPartRecord {
    uint32_t data;
    uint16_t qwc;
    uint16_t tex;
};
static_assert(sizeof(VifModelHeader) == 0x10 && sizeof(VifPartRecord) == 8, "VifModel layout");
} // namespace gt3vif
