#include "engine/pgl/vulkan/gs.h"
#include "engine/pgl/native/gs_tex1.h"
#include <cstring>
#include <stdexcept>

namespace gt3vk {
namespace {
struct Tex1Header {
    uint32_t magic,self,ptr08,size;
    uint16_t base,blocks,textures,uploads;
    uint32_t textureTable,uploadTable,variations,animations;
    uint8_t pad[8];
};
static_assert(sizeof(Tex1Header)==0x30,"Tex1 header layout");
}
void GsRenderer::tex1(const void *image,uint32_t base,const void *copy,size_t copyBytes,bool source,uint64_t tex0)
{
    if(!image){if(source)sourceSpace_.reset();return;}
    gstex::Tex1Set set;
    if(copy && copyBytes){
        if(copyBytes<sizeof(Tex1Header))throw std::runtime_error("Truncated Tex1 command snapshot");
        Tex1Header header;memcpy(&header,copy,sizeof(header));
        size_t textureBytes=header.textureTable?(size_t)header.textures*0x28:0;
        size_t uploadBytes=header.uploadTable?(size_t)header.uploads*0xc:0;
        if(textureBytes+uploadBytes>copyBytes-sizeof(header))throw std::runtime_error("Truncated Tex1 command tables");
        auto tables=(const uint8_t *)copy+sizeof(header);
        if(!gstex::tex1_from_copy((const uint8_t *)copy,tables,tables+textureBytes,set))throw std::runtime_error("Invalid Tex1 command snapshot");
    }else if(!gstex::tex1_from_memory(image,set))throw std::runtime_error("Invalid relocated Tex1 image");
    if(source){
        // A Tex1 source owns only its declared range, rather than clearing
        // a new 4 MB allocation for every material binding.
        sourceSpace_=std::make_unique<gstex::TexSpace>(base,set.vramSize);sourceTex0_=tex0&~(7ull<<61);
    }else sourceSpace_.reset();
    auto &space=source?*sourceSpace_:memory_;
    for(const auto &upload:set.uploads){
        auto transfer=upload.t;transfer.dbp=(transfer.dbp+base-set.vramBase)&0x3fff;
        space.upload(transfer,upload.data,upload.bytes);
        if(!source)uploaded(transfer);
    }
}
}
