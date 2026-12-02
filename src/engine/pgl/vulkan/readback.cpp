#include "engine/pgl/vulkan/gs.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace gt3vk {
void GsRenderer::readback(const pglr::CmdReadback &command)
{
    if(command.w<=0 || command.h<=0 || !command.dst)return;
    targets_.end_rendering();
    bool depth=gstex::psm_depth(command.spsm);auto target=targets_.find(command.sbp,depth);
    auto bits=gstex::psm_transfer_bits(command.spsm);if(!bits)throw std::runtime_error("Unsupported GS readback format");
    auto bytes=gstex::image_bytes(command.spsm,command.w,command.h);memset(command.dst,0,bytes);
    std::vector<uint8_t> pixels;VkRect2D area{};
    float scaleX=1,scaleY=1;
    if(target){
        auto size=target->image.extent;
        scaleX=(float)size.width/target->gsExtent.width;scaleY=(float)size.height/target->gsExtent.height;
        int x0=std::clamp((int)std::floor(command.sx*scaleX),0,(int)size.width),y0=std::clamp((int)std::floor(command.sy*scaleY),0,(int)size.height);
        int x1=std::clamp((int)std::ceil((command.sx+command.w)*scaleX),0,(int)size.width),y1=std::clamp((int)std::ceil((command.sy+command.h)*scaleY),0,(int)size.height);
        area={{x0,y0},{(uint32_t)std::max(0,x1-x0),(uint32_t)std::max(0,y1-y0)}};
        pixels=context_.read_image(targets_.read(*target),area);
    }
    for(int y=0;y<command.h;y++)for(int x=0;x<command.w;x++){
        uint32_t value=0;int sx=command.sx+x,sy=command.sy+y;
        if(target){
            sx=(int)std::floor((sx+0.5f)*scaleX);sy=(int)std::floor((sy+0.5f)*scaleY);
            if(sx<area.offset.x || sy<area.offset.y || sx>=area.offset.x+(int)area.extent.width || sy>=area.offset.y+(int)area.extent.height)continue;
            size_t index=(size_t)(sy-area.offset.y)*area.extent.width+(sx-area.offset.x);memcpy(&value,pixels.data()+index*4,4);
            if(depth){
                float z;memcpy(&z,&value,4);unsigned zbits=bits==24?24:bits==16?16:32;
                value=(uint32_t)std::clamp(std::ldexp((double)z,zbits),0.0,std::ldexp(1.0,zbits)-1);
            }else if(bits==16){
                value=((value>>3)&31)|((value>>6)&0x3e0)|((value>>9)&0x7c00)|((value>>16)&0x8000);
            }
        }else if(sx>=0 && sy>=0)value=memory_.read(command.spsm,command.sbp,command.sbw,sx,sy);
        size_t bit=((size_t)y*command.w+x)*bits;auto out=(uint8_t *)command.dst+bit/8;
        if(bits==4)*out|=(uint8_t)((value&15)<<(bit%8));
        else memcpy(out,&value,bits/8);
    }
    if(command.cb){if(readbackCallback_)readbackCallback_(command.cb,command.madr,command.arg);else command.cb(command.madr,command.arg);}
}
}
