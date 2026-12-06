#include "effects.h"
#include "engine/pgl/vulkan/gs.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace {
namespace ir=pglr;
namespace gs=pgl::gs;
std::vector<uint32_t> code(const char *name)
{
    std::ifstream file(std::string(GT3PC_VULKAN_SHADER_DIR)+"/"+name,std::ios::binary|std::ios::ate);
    if(!file)throw std::runtime_error(std::string("Cannot open shader: ")+name);
    auto bytes=file.tellg();if(bytes<=0 || bytes%4)throw std::runtime_error("Invalid SPIR-V size");
    std::vector<uint32_t> result((size_t)bytes/4);file.seekg(0);file.read((char *)result.data(),bytes);return result;
}
template<class T>T &add(ir::CmdList &list,ir::CmdType type)
{
    auto p=(T *)list.add(type,sizeof(T));*p={};return *p;
}
void reg(ir::CmdList &list,unsigned index,uint64_t value)
{
    auto &r=add<ir::CmdRegs>(list,ir::CMD_REGS);r.mask=1ull<<index;r.reg[index]=value;
}
void sprite(ir::CmdList &list,unsigned width,unsigned height,uint32_t color,uint32_t z=0,uint32_t attributes=0,uint32_t flags=0)
{
    auto c=(ir::CmdPrim *)list.add(ir::CMD_PRIM,sizeof(ir::CmdPrim)+2*sizeof(pgl::prim::GsVertex));
    *c={pgl::prim::PRIM_SPRITE|attributes,flags,2};auto v=(pgl::prim::GsVertex *)(c+1);
    v[0]={0,0,z,255,color,0,0,false};v[1]={(uint16_t)(width*16),(uint16_t)(height*16),z,255,color,1024,1024,true};
}
uint32_t pixel(gt3vk::GsRenderer &renderer,uint32_t base)
{
    uint32_t result=0;ir::CmdList commands;auto &c=add<ir::CmdReadback>(commands,ir::CMD_READBACK);
    c={base,1,0,16,16,1,1,&result,nullptr,0,0,0};renderer.execute(commands);return result;
}
}
std::vector<uint8_t> effects_test(gt3vk::Context &context,bool &correct)
{
    gt3vk::GsRenderer renderer(context);renderer.init(code("vs_gs.spv"),code("ps_main.spv"));
    renderer.init_effects(code("vs_full.spv"),{{gt3vk::Effect::Present,code("ps_present.spv")},
        {gt3vk::Effect::Color,code("ps_pfx_color.spv")},{gt3vk::Effect::Plane,code("ps_plane.spv")},
        {gt3vk::Effect::Flare,code("ps_flare.spv")},{gt3vk::Effect::Fxaa,code("ps_fxaa.spv")}});
    renderer.set_fxaa(true);correct=true;std::vector<uint8_t> capture;
    renderer.init_depth(code("ps_depth_copy.spv"),code("ps_depth_color.spv"));
    renderer.init_feedback(code("vs_full.spv"),code("ps_main_fb.spv"),code("ps_main_flat_fb.spv"),code("ps_snapshot.spv"));
    auto verify=[&](const char *name,uint32_t value,uint32_t expected){
        bool match=value==expected;correct&=match;fprintf(stderr,"Vulkan %s: %08x%s\n",name,value,match?"":" FAILED");
    };
    uint32_t palette[256];for(unsigned i=0;i<256;i++){
        // The GS's CSM1 CLUT swaps index bits 3 and 4 in its 16x16 image.
        unsigned position=(i&~24u)|((i&8)<<1)|((i&16)>>1);palette[position]=i|(i<<8)|(i<<16)|0x80000000;
    }
    for(unsigned frame=0;frame<3;frame++){
        if(frame==1)renderer.set_resolution(2.25f,1080.0f/448);
        SDL_PumpEvents();context.begin_frame();renderer.begin_frame();
        ir::CmdList setup;for(uint32_t base:{0u,0x2000u})add<ir::CmdTarget>(setup,ir::CMD_TARGET)={base,1,0,64,64,0,0};
        auto &r=add<ir::CmdRegs>(setup,ir::CMD_REGS);r.mask=((1ull<<gs::REG_COUNT)-1)|(((1ull<<gs::GEN_COUNT)-1)<<32);
        r.reg[gs::REG_FRAME]=1ull<<16;r.reg[gs::REG_SCISSOR]=(63ull<<16)|(63ull<<48);r.reg[gs::REG_ZBUF]=1ull<<32;
        r.gen[gs::GEN_PRMODECONT]=1;r.gen[gs::GEN_COLCLAMP]=1;r.gen[gs::GEN_TEXA]=128ull<<32;
        sprite(setup,64,64,0x80806040);
        add<ir::CmdHalfBlend>(setup,ir::CMD_HALF_BLEND)={1,0,1,0,64,64};
        sprite(setup,64,64,0x504020c0);add<ir::CmdHalfBlend>(setup,ir::CMD_HALF_BLEND)={0,0,1,0,64,64};
        renderer.execute(setup);verify("half-strength blend",pixel(renderer,0),0x50604080);

        ir::CmdList correction;auto &pfx=add<ir::CmdPfxColor>(correction,ir::CMD_PFX_COLOR);
        pfx.src=pfx.dst=0;pfx.fbw=1;pfx.w=pfx.h=64;pfx.colR=128;pfx.colG=128<<8;pfx.colB=128<<16;
        for(unsigned i=0;i<256;i++)for(unsigned c=0;c<3;c++)pfx.curve[3*i+c]=255-i;
        renderer.execute(correction);verify("color curve/alpha preservation",pixel(renderer,0),0x509fbf7f);

        ir::CmdList split;add<ir::CmdPfxSplit>(split,ir::CMD_PFX_SPLIT)={0,0x800,0x1000,0x1800,64,64};renderer.execute(split);
        verify("red byte plane",pixel(renderer,0x800),0x7f000000);
        verify("green byte plane",pixel(renderer,0x1000),0xbf000000);
        verify("blue byte plane",pixel(renderer,0x1800),0x9f000000);

        // The race stores two planes over its alternating CT24 frames. A cut
        // must keep both pictures visible, including the one being sampled.
        ir::CmdList aliased;
        reg(aliased,gs::REG_FRAME,(1ull<<16)|(0x2000/32)|(1ull<<24));
        sprite(aliased,64,64,0x80ccbbaa);
        add<ir::CmdPfxSplit>(aliased,ir::CMD_PFX_SPLIT)={0,0,0x2000,0x1800,64,64};
        renderer.execute(aliased);
        verify("red plane preserves previous frame RGB",pixel(renderer,0),0x7f9fbf7f);
        verify("green plane preserves current frame RGB",pixel(renderer,0x2000),0xbfccbbaa);

        ir::CmdList resized;
        add<ir::CmdPfxSplit>(resized,ir::CMD_PFX_SPLIT)={0,0,0x1000,0x1800,32,32};
        renderer.execute(resized);
        verify("resized source used as red plane",pixel(renderer,0),0x7f000000);
        verify("green after resizing the source",pixel(renderer,0x1000),0xbf000000);
        verify("blue after resizing the source",pixel(renderer,0x1800),0x9f000000);

        ir::CmdList plane;
        add<ir::CmdUpload>(plane,ir::CMD_UPLOAD)={0x3000,1,0,0,0,16,16,palette};
        reg(plane,gs::REG_FRAME,(1ull<<16)|(0x2000/32));reg(plane,gs::REG_CLAMP,5);
        gstex::Tex0 tex;tex.tbp0=0x800;tex.tbw=1;tex.psm=gstex::PSMT8H;tex.tw=tex.th=6;tex.tcc=1;tex.tfx=1;
        tex.cbp=0x3000;tex.cld=1;reg(plane,gs::REG_TEX0,tex.encode());
        sprite(plane,64,64,0x80808080,0,pgl::prim::PRIM_TME|pgl::prim::PRIM_FST);
        renderer.execute(plane);verify("GPU byte-plane palette lookup",pixel(renderer,0x2000),0x807f7f7f);

        ir::CmdList queries;
        reg(queries,gs::REG_FRAME,(1ull<<16)|(0x2000/32)|(0xffffffffull<<32));
        reg(queries,gs::REG_ZBUF,0x2800/32);reg(queries,gs::REG_TEST,(1ull<<16)|(1ull<<17));
        sprite(queries,32,64,0,0xc0000000);
        // S-8 stores its sun visibility with a red work texel and vertex RGB 63.
        // Cover half, full and zero visibility, plus saturation at full GS colour.
        const int boxX[]={30,40,10,40};
        for(unsigned q=0;q<4;q++){
            auto &c=add<PglrFlareQuery>(queries,ir::CMD_FLARE_QUERY);c.frameBlock=0x2000;c.fbw=1;c.frameW=c.frameH=64;
            c.zBlock=0x2800;c.zpsm=0x30;c.ztest=2;c.z=0x80000000;
            c.box[0]=boxX[q];c.box[1]=10;c.box[2]=c.box[3]=4;
            c.rect[0][2]=c.rect[0][3]=64;c.nRects=1;c.cs=q==3?128:63;c.resultBlock=0x2c00;c.resultH=1;c.q=q;
        }
        renderer.execute(queries);
        uint32_t visibility[4]{};ir::CmdList read;
        add<ir::CmdReadback>(read,ir::CMD_READBACK)={0x2c00,1,0,0,0,4,1,visibility,nullptr,0,0,0};renderer.execute(read);
        verify("half-visible flare",visibility[0],0x8000007d);
        verify("visible S-8 sun",visibility[1],0xff0000f9);
        verify("occluded flare",visibility[2],0);
        verify("saturated flare",visibility[3],0xff0000ff);

        // The rally renderer shares the scene Z address with small effect targets.
        // Leave the smaller attachment active before sampling the full scene.
        ir::CmdList scratch;
        add<ir::CmdTarget>(scratch,ir::CMD_TARGET)={0x3200,1,0,32,32,0,0};
        reg(scratch,gs::REG_FRAME,(1ull<<16)|(0x3200/32));
        reg(scratch,gs::REG_ZBUF,0x2800/32);reg(scratch,gs::REG_TEST,(1ull<<16)|(1ull<<17));
        sprite(scratch,32,32,0,0x20000000);
        renderer.execute(scratch);

        ir::CmdList depthCopy;
        add<ir::CmdTarget>(depthCopy,ir::CMD_TARGET)={0x3400,1,0x30,64,64,0,0};
        reg(depthCopy,gs::REG_FRAME,(1ull<<16)|(0x3400/32)|(0x30ull<<24));
        reg(depthCopy,gs::REG_ZBUF,1ull<<32);reg(depthCopy,gs::REG_TEST,0);
        gstex::Tex0 ztex;ztex.tbp0=0x2800;ztex.tbw=1;ztex.psm=0x30;ztex.tw=ztex.th=6;
        reg(depthCopy,gs::REG_TEX0,ztex.encode());sprite(depthCopy,64,64,0x80808080,0,pgl::prim::PRIM_TME|pgl::prim::PRIM_FST);
        uint32_t copiedDepth=0;
        add<ir::CmdReadback>(depthCopy,ir::CMD_READBACK)={0x3400,1,0x30,16,16,1,1,&copiedDepth,nullptr,0,0,0};
        renderer.execute(depthCopy);verify("depth framebuffer copy",copiedDepth,0xc0000000);
        ir::CmdList scratchCopy;
        ztex.tw=ztex.th=5;
        reg(scratchCopy,gs::REG_TEX0,ztex.encode());sprite(scratchCopy,32,32,0x80808080,0,pgl::prim::PRIM_TME|pgl::prim::PRIM_FST);
        add<ir::CmdReadback>(scratchCopy,ir::CMD_READBACK)={0x3400,1,0x30,16,16,1,1,&copiedDepth,nullptr,0,0,0};
        renderer.execute(scratchCopy);verify("shared-address small depth copy",copiedDepth,0x20000000);
        ir::CmdList depthClear;sprite(depthClear,64,64,0x40000000);
        add<ir::CmdReadback>(depthClear,ir::CMD_READBACK)={0x3400,1,0x30,16,16,1,1,&copiedDepth,nullptr,0,0,0};
        renderer.execute(depthClear);verify("depth framebuffer color clear",copiedDepth,0x40000000);

        // A CT32 transfer can replace an indexed texture inside an older
        // framebuffer, even when DBP differs from that framebuffer's base.
        ir::CmdList reuse;
        add<ir::CmdTarget>(reuse,ir::CMD_TARGET)={0x3800,1,0,64,64,0,0};
        reg(reuse,gs::REG_FRAME,(1ull<<16)|(0x3800/32));reg(reuse,gs::REG_TEST,0);
        sprite(reuse,64,64,0x80ff00ff);
        uint32_t indices[16*8];for(auto &value:indices)value=0x01010101;
        add<ir::CmdUpload>(reuse,ir::CMD_UPLOAD)={0x37ff,1,0,0,0,16,8,indices};
        reg(reuse,gs::REG_FRAME,(1ull<<16)|(0x2000/32));
        gstex::Tex0 reused;reused.tbp0=0x3800;reused.tbw=2;reused.psm=gstex::PSMT8;
        reused.tw=reused.th=4;reused.tcc=1;reused.tfx=1;reused.cbp=0x3000;reused.cld=1;
        reg(reuse,gs::REG_TEX0,reused.encode());
        auto &region=add<ir::CmdRegs>(reuse,ir::CMD_REGS);region.mask=1ull<<gs::REG_CLAMP;
        region.reg[gs::REG_CLAMP]=10ull|(15ull<<14)|(15ull<<34);
        sprite(reuse,64,64,0x80808080,0,pgl::prim::PRIM_TME|pgl::prim::PRIM_FST);
        renderer.execute(reuse);verify("uploaded indexed texture replaces an overlapping framebuffer",pixel(renderer,0x2000),0x80010101);

        ir::CmdList repeat;uint32_t stripes[]={0x800000ff,0x8000ff00,0x80ff0000,0x80ffffff};
        add<ir::CmdUpload>(repeat,ir::CMD_UPLOAD)={0x3a00,1,0,0,0,4,1,stripes};
        gstex::Tex0 repeated;repeated.tbp0=0x3a00;repeated.tbw=1;repeated.tw=1;repeated.tcc=1;repeated.tfx=1;
        reg(repeat,gs::REG_TEX0,repeated.encode());reg(repeat,gs::REG_TEX1,0);
        // Read columns 2 / 3 although TEX0 declares a width of two: U =
        // (floor(U) & 1) | 2. The region overrides the power-of-two wrap.
        reg(repeat,gs::REG_CLAMP,3ull|(1ull<<2)|(1ull<<4)|(2ull<<14));
        sprite(repeat,64,64,0x80808080,0,pgl::prim::PRIM_TME|pgl::prim::PRIM_FST);
        renderer.execute(repeat);verify("GS region-repeat point addressing",pixel(renderer,0x2000),0x80ff0000);

        ir::CmdList linear;reg(linear,gs::REG_TEX1,1ull<<5);
        sprite(linear,64,64,0x80808080,0,pgl::prim::PRIM_TME|pgl::prim::PRIM_FST);
        renderer.execute(linear);
        // At GS U=16 the two addressed taps are 3 (white) and 2 (blue).
        if(frame==0)verify("GS region-repeat bilinear boundary",pixel(renderer,0x2000),0x80ff8080);

        ir::CmdList aa;add<ir::CmdPostAa>(aa,ir::CMD_POST_AA)={0x2000,64,64};
        // Restore a constant image before checking FXAA (the repeat fixture
        // deliberately varies every texel).
        ir::CmdList constant;sprite(constant,64,64,0x80010101);renderer.execute(constant);
        renderer.execute(aa);verify("FXAA on a constant image",pixel(renderer,0x2000),0x80010101);

        // The race HUD builds its car icon in two passes. The mask's high
        // byte belongs to a render target while its RGB still belongs to an upload.
        ir::CmdList icon;
        constexpr uint32_t maskBase = 0x3200;
        constexpr uint64_t alphaOnly = 0x00ffffffull << 32;
        uint32_t empty = 0;
        add<ir::CmdUpload>(icon,ir::CMD_UPLOAD)={maskBase,1,0,0,0,1,1,&empty};
        add<ir::CmdTarget>(icon,ir::CMD_TARGET)={maskBase,1,0,64,64,0,0};
        reg(icon,gs::REG_FRAME,(maskBase/32)|(1ull<<16)|alphaOnly);
        sprite(icon,64,64,0x40000000);
        gstex::Tex0 mask;
        mask.tbp0=maskBase;mask.tbw=1;mask.tw=mask.th=6;mask.tcc=1;mask.tfx=1;
        reg(icon,gs::REG_TEX0,mask.encode());reg(icon,gs::REG_CLAMP,5);
        reg(icon,gs::REG_FRAME,(0x2000/32)|(1ull<<16)|alphaOnly);
        sprite(icon,64,64,0x80808080,0,pgl::prim::PRIM_TME|pgl::prim::PRIM_FST);
        renderer.execute(icon);
        verify("race icon alpha from a separate owner",pixel(renderer,0x2000),0x40010101);

        // A countdown fade spans multiple flips. Reuse the source address
        // at a different size and overwrite all four channels before blending.
        ir::CmdList fade;
        constexpr uint32_t frameBase=0x1000;
        constexpr uint64_t frameReg=(1ull<<16)|(frameBase/32);
        add<ir::CmdTarget>(fade,ir::CMD_TARGET)={frameBase,1,0,64,64,0,0};
        reg(fade,gs::REG_FRAME,frameReg);
        sprite(fade,64,64,0xffc08040);
        add<ir::CmdCaptureAfterimage>(fade,ir::CMD_CAPTURE_AFTERIMAGE)={frameBase};
        add<ir::CmdTarget>(fade,ir::CMD_TARGET)={frameBase,1,0,32,32,0,0};
        sprite(fade,32,32,0x32a04020);
        reg(fade,gs::REG_FRAME,frameReg|(0xff000000ull<<32));
        reg(fade,gs::REG_ALPHA,0x64|(64ull<<32)); // half old shot, half new
        reg(fade,gs::REG_CLAMP,5);
        sprite(fade,32,32,0x80ffffff,0,pgl::prim::PRIM_TME|pgl::prim::PRIM_FST|pgl::prim::PRIM_ABE,PGLR_AFTERIMAGE);
        renderer.execute(fade);
        verify("camera fade preserves captured RGB and destination alpha",pixel(renderer,frameBase),0x32b06030);

        renderer.display(0x2000);capture=context.end_frame(frame==2);
    }
    context.wait_idle();renderer.shutdown();return capture;
}
