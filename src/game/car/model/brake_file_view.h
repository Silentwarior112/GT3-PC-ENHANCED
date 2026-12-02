// Bounded view of race/brake.bin (GTBR). Tables and Tex1 share the header's saved base.
#pragma once
#include "engine/pgl/native/asset_view.h"
#include "game/car/model/brake_data.h"
#include <cstring>
#include <initializer_list>

namespace gt3 {
class BrakeFileView {
public:
    explicit BrakeFileView(AssetView file)
    {
        if (!file.at(0, sizeof(header)) || std::memcmp(file.data, "GTBR", 4))
            return;
        std::memcpy(&header, file.data, sizeof(header));
        if (header.size >= sizeof(header) && file.at(0, header.size))
            bytes = {file.data, header.size};
    }

    AssetView texture() const
    {
        auto image = section(header.texture);
        return image.at(0, 0x30) && !std::memcmp(image.data, "Tex1", 4) ? image : AssetView{};
    }

    // GTCI numbers discs starting at one and calipers starting at two.
    bool disc(int number, size_t &slot) const
    {
        return number >= 1 && select(section(header.discs), number - 1, sizeof(BrakeDisc), header.discTex, slot);
    }

    bool caliper(int number, size_t &slot, BrakeCaliper &shape) const
    {
        auto table = section(header.calipers);
        if (number < 2 || !select(table, number - 2, sizeof(shape), header.caliperTex, slot))
            return false;
        std::memcpy(&shape, table.data + size_t(number - 2) * sizeof(shape), sizeof(shape));
        return true;
    }

private:
    struct Header {
        uint32_t magic, self, reserved, size, texture, discTex, caliperTex, glowTex, discs, calipers;
    } header{};
    static_assert(sizeof(Header) == 0x28);
    AssetView bytes{};

    AssetView section(uint32_t address) const
    {
        if (!address || address < header.self || address - header.self < sizeof(Header))
            return {};
        size_t start = address - header.self, end = bytes.size;
        if (!bytes.at(start, 1))
            return {};
        for (uint32_t other : {header.texture, header.discs, header.calipers}) {
            if (other > address && other - header.self < end)
                end = other - header.self;
        }
        return {bytes.data + start, end - start};
    }

    static bool select(AssetView table, unsigned index, size_t stride, uint32_t first, size_t &slot)
    {
        if (index >= table.size / stride || first > UINT32_MAX - index)
            return false;
        slot = first + index;
        return true;
    }
};
} // namespace gt3
