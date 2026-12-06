#include "engine/pgl/vulkan/gs.h"
#include "engine/pgl/native/gs_tex1.h"
#include <cstring>
#include <stdexcept>

namespace gt3vk {
void GsRenderer::tex1(const void *image,uint32_t base,const void *copy,size_t copyBytes,gt3::AssetView file,bool source,uint64_t tex0)
{
    flush_deferred();
    if(!image){if(source)sourceSpace_.reset();return;}
    gstex::Tex1Set set;
    if(copy && copyBytes){
        if(copyBytes<sizeof(gstex::Tex1Header))throw std::runtime_error("Truncated Tex1 command snapshot");
        gstex::Tex1Header header;memcpy(&header,copy,sizeof(header));
        size_t textureBytes=header.textureBytes();
        size_t uploadBytes=header.uploadBytes();
        if(textureBytes+uploadBytes>copyBytes-sizeof(header))throw std::runtime_error("Truncated Tex1 command tables");
        auto tables=(const uint8_t *)copy+sizeof(header);
        if(!gstex::tex1_from_copy((const uint8_t *)copy,tables,tables+textureBytes,set,file,image))throw std::runtime_error("Invalid Tex1 command snapshot");
    }else if(file.data){
        if(!file.contains(image,sizeof(gstex::Tex1Header)) ||
           !gstex::tex1_parse(file.data,file.size,static_cast<const uint8_t *>(image)-file.data,set))
            throw std::runtime_error("Invalid Tex1 asset");
    }else if(!gstex::tex1_from_memory(image,set))throw std::runtime_error("Invalid relocated Tex1 image");
    if(source){
        // A Tex1 source owns only its declared range, rather than clearing
        // a new 4 MB allocation for every material binding.
        sourceHashes_.reset();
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
