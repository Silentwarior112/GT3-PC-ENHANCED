#include "engine/pgl/vulkan/gs.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace gt3vk {
namespace {
namespace gs=pgl::gs;
namespace pr=pgl::prim;
const uint8_t contextAddress[gs::REG_COUNT]={0x4c,0x18,0x4a,0x4e,0x40,0x42,0x47,0x08,0x16,0x14,0x06,0x34,0x36};
const uint8_t generalAddress[gs::GEN_COUNT]={0x46,0x44,0x45,0x3d,0x49,0x1a,0x22,0x3b,0x1c,0x3f};
void viewport(VkCommandBuffer commands,VkExtent2D size,VkRect2D scissor)
{
    // Shared shaders use a top-left origin and D3D-style NDC Y. Vulkan's
    // negative viewport height preserves the same raster coordinates.
    VkViewport vp{0,(float)size.height,(float)size.width,-(float)size.height,0,1};
    vkCmdSetViewport(commands,0,1,&vp);vkCmdSetScissor(commands,0,1,&scissor);
}
}
GsRenderer::~GsRenderer(){shutdown();}
void GsRenderer::init(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment)
{
    draw_.init(vertex,fragment);
    white_=context_.create_image({1,1},VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
}
void GsRenderer::begin_frame()
{
    ++displayFrame_;
    targets_.begin_frame();draw_.begin_frame();lineWidth_=1;designX_=designY_=1;
    ++textureFrame_;trim_textures();
    for (auto it = fileModels_.begin(); it != fileModels_.end(); ) {
        if (it->first.expired())
            it = fileModels_.erase(it);
        else
            ++it;
    }
    targets_.defer(halfSnapshot_);
    if(white_.layout==VK_IMAGE_LAYOUT_UNDEFINED){
        const uint8_t white[]={255,255,255,128};draw_.upload_rgba(context_.commands(),white_,white);
    }
}
void GsRenderer::trim_textures()
{
    constexpr uint64_t budget=128ull*1024*1024;
    if(textureBytes_<=budget && textures_.size()<=2048)return;
    // Animated textures can fill the entry limit between two replay cuts.
    // Give new entries two frames to find reuse, and retain the materials
    // seen across multiple ticks. Within each group evict the oldest first.
    struct Candidate {bool keep;uint64_t lastUse;decltype(textures_)::iterator entry;};
    std::vector<Candidate> candidates;
    candidates.reserve(textures_.size());
    for(auto entry=textures_.begin();entry!=textures_.end();++entry){
        const auto &t=entry->second;
        bool keep=textureFrame_-t.lastUse<=2 || t.lastUse-t.firstUse>=8;
        candidates.push_back({keep,t.lastUse,entry});
    }
    std::sort(candidates.begin(),candidates.end(),[](const Candidate &a,const Candidate &b){
        return std::tie(a.keep,a.lastUse)<std::tie(b.keep,b.lastUse);
    });
    for(const auto &candidate:candidates){
        if(textureBytes_<=budget && textures_.size()<=2048)break;
        auto entry=candidate.entry;
        auto &image=entry->second.image;textureBytes_-=uint64_t(image.extent.width)*image.extent.height*4;
        targets_.defer(image);textures_.erase(entry);
    }
}
void GsRenderer::write_register(uint32_t address,uint64_t value)
{
    for(unsigned i=0;i<gs::REG_COUNT;i++)for(unsigned context=0;context<2;context++){
        if(address!=contextAddress[i]+context)continue;
        auto &r=regs_[context];
        if(i==gs::REG_TEX2){
            const uint64_t mask=(0x3full<<20)|(~0ull<<37);
            r.reg[gs::REG_TEX0]=(r.reg[gs::REG_TEX0]&~mask)|(value&mask);
        }
        r.reg[i]=value;
        if((i==gs::REG_TEX0 || i==gs::REG_TEX2) && (value>>61)){
            auto t=gstex::Tex0::decode(r.reg[gs::REG_TEX0]);
            if(gstex::psm_indexed(t.psm)){
                auto tc=gstex::TexClut::decode(r.gen[gs::GEN_TEXCLUT]);
                constexpr uint64_t paletteMask=((1ull<<19)-1)<<37; // CBP, CPSM, CSM
                auto &space=sourceSpace_ && ((r.reg[gs::REG_TEX0]^sourceTex0_)&paletteMask)==0?*sourceSpace_:memory_;
                clut_.load(space,t,&tc);
            }
        }
        return;
    }
    for(unsigned i=0;i<gs::GEN_COUNT;i++)if(address==generalAddress[i]){
        regs_[0].gen[i]=regs_[1].gen[i]=value;return;
    }
    if(address==0x3f)return; // TEXFLUSH: every draw resolves a fresh target copy.
    raw_register(address,value);
}
void GsRenderer::upload(const pglr::CmdUpload &command)
{
    if(command.w<=0 || command.h<=0)return;
    if(command.dx<0 || command.dy<0 || !command.data || !gstex::psm_valid(command.dpsm))
        throw std::runtime_error("Invalid GS texture upload");
    sourceSpace_.reset();
    gstex::Transfer transfer;
    transfer.dbp=command.dbp;transfer.dbw=command.dbw;transfer.dpsm=command.dpsm;
    transfer.dsax=command.dx;transfer.dsay=command.dy;transfer.w=command.w;transfer.h=command.h;
    memory_.upload(transfer,command.data,gstex::image_bytes(command.dpsm,command.w,command.h));
    uploaded(transfer);
}
const Image &GsRenderer::texture(const gs::Regs &regs,pglr::CbPs &ps,SamplerState &sampler,float &width,float &height,bool alphaOnly,const RenderTarget *color,const RenderTarget *depth)
{
    auto t=gstex::Tex0::decode(regs.reg[gs::REG_TEX0]);
    auto clamp=gstex::Clamp::decode(regs.reg[gs::REG_CLAMP]);
    auto filter=gstex::Tex1::decode(regs.reg[gs::REG_TEX1]);
    width=(float)t.width();height=(float)t.height();
    sampler={filter.mmag!=0 || filter.mmin==1,clamp.wms==0,clamp.wmt==0};
    if(clamp.wms==3)sampler.regionU=(1u<<20)|clamp.minu|(clamp.maxu<<10);
    if(clamp.wmt==3)sampler.regionV=(1u<<20)|clamp.minv|(clamp.maxv<<10);
    ps.flags|=pglr::PSF_TME|(t.tfx<<pglr::PSF_TFX_SHIFT)|(t.tcc?pglr::PSF_TCC:0);
    if(t.tbw==0 && t.psm==gstex::PSMCT32 && hostLookup_){
        if(auto host=hostLookup_(t.tbp0);host && host->tex0==(regs.reg[gs::REG_TEX0]&((1ull<<37)-1))){
            std::lock_guard<std::mutex> lock(*host->lock);auto &source=*host->image;auto &cached=hosts_[t.tbp0];
            if(source.w<=0 || source.h<=0 || source.gsW<=0 || source.gsH<=0 || !source.pixels){skipTexture_=true;return white_;}
            bool resize=cached.image.extent.width!=(unsigned)source.w || cached.image.extent.height!=(unsigned)source.h;
            if(resize || cached.generation!=source.generation || source.dirtyY1>source.dirtyY0){
                targets_.end_rendering();
                if(resize){
                    auto replacement=context_.create_image({(uint32_t)source.w,(uint32_t)source.h},VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
                    targets_.defer(cached.image);cached.image=replacement;
                }
                draw_.upload_rgba(context_.commands(),cached.image,(const uint8_t *)source.pixels);
                cached.generation=source.generation;source.dirtyY0=source.dirtyY1=0;
            }
            ps.texInvW=1.0f/source.gsW;ps.texInvH=1.0f/source.gsH;sampler={true,false,false};return cached.image;
        }
    }
    auto target=texture_owner(t.tbp0,t.psm,alphaOnly);
    if(!target && gstex::psm_depth(t.psm) && !memory_.written(t.tbp0))target=&targets_.get(t.tbp0,{t.width(),t.height()},true);
    if(sourceSpace_ && (regs.reg[gs::REG_TEX0]&~(7ull<<61))==sourceTex0_)target=nullptr;
    if(target){
        if(gstex::psm_depth(t.psm) && target->base==t.tbp0 && (target->image.aspect&VK_IMAGE_ASPECT_DEPTH_BIT))
            target=&targets_.depth_texture_view(*target,t.tbw,{t.width(),t.height()});
        targetTexture_=true;
        const auto &copy=(target==color || target==depth)?targets_.sample(*target):targets_.sample_direct(*target);
        ps.texInvW=1.0f/target->gsExtent.width;ps.texInvH=1.0f/target->gsExtent.height;
        // A framebuffer usually covers only part of TEX0's power-of-two
        // address space. Its physical edge must not wrap to the other side.
        sampler.repeatU&=target->gsExtent.width>=t.width();sampler.repeatV&=target->gsExtent.height>=t.height();
        if(gstex::psm_indexed(t.psm)){
            if(t.psm!=gstex::PSMT8H && t.psm!=gstex::PSMT4HL && t.psm!=gstex::PSMT4HH)
                throw std::runtime_error("Indexed framebuffer layout is not connected yet");
            TextureKey key{(regs.reg[gs::REG_TEX0]&~(7ull<<61))|(1ull<<63),regs.reg[gs::REG_CLAMP],
                regs.gen[gs::GEN_TEXA],paletteHashes_.get(t),target->generation};
            auto found=textures_.find(key);
            ++textureRequests_;if(found==textures_.end())++textureMisses_;else ++textureHits_;
            if(found==textures_.end()){
                auto pal=palette(t,gstex::Texa::decode(regs.gen[gs::GEN_TEXA]));RenderTarget decoded;
                try{
                    decoded.image=context_.create_image(target->image.extent,VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
                    pglr::CbPlane constants{3,t.psm==gstex::PSMT4HH?4:0,t.psm==gstex::PSMT8H?255:15,0};
                    effect(decoded,Effect::Plane,&constants,sizeof(constants),copy,&pal);targets_.end_rendering();
                    image_barrier(context_.commands(),decoded.image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                    Texture entry;entry.image=std::exchange(decoded.image,{});entry.rect={0,0,entry.image.extent.width,entry.image.extent.height};
                    entry.firstUse=textureFrame_;found=textures_.emplace(key,entry).first;
                    textureBytes_+=uint64_t(entry.image.extent.width)*entry.image.extent.height*4;
                }catch(...){targets_.end_rendering();targets_.defer(decoded.image);targets_.defer(pal);throw;}
                targets_.defer(pal);
            }
            found->second.lastUse=textureFrame_;return found->second.image;
        }
        if(t.psm==gstex::PSMCT24)ps.flags|=1u<<pglr::PSF_AMODE_SHIFT;
        else if(t.psm==gstex::PSMCT16 || t.psm==gstex::PSMCT16S)ps.flags|=2u<<pglr::PSF_AMODE_SHIFT;
        return copy;
    }
    if(!gstex::psm_valid(t.psm))throw std::runtime_error("Invalid GS texture format");
    bool scoped = sourceSpace_ && (regs.reg[gs::REG_TEX0]&~(7ull<<61))==sourceTex0_;
    auto &space = scoped ? *sourceSpace_ : memory_;
    auto &hashes = scoped ? sourceHashes_ : memoryHashes_;
    auto key = texture_key(t, clamp, gstex::Texa::decode(regs.gen[gs::GEN_TEXA]),
                           paletteHashes_.get(t), hashes.get(space,t,clamp));
    auto found=textures_.find(key);
    ++textureRequests_;if(found==textures_.end())++textureMisses_;else ++textureHits_;
    if(found==textures_.end()){
        targets_.end_rendering();
        Texture decoded;decoded.rect=texture_region(t,clamp);
        const auto &r=decoded.rect;
        if(!r.w || !r.h || r.w>1024 || r.h>1024)throw std::runtime_error("Invalid GS texture dimensions");
        std::vector<uint32_t> pixels((size_t)r.w*r.h);
        gstex::decode_tex0(space,t,&clut_,gstex::Texa::decode(regs.gen[gs::GEN_TEXA]),r.x,r.y,r.w,r.h,pixels.data(),r.w);
        decoded.image=context_.create_image({r.w,r.h},VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
        try{draw_.upload_rgba(context_.commands(),decoded.image,(const uint8_t *)pixels.data());}
        catch(...){targets_.defer(decoded.image);throw;}
        decoded.firstUse=textureFrame_;found=textures_.emplace(key,decoded).first;
        textureBytes_+=uint64_t(r.w)*r.h*4;
    }
    found->second.lastUse=textureFrame_;
    const auto &r=found->second.rect;ps.texX0=(float)r.x;ps.texY0=(float)r.y;ps.texInvW=1.0f/r.w;ps.texInvH=1.0f/r.h;
    return found->second.image;
}
std::optional<GsRenderer::Draw> GsRenderer::prepare(uint32_t prim,uint32_t flags)
{
    const auto &regs=regs_[(prim>>9)&1];
    auto state=gs::translate(regs,(regs.gen[gs::GEN_PRMODECONT]&1)?prim:((prim&7)|(prmode_&0x7f8)));
    if(!state.passCount)return std::nullopt;
    auto frame=gs::decodeFrame(regs.reg[gs::REG_FRAME]);
    bool depthFrame=gstex::psm_depth(frame.psm);
    uint32_t base=(uint32_t)frame.fbp*32;auto hint=sizes_.find(base);
    VkExtent2D size{(uint32_t)(hint==sizes_.end()?std::max(1,(int)frame.fbw*64):hint->second.w),
        (uint32_t)(hint==sizes_.end()?state.scissor.y1+1:hint->second.h)};
    float detailX=hint==sizes_.end()?1:hint->second.detailX,detailY=hint==sizes_.end()?1:hint->second.detailY;
    auto &target=targets_.get(base,size,depthFrame,detailX,detailY);
    target.gsPsm=frame.psm;target.gsFbw=frame.fbw;
    float scaleX=(float)target.image.extent.width/size.width,scaleY=(float)target.image.extent.height/size.height;
    VkRect2D scissor;
    scissor.offset={(int32_t)std::min<unsigned>(state.scissor.x0,size.width),(int32_t)std::min<unsigned>(state.scissor.y0,size.height)};
    scissor.extent={std::min<unsigned>(state.scissor.x1+1,size.width)-(unsigned)scissor.offset.x,
        std::min<unsigned>(state.scissor.y1+1,size.height)-(unsigned)scissor.offset.y};
    if(state.scissor.x1<state.scissor.x0 || state.scissor.y1<state.scissor.y0 || !scissor.extent.width || !scissor.extent.height)return std::nullopt;
    auto right=(uint32_t)std::ceil((scissor.offset.x+scissor.extent.width)*scaleX-0.01f);
    auto bottom=(uint32_t)std::ceil((scissor.offset.y+scissor.extent.height)*scaleY-0.01f);
    scissor.offset={(int32_t)std::ceil(scissor.offset.x*scaleX-0.01f),(int32_t)std::ceil(scissor.offset.y*scaleY-0.01f)};
    scissor.extent={right-(unsigned)scissor.offset.x,bottom-(unsigned)scissor.offset.y};
    RenderTarget *depth=nullptr;
    if(!depthFrame && (state.depthTest || state.depthWrite)){
        auto z=gs::decodeZbuf(regs.reg[gs::REG_ZBUF]);depth=&targets_.get((uint32_t)z.zbp*32,size,true,detailX,detailY);
        depth->gsPsm=0x30|z.psm;depth->gsFbw=frame.fbw;
    }
    pglr::CbPs ps{};ps.rowScale=scaleY;ps.aref=state.aref;ps.fix=state.blend.fix;
    auto texa=gs::decodeTexa(regs.gen[gs::GEN_TEXA]);ps.ta0=texa.ta0;ps.ta1=texa.ta1;
    if(depthFrame)ps.pad1=(frame.psm&15)==0?32:(frame.psm&15)==1?24:16;
    ps.fogR=state.fogColor.r;ps.fogG=state.fogColor.g;ps.fogB=state.fogColor.b;
    if(state.fog)ps.flags|=pglr::PSF_FGE;if(state.fba)ps.flags|=pglr::PSF_FBA;
    if(prim&pr::PRIM_FULL_COLOR)ps.flags|=pglr::PSF_FULL_COLOR;
    if(state.scanmask>=2)ps.flags|=(uint32_t)state.scanmask<<pglr::PSF_SCAN_SHIFT;
    if(state.blend.enable){ps.flags|=(uint32_t)state.blend.premul<<pglr::PSF_PREMUL_SHIFT;
        if(state.blend.c==gs::CSource::Fix)ps.flags|=pglr::PSF_CFIX;}
    // Both Ad forms can use the shared shader's exact integer equation.
    // This also avoids clamping Ad/128 to one in fixed-function blending.
    bool ad=!depthFrame && (state.frameWriteMask&7) && state.blend.ad!=gs::AdMode::None;
    if(ad){ps.flags|=pglr::PSF_BLEND_AD;ps.adSel=(float)(state.blend.selectors&0xcf);}
    if(!depthFrame && state.date)ps.flags|=pglr::PSF_DATE|(state.datm?pglr::PSF_DATM:0);
    float tw=1,th=1;SamplerState sampler;
    skipTexture_=targetTexture_=false;
    const Image *image=&white_;
    if(flags&PGLR_AFTERIMAGE){
        if(!afterimage_.image)return std::nullopt;
        image=&afterimage_;
        tw=(float)afterimageExtent_.width;th=(float)afterimageExtent_.height;
        ps.texInvW=1.0f/tw;ps.texInvH=1.0f/th;
        ps.flags|=pglr::PSF_TME|(1u<<pglr::PSF_TFX_SHIFT); // DECAL, RGB only
        sampler={false,false,false};
        targetTexture_=true;
    }else if(state.prim.tme){
        image=&texture(regs,ps,sampler,tw,th,state.frameWriteMask==gs::WRITE_A,&target,depth);
        if(skipTexture_)return std::nullopt;
    }
    return Draw{state,&target,depth,image,nullptr,ps,sampler,size,scissor,tw,th,scaleX,scaleY,depthFrame};
}
void GsRenderer::bound_vertices(Draw &draw,const std::vector<pglr::GsVtx> &vertices)
{
    if(vertices.empty()){draw.scissor.extent={};return;}
    float x0=vertices[0].x,x1=x0,y0=vertices[0].y,y1=y0;
    for(const auto &v:vertices){
        x0=std::min(x0,v.x);x1=std::max(x1,v.x);y0=std::min(y0,v.y);y1=std::max(y1,v.y);
    }
    // Include a physical pixel of slack for rasterizer subpixel rounding.
    auto &r=draw.scissor;
    int right=std::min(r.offset.x+(int)r.extent.width,(int)std::ceil(x1*draw.scaleX)+1);
    int bottom=std::min(r.offset.y+(int)r.extent.height,(int)std::ceil(y1*draw.scaleY)+1);
    r.offset.x=std::max(r.offset.x,(int)std::floor(x0*draw.scaleX)-1);
    r.offset.y=std::max(r.offset.y,(int)std::floor(y0*draw.scaleY)-1);
    r.extent={(unsigned)std::max(0,right-r.offset.x),(unsigned)std::max(0,bottom-r.offset.y)};
}
void GsRenderer::passes(Draw &draw,const std::function<void(PipelineState,const pglr::CbPs &)> &submit,
                        const VkRect2D *feedbackArea)
{
    const auto &state=draw.state;
    if(!draw.scissor.extent.width || !draw.scissor.extent.height)return;
    const bool ad=(draw.ps.flags&pglr::PSF_BLEND_AD)!=0;
    if(!draw.depthFrame && (ad || state.date)){
        // DATE and Ad equations with no Cd term read only the stored alpha.
        auto s=state.blend.selectors;
        bool readsRgb=ad && ((s&3)==1 || ((s>>2)&3)==1 || ((s>>6)&3)==1);
        draw.destination=&targets_.sample(*draw.color,!readsRgb,feedbackArea?feedbackArea:&draw.scissor);
    }
    if(draw.depthFrame)targets_.bind_depth(*draw.color);else targets_.bind(*draw.color,draw.depth);
    viewport(context_.commands(),draw.color->image.extent,draw.scissor);
    uint8_t writtenChannels=0;bool wroteDepth=false;
    for(unsigned p=0;p<state.passCount;p++){
        const auto &pass=state.pass[p];auto constants=draw.ps;
        if(pass.gate!=gs::AlphaGate::None)constants.flags|=(uint32_t)pass.gate<<pglr::PSF_GATE_SHIFT|(uint32_t)state.alphaFunc<<pglr::PSF_ATST_SHIFT;
        PipelineState pipeline;pipeline.colorFormat=draw.color->image.format;pipeline.depthFormat=draw.depth?draw.depth->image.format:VK_FORMAT_UNDEFINED;
        pipeline.blend=state.blend;if(state.blend.ad!=gs::AdMode::None)pipeline.blend.enable=false;
        pipeline.writeMask=pass.writeMask&state.frameWriteMask;pipeline.depthTest=state.depthTest;
        pipeline.depthWrite=pass.depthWrite;pipeline.depthFunc=state.depthFunc;
        if(draw.depthFrame){
            if(!(pass.writeMask&state.frameWriteMask))continue;
            pipeline.colorFormat=VK_FORMAT_UNDEFINED;pipeline.depthFormat=draw.color->image.format;
            pipeline.depthFrame=true;pipeline.depthColor=!state.prim.tme;pipeline.depthTest=false;pipeline.depthWrite=true;
        }
        submit(pipeline,constants);
        writtenChannels|=pipeline.writeMask;wroteDepth|=pipeline.depthWrite;
    }
    if(writtenChannels || (draw.depthFrame && wroteDepth))written(*draw.color,writtenChannels,&draw.scissor);
    if(draw.depth && wroteDepth)written(*draw.depth,15,&draw.scissor);
}
void GsRenderer::primitives(const pglr::CmdPrim &command)
{
    if(command.n<=0)return;
    raw_register(0,command.prim);
    if((command.prim&7)<3){
        raw_register(0,command.prim);auto previous=primitiveFlags_;primitiveFlags_=command.flags;
        auto vertices=(const pr::GsVertex *)(&command+1);
        for(int i=0;i<command.n;i++){
            const auto &v=vertices[i];rgba_=v.rgba;u_=v.u;v_=v.v;q_=1;s_=t_=0;
            raw_vertex(v.x,v.y,v.z,v.f,v.kick);
        }
        primitiveFlags_=previous;return;
    }
    auto draw=prepare(command.prim,command.flags);if(!draw)return;
    const auto &state=draw->state;const auto &regs=regs_[(command.prim>>9)&1];
    auto input=reinterpret_cast<const pr::GsVertex *>(&command+1);
    std::vector<pglr::GsVtx> converted;converted.reserve(command.n);
    for(int i=0;i<command.n;i++){
        const auto &v=input[i];pglr::GsVtx out;
        out.x=pr::windowX(v.x,state.offset.ofx)+0.5f/draw->scaleX;
        // Coordinates have already been converted to GS field rows by
        // pgl. The target's native/GS ratio expands the field exactly once.
        out.y=pr::windowY(v.y,state.offset.ofy)+0.5f/draw->scaleY;
        out.z=pr::depthOf(v.z,state.zpsm);out.q=1;out.u=pr::texelU(v.u);out.v=pr::texelU(v.v);
        out.rgba=v.rgba;out.fog=v.f;
        auto clamp=gs::decodeClamp(regs.reg[gs::REG_CLAMP]);
        if(clamp.wms==2){out.tu0=clamp.minu+0.5f;out.tu1=clamp.maxu+0.5f;}
        if(clamp.wmt==2){out.tv0=clamp.minv+0.5f;out.tv1=clamp.maxv+0.5f;}
        converted.push_back(out);
    }
    std::vector<pglr::GsVtx> vertices;
    auto triangle=[&](size_t a,size_t b,size_t c){
        if(!input[c].kick)return;
        for(auto index:{a,b,c}){auto v=converted[index];if(!state.prim.iip)v.rgba=converted[c].rgba;vertices.push_back(v);}
    };
    switch(state.prim.type){
    case gs::PrimType::Sprite:
        for(int i=0;i+1<command.n;i+=2){
            if(!input[i+1].kick)continue;
            auto a=converted[i],b=converted[i+1];if(state.prim.tme)sprite_bias(a,b);auto c=b,d=b;
            a.rgba=b.rgba;a.fog=b.fog;a.z=b.z;c.y=a.y;c.v=a.v;d.x=a.x;d.u=a.u;
            vertices.insert(vertices.end(),{a,c,d,d,c,b});
        }break;
    case gs::PrimType::Triangle:for(int i=0;i+2<command.n;i+=3)triangle(i,i+1,i+2);break;
    case gs::PrimType::TriStrip:for(int i=2;i<command.n;i++)triangle(i-2,i-1,i);break;
    case gs::PrimType::TriFan:for(int i=2;i<command.n;i++)triangle(0,i-1,i);break;
    default:throw std::runtime_error("Vulkan point and line assembly is not connected yet");
    }
    pglr::CbGs vs{(float)draw->size.width,(float)draw->size.height,0,0};
    bound_vertices(*draw,vertices);
    passes(*draw,[&](PipelineState pipeline,const pglr::CbPs &ps){
        draw_.draw_gs(context_.commands(),pipeline,vertices.data(),vertices.size(),vs,ps,*draw->image,draw->destination,draw->sampler);
    });
}
void GsRenderer::sprite_bias(pglr::GsVtx &a,pglr::GsVtx &b)
{
    if(targetTexture_)return;
    if(b.x!=a.x){float bias=(b.u-a.u)/(b.x-a.x)*0.5f*(1-designX_);a.u+=bias;b.u+=bias;}
    if(b.y!=a.y){float bias=(b.v-a.v)/(b.y-a.y)*0.5f*(1-designY_);a.v+=bias;b.v+=bias;}
}
void GsRenderer::execute(const pglr::CmdList &commands,const SubLookup &subList)
{
    if(subDepth_>=32)throw std::runtime_error("Vulkan subpacket nesting exceeded 32 levels");
    ++subDepth_;
    try{
    for(size_t i=0;i<commands.size();i++){
        auto payload=commands.payload(i);
        switch(commands.type(i)){
        case pglr::CMD_REGS:{
            auto &c=*(const pglr::CmdRegs *)payload;
            for(unsigned context=0;context<2;context++)for(unsigned r=0;r<gs::REG_COUNT;r++)
                if(c.mask&(1ull<<(r+16*context)))write_register(contextAddress[r]+context,c.reg[r]);
            for(unsigned r=0;r<gs::GEN_COUNT;r++)if(c.mask&(1ull<<(32+r)))write_register(generalAddress[r],c.gen[r]);
            break;}
        case pglr::CMD_AD:{auto &c=*(const pglr::CmdAd *)payload;write_register(c.addr,c.value);break;}
        case pglr::CMD_TARGET:{
            auto &c=*(const pglr::CmdTarget *)payload;
            if(c.w<0)targets_.mark_freed(c.base);
            else if(c.w>0 && c.h>0){
                auto &hint=sizes_[c.base];
                if(hint.w!=c.w || hint.h!=c.h)hint={c.w,c.h};
                if(c.dx>0){hint.detailX=c.dx;hint.detailY=c.dy;}
            }
            break;}
        case pglr::CMD_PRIM:primitives(*(const pglr::CmdPrim *)payload);break;
        case pglr::CMD_GIF:gif(*(const pglr::CmdGif *)payload);break;
        case pglr::CMD_STRIP:strip(*(const pglr::CmdStrip *)payload);break;
        case pglr::CMD_TRI16:tri16(*(const pglr::CmdTri16 *)payload);break;
        case pglr::CMD_MODEL:model(*(const pglr::CmdModel *)payload, commands);break;
        case pglr::CMD_UPLOAD:upload(*(const pglr::CmdUpload *)payload);break;
        case pglr::CMD_READBACK:readback(*(const pglr::CmdReadback *)payload);break;
        case pglr::CMD_PFX_COLOR:pfx_color(*(const pglr::CmdPfxColor *)payload);break;
        case pglr::CMD_PFX_SPLIT:pfx_split(*(const pglr::CmdPfxSplit *)payload);break;
        case pglr::CMD_CAPTURE_AFTERIMAGE:{
            auto base=static_cast<const pglr::CmdCaptureAfterimage *>(payload)->base;
            targets_.defer(afterimage_);
            if(auto source=targets_.find(base)){
                afterimage_=targets_.snapshot(*source);
                afterimageExtent_=source->gsExtent;
            }
            break;
        }
        case pglr::CMD_HALF_BLEND:half_blend(*(const pglr::CmdHalfBlend *)payload);break;
        case pglr::CMD_FLARE_QUERY:flare_query(*(const PglrFlareQuery *)payload);break;
        case pglr::CMD_FSR_BEGIN:{
            float ratio=static_cast<const pglr::CmdFsrBegin *>(payload)->ratio;
            targets_.set_scale(outputScaleX_*ratio,outputScaleY_*ratio);break;
        }
        case pglr::CMD_FSR_RESOLVE:
            targets_.set_scale(outputScaleX_,outputScaleY_);
#ifdef GT3PC_FSR4
            fsr_resolve(*static_cast<const pglr::CmdFsrResolve *>(payload));
#endif
            break;
        case pglr::CMD_POST_AA:post_aa(*(const pglr::CmdPostAa *)payload);break;
        case pglr::CMD_SUBCALL:{
            auto &c=*(const pglr::CmdSubcall *)payload;
            auto list=subList?subList(c.key):nullptr;if(!list)throw std::runtime_error("Recorded Vulkan subpacket was not found");
            execute(*list,subList);break;}
        case pglr::CMD_TEX1_UPLOAD:{auto &c=*(const pglr::CmdTex1 *)payload;tex1(c.img,c.vramBase,&c+1,c.copyBytes,c.file);break;}
        case pglr::CMD_TEX_SOURCE:{auto &c=*(const pglr::CmdTexSource *)payload;tex1(c.img,c.vramBase,&c+1,c.copyBytes,c.file,true,c.tex0);break;}
        case pglr::CMD_GPU_SECTION:break; // Optional timing marker has no drawing effect.
        case pglr::CMD_LINE_WIDTH:lineWidth_=std::max(1.0f,((const pglr::CmdLineWidth *)payload)->px);break;
        case pglr::CMD_DESIGN:{auto &c=*(const pglr::CmdDesign *)payload;designX_=c.kx;designY_=c.ky;break;}
        default:throw std::runtime_error("Vulkan command not connected yet: "+std::to_string(commands.type(i)));
        }
    }
    targets_.end_rendering();
    }catch(...){--subDepth_;throw;}
    --subDepth_;
}
void GsRenderer::display(uint32_t base,VkRect2D rectangle,float aspect)
{
    auto target=targets_.find(base);
    if(!target){VkClearColorValue clear{};context_.begin_rendering(clear);context_.end_rendering();return;}
    const Image &image=targets_.sample_direct(*target);targets_.end_rendering();
    VkClearColorValue clear{};context_.begin_rendering(clear);
    auto size=context_.extent();viewport(context_.commands(),size,{{0,0},size});
    float width=(float)size.width,height=(float)size.height;
    if(aspect>0){if(width/height>aspect)width=height*aspect;else height=width/aspect;}
    pglr::GsVtx a{},b{},c{},d{};a.x=c.x=(size.width-width)/2;a.y=b.y=(size.height-height)/2;
    b.x=d.x=a.x+width;c.y=d.y=a.y+height;
    if(!rectangle.extent.width || !rectangle.extent.height)rectangle={{0,0},target->gsExtent};
    float sx=(float)image.extent.width/target->gsExtent.width,sy=(float)image.extent.height/target->gsExtent.height;
    rectangle.offset={(int32_t)std::lround(rectangle.offset.x*sx),(int32_t)std::lround(rectangle.offset.y*sy)};
    rectangle.extent={(uint32_t)std::lround(rectangle.extent.width*sx),(uint32_t)std::lround(rectangle.extent.height*sy)};
    a.u=c.u=(float)rectangle.offset.x;a.v=b.v=(float)rectangle.offset.y;
    b.u=d.u=a.u+rectangle.extent.width;c.v=d.v=a.v+rectangle.extent.height;
    pglr::GsVtx vertices[]={a,b,c,c,b,d};for(auto &v:vertices){v.q=1;v.rgba=0x80808080;v.fog=255;}
    pglr::CbGs vs{(float)size.width,(float)size.height,0,0};pglr::CbPs ps{};
    ps.texInvW=1.0f/image.extent.width;ps.texInvH=1.0f/image.extent.height;
    ps.flags=pglr::PSF_TME|(1u<<pglr::PSF_TFX_SHIFT)|pglr::PSF_TCC;ps.rowScale=1;
    PipelineState pipeline;pipeline.colorFormat=context_.color_format();
    draw_.draw_gs(context_.commands(),pipeline,vertices,6,vs,ps,image,nullptr,{true,false,false});context_.end_rendering();
}
GsRenderer::Capture GsRenderer::capture(uint32_t base,VkRect2D rectangle)
{
    auto target=targets_.find(base);if(!target)return {};
    auto &image=targets_.read(*target);
    if(!rectangle.extent.width || !rectangle.extent.height)rectangle={{0,0},target->gsExtent};
    float sx=(float)image.extent.width/target->gsExtent.width,sy=(float)image.extent.height/target->gsExtent.height;
    rectangle.offset={(int32_t)std::lround(rectangle.offset.x*sx),(int32_t)std::lround(rectangle.offset.y*sy)};
    rectangle.extent={(uint32_t)std::lround(rectangle.extent.width*sx),(uint32_t)std::lround(rectangle.extent.height*sy)};
    rectangle.offset.x=std::clamp(rectangle.offset.x,0,(int)image.extent.width);
    rectangle.offset.y=std::clamp(rectangle.offset.y,0,(int)image.extent.height);
    rectangle.extent.width=std::min(rectangle.extent.width,image.extent.width-(uint32_t)std::clamp(rectangle.offset.x,0,(int)image.extent.width));
    rectangle.extent.height=std::min(rectangle.extent.height,image.extent.height-(uint32_t)std::clamp(rectangle.offset.y,0,(int)image.extent.height));
    return {context_.read_image(image,rectangle),(int)rectangle.extent.width,(int)rectangle.extent.height};
}
void GsRenderer::overlay(const OverlayVertex *vertices,size_t count)
{
    targets_.end_rendering();context_.end_rendering();VkClearColorValue clear{};context_.begin_rendering(clear,true);
    viewport(context_.commands(),context_.extent(),{{0,0},context_.extent()});
    draw_.draw_overlay(context_.commands(),context_.color_format(),vertices,count,white_);context_.end_rendering();
}
void GsRenderer::shutdown()
{
    if(!context_.device())return;
    context_.wait_idle();
    for(auto &[key,texture]:textures_)context_.destroy_image(texture.image);textures_.clear();
    textureBytes_=0;
    for(auto &[id,host]:hosts_)context_.destroy_image(host.image);hosts_.clear();
    context_.destroy_image(white_);targets_.shutdown();draw_.shutdown();
    context_.destroy_image(halfSnapshot_);
    context_.destroy_image(afterimage_);
}
}
