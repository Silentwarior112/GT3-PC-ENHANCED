// A borrowed file image. GT3 stores 32-bit addresses relative to a record's
// saved self address. The record and its targets can lie anywhere in the file.
#pragma once
#include <cstddef>
#include <cstdint>

namespace gt3 {
// Live game records contain relocated 32-bit addresses into the game arena.
#if defined(GT3PC_X64_GAME)
inline constexpr bool supportsRelocatedAssets = true;
#else
inline constexpr bool supportsRelocatedAssets = sizeof(void *) == 4;
#endif

struct AssetView {
    const uint8_t *data;
    size_t size;

    const uint8_t *at(size_t offset, size_t bytes) const
    {
        return data && offset <= size && bytes <= size - offset ? data + offset : nullptr;
    }

    bool contains(const void *pointer, size_t bytes) const
    {
        uintptr_t p = reinterpret_cast<uintptr_t>(pointer);
        uintptr_t start = reinterpret_cast<uintptr_t>(data);
        return data && p >= start && p - start <= size && bytes <= size - (p - start);
    }

    const uint8_t *resolve(const void *record, uint32_t self, uint32_t address, size_t bytes) const
    {
        if (!contains(record, 0))
            return nullptr;
        size_t offset = static_cast<const uint8_t *>(record) - data;
        if (address < self) {
            size_t back = self - address;
            return back <= offset ? at(offset - back, bytes) : nullptr;
        }
        size_t forward = address - self;
        return forward <= size - offset ? at(offset + forward, bytes) : nullptr;
    }
};
} // namespace gt3
