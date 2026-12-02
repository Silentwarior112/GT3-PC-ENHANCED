// Publish a generated VifModel to the game renderer.
#include "game/car/model/T448_strip_builder.h"
#include "engine/pgl/G001_flare.h"
#include "engine/pgl/native/vif_layout.h"

// FUNC 0x00221CA0 TStripBuilder::finish
VifModel *TStripBuilder::finish(int mode, int scaleFlags)
{
    static_assert(sizeof(VifPart) == sizeof(gt3vif::VifPartRecord));
    const auto base = reinterpret_cast<uintptr_t>(head);
    auto *header = finishRelative(mode, scaleFlags);
    // Every block precedes the header. Keep packet-local offsets when the
    // buffer lives above the EE address space (e.g. an embedded HUD dial).
    if (reinterpret_cast<uintptr_t>(header) <= UINT32_MAX) {
        auto *parts = reinterpret_cast<gt3vif::VifPartRecord *>(header + 1);
        for (unsigned i = 0; i < header->nParts; ++i)
            parts[i].data += static_cast<uint32_t>(base);
        header->self = 0;
    }
    auto *model = reinterpret_cast<VifModel *>(header);
    gfx_model_written(model);
    return model;
}
