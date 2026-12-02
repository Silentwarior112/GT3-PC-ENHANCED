#include "engine/pgl/vulkan/texture_key.h"
#include "engine/pgl/native/gs_tex_layout.h"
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
    auto hash=mix(seed,clut.cpsm()|(clut.loaded()?0x100:0));
    unsigned entries=texture.psm==gstex::PSMT8 || texture.psm==gstex::PSMT8H?256:16;
    for(unsigned i=0;i<entries;i++)hash=mix(hash,clut.lookup_raw(texture.psm,texture.csa,i));
    return hash;
}
gstex::Rect texture_region(const gstex::Tex0 &texture,const gstex::Clamp &clamp)
{
    auto rectangle=gstex::decode_region(texture,clamp);
    if(clamp.wms==3){rectangle.x=clamp.maxu;rectangle.w=(clamp.minu|clamp.maxu)-rectangle.x+1;}
    if(clamp.wmt==3){rectangle.y=clamp.maxv;rectangle.h=(clamp.minv|clamp.maxv)-rectangle.y+1;}
    return rectangle;
}
TextureKey texture_key(const gstex::TexSpace &space,const gstex::Tex0 &texture,
                       const gstex::Clamp &clamp,const gstex::Texa &texa,
                       const gstex::ClutBuffer &clut)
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
                auto block=space.block(gstex::block_number(texture.psm,texture.tbp0,texture.tbw,x,y));
                for(unsigned offset=0;offset<gstex::GS_BLOCK_BYTES;offset+=8){
                    uint64_t word=0;if(block)memcpy(&word,block+offset,sizeof(word));hash=mix(hash,word);
                }
            }
    constexpr uint64_t addresses=0x3fffull|(0x3fffull<<37)|(7ull<<61);
    return {texture.encode()&~addresses,clamp.encode(),texa.encode(),palette_hash(texture,clut),hash};
}
}
