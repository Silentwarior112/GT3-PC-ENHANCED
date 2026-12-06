#include "engine/pgl/vulkan/gs.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace gt3vk {
namespace {
float floating(uint32_t value){float result;memcpy(&result,&value,4);return result;}
}
void GsRenderer::raw_register(uint32_t address,uint64_t value)
{
    switch(address){
    case 0x00:prim_=(uint32_t)value;queue_.clear();break;
    case 0x01:rgba_=(uint32_t)value;q_=floating((uint32_t)(value>>32));break;
    case 0x02:s_=floating((uint32_t)value);t_=floating((uint32_t)(value>>32));break;
    case 0x03:u_=value&0x3fff;v_=(value>>16)&0x3fff;break;
    case 0x04:case 0x0c:
        fog_=(uint8_t)(value>>56);raw_vertex(value,value>>16,(value>>32)&0xffffff,fog_,address==0x04);break;
    case 0x05:case 0x0d:raw_vertex(value,value>>16,value>>32,fog_,address==0x05);break;
    case 0x0a:fog_=(uint8_t)(value>>56);break;
    case 0x1b:prmode_=(uint32_t)value;break;
    case 0x50:bitblt_=value;break;
    case 0x51:trxpos_=value;break;
    case 0x52:trxreg_=value;break;
    case 0x53:
        transferBytes_=0;transferData_.clear();
        if((value&3)==3)break;
        if(value&3)throw std::runtime_error("Vulkan GIF local-memory transfer is not connected yet");
        transfer_.dbp=(bitblt_>>32)&0x3fff;transfer_.dbw=(bitblt_>>48)&0x3f;transfer_.dpsm=(bitblt_>>56)&0x3f;
        transfer_.dx=(trxpos_>>32)&0x7ff;transfer_.dy=(trxpos_>>48)&0x7ff;
        transfer_.w=trxreg_&0xfff;transfer_.h=(trxreg_>>32)&0xfff;
        transferBytes_=gstex::image_bytes(transfer_.dpsm,transfer_.w,transfer_.h);break;
    case 0x0f:case 0x54:case 0x60:case 0x61:case 0x62:break; // NOP, HWREG, SIGNAL, FINISH, LABEL
    default:throw std::runtime_error("Unknown Vulkan GS register: "+std::to_string(address));
    }
}
void GsRenderer::raw_vertex(uint16_t x,uint16_t y,uint32_t z,uint8_t fog,bool kick)
{
    queue_.push_back({x,y,z,rgba_,s_,t_,q_,u_,v_,fog});
    auto type=(pgl::gs::PrimType)(prim_&7);size_t need;
    switch(type){
    case pgl::gs::PrimType::Point:need=1;break;
    case pgl::gs::PrimType::Line:case pgl::gs::PrimType::LineStrip:case pgl::gs::PrimType::Sprite:need=2;break;
    case pgl::gs::PrimType::Triangle:case pgl::gs::PrimType::TriStrip:case pgl::gs::PrimType::TriFan:need=3;break;
    default:queue_.clear();return;
    }
    if(queue_.size()<need)return;
    if(kick){
        const auto &regs=regs_[(prim_>>9)&1];
        std::optional<Draw> prepared;
        const Draw *draw=deferred_state(regs);
        const bool queued=draw!=nullptr;
        if(!queued){prepared=prepare(prim_,0,true);if(prepared)draw=&*prepared;}
        else targetTexture_=selfTexture_=true; // as prepare() left them for this state
        if(draw){
            const auto &state=draw->state;std::vector<pglr::GsVtx> vertices;
            for(const auto &v:queue_){
                pglr::GsVtx out;out.x=pgl::prim::windowX(v.x,state.offset.ofx)+0.5f/draw->scaleX;
                out.y=pgl::prim::windowY(v.y,state.offset.ofy)+0.5f/draw->scaleY;
                out.z=pgl::prim::depthOf(v.z,state.zpsm);out.rgba=state.prim.iip?v.rgba:queue_.back().rgba;out.fog=v.fog;
                out.q=state.prim.fst || !state.prim.tme?1:v.q;out.u=state.prim.fst?v.u/16.0f:v.s*draw->texW;
                out.v=state.prim.fst?v.v/16.0f:v.t*draw->texH;
                auto clamp=pgl::gs::decodeClamp(regs_[(prim_>>9)&1].reg[pgl::gs::REG_CLAMP]);
                if(clamp.wms==2){out.tu0=clamp.minu+0.5f;out.tu1=clamp.maxu+0.5f;}
                if(clamp.wmt==2){out.tv0=clamp.minv+0.5f;out.tv1=clamp.maxv+0.5f;}
                vertices.push_back(out);
            }
            if(type==pgl::gs::PrimType::Sprite){
                auto a=vertices[0],b=vertices[1];
                if(!state.prim.fst){a.u/=a.q?a.q:1;a.v/=a.q?a.q:1;b.u/=b.q?b.q:1;b.v/=b.q?b.q:1;a.q=b.q=1;}
                if(state.prim.tme)sprite_bias(a,b);
                a.rgba=b.rgba;a.fog=b.fog;a.z=b.z;auto c=b,d=b;c.y=a.y;c.v=a.v;d.x=a.x;d.u=a.u;
                vertices={a,c,d,d,c,b};
            }else if(type==pgl::gs::PrimType::Point){
                auto a=vertices[0];a.x-=0.5f;a.y-=0.5f;auto b=a,c=a,d=a;
                b.x+=1;c.y+=1;d.x+=1;d.y+=1;vertices={a,b,c,c,b,d};
            }else if(type==pgl::gs::PrimType::Line || type==pgl::gs::PrimType::LineStrip){
                auto a=vertices[0],b=vertices[1];float dx=b.x-a.x,dy=b.y-a.y;
                float length=std::hypot(dx,dy);if(length>1e-4f){dx/=length;dy/=length;}else{dx=1;dy=0;}
                float half=lineWidth_*0.5f,nx=-dy*half,ny=dx*half;
                auto c=a,d=b;a.x+=nx;a.y+=ny;b.x+=nx;b.y+=ny;c.x-=nx;c.y-=ny;d.x-=nx;d.y-=ny;
                vertices={a,b,c,c,b,d};
            }
            if(queued || selfTexture_)defer(*draw,regs,vertices);
            else{
                pglr::CbGs vs{(float)draw->size.width,(float)draw->size.height,0,0};
                bound_vertices(*prepared,vertices);
                passes(*prepared,[&](PipelineState pipeline,const pglr::CbPs &ps){
                    draw_.draw_gs(context_.commands(),pipeline,vertices.data(),vertices.size(),vs,ps,*draw->image,draw->destination,draw->sampler);
                });
            }
        }
    }
    if(type==pgl::gs::PrimType::LineStrip || type==pgl::gs::PrimType::TriStrip)queue_.erase(queue_.begin());
    else if(type==pgl::gs::PrimType::TriFan)queue_.erase(queue_.begin()+1);
    else queue_.clear();
}
void GsRenderer::image_data(const uint8_t *data,size_t bytes)
{
    if(!transferBytes_)return;
    auto take=std::min(bytes,transferBytes_-transferData_.size());transferData_.insert(transferData_.end(),data,data+take);
    if(transferData_.size()==transferBytes_){transfer_.data=transferData_.data();upload(transfer_);transferBytes_=0;transferData_.clear();}
}
void GsRenderer::packed(uint32_t address,const uint8_t *data)
{
    uint32_t word[4];uint64_t low,high;memcpy(word,data,16);memcpy(&low,data,8);memcpy(&high,data+8,8);
    switch(address){
    case 0:write_register(0,word[0]&0x7ff);break;
    case 1:rgba_=(word[0]&255)|((word[1]&255)<<8)|((word[2]&255)<<16)|((word[3]&255)<<24);break;
    case 2:s_=floating(word[0]);t_=floating(word[1]);q_=floating(word[2]);break;
    case 3:u_=word[0]&0x3fff;v_=word[1]&0x3fff;break;
    case 4:fog_=(word[3]>>4)&255;raw_vertex(word[0],word[1],(word[2]>>4)&0xffffff,fog_,!(word[3]&(1<<15)));break;
    case 5:raw_vertex(word[0],word[1],word[2],fog_,!(word[3]&(1<<15)));break;
    case 10:fog_=(word[3]>>4)&255;break;
    case 14:write_register(high&255,low);break;
    case 11:case 15:break;
    default:write_register(address,low);break;
    }
}
void GsRenderer::gif(const pglr::CmdGif &command)
{
    if(!command.data)return;
    const auto *data=(const uint8_t *)command.data;uint32_t left=command.qwc;
    auto previous=primitiveFlags_;primitiveFlags_=command.flags;
    while(left){
        uint64_t low,high;memcpy(&low,data,8);memcpy(&high,data+8,8);data+=16;--left;
        unsigned loops=low&0x7fff,format=(low>>58)&3,registers=(low>>60)&15;if(!registers)registers=16;
        if(format==0){
            if(low&(1ull<<46))write_register(0,(low>>47)&0x7ff);
            if((uint64_t)loops*registers>left)throw std::runtime_error("Truncated packed GIF command");
            for(unsigned loop=0;loop<loops;loop++)for(unsigned r=0;r<registers;r++){
                packed((high>>(4*r))&15,data);data+=16;--left;
            }
        }else if(format==1){
            unsigned count=loops*registers,qwords=(count+1)/2;if(qwords>left)throw std::runtime_error("Truncated GIF register list");
            for(unsigned i=0;i<count;i++){
                unsigned address=(high>>(4*(i%registers)))&15;uint64_t value;memcpy(&value,data+8*i,8);
                if(address!=14 && address!=15)write_register(address,value);
            }
            data+=16*qwords;left-=qwords;
        }else{
            if(loops>left)throw std::runtime_error("Truncated GIF image transfer");image_data(data,16*loops);data+=16*loops;left-=loops;
        }
    }
    primitiveFlags_=previous;
}
}
