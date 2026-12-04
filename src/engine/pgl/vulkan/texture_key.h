// Content identity for decoded textures, independent of recycled VRAM addresses.
#pragma once
#include "engine/pgl/native/gs_tex_decode.h"
#include <array>
#include <bitset>

namespace gt3vk {
using TextureKey=std::array<uint64_t,5>;
gstex::Rect texture_region(const gstex::Tex0 &texture,const gstex::Clamp &clamp);
uint64_t palette_hash(const gstex::Tex0 &texture,const gstex::ClutBuffer &clut);
// Each cache belongs to one GS memory image. A replacement image invalidates
// every entry, even if the allocator reuses the same host address.
class TexelHashCache {
public:
    void wrote_block(unsigned block);
    void reset() { resetRevision_ = ++revision_; validBlocks_.reset(); }
    uint64_t get(const gstex::TexSpace &space, const gstex::Tex0 &texture, const gstex::Clamp &clamp);
    uint64_t hits() const { return hits_; }
    uint64_t misses() const { return misses_; }

private:
    struct Entry {
        uint64_t layout = 0, clamp = 0, revision = 0, hash = 0;
        unsigned firstPage = 0, lastPage = 0;
    };
    static constexpr unsigned blocksPerPage = 32;
    std::array<uint64_t, gstex::GS_MEM_BLOCKS / blocksPerPage> pages_{};
    std::array<uint64_t, gstex::GS_MEM_BLOCKS> blockHashes_{};
    std::bitset<gstex::GS_MEM_BLOCKS> validBlocks_;
    std::array<Entry, 256> entries_{};
    uint64_t revision_ = 1, resetRevision_ = 1, hits_ = 0, misses_ = 0;
};

// One physical CLUT is shared by both GS contexts.
class PaletteHashCache {
public:
    explicit PaletteHashCache(const gstex::ClutBuffer &clut) : clut_(clut) {}
    uint64_t get(const gstex::Tex0 &texture);
private:
    struct Entry { uint64_t revision = ~uint64_t(0), hash = 0; uint32_t cpsm = 0; };
    const gstex::ClutBuffer &clut_;
    std::array<Entry, 64> entries_{};
};

TextureKey texture_key(const gstex::Tex0 &texture, const gstex::Clamp &clamp,
                       const gstex::Texa &texa, uint64_t palette, uint64_t texels);
TextureKey texture_key(const gstex::TexSpace &space,const gstex::Tex0 &texture,
                       const gstex::Clamp &clamp,const gstex::Texa &texa,
                       const gstex::ClutBuffer &clut);
}
