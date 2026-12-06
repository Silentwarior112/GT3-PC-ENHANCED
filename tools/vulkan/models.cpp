#include "models.h"
#include "engine/pgl/vulkan/draw.h"
#include "engine/pgl/vulkan/gs.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace {
std::vector<uint32_t> code(const char *name)
{
    std::ifstream file(std::string(GT3PC_VULKAN_SHADER_DIR)+"/"+name,std::ios::binary|std::ios::ate);
    if(!file)throw std::runtime_error(std::string("Cannot open shader: ")+name);
    auto bytes=file.tellg();if(bytes<=0 || bytes%4)throw std::runtime_error("Invalid SPIR-V size");
    std::vector<uint32_t> result((size_t)bytes/4);file.seekg(0);file.read((char *)result.data(),bytes);return result;
}
// Two identical surfaces at the same GS depth. Strict GREATER rejects the
// second draw until ModelSet registration moves its coincident triangles forward.
bool overlay_pixels(gt3vk::GsRenderer &renderer, pglr::CmdModel draw, const std::vector<uint8_t> &asset)
{
    using namespace pglr;
    std::vector<uint8_t> pair(asset);
    pair.insert(pair.end(), asset.begin(), asset.end());
    const void *packets[] = {pair.data(), pair.data() + asset.size()};
    for (size_t offset : {size_t(0), asset.size()}) {
        gt3vif::VifPartRecord part;
        auto *record = pair.data() + offset + sizeof(gt3vif::VifModelHeader);
        memcpy(&part, record, sizeof(part));
        part.data = sizeof(gt3vif::VifModelHeader) + sizeof(part);
        memcpy(record, &part, sizeof(part));
    }
    draw.file = {pair.data(), pair.size()};
    draw.vu.viewCenter[2] = 8192;
    const float red = draw.part.light[0][0];
    for (unsigned pass = 0; pass < 3; ++pass) {
        bool registered = pass == 1;
        if (pass == 2)
            renderer.model_loaded(packets[1]);
        if (registered)
            renderer.model_set_loaded(packets, 2, draw.file);
        CmdList list;
        auto &regs = *static_cast<CmdRegs *>(list.add(CMD_REGS, sizeof(CmdRegs)));
        regs = {};
        regs.mask = (1ull << pgl::gs::REG_FRAME) | (1ull << pgl::gs::REG_ZBUF) | (1ull << pgl::gs::REG_TEST);
        regs.reg[pgl::gs::REG_FRAME] = (5ull << 16) | (0x2000 / 32);
        regs.reg[pgl::gs::REG_ZBUF] = (0x3000 + pass * 0x400) / 32;
        regs.reg[pgl::gs::REG_TEST] = (2u << 17) | (1u << 16); // GEQUAL writes the lens.
        draw.part.model = packets[0];
        draw.part.light[0][0] = red;
        *static_cast<CmdModel *>(list.add(CMD_MODEL, sizeof(draw))) = draw;
        auto &strict = *static_cast<CmdRegs *>(list.add(CMD_REGS, sizeof(CmdRegs)));
        strict = {};
        strict.mask = 1ull << pgl::gs::REG_TEST;
        strict.reg[pgl::gs::REG_TEST] = (3u << 17) | (1u << 16);
        draw.part.model = packets[1];
        draw.part.light[0][0] = 0;
        *static_cast<CmdModel *>(list.add(CMD_MODEL, sizeof(draw))) = draw;
        uint32_t pixel = 0;
        auto *read = static_cast<CmdReadback *>(list.add(CMD_READBACK, sizeof(CmdReadback)));
        *read = {0x2000, 5, 0, 60, 60, 1, 1, &pixel, nullptr, 0, 0, 0};
        renderer.execute(list);
        unsigned r = pixel & 255;
        bool match = registered ? r == 0 : (r == 127 || r == 128);
        fprintf(stderr, "Vulkan coincident packets, pass %u: red %u%s\n", pass, r, match ? "" : " FAILED");
        if (!match)
            return false;
    }
    renderer.model_loaded(packets[0]);
    return true;
}
// Prime the destination-alpha snapshot with a transparent target, then
// change its alpha and read it again with an off-centre, mirrored model.
bool model_feedback_pixels(gt3vk::GsRenderer &renderer, pglr::CmdModel draw)
{
    using namespace pglr;
    namespace gs=pgl::gs;
    CmdList list;
    auto reg=[&](unsigned id,uint64_t value){
        auto *r=static_cast<CmdRegs *>(list.add(CMD_REGS,sizeof(CmdRegs)));
        *r={};r->mask=1ull<<id;r->reg[id]=value;
    };
    reg(gs::REG_FRAME,(5ull<<16)|(0x2400/32));
    reg(gs::REG_ZBUF,1ull<<32);
    draw.vu.viewCenter[0]=250;draw.vu.viewCenter[1]=38;
    draw.vu.viewScale[0]=-16;draw.vu.viewScale[1]=10;
    draw.vu.m[10]=0;
    draw.part.primMask=gt3vif::PRIM_TME;draw.part.primAttr=0;
    const uint64_t alphaSet=(1u<<14)|(1u<<15);
    for(unsigned pass=0;pass<3;++pass){
        reg(gs::REG_TEST,pass==1?0:alphaSet);
        draw.part.light[0][0]=pass==1?0:1;
        draw.part.light[0][1]=pass==1?1:0;
        draw.part.light[0][2]=0;
        *static_cast<CmdModel *>(list.add(CMD_MODEL,sizeof(draw)))=draw;
    }
    uint32_t pixel=0;
    auto *read=static_cast<CmdReadback *>(list.add(CMD_READBACK,sizeof(CmdReadback)));
    *read={0x2400,5,0,250,38,1,1,&pixel,nullptr,0,0,0};
    renderer.execute(list);
    const bool match=pixel==0x80000080;
    fprintf(stderr,"Vulkan model destination alpha: %08x%s\n",pixel,match?"":" FAILED");
    return match;
}
std::vector<uint8_t> model_commands(gt3vk::Context &context,bool &correct)
{
    // A small VifModel in the original 32-bit file layout. Its packet
    // is decoded by the same VIF decoder used by real car/course models.
    std::vector<uint32_t> packet;
    auto append=[&](uint32_t command,const void *data,size_t bytes){
        packet.push_back(command);auto at=packet.size();packet.resize(at+(bytes+3)/4,0);memcpy(packet.data()+at,data,bytes);
    };
    uint32_t lengths=1|(6<<8);append(0x62024040,&lengths,2); // Two S8 values: one strip, six triangle indices.
    const float positions[]={-1,-1,0, 1,-1,2, -1,1,0, 1,1,2};
    const float st[]={0,0,1,0,0,1,1,1};uint32_t colors[]={0x80808080,0x80808080,0x80808080,0x80808080};
    append(0x68040000,positions,sizeof(positions)); // V3_32 XYZ
    uint32_t mask=0xc0c0c0c0;append(0x20000000,&mask,4);
    append(0x74040040,st,sizeof(st)); // Masked V2_32 ST, preserving strip metadata in W.
    append(0x6e044080,colors,sizeof(colors)); // Unsigned V4_8 RGBA
    uint32_t prim=gt3vif::PRIM_TRISTRIP|gt3vif::PRIM_IIP|gt3vif::PRIM_TME;
    uint64_t tag[]={4|(1ull<<46)|((uint64_t)prim<<47)|(3ull<<60),0x412};
    append(0x6c0100c0,tag,sizeof(tag));while(packet.size()%4)packet.push_back(0);
    struct Model {gt3vif::VifModelHeader header;gt3vif::VifPartRecord part;} model{};
    model.header.nParts=1;model.header.nVerts=4;model.header.nPrims=2;
    model.part.qwc=(uint16_t)(packet.size()/4);
    auto replaced=packet;
    for(size_t i=0;i<replaced.size();i++)if(replaced[i]==0x6e044080)
        for(unsigned c=1;c<=4;c++)replaced[i+c]=0x80000000;
    // Two possible packet targets in one asset, both following the part table.
    size_t packetBytes = packet.size() * sizeof(uint32_t);
    std::vector<uint8_t> asset(sizeof(model) + 2 * packetBytes);
    memcpy(asset.data() + sizeof(model), packet.data(), packetBytes);
    memcpy(asset.data() + sizeof(model) + packetBytes, replaced.data(), packetBytes);
    gt3vk::GsRenderer renderer(context);init_model_renderer(renderer);
    const uint32_t pixels[]={0x800000ff,0x8000ff00,0x80ff0000,0x80ffffff};
    std::vector<uint8_t> result;
    for(unsigned frame=0;frame<3;frame++){
        if(frame==1)renderer.set_resolution(2.25f,1080.0f/448);
        // Streaming assets reuse a model address with a different part table.
        size_t offset = sizeof(model) + (frame == 1 ? packetBytes : 0);
        if constexpr (sizeof(void *) == 4)
            model.part.data = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(asset.data() + offset));
        else
            model.part.data = static_cast<uint32_t>(offset);
        memcpy(asset.data(), &model, sizeof(model));
        context.begin_frame();renderer.begin_frame();pglr::CmdList commands;
        auto target=(pglr::CmdTarget *)commands.add(pglr::CMD_TARGET,sizeof(pglr::CmdTarget));*target={0,5,0,320,240,0,0};
        auto upload=(pglr::CmdUpload *)commands.add(pglr::CMD_UPLOAD,sizeof(pglr::CmdUpload));*upload={0x1000,1,0,0,0,2,2,pixels};
        auto regs=(pglr::CmdRegs *)commands.add(pglr::CMD_REGS,sizeof(pglr::CmdRegs));*regs={};
        regs->mask=((1ull<<pgl::gs::REG_COUNT)-1)|(((1ull<<pgl::gs::GEN_COUNT)-1)<<32);
        regs->reg[pgl::gs::REG_FRAME]=5ull<<16;regs->reg[pgl::gs::REG_SCISSOR]=(319ull<<16)|(239ull<<48);
        regs->reg[pgl::gs::REG_ZBUF]=1ull<<32;regs->reg[pgl::gs::REG_CLAMP]=5;
        gstex::Tex0 texture;texture.tbp0=0x1000;texture.tbw=1;texture.tw=texture.th=1;texture.tcc=1;
        regs->reg[pgl::gs::REG_TEX0]=texture.encode();regs->gen[pgl::gs::GEN_PRMODECONT]=1;regs->gen[pgl::gs::GEN_COLCLAMP]=1;
        auto draw=(pglr::CmdModel *)commands.add(pglr::CMD_MODEL,sizeof(pglr::CmdModel));*draw={};
        for(unsigned i=0;i<4;i++)draw->vu.m[i*4+i]=1;draw->vu.prog=0x320;
        draw->vu.viewScale[0]=160;draw->vu.viewScale[1]=120;draw->vu.viewCenter[0]=160;draw->vu.viewCenter[1]=120;
        draw->vu.viewCenter[2]=2147483648.0f;draw->vu.viewCenter[3]=255;draw->vu.limits[3]=1;
        draw->part.model=asset.data();draw->part.lightProg=0x2db;
        if constexpr (sizeof(void *) == 8)
            draw->file = {asset.data(), asset.size()};
        draw->part.light[0][0]=0.5f;draw->part.light[0][1]=1;draw->part.light[0][2]=0.25f;draw->part.light[0][3]=1;
        for(auto &v:draw->part.light[1])v=255;
        renderer.execute(commands);
        if (frame == 0) {
            correct &= overlay_pixels(renderer, *draw, asset);
            correct &= model_feedback_pixels(renderer,*draw);
        }
        renderer.display(0);result=context.end_frame(true);
        auto size=context.extent();
        const int expected[4][3]={{127,0,0},{0,0,0},{0,0,63},{0,0,0}};
        for(unsigned i=0;i<4;i++){
            unsigned x=size.width*(i%2?3:1)/4,y=size.height*(i/2?3:1)/4;
            auto pixel=result.data()+((size_t)y*size.width+x)*4;bool match=true;
            for(unsigned c=0;c<3;c++)if(abs((int)pixel[c]-(frame==1?0:expected[i][c]))>1)match=false;
            correct&=match;
            if(frame==2 || !match)fprintf(stderr,"VIF model commands frame %u cell %u: %u,%u,%u%s\n",frame,i,pixel[0],pixel[1],pixel[2],match?"":" FAILED");
        }
    }
    context.wait_idle();renderer.shutdown();return result;
}
}
void init_model_renderer(gt3vk::GsRenderer &renderer)
{
    renderer.init(code("vs_gs.spv"), code("ps_main.spv"));
    renderer.init_vu1(code("vs_vu1.spv"), code("gs_vu1.spv"), code("vs_vu1_direct.spv"), code("ps_main_flat.spv"),
                      code("ps_model.spv"));
    renderer.init_feedback(code("vs_full.spv"),code("ps_main_fb.spv"),code("ps_main_flat_fb.spv"),code("ps_snapshot.spv"),
                           code("ps_model_fb.spv"));
}
std::vector<uint8_t> model_test(gt3vk::Context &context,bool &correct)
{
    gt3vk::DrawRenderer renderer(context);renderer.init(code("vs_gs.spv"),code("ps_main.spv"));
    renderer.init_vu1(code("vs_vu1.spv"),code("gs_vu1.spv"),code("vs_vu1_direct.spv"),code("ps_main_flat.spv"),
        code("ps_model.spv"));
    auto texture=context.create_image({2,2},VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const uint8_t texels[]={255,0,0,128,0,255,0,128,0,0,255,128,255,255,255,128};
    gt3vif::Vertex vertices[4]{};
    for(unsigned i=0;i<4;i++){
        auto &v=vertices[i];v.pos[0]=(i&1)?1:-1;v.pos[1]=(i&2)?1:-1;
        // The right edge is beyond the VU1 far plane. The custom clipper
        // must cut it even though the final GS depth is a constant 0.5.
        v.pos[2]=(i&1)?2:0;v.st[0]=(i&1)?1:0;v.st[1]=(i&2)?1:0;
        memset(v.rgba,128,4);memcpy(v.pos2,v.pos,12);memcpy(v.st2,v.st,8);memcpy(v.rgba2,v.rgba,4);
    }
    uint32_t indices[]={0,1,2,2,1,3};
    pglr::CbVu1 vs{};for(unsigned i=0;i<4;i++)vs.C[i][i]=1;
    vs.ndcMap[0]=vs.ndcMap[1]=vs.ndcMap[2]=vs.ndcMap[3]=1;
    vs.viewCenter[2]=0.5f;vs.viewCenter[3]=255;vs.zNorm=1;vs.limits[3]=1;
    vs.program=pglr::VU1P_CONST;vs.specExp=16;
    vs.L[0][0]=0.5f;vs.L[0][1]=1;vs.L[0][2]=0.25f;vs.L[0][3]=1;
    for(auto &v:vs.L[1])v=255;
    pglr::Vu1Inst instance{};instance.texW=instance.texH=2;instance.lightBase=-1;
    instance.texRect[2]=instance.texRect[3]=0.5f;
    pglr::CbPs ps{};ps.flags=pglr::PSF_TME|pglr::PSF_TCC|pglr::PSF_INST_RECT;ps.rowScale=1;
    gt3vk::PipelineState state;state.colorFormat=context.color_format();
    std::vector<uint8_t> result;correct=true;
    for(unsigned frame=0;frame<4;frame++){
        SDL_PumpEvents();auto commands=context.begin_frame();renderer.begin_frame();
        if(frame==0)renderer.upload_rgba(commands,texture,texels);
        VkClearColorValue clear{};context.begin_rendering(clear);auto size=context.extent();
        VkViewport viewport{0,(float)size.height,(float)size.width,-(float)size.height,0,1};VkRect2D scissor{{0,0},size};
        vkCmdSetViewport(commands,0,1,&viewport);vkCmdSetScissor(commands,0,1,&scissor);
        state.clip=(frame&1)!=0;state.flat=frame>=2;
        renderer.draw_vu1(commands,state,vertices,4,indices,6,vs,instance,ps,texture);
        result=context.end_frame(true);
        const int expected[4][3]={{127,0,0},{0,255,0},{0,0,63},{127,255,63}};
        for(unsigned i=0;i<4;i++){
            unsigned x=size.width*(i%2?3:1)/4,y=size.height*(i/2?3:1)/4;
            auto pixel=result.data()+((size_t)y*size.width+x)*4;bool match=true;
            for(unsigned c=0;c<3;c++){
                int value=state.clip && (i&1)?0:expected[i][c];if(abs((int)pixel[c]-value)>1)match=false;
            }
            correct&=match;
            fprintf(stderr,"VU1 %s/%s cell %u: %u,%u,%u%s\n",state.clip?"clipped":"direct",state.flat?"flat":"smooth",i,pixel[0],pixel[1],pixel[2],match?"":" FAILED");
        }
    }
    context.wait_idle();renderer.shutdown();context.destroy_image(texture);
    return model_commands(context,correct);
}
