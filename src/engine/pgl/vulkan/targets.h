// GPU surfaces addressed by the game's GS block numbers. Resources replaced
// while recording stay alive until their frame's submission has completed.
#pragma once
#include "platform/vulkan/context.h"
#include <map>
#include <memory>
#include <tuple>

namespace gt3vk {
struct RenderTarget {
    uint32_t base=0;
    Image image,copy;
    VkExtent2D gsExtent{};
    uint32_t gsPsm=0,gsFbw=0;
    uint8_t ownershipDirty=3;
    uint64_t generation=1,copyGeneration=0,alphaGeneration=1,copyAlphaGeneration=0;
    bool initialized=false,retainSizes=false;
    uint64_t freedAt=0;
    uint64_t lastUse=0;
    VkRect2D dirty{};
};

class TargetStore {
public:
    explicit TargetStore(Context &context):context_(context){}
    ~TargetStore();
    // Context::begin_frame must have waited for this slot's fence first.
    void begin_frame();
    void set_scale(float x,float y){scaleX_=x;scaleY_=y;scaled_=true;}
    VkExtent2D extent_for(VkExtent2D logical,float detailX=1,float detailY=1)const;
    RenderTarget &promote(RenderTarget &target);
    RenderTarget &get(uint32_t base,VkExtent2D extent,bool depth=false,float detailX=1,float detailY=1);
    // Query result strips contain exact texels, regardless of output size.
    RenderTarget &get_native(uint32_t base,VkExtent2D extent,bool depth=false);
    RenderTarget *find(uint32_t base,bool depth=false);
    RenderTarget *peek(uint32_t base,bool depth=false)const;
    RenderTarget &depth_texture_view(RenderTarget &active,uint32_t fbw,VkExtent2D textureSize);
    void erase(uint32_t base);
    void mark_freed(uint32_t base);
    void stats(int *alive,unsigned *created,unsigned *retired)const;
    void defer(Image &image);
    void bind(RenderTarget &color,RenderTarget *depth=nullptr);
    void bind_depth(RenderTarget &depth);
    void end_rendering();
    void written(RenderTarget &target,uint8_t channels=15,const VkRect2D *area=nullptr);
    const Image &sample(RenderTarget &target,bool alphaOnly=false,const VkRect2D *area=nullptr);
    const Image &sample_direct(RenderTarget &target);
    Image snapshot(RenderTarget &target);
    Image &read(RenderTarget &target){end_rendering();initialize(target);return target.image;}
    void shutdown();
private:
    void initialize(RenderTarget &target);
    RenderTarget &acquire(uint32_t base,VkExtent2D logical,VkExtent2D physical,bool depth);
    void copy_into(RenderTarget &target,Image &copy,VkRect2D area);
    Context &context_;
    std::map<uint32_t,std::unique_ptr<RenderTarget>> targets_;
    // One GS Z address is shared by full-size frames and wheel/effect work
    // buffers. Switching attachments must not clear the other size's depth.
    using DepthKey=std::tuple<uint32_t,uint32_t,uint32_t>;
    std::map<DepthKey,std::unique_ptr<RenderTarget>> variants_;
    std::vector<Image> retired_[2];
    RenderTarget *color_=nullptr,*depth_=nullptr;
    uint64_t frame_=0;
    uint64_t generation_=1;
    float scaleX_=1,scaleY_=1;
    bool scaled_=false;
    unsigned created_=0,retiredCount_=0;
};
}
