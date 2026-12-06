// Exercise shared game commands through the direct Vulkan executor. Expected
// colors come from the GS rules, independently of Vulkan pipeline setup.
#include "commands.h"
#include "engine/pgl/vulkan/gs.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace {
namespace gs=pgl::gs;
namespace pr=pgl::prim;
namespace ir=pglr;
struct Readback {uint32_t color=0,depth=0,texture=0;};
unsigned callbacks=0;
void complete(uint32_t address,uint32_t argument)
{
    if(address!=0x1234 || argument!=0xabcd)throw std::runtime_error("Readback callback arguments changed");
    ++callbacks;
}
std::vector<uint32_t> code(const char *name)
{
    std::ifstream file(std::string(GT3PC_VULKAN_SHADER_DIR)+"/"+name,std::ios::binary|std::ios::ate);
    if(!file)throw std::runtime_error(std::string("Cannot open shader: ")+name);
    auto bytes=file.tellg();if(bytes<=0 || bytes%4)throw std::runtime_error("Invalid SPIR-V size");
    std::vector<uint32_t> result((size_t)bytes/4);file.seekg(0);file.read((char *)result.data(),bytes);return result;
}
template<class T>T &add(ir::CmdList &list,ir::CmdType type)
{
    auto result=(T *)list.add(type,sizeof(T));*result={};return *result;
}
void reg(ir::CmdList &list,unsigned index,uint64_t value)
{
    auto &c=add<ir::CmdRegs>(list,ir::CMD_REGS);c.mask=1ull<<index;c.reg[index]=value;
}
void sprite(ir::CmdList &list,int x0,int y0,int x1,int y1,uint32_t z,uint32_t rgba,uint32_t attributes=0)
{
    auto command=(ir::CmdPrim *)list.add(ir::CMD_PRIM,sizeof(ir::CmdPrim)+2*sizeof(pr::GsVertex));
    *command={pr::PRIM_SPRITE|attributes,0,2};auto vertices=(pr::GsVertex *)(command+1);
    vertices[0]={(uint16_t)(x0*16),(uint16_t)(y0*16),z,255,rgba,0,0,false};
    vertices[1]={(uint16_t)(x1*16),(uint16_t)(y1*16),z,255,rgba,32,32,true};
}
void tex1(ir::CmdList &list,bool source,uint64_t tex0)
{
    struct Header {
        uint32_t magic,self,ptr08,size;
        uint16_t base,blocks,textures,uploads;
        uint32_t textureTable,uploadTable,variations,animations;
        uint8_t pad[8];
    };
    struct Transfer {uint32_t data;uint16_t base;uint8_t width,format;uint16_t w,h;};
    static_assert(sizeof(Header)==0x30 && sizeof(Transfer)==12,"original Tex1 layout");
    struct Asset {Header live; uint64_t table[5]; Transfer transfer; uint32_t pixels[4];};
    static Asset asset;
    auto &live = asset.live;
    auto &table = asset.table;
    auto &transfer = asset.transfer;
    const uint32_t colors[] = {0x800000ff,0x8000ff00,0x80ff0000,0x80ffffff};
    memcpy(asset.pixels, colors, sizeof(colors));
    gt3::AssetView file{};
    if constexpr (sizeof(void *) == 8)
        file = {reinterpret_cast<const uint8_t *>(&asset), sizeof(asset)};
    auto word = [&](const void *p) -> uint32_t {
        if (file.data)
            return static_cast<uint32_t>(static_cast<const uint8_t *>(p) - file.data);
        return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); // relocated x86 fixture
    };
    live={};live.magic=0x31786554;live.base=0x1200;live.blocks=1;live.textures=live.uploads=1;
    live.textureTable=word(table);live.uploadTable=word(&transfer);
    table[0]=(tex0&~0x3fffull)|0x1200;table[4]=5;
    transfer={word(asset.pixels),0x1200,1,0,2,2};
    if (!list.addTex1(&live, 0x1000, file, source ? std::optional<uint64_t>(tex0) : std::nullopt))
        throw std::runtime_error("Could not record Tex1 fixture");
    // The game relinks these before the renderer executes. Only referenced
    // pixel data stays live; addresses/tables must come from the snapshot.
    live.base=0x1800;table[0]=(tex0&~0x3fffull)|0x1800;transfer.base=0x1800;
}
void gif_upload(ir::CmdList &list)
{
    static std::vector<uint64_t> packet;packet.clear();
    packet.insert(packet.end(),{4|(1ull<<60),0xe}); // Four packed A+D writes.
    packet.insert(packet.end(),{(0x1000ull<<32)|(1ull<<48),0x50,0,0x51,2|(2ull<<32),0x52,0,0x53});
    packet.insert(packet.end(),{1|(2ull<<58),0,0x8000ff00800000ff,0x80ffffff80ff0000});
    auto &command=add<ir::CmdGif>(list,ir::CMD_GIF);command={packet.data(),(uint32_t)(packet.size()/2),0};
}
void gif_sprite(ir::CmdList &list,unsigned w,unsigned h)
{
    static uint32_t packet[28];memset(packet,0,sizeof(packet));
    uint32_t prim=pr::PRIM_SPRITE|pr::PRIM_TME|pr::PRIM_FST;
    uint64_t tag=2|(1ull<<46)|((uint64_t)prim<<47)|(3ull<<60);memcpy(packet,&tag,8);packet[2]=0x531;
    for(unsigned vertex=0;vertex<2;vertex++){
        auto p=packet+4+12*vertex;p[0]=p[1]=p[2]=p[3]=128;
        p[4]=p[5]=vertex?32:0;p[8]=vertex?w*16:0;p[9]=vertex?h*16:0;p[10]=0x80000000;p[11]=vertex?0:1<<15;
    }
    auto &command=add<ir::CmdGif>(list,ir::CMD_GIF);command={packet,7,0};
}
ir::CmdList fixture(unsigned w,unsigned h,unsigned uploadKind,Readback &readback)
{
    ir::CmdList list;auto &target=add<ir::CmdTarget>(list,ir::CMD_TARGET);target={0,w/64,0,(int)w,(int)h,0,0};
    // An upload in GS CT32 layout; the executor must decode its swizzled
    // representation, rather than binding these bytes as a host texture.
    static const uint32_t pixels[]={0x800000ff,0x8000ff00,0x80ff0000,0x80ffffff};
    static const uint32_t wrongPixels[]={0x80ff00ff,0x80ff00ff,0x80ff00ff,0x80ff00ff};
    if(uploadKind==3)gif_upload(list);
    else if(uploadKind!=1){auto &upload=add<ir::CmdUpload>(list,ir::CMD_UPLOAD);upload={0x1000,1,0,0,0,2,2,uploadKind==2?wrongPixels:pixels};}
    constexpr uint64_t test=(1ull<<16)|(2ull<<17); // ZTE, GEQUAL
    auto &r=add<ir::CmdRegs>(list,ir::CMD_REGS);r.mask=((1ull<<gs::REG_COUNT)-1)|(((1ull<<gs::GEN_COUNT)-1)<<32);
    r.reg[gs::REG_FRAME]=(uint64_t)(w/64)<<16;r.reg[gs::REG_ZBUF]=0x2000/32;
    r.reg[gs::REG_SCISSOR]=(uint64_t)(w-1)<<16|(uint64_t)(h-1)<<48;r.reg[gs::REG_TEST]=test;
    r.reg[gs::REG_CLAMP]=1|1<<2;
    gstex::Tex0 texture;texture.tbp0=0x1000;texture.tbw=1;texture.tw=texture.th=1;texture.tcc=1;texture.tfx=1;
    r.reg[gs::REG_TEX0]=texture.encode();r.gen[gs::GEN_COLCLAMP]=1;r.gen[gs::GEN_PRMODECONT]=1;r.gen[gs::GEN_TEXA]=128ull<<32;
    if(uploadKind==1 || uploadKind==2)tex1(list,uploadKind==2,texture.encode());
    // The depth surface persists between frames. Clear it through the same
    // depth-only sprite path used by the game, with ZTST=ALWAYS.
    reg(list,gs::REG_FRAME,(uint64_t)(w/64)<<16|(0xffffffffull<<32));
    reg(list,gs::REG_TEST,(1ull<<16)|(1ull<<17));
    sprite(list,0,0,w,h,0,0);
    reg(list,gs::REG_FRAME,(uint64_t)(w/64)<<16);reg(list,gs::REG_TEST,test);
    if(uploadKind==3)gif_sprite(list,w,h);
    else sprite(list,0,0,w,h,0x80000000,0x80808080,pr::PRIM_TME|pr::PRIM_FST);
    // Wheel effects temporarily render at a smaller size using the same GS
    // Z address. Returning to the main frame must retain its existing depth.
    add<ir::CmdTarget>(list,ir::CMD_TARGET)={0x800,1,0,32,32,0,0};
    reg(list,gs::REG_FRAME,(1ull<<16)|(0x800/32));reg(list,gs::REG_SCISSOR,(31ull<<16)|(31ull<<48));
    reg(list,gs::REG_TEST,(1ull<<16)|(1ull<<17));sprite(list,0,0,32,32,0,0);
    reg(list,gs::REG_FRAME,(uint64_t)(w/64)<<16);reg(list,gs::REG_SCISSOR,(uint64_t)(w-1)<<16|(uint64_t)(h-1)<<48);
    reg(list,gs::REG_TEST,test);
    // Smaller Z is farther away. Neither this full-screen draw nor the
    // next DATE mismatch may change the texture's four quadrants.
    sprite(list,0,0,w,h,0x40000000,0x80ff00ff);
    reg(list,gs::REG_TEST,test|(1ull<<14)); // DATE, DATM=0; stored alpha is 128.
    sprite(list,0,0,w,h,0xf0000000,0x80ff00ff);
    // Failed alpha test with RGB_ONLY writes cyan but preserves alpha and Z.
    reg(list,gs::REG_TEST,test|1|(6ull<<1)|(128ull<<4)|(3ull<<12));
    sprite(list,0,0,w/2,h/2,0xe0000000,0x40c8c800);
    reg(list,gs::REG_TEST,test);
    sprite(list,0,0,w/4,h/2,0xa0000000,0x801464c8); // Must pass: AFAIL left Z at 0x80000000.
    // Half-strength fixed alpha blend: red over green -> (128,128,0).
    reg(list,gs::REG_ALPHA,0x64|(64ull<<32));
    sprite(list,w/2,0,w,h/2,0xa0000000,0x800000ff,pr::PRIM_ABE);
    // A matching DATE test must pass, and must not copy an older frame.
    reg(list,gs::REG_TEST,test|(1ull<<14)|(1ull<<15));
    sprite(list,0,h/2,w/2,h,0xa0000000,0x8000c8c8);
    reg(list,gs::REG_TEST,test);
    // Framebuffer green-byte mask preserves white's green channel.
    reg(list,gs::REG_FRAME,(uint64_t)(w/64)<<16|(0xff00ull<<32));
    sprite(list,w/2,h/2,w,h,0xa0000000,0x463c3732);
    reg(list,gs::REG_FRAME,(uint64_t)(w/64)<<16);
    // Cs * Ad / 128 + Cd, with stored Ad=70: (104,255,92).
    reg(list,gs::REG_ALPHA,0x58);
    sprite(list,w/2,h/2,w*3/4,h,0xc0000000,0x803c5064,pr::PRIM_ABE);
    auto &color=add<ir::CmdReadback>(list,ir::CMD_READBACK);
    color={0,w/64,0,(int)(w*5/8),(int)(h*3/4),1,1,&readback.color,complete,0x1234,0xabcd,0};
    auto &depth=add<ir::CmdReadback>(list,ir::CMD_READBACK);
    depth={0x2000,w/64,0x30,(int)(w*5/8),(int)(h*3/4),1,1,&readback.depth,nullptr,0,0,0};
    auto &textureRead=add<ir::CmdReadback>(list,ir::CMD_READBACK);
    textureRead={0x1000,1,0,0,0,1,1,&readback.texture,nullptr,0,0,0};
    return list;
}
}

std::vector<uint8_t> command_test(gt3vk::Context &context,bool &correct)
{
    gt3vk::GsRenderer renderer(context);renderer.init(code("vs_gs.spv"),code("ps_main.spv"));
    renderer.init_feedback(code("vs_full.spv"),code("ps_main_fb.spv"),code("ps_main_flat_fb.spv"),code("ps_snapshot.spv"));
    std::vector<uint8_t> result;correct=true;callbacks=0;
    const int expected[8][3]={{200,100,20},{0,200,200},{128,128,0},{128,128,0},
        {200,200,0},{200,200,0},{104,255,92},{50,255,60}};
    for(unsigned frame=0;frame<12;frame++){
        if(frame==8)renderer.set_resolution(2.25f,1080.0f/448);
        SDL_PumpEvents();context.begin_frame();renderer.begin_frame();
        // Resize while two submissions can still be in flight. The old
        // attachments and descriptor-referenced texture must remain alive.
        unsigned kind=frame==3?3:frame<4?0:frame<6?1:2;Readback readback;
        auto commands=fixture(frame<5?320:640,frame>=9?224:frame<5?240:480,kind,readback);
        if(frame==10)for(size_t i=0;i<commands.size();i++)if(commands.type(i)==ir::CMD_PRIM)
            ((ir::CmdPrim *)const_cast<void *>(commands.payload(i)))->flags|=PGLR_HALF_HEIGHT;
        renderer.execute(commands);
        bool readbackCorrect=readback.color==0x805cff68 && readback.depth==0xc0000000 && callbacks==frame+1 &&
            readback.texture==(kind==2?0x80ff00ff:0x800000ff);
        correct&=readbackCorrect;
        if(frame==7 || !readbackCorrect)fprintf(stderr,"GS readbacks frame %u: color %08x, depth %08x, texture %08x, callbacks %u%s\n",
            frame,readback.color,readback.depth,readback.texture,callbacks,readbackCorrect?"":" FAILED");
        if(frame==9){
            auto picture=renderer.capture(0);
            bool sized=picture.width==1440 && picture.height==1080;correct&=sized;
            fprintf(stderr,"HD field target capture: %d x %d%s\n",picture.width,picture.height,sized?"":" FAILED");
        }
        renderer.display(0);auto capture=context.end_frame(frame==2 || frame==3 || frame==5 || frame>=7);
        if(capture.empty())continue;
        result=std::move(capture);
        auto size=context.extent();
        for(unsigned i=0;i<8;i++){
            unsigned x=size.width*(2*(i%4)+1)/8,y=size.height*(2*(i/4)+1)/4;
            auto pixel=result.data()+((size_t)y*size.width+x)*4;
            bool match=true;for(unsigned c=0;c<3;c++)if(abs((int)pixel[c]-expected[i][c])>1)match=false;
            correct&=match;
            if(frame==11 || !match)fprintf(stderr,"GS commands frame %u cell %u: %u,%u,%u%s\n",frame,i,pixel[0],pixel[1],pixel[2],match?"":" FAILED");
        }
    }
    context.wait_idle();renderer.shutdown();return result;
}
