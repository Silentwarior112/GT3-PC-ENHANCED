// Direct Vulkan executor for the GS portion of the shared command stream.
// VU1 model draws share the GS state and texture paths. Post-processing and
// the platform will be connected before replacing the game's current backend.
#pragma once
#include "engine/pgl/vulkan/draw.h"
#include "engine/pgl/vulkan/targets.h"
#include "engine/pgl/vulkan/texture_key.h"
#include "engine/pgl/native/pgl_commands.h"
#include "engine/pgl/native/gs_tex_decode.h"
#include "engine/pgl/vulkan/fsr4.h"
#include <array>
#include <functional>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <mutex>

namespace gt3vk {
class GsRenderer {
public:
    struct HostImage {PglrHostImage *image;std::mutex *lock;uint64_t tex0;};
    struct Capture {std::vector<uint8_t> pixels;int width=0,height=0;};
    using HostLookup=std::function<const HostImage *(uint32_t)>;
    using SubLookup=std::function<const pglr::CmdList *(const void *)>;
    using ReadbackCallback=std::function<void(PglrReadbackFunc,uint32_t,uint32_t)>;
    explicit GsRenderer(Context &context):context_(context),draw_(context),targets_(context),memory_(0,gstex::GS_MEM_BLOCKS){}
    ~GsRenderer();
    void init(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment);
    void init_vu1(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &geometry,
                  const std::vector<uint32_t> &direct,const std::vector<uint32_t> &flat,
                  const std::vector<uint32_t> &smooth={})
        {draw_.init_vu1(vertex,geometry,direct,flat,smooth);}
    void init_effects(const std::vector<uint32_t> &vertex,const std::map<Effect,std::vector<uint32_t>> &fragments)
        {draw_.init_effects(vertex,fragments);}
    void set_fxaa(bool enabled){fxaa_=enabled;}
    void set_resolution(float x,float y){outputScaleX_=x;outputScaleY_=y;targets_.set_scale(x,y);}
#ifdef GT3PC_FSR4
    void init_fsr(std::string directory,const std::vector<uint32_t> &shader){
        fsr_=std::make_unique<Fsr4>(context_,std::move(directory),shader);
    }
    bool fsr_available(){return fsr_ && fsr_->available();}
#endif
    void set_host_lookup(HostLookup lookup){hostLookup_=std::move(lookup);}
    void set_readback_callback(ReadbackCallback callback){readbackCallback_=std::move(callback);}
    void target_stats(int *alive,unsigned *created,unsigned *retired)const{targets_.stats(alive,created,retired);}
    struct Stats {uint64_t draws,requests,hits,misses,uploads,entries,bytes,hashHits,hashMisses;};
    Stats stats()const{return {draw_.draw_calls(),textureRequests_,textureHits_,textureMisses_,draw_.uploaded_bytes(),textures_.size(),textureBytes_,
        memoryHashes_.hits()+sourceHashes_.hits(),memoryHashes_.misses()+sourceHashes_.misses()};}
    void init_overlay(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment){draw_.init_overlay(vertex,fragment);}
    void init_depth(const std::vector<uint32_t> &copy,const std::vector<uint32_t> &color){draw_.init_depth(copy,color);}
    // Shaders for destination reads inside the pass (the attached snapshot).
    void init_feedback(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment,
                       const std::vector<uint32_t> &flat,const std::vector<uint32_t> &snapshot,
                       const std::vector<uint32_t> &smooth={})
        {draw_.init_feedback(vertex,fragment,flat,snapshot,smooth);}
    void overlay(const OverlayVertex *vertices,size_t count);
    void model_written(const void *model){models_.erase(model);}
    void model_loaded(const void *model){model_written(model);modelLayers_.erase(model);}
    void model_set_loaded(const void *const *packets, int count, gt3::AssetView file = {});
    void begin_frame();
    void execute(const pglr::CmdList &commands,const SubLookup &subList={});
    // Present the entire GS color surface into the current swapchain image.
    void display(uint32_t base,VkRect2D rectangle={},float aspect=0);
    Capture capture(uint32_t base,VkRect2D rectangle={});
    void shutdown();
private:
    float outputScaleX_=1,outputScaleY_=1;
    uint64_t displayFrame_=0;
#ifdef GT3PC_FSR4
    std::unique_ptr<Fsr4> fsr_;
    void fsr_resolve(const pglr::CmdFsrResolve &command);
#endif
    struct TargetSize {int w=0,h=0;float detailX=1,detailY=1;};
    struct Texture {Image image;gstex::Rect rect;uint64_t firstUse=0,lastUse=0;};
    struct Draw {
        pgl::gs::DrawState state;
        RenderTarget *color,*depth;
        const Image *image,*destination;
        pglr::CbPs ps;
        SamplerState sampler;
        VkExtent2D size;
        VkRect2D scissor;
        float texW,texH;
        float scaleX,scaleY;
        bool depthFrame;
    };
    // selfTextures: the caller can queue a primitive that samples its own target.
    std::optional<Draw> prepare(uint32_t prim,uint32_t flags=0,bool selfTextures=false);
    static void bound_vertices(Draw &draw,const std::vector<pglr::GsVtx> &vertices);
    // writtenArea: the pixels a merged draw can change, when smaller than its scissor.
    // unseen: nothing of the draw can reach the target. Its place in the
    // surfaces' bookkeeping is kept, and nothing is sent to the GPU.
    void passes(Draw &draw,const std::function<void(PipelineState,const pglr::CbPs &)> &submit,
                const VkRect2D *feedbackArea=nullptr,const VkRect2D *writtenArea=nullptr,bool unseen=false);
    // A primitive that textures from the surface it draws into reads a
    // snapshot of it. Rain draws thousands of these per frame. They wait here
    // and are drawn in waves: a primitive joins the first wave whose snapshot
    // already holds every earlier write it can sample, so one refresh serves
    // all the primitives that do not depend on each other.
    struct Deferred {
        uint32_t state;         // deferredStates_
        uint32_t first,count;   // deferredVertices_
        VkRect2D write,read;    // target pixels drawn and sampled
        uint32_t wave;
    };
    struct DeferredState {Draw draw;pgl::gs::Regs regs;uint32_t prim,mode;};
    bool samples_own_target(const pgl::gs::Regs &regs,const RenderTarget &target,bool alphaOnly);
    const Draw *deferred_state(const pgl::gs::Regs &regs)const;
    void defer(const Draw &draw,const pgl::gs::Regs &regs,const std::vector<pglr::GsVtx> &vertices);
    void flush_deferred();
    void discard_deferred();
    std::vector<Deferred> deferred_;
    std::vector<DeferredState> deferredStates_;
    std::vector<pglr::GsVtx> deferredVertices_,mergedVertices_;
    // Per grid cell, one more than the latest wave that writes or samples it.
    std::vector<uint16_t> deferredWrites_,deferredReads_;
    std::vector<uint32_t> deferredOrder_,deferredBegin_;
    std::vector<VkRect2D> deferredStale_;
    unsigned deferredCell_=16,deferredColumns_=0,deferredRows_=0;
    bool deferSelf_=false,selfTexture_=false;
    void write_register(uint32_t address,uint64_t value);
    void raw_register(uint32_t address,uint64_t value);
    void raw_vertex(uint16_t x,uint16_t y,uint32_t z,uint8_t fog,bool kick);
    void gif(const pglr::CmdGif &command);
    void packed(uint32_t address,const uint8_t *data);
    void image_data(const uint8_t *data,size_t bytes);
    void readback(const pglr::CmdReadback &command);
    void pfx_color(const pglr::CmdPfxColor &command);
    void pfx_split(const pglr::CmdPfxSplit &command);
    void half_blend(const pglr::CmdHalfBlend &command);
    void flare_query(const PglrFlareQuery &command);
    void post_aa(const pglr::CmdPostAa &command);
    Image palette(const gstex::Tex0 &texture,const gstex::Texa &texa);
    void effect(RenderTarget &target,Effect effect,const void *constants,size_t bytes,const Image &source,
                const Image *auxiliary=nullptr,uint8_t mask=15,bool half=false);
    void primitives(const pglr::CmdPrim &command);
    void strip(const pglr::CmdStrip &command);
    void tri16(const pglr::CmdTri16 &command);
    void model(const pglr::CmdModel &command, const pglr::CmdList &list);
    void vu1(const PglrVu1 &vu,uint32_t prim,const gt3vif::Vertex *vertices,size_t vertexCount,
              const uint32_t *indices,size_t indexCount,const PglrModelPart *part=nullptr,int format=0,int layer=0,
              const gt3vif::Batch *batch=nullptr);
    void upload(const pglr::CmdUpload &command);
    void uploaded(const gstex::Transfer &transfer);
    void written(RenderTarget &target,uint8_t channels=15,const VkRect2D *area=nullptr);
    void own(uint32_t block,unsigned layers,uint16_t owner);
    RenderTarget *texture_owner(uint32_t base,uint32_t psm,bool alphaOnly);
    void tex1(const void *image,uint32_t base,const void *copy,size_t copyBytes,gt3::AssetView file,bool source=false,uint64_t tex0=0);
    void trim_textures();
    const Image &texture(const pgl::gs::Regs &regs,pglr::CbPs &ps,SamplerState &sampler,
                         float &width,float &height,bool alphaOnly,const RenderTarget *color,const RenderTarget *depth);
    Context &context_;
    DrawRenderer draw_;
    TargetStore targets_;
    pgl::gs::Regs regs_[2]{};
    std::map<uint32_t,TargetSize> sizes_;
    gstex::TexSpace memory_;
    gstex::ClutBuffer clut_;
    TexelHashCache memoryHashes_, sourceHashes_;
    PaletteHashCache paletteHashes_{clut_};
    // RGB and the high byte may have different producers (CT24 / T8H).
    std::array<std::array<uint16_t,gstex::GS_MEM_BLOCKS>,2> owners_{};
    std::map<TextureKey,Texture> textures_;
    uint64_t textureFrame_=0,textureBytes_=0;
    uint64_t textureRequests_=0,textureHits_=0,textureMisses_=0;
    struct Model {gt3vif::Mesh mesh;uint64_t tableHash=0,dataHash=0,checkedFrame=~0ull;bool changing=false;};
    std::map<const void *,Model> models_;
    std::vector<uint32_t> modelIndices_;
    std::unordered_map<const void *,int> modelLayers_;
    // The loader may reuse a car buffer immediately after its last list is
    // consumed. Scope decoded meshes to the immutable file's ownership.
    using WeakFile = std::weak_ptr<const std::vector<uint8_t>>;
    // A wheel view can have a tighter extent inside the parent file.
    using FileModelKey = std::tuple<size_t, size_t, size_t>; // view offset, view size, model offset
    std::map<WeakFile, std::map<FileModelKey, gt3vif::Mesh>, std::owner_less<WeakFile>> fileModels_;
    struct HostTexture {Image image;uint32_t generation=0;};
    std::map<uint32_t,HostTexture> hosts_;
    HostLookup hostLookup_;
    ReadbackCallback readbackCallback_;
    bool skipTexture_=false;
    bool targetTexture_=false;
    float designX_=1,designY_=1;
    unsigned subDepth_=0;
    std::unique_ptr<gstex::TexSpace> sourceSpace_;
    uint64_t sourceTex0_=0;
    struct RawVertex {
        uint16_t x,y;
        uint32_t z,rgba;
        float s,t,q;
        uint16_t u,v;
        uint8_t fog;
    };
    std::vector<RawVertex> queue_;
    uint32_t prim_=0,prmode_=0,rgba_=0x80808080,primitiveFlags_=0;
    uint16_t u_=0,v_=0;
    uint8_t fog_=255;
    float s_=0,t_=0,q_=1,lineWidth_=1;
    uint64_t bitblt_=0,trxpos_=0,trxreg_=0;
    pglr::CmdUpload transfer_{};
    size_t transferBytes_=0;
    std::vector<uint8_t> transferData_;
    Image halfSnapshot_;
    Image afterimage_;
    VkExtent2D afterimageExtent_{};
    uint32_t halfBase_=0;
    bool fxaa_=false;
    void sprite_bias(pglr::GsVtx &a,pglr::GsVtx &b);
    Image white_;
};
}
