// Vulkan implementation of GS vertex/fragment draws. The shader data layouts
// are shared with the Windows renderer; GPU resources and commands are native.
#pragma once
#include "platform/vulkan/context.h"
#include "engine/pgl/native/pgl_uniforms.h"
#include "engine/pgl/native/pgl_state_gs.h"
#include "engine/pgl/native/vif_model.h"
#include <map>
#include <tuple>

namespace gt3vk {
// Snapshot: copies the target, read as an input attachment, into the snapshot attached beside it.
enum class Effect : uint8_t {None,Present,Color,Plane,Flare,Fxaa,Snapshot};
struct OverlayVertex {float x,y;uint32_t color;};
struct PipelineState {
    VkFormat colorFormat=VK_FORMAT_UNDEFINED;
    VkFormat depthFormat=VK_FORMAT_UNDEFINED;
    pgl::gs::Blend blend{};
    uint8_t writeMask=pgl::gs::WRITE_RGBA;
    bool depthTest=false,depthWrite=false;
    pgl::gs::Compare depthFunc=pgl::gs::Compare::Always;
    bool model=false,clip=true,flat=false;
    VkCullModeFlags cull=VK_CULL_MODE_NONE;
    Effect effect=Effect::None;
    bool half=false;
    bool overlay=false;
    bool depthFrame=false,depthColor=false;
    // The pass has the target's snapshot as a second colour attachment.
    // feedback: the draw reads the destination there, as an input attachment.
    bool snapshotAttached=false,feedback=false;
};
struct SamplerState {
    bool linear=false;
    bool repeatU=false,repeatV=false;
    uint32_t regionU=0,regionV=0; // enabled bit 20, GS AND mask / OR fix, 10 bits each
};
class DrawRenderer {
public:
    explicit DrawRenderer(Context &context):context_(context){}
    ~DrawRenderer();
    void init(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment);
    void init_vu1(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &geometry,
                  const std::vector<uint32_t> &direct,const std::vector<uint32_t> &flat,
                  const std::vector<uint32_t> &smooth={});
    // smooth: the pixel shader of smooth-shaded models. With it a batch inside
    // the clip planes can skip the geometry stage and still give the same pixels.
    bool direct_ready()const{return smooth_!=VK_NULL_HANDLE;}
    void init_effects(const std::vector<uint32_t> &vertex,const std::map<Effect,std::vector<uint32_t>> &fragments);
    void init_overlay(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment);
    void init_depth(const std::vector<uint32_t> &copy,const std::vector<uint32_t> &color);
    // vertex: the full-screen triangle the snapshot copy draws (also init_effects').
    void init_feedback(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment,
                       const std::vector<uint32_t> &flat,const std::vector<uint32_t> &snapshot,
                       const std::vector<uint32_t> &smooth={});
    bool feedback_ready()const{return feedback_ && feedbackFlat_ && snapshot_ && full_;}
    // Inside a pass with the snapshot attached: copy the target's pixels under the current scissor into it.
    void draw_snapshot(VkCommandBuffer commands,PipelineState state,const Image &target,const Image &dummy);
    void shutdown();
    // Call after Context::begin_frame has waited for this frame's fence.
    void begin_frame();
    void upload_rgba(VkCommandBuffer commands,Image &image,const uint8_t *pixels);
    uint64_t uploaded_bytes()const{return uploadedBytes_;}
    uint64_t draw_calls()const{return drawCalls_;}
    void draw_gs(VkCommandBuffer commands,VkFormat targetFormat,const pglr::GsVtx *vertices,size_t count,
                 const pglr::CbGs &vs,const pglr::CbPs &ps,const Image &texture,bool blend);
    void draw_gs(VkCommandBuffer commands,const PipelineState &state,const pglr::GsVtx *vertices,size_t count,
                 const pglr::CbGs &vs,const pglr::CbPs &ps,const Image &texture,
                 const Image *destination=nullptr,SamplerState sampler={});
    void draw_vu1(VkCommandBuffer commands,const PipelineState &state,const gt3vif::Vertex *vertices,size_t vertexCount,
                  const uint32_t *indices,size_t indexCount,const pglr::CbVu1 &vs,const pglr::Vu1Inst &instance,
                  const pglr::CbPs &ps,const Image &texture,const Image *destination=nullptr,SamplerState sampler={},
                  const Image *flare=nullptr);
    void draw_effect(VkCommandBuffer commands,Effect effect,PipelineState state,const void *constants,size_t bytes,
                     const Image &source,const Image *auxiliary=nullptr,SamplerState sampler={});
    void draw_overlay(VkCommandBuffer commands,VkFormat format,const OverlayVertex *vertices,size_t count,const Image &dummy);
private:
    struct Upload {Buffer *buffer;VkDeviceSize offset;void *data;};
    Upload upload(size_t size,VkDeviceSize alignment);
    VkPipeline pipeline(const PipelineState &state);
    VkSampler sampler(SamplerState state);
    VkDescriptorPool descriptor_pool();
    VkDescriptorSet descriptor_set();
    // The last two: the snapshot and the target as input attachments, when a shader reads them.
    using DescriptorKey=std::tuple<VkBuffer,VkDeviceSize,VkBuffer,VkDeviceSize,VkImageView,VkImageView,VkImageView,VkSampler,VkImageView,VkImageView>;
    VkDescriptorSet draw_descriptors(const DescriptorKey &key);
    // Only used while recording. The frame pool owns the sets until its fence signals.
    std::map<DescriptorKey,VkDescriptorSet> drawDescriptors_;
    void record(VkCommandBuffer commands,const PipelineState &state,const void *vertices,size_t vertexBytes,
                size_t vertexCount,const void *constants,size_t constantBytes,const void *pixelConstants,size_t pixelBytes,
                const Image &texture,const Image *destination,SamplerState sampler,
                const pglr::Vu1Inst *instance=nullptr,const uint32_t *indices=nullptr,size_t indexCount=0,
                const Image *vertexTexture=nullptr);
    Context &context_;
    uint64_t uploadedBytes_=0,drawCalls_=0;
    VkDescriptorSetLayout descriptors_=VK_NULL_HANDLE;
    VkPipelineLayout layout_=VK_NULL_HANDLE;
    VkShaderModule vertex_=VK_NULL_HANDLE,fragment_=VK_NULL_HANDLE;
    VkShaderModule vu1_=VK_NULL_HANDLE,geometry_=VK_NULL_HANDLE,direct_=VK_NULL_HANDLE,flat_=VK_NULL_HANDLE;
    VkShaderModule smooth_=VK_NULL_HANDLE,feedbackSmooth_=VK_NULL_HANDLE;
    VkShaderModule full_=VK_NULL_HANDLE;
    VkShaderModule overlayVertex_=VK_NULL_HANDLE,overlay_=VK_NULL_HANDLE;
    VkShaderModule depthCopy_=VK_NULL_HANDLE,depthColor_=VK_NULL_HANDLE;
    VkShaderModule feedback_=VK_NULL_HANDLE,feedbackFlat_=VK_NULL_HANDLE,snapshot_=VK_NULL_HANDLE;
    std::map<Effect,VkShaderModule> effects_;
    Buffer dummy_;
    VkBufferView dummyUint_=VK_NULL_HANDLE,dummyFloat_=VK_NULL_HANDLE;
    struct Frame {
        std::vector<VkDescriptorPool> pools;
        size_t pool=0,sets=0;
        std::vector<Buffer> chunks;
        size_t chunk=0;
        VkDeviceSize offset=0;
    } frames_[2];
    using PipelineKey=std::tuple<uint32_t,uint32_t,uint32_t,uint32_t,uint32_t>;
    std::map<PipelineKey,VkPipeline> pipelines_;
    std::map<unsigned,VkSampler> samplers_;
};
}
