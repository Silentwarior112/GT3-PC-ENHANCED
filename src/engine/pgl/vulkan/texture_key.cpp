#include "engine/pgl/vulkan/texture_key.h"
#include "engine/pgl/native/gs_tex_layout.h"
#include <algorithm>
#include <cstring>

namespace gt3vk {
namespace {
uint64_t mix(uint64_t hash,uint64_t word)
{
    hash=(hash^word)*0xff51afd7ed558ccdull;
    return hash^(hash>>32);
}
constexpr uint64_t seed=0x9e3779b185ebca87ull;
}
uint64_t palette_hash(const gstex::Tex0 &texture,const gstex::ClutBuffer &clut)
{
    if(!gstex::psm_indexed(texture.psm))return 0;
    auto hash=mix(seed,texture.cpsm|(clut.loaded()?0x100:0));
    unsigned entries=texture.psm==gstex::PSMT8 || texture.psm==gstex::PSMT8H?256:16;
    for(unsigned i=0;i<entries;i++)hash=mix(hash,clut.lookup_raw(texture,i));
    return hash;
}
gstex::Rect texture_region(const gstex::Tex0 &texture,const gstex::Clamp &clamp)
{
    auto rectangle=gstex::decode_region(texture,clamp);
    if(clamp.wms==3){rectangle.x=clamp.maxu;rectangle.w=(clamp.minu|clamp.maxu)-rectangle.x+1;}
    if(clamp.wmt==3){rectangle.y=clamp.maxv;rectangle.h=(clamp.minv|clamp.maxv)-rectangle.y+1;}
    return rectangle;
}
static uint64_t block_hash(const gstex::TexSpace &space, unsigned address)
{
    const auto *block = space.block(address);
    uint64_t hash = seed;
    for(unsigned offset = 0; offset < gstex::GS_BLOCK_BYTES; offset += sizeof(uint64_t)){
        uint64_t word = 0;
        if(block) memcpy(&word,block+offset,sizeof(word));
        hash = mix(hash,word);
    }
    return hash;
}

template<class BlockHash>
static uint64_t texel_hash(const gstex::Tex0 &texture, const gstex::Clamp &clamp, BlockHash hashBlock)
{
    auto rectangle=texture_region(texture,clamp);
    auto geometry=gstex::psm_geom(texture.psm);
    uint64_t hash=seed;
    // Include every byte of each intersecting block, in logical block order.
    // Addresses may move and pixels outside the rectangle may cause harmless
    // misses, but a changed texel can never reuse the old decoded image.
    if(geometry.blockW && geometry.blockH)
        for(unsigned y=rectangle.y/geometry.blockH*geometry.blockH;y<rectangle.y+rectangle.h;y+=geometry.blockH)
            for(unsigned x=rectangle.x/geometry.blockW*geometry.blockW;x<rectangle.x+rectangle.w;x+=geometry.blockW){
                auto address = gstex::block_number(texture.psm,texture.tbp0,texture.tbw,x,y) & (gstex::GS_MEM_BLOCKS-1);
                hash=mix(hash,hashBlock(address));
            }
    return hash;
}

void TexelHashCache::wrote_block(unsigned block)
{
    block &= gstex::GS_MEM_BLOCKS-1;
    validBlocks_.reset(block);
    pages_[block / blocksPerPage] = ++revision_;
}

uint64_t TexelHashCache::get(const gstex::TexSpace &space, const gstex::Tex0 &texture,
                             const gstex::Clamp &clamp)
{
    // TBP0 through TH determine the address and layout. The CLUT, TEXA and
    // texture function can change independently of the bytes in these blocks.
    uint64_t layout = texture.encode() & ((1ull << 34) - 1);
    uint64_t region = clamp.encode();
    auto &entry = entries_[mix(mix(seed, layout), region) % entries_.size()];
    if (entry.layout == layout && entry.clamp == region && entry.revision >= resetRevision_) {
        if (entry.revision == revision_ ||
            std::none_of(pages_.begin() + entry.firstPage, pages_.begin() + entry.lastPage + 1,
                         [&](uint64_t write) { return write > entry.revision; })) {
            entry.revision = revision_;
            ++hits_;
            return entry.hash;
        }
    }

    unsigned first = pages_.size()-1, last = 0;
    auto hash = texel_hash(texture, clamp, [&](unsigned block) {
        unsigned page = block / blocksPerPage;
        first = std::min(first, page);
        last = std::max(last, page);
        if (!validBlocks_[block]) {
            blockHashes_[block] = block_hash(space, block);
            validBlocks_.set(block);
        }
        return blockHashes_[block];
    });
    // Including gaps or a wrapped range can cause an extra hash after a write.
    entry = {layout, region, revision_, hash, std::min(first, last), last};
    ++misses_;
    return hash;
}

uint64_t PaletteHashCache::get(const gstex::Tex0 &texture)
{
    if (!gstex::psm_indexed(texture.psm)) return 0;
    bool wide = texture.psm == gstex::PSMT8 || texture.psm == gstex::PSMT8H;
    auto &entry = entries_[(texture.csa & 31) + (wide ? 32 : 0)];
    if (entry.revision != clut_.revision() || entry.cpsm != texture.cpsm) {
        entry = {clut_.revision(), palette_hash(texture, clut_), texture.cpsm};
    }
    return entry.hash;
}

TextureKey texture_key(const gstex::Tex0 &texture, const gstex::Clamp &clamp,
                       const gstex::Texa &texa, uint64_t palette, uint64_t texels)
{
    constexpr uint64_t addresses=0x3fffull|(0x3fffull<<37)|(7ull<<61);
    return {texture.encode()&~addresses,clamp.encode(),texa.encode(),palette,texels};
}

TextureKey texture_key(const gstex::TexSpace &space,const gstex::Tex0 &texture,
                       const gstex::Clamp &clamp,const gstex::Texa &texa,
                       const gstex::ClutBuffer &clut)
{
    return texture_key(texture, clamp, texa, palette_hash(texture, clut),
                       texel_hash(texture, clamp, [&](unsigned block) { return block_hash(space, block); }));
}
}
