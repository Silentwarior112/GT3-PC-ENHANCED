#include "engine/pgl/vulkan/gs.h"
#include "engine/pgl/native/gs_tex_layout.h"

namespace gt3vk {
namespace {
unsigned layers(uint32_t psm,unsigned channels=15)
{
    if(psm==gstex::PSMCT24 || psm==gstex::PSMZ24)return channels&7?1:0;
    if(psm==gstex::PSMT8H || psm==gstex::PSMT4HL || psm==gstex::PSMT4HH)return 2;
    if(psm==gstex::PSMCT32 || psm==gstex::PSMZ32)return (channels&7?1:0)|(channels&8?2:0);
    return channels?3:0;
}
template<class Function>void blocks(uint32_t psm,uint32_t base,uint32_t width,unsigned x,unsigned y,unsigned w,unsigned h,Function function)
{
    auto geometry=gstex::psm_geom(psm);if(!geometry.blockW || !geometry.blockH)return;
    for(unsigned by=y/geometry.blockH*geometry.blockH;by<y+h;by+=geometry.blockH)
        for(unsigned bx=x/geometry.blockW*geometry.blockW;bx<x+w;bx+=geometry.blockW)
            function(gstex::block_number(psm,base,width,bx & 0x7ff,by & 0x7ff)&0x3fff);
}
}
void GsRenderer::own(uint32_t block,unsigned mask,uint16_t owner)
{
    for(unsigned layer=0;layer<2;layer++)if(mask&(1<<layer)){
        auto &previous=owners_[layer][block];if(previous==owner)continue;
        if(previous){
            unsigned key=previous-1;
            if(auto target=targets_.peek(key&0x3fff,(key&0x4000)!=0))target->ownershipDirty|=1<<layer;
        }
        previous=owner;
    }
}
void GsRenderer::uploaded(const gstex::Transfer &transfer)
{
    unsigned mask=layers(transfer.dpsm);
    blocks(transfer.dpsm,transfer.dbp,transfer.dbw,transfer.dsax,transfer.dsay,transfer.w,transfer.h,
        [&](unsigned block){memoryHashes_.wrote_block(block);own(block,mask,0);});
}
void GsRenderer::written(RenderTarget &target,uint8_t channels,const VkRect2D *area)
{
    targets_.written(target,channels,area);
    bool depth=(target.image.aspect&VK_IMAGE_ASPECT_DEPTH_BIT)!=0;
    if(targets_.peek(target.base,depth)!=&target)return; // temporary palette/effect surfaces
    unsigned mask=layers(target.gsPsm,channels)&target.ownershipDirty;if(!mask)return;
    uint16_t token=(target.base|(depth?0x4000:0))+1;
    blocks(target.gsPsm,target.base,target.gsFbw,0,0,target.gsExtent.width,target.gsExtent.height,
        [&](unsigned block){own(block,mask,token);});
    target.ownershipDirty&=~mask;
}
RenderTarget *GsRenderer::texture_owner(uint32_t base,uint32_t psm,bool alphaOnly)
{
    // A PSMCT32 mask can share its address with unrelated RGB data. The
    // race icon downsamples that mask into alpha before copying the car's RGB.
    unsigned layer=(layers(psm)==2 || (psm==gstex::PSMCT32 && alphaOnly))?1:0;
    auto token=owners_[layer][base&0x3fff];
    if(!token)return nullptr;
    unsigned key=token-1;return targets_.find(key&0x3fff,(key&0x4000)!=0);
}
}
