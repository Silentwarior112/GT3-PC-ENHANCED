// Vulkan implementation of GS vertex/fragment draws. The shader data layouts
// are shared with the Windows renderer; GPU resources and commands are native.
#pragma once
#include "platform/vulkan/context.h"
#include "engine/pgl/native/pgl_uniforms.h"
#include <map>

namespace gt3vk {
class DrawRenderer {
public:
    explicit DrawRenderer(Context &context):context_(context){}
    ~DrawRenderer();
    void init(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment);
    void shutdown();
    // Call after Context::begin_frame has waited for this frame's fence.
    void begin_frame();
    void upload_rgba(VkCommandBuffer commands,Image &image,const uint8_t *pixels);
    void draw_gs(VkCommandBuffer commands,VkFormat targetFormat,const pglr::GsVtx *vertices,size_t count,
                 const pglr::CbGs &vs,const pglr::CbPs &ps,const Image &texture,bool blend);
private:
    struct Upload {Buffer *buffer;VkDeviceSize offset;void *data;};
    Upload upload(size_t size,VkDeviceSize alignment);
    VkPipeline pipeline(VkFormat format,bool blend);
    Context &context_;
    VkDescriptorSetLayout descriptors_=VK_NULL_HANDLE;
    VkPipelineLayout layout_=VK_NULL_HANDLE;
    VkShaderModule vertex_=VK_NULL_HANDLE,fragment_=VK_NULL_HANDLE;
    VkSampler sampler_=VK_NULL_HANDLE;
    struct Frame {
        VkDescriptorPool pool=VK_NULL_HANDLE;
        std::vector<Buffer> chunks;
        size_t chunk=0;
        VkDeviceSize offset=0;
    } frames_[2];
    std::map<uint64_t,VkPipeline> pipelines_;
};
}
