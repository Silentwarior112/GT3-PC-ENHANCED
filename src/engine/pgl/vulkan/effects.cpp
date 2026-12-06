#include "engine/pgl/vulkan/gs.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace gt3vk {
namespace {
void viewport(VkCommandBuffer commands,VkExtent2D size)
{
    VkViewport vp{0,(float)size.height,(float)size.width,-(float)size.height,0,1};VkRect2D scissor{{0,0},size};
    vkCmdSetViewport(commands,0,1,&vp);vkCmdSetScissor(commands,0,1,&scissor);
}
struct Step {int a,b;};
int half(int n){int h=n>>1;if((h<<1)!=n)h<<=1;return std::max(1,h);}
void weights(int copied,const std::vector<Step> &steps,float out[68])
{
    float current[64][64]{},next[64][64]{};
    for(int x=0;x<64;x++)if(x<copied)current[x][x]=1;
    for(auto step:steps){
        for(int x=0;x<std::min(step.b,64);x++){
            float t=0.5f+(float)x*step.a/step.b;int i=(int)std::floor(t);float f=t-i;
            int lo=std::clamp(i,0,63),hi=std::clamp(i+1,0,63);
            for(int c=0;c<64;c++)next[x][c]=current[lo][c]*(1-f)+current[hi][c]*f;
        }
        for(int x=0;x<std::min(step.b,64);x++)memcpy(current[x],next[x],sizeof(current[x]));
    }
    memcpy(out,current[0],sizeof(current[0]));std::fill(out+64,out+68,0);
}
}
void GsRenderer::effect(RenderTarget &target,Effect shader,const void *constants,size_t bytes,const Image &source,
    const Image *auxiliary,uint8_t mask,bool half)
{
    targets_.bind(target,nullptr,&source,auxiliary);viewport(context_.commands(),target.image.extent);
    PipelineState pipeline;pipeline.colorFormat=target.image.format;pipeline.writeMask=mask;pipeline.half=half;
    pipeline.snapshotAttached=targets_.snapshot_attached();
    draw_.draw_effect(context_.commands(),shader,pipeline,constants,bytes,source,auxiliary,{true,false,false});
    written(target,mask);
}
Image GsRenderer::palette(const gstex::Tex0 &texture,const gstex::Texa &texa)
{
    targets_.end_rendering();uint32_t pixels[256];
    for(unsigned i=0;i<256;i++)pixels[i]=clut_.lookup(texture,i,texa);
    auto image=context_.create_image({256,1},VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
    try{draw_.upload_rgba(context_.commands(),image,(const uint8_t *)pixels);}catch(...){targets_.defer(image);throw;}
    return image;
}
void GsRenderer::pfx_color(const pglr::CmdPfxColor &command)
{
    targets_.end_rendering();auto source=targets_.find(command.src);if(!source)return;
    auto &target=targets_.get(command.dst,{(uint32_t)command.w,(uint32_t)command.h});
    const auto &image=source==&target?targets_.sample(*source):targets_.sample_direct(*source);
    uint8_t pixels[256*4];
    for(unsigned i=0;i<256;i++){memcpy(pixels+4*i,command.curve+3*i,3);pixels[4*i+3]=255;}
    auto curve=context_.create_image({256,1},VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
    try{
        draw_.upload_rgba(context_.commands(),curve,pixels);pglr::CbPfx constants{};
        for(unsigned k=0;k<3;k++){
            constants.colR[k]=(command.colR>>(8*k))&255;constants.colG[k]=(command.colG>>(8*k))&255;constants.colB[k]=(command.colB>>(8*k))&255;
        }
        constants.srcScale[0]=(float)image.extent.width/target.image.extent.width;
        constants.srcScale[1]=(float)image.extent.height/target.image.extent.height;
        effect(target,Effect::Color,&constants,sizeof(constants),image,&curve,pgl::gs::WRITE_RGB);
    }catch(...){targets_.defer(curve);throw;}
    targets_.defer(curve);
}
void GsRenderer::pfx_split(const pglr::CmdPfxSplit &command)
{
    targets_.end_rendering();auto source=targets_.find(command.src);if(!source)return;
    // Store each captured channel in the alpha byte that T8H/T4H reads.
    // A channel can reuse the source GS address at a different size. Keep
    // its sampled handles when get() retires the old image for this frame.
    const Image image=targets_.sample(*source);
    uint32_t colors[256];for(unsigned i=0;i<256;i++)colors[i]=i<<24;
    auto pal=context_.create_image({256,1},VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
    try{
        draw_.upload_rgba(context_.commands(),pal,(const uint8_t *)colors);
        uint32_t bases[]={command.r,command.g,command.b};
        for(int c=0;c<3;c++){
            auto &target=targets_.get(bases[c],{(uint32_t)command.w,(uint32_t)command.h});
            // These are the spare high bytes of the live CT24/Z24 buffers.
            // The split addresses them as CT32, and leaves their RGB intact.
            target.gsPsm=gstex::PSMCT32;
            pglr::CbPlane constants{c,0,255,0};
            effect(target,Effect::Plane,&constants,sizeof(constants),image,&pal,pgl::gs::WRITE_A);
            targets_.end_rendering();
        }
    }catch(...){targets_.defer(pal);throw;}
    targets_.defer(pal);
}
void GsRenderer::half_blend(const pglr::CmdHalfBlend &command)
{
    targets_.end_rendering();
    if(command.begin){
        targets_.defer(halfSnapshot_);auto &target=targets_.get(command.base,{(uint32_t)command.w,(uint32_t)command.h});
        halfSnapshot_=targets_.snapshot(target);halfBase_=command.base;return;
    }
    if(!halfSnapshot_.image)return;
    auto target=targets_.find(halfBase_);
    if(target && target->image.extent.width==halfSnapshot_.extent.width && target->image.extent.height==halfSnapshot_.extent.height){
        pglr::CbPresent constants{0,0,1,1};effect(*target,Effect::Present,&constants,sizeof(constants),halfSnapshot_,nullptr,pgl::gs::WRITE_RGB,true);
    }
    targets_.defer(halfSnapshot_);
}
#ifdef GT3PC_FSR4
void GsRenderer::fsr_resolve(const pglr::CmdFsrResolve &command)
{
    targets_.end_rendering();
    auto color=targets_.find(command.color);
    auto depth=targets_.find(command.depth,true);
    if(!color){
        if(fsr_)fsr_->disable("missing race color buffer");
        return;
    }
    auto size=targets_.extent_for(color->gsExtent);
    const Image *result=nullptr;
    if(depth && fsr_)
        result=fsr_->dispatch(targets_.read(*color),targets_.read(*depth),size,command.camera,displayFrame_);
    else if(fsr_)
        fsr_->disable("missing race depth buffer");
    // The game still uses the GS alpha plane and depth for the following effects.
    auto &full=targets_.promote(*color);
    if(depth)targets_.promote(*depth);
    if(result){
        const float present[8]={0,0,1,1,0,0,1,1};
        effect(full,Effect::Present,present,sizeof(present),*result,nullptr,7);
    }
    written(full);
}
#endif
void GsRenderer::post_aa(const pglr::CmdPostAa &command)
{
    if(!fxaa_)return;
    targets_.end_rendering();auto target=targets_.find(command.base);if(!target)return;
    const auto &image=targets_.sample(*target);float constants[]={1.0f/image.extent.width,1.0f/image.extent.height,0,0};
    effect(*target,Effect::Fxaa,constants,sizeof(constants),image);
}
void GsRenderer::flare_query(const PglrFlareQuery &command)
{
    targets_.end_rendering();
    if(command.q<0 || command.resultH<=0 || (command.q>>6)>=command.resultH || command.nRects<0 || command.nRects>5)
        throw std::runtime_error("Invalid flare occlusion query");
    auto &target=targets_.get_native(command.resultBlock,{64,(uint32_t)command.resultH});
    const Image *depth=&white_;float scaleX=1,scaleY=1;
    if(command.ztest>=2){
        auto &z=targets_.get(command.zBlock,{(uint32_t)command.frameW,(uint32_t)command.frameH},true);depth=&targets_.sample_direct(z);
        scaleX=(float)z.image.extent.width/z.gsExtent.width;scaleY=(float)z.image.extent.height/z.gsExtent.height;
    }
    pglr::CbFlare constants{};constants.box[0]=command.box[0];constants.box[1]=command.box[1];
    constants.box[2]=std::clamp(command.box[2]+1,0,64);constants.box[3]=std::clamp(command.box[3]+1,0,64);
    memcpy(constants.rect,command.rect,sizeof(constants.rect));constants.nRects=command.nRects;
    constants.ztest=command.ztest;constants.cs=command.cs;constants.halfY=command.halfY;
    constants.scale[0]=scaleX;constants.scale[1]=scaleY;constants.screen[0]=command.frameW;constants.screen[1]=command.frameH;
    unsigned bits=(command.zpsm&15)==0?32:(command.zpsm&15)==1?24:16;constants.z=std::ldexp((float)command.z,-(int)bits);
    std::vector<Step> xs,ys;int w=command.box[2];
    if(w>=2){
        int a=std::min(w,64),b=w<18?a:std::min(command.box[3],64);
        while((a>=2 || b>=2) && xs.size()<16){int na=half(a),nb=half(b);xs.push_back({a,na});ys.push_back({b,nb});a=na;b=nb;}
    }
    weights(constants.box[2],xs,constants.wx);weights(constants.box[3],ys,constants.wy);
    targets_.bind(target);int x=command.q&63,y=command.q>>6;
    VkViewport vp{(float)x,(float)y+1,1,-1,0,1};VkRect2D scissor{{x,y},{1,1}};
    vkCmdSetViewport(context_.commands(),0,1,&vp);vkCmdSetScissor(context_.commands(),0,1,&scissor);
    PipelineState pipeline;pipeline.colorFormat=target.image.format;pipeline.snapshotAttached=targets_.snapshot_attached();
    draw_.draw_effect(context_.commands(),Effect::Flare,pipeline,&constants,sizeof(constants),*depth);
    written(target,15,&scissor);
}
}
