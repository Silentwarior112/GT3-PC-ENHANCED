// Bounded access to a cars/{day,eve,night} or menu/cars file.
#pragma once
#include "engine/pgl/native/asset_view.h"
#include "game/car/model/T456_car_model_file.h"
#include "game/car/model/brake_data.h"
#include <cstring>

namespace gt3 {
class CarFileView {
public:
    explicit CarFileView(AssetView bytes) : file(bytes)
    {
        if (file.at(0, sizeof(header)))
            std::memcpy(&header, file.data, sizeof(header));
    }

    bool hasInfo() const { return part(header.infoAddress, "GTCI", 0x10) != nullptr; }
    bool axle(unsigned index, CarAxleSpec &spec) const
    {
        auto info = subfile(header.infoAddress, "GTCI");
        if (index >= 2 || !info.at(0x14 + index * sizeof(spec), sizeof(spec)))
            return false;
        std::memcpy(&spec, info.data + 0x14 + index * sizeof(spec), sizeof(spec));
        return true;
    }
    bool hasBodyAddress() const { return header.bodyAddress != 0; }
    bool hasWheelAddress() const { return header.wheelAddress != 0; }
    const uint8_t *body() const { return part(header.bodyAddress, "GTM1", 0x40); }

    AssetView wheelFile() const { return subfile(header.wheelAddress, "GTTW"); }
    AssetView tireFile() const { return subfile(header.tireAddress, "GTTR"); }

    // Both subfile formats store a single child address at +0x1c. The
    // child's bytes must survive extracting the subfile on its own.
    static const uint8_t *wheelModel(AssetView wheel) { return child(wheel, "GTTW", "GTM1", 0x40); }
    static const uint8_t *treadTexture(AssetView tire) { return child(tire, "GTTR", "Tex1", 0x30); }

private:
    static uint32_t word(const uint8_t *p)
    {
        uint32_t v;
        std::memcpy(&v, p, sizeof(v));
        return v;
    }

    static const uint8_t *child(AssetView bytes, const char *outer, const char *tag, size_t size)
    {
        const auto *p = bytes.at(0, 0x20);
        if (!p || std::memcmp(p, outer, 4) || !word(p + 0x1c))
            return nullptr;
        const auto *record = bytes.resolve(p, word(p + 4), word(p + 0x1c), size);
        return record && !std::memcmp(record, tag, 4) ? record : nullptr;
    }

    const uint8_t *part(uint32_t address, const char *tag, size_t size) const
    {
        if (!address || address < header.savedBase || address - header.savedBase < sizeof(header))
            return nullptr;
        const auto *p = file.at(address - header.savedBase, size);
        return p && !std::memcmp(p, tag, 4) ? p : nullptr;
    }

    AssetView subfile(uint32_t address, const char *tag) const
    {
        const auto *p = part(address, tag, 0x20);
        if (!p)
            return {};
        const size_t size = word(p + 0x0c);
        return size >= 0x20 && file.contains(p, size) ? AssetView{p, size} : AssetView{};
    }

    AssetView file;
    CarModelFile header{};
};
} // namespace gt3
