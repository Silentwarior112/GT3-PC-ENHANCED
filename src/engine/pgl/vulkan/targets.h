// GPU surfaces addressed by the game's GS block numbers. Resources replaced
// while recording stay alive until their frame's submission has completed.
#pragma once
#include "platform/vulkan/context.h"
#include <map>
#include <memory>

namespace gt3vk {
struct RenderTarget {
    uint32_t base=0;
    Image image,copy;
    uint64_t generation=1,copyGeneration=0;
    bool initialized=false;
    uint64_t freedAt=0;
};

class TargetStore {
public:
    explicit TargetStore(Context &context):context_(context){}
    ~TargetStore();
    // Context::begin_frame must have waited for this slot's fence first.
    void begin_frame();
    RenderTarget &get(uint32_t base,VkExtent2D extent,bool depth=false);
    RenderTarget *find(uint32_t base,bool depth=false);
    void erase(uint32_t base);
    void mark_freed(uint32_t base);
    void stats(int *alive,unsigned *created,unsigned *retired)const;
    void defer(Image &image);
    void bind(RenderTarget &color,RenderTarget *depth=nullptr);
    void bind_depth(RenderTarget &depth);
    void end_rendering();
    void written(RenderTarget &target){++target.generation;}
    const Image &sample(RenderTarget &target);
    Image snapshot(RenderTarget &target);
    Image &read(RenderTarget &target){end_rendering();initialize(target);return target.image;}
    void shutdown();
private:
    void initialize(RenderTarget &target);
    void copy_into(RenderTarget &target,Image &copy);
    Context &context_;
    std::map<uint32_t,std::unique_ptr<RenderTarget>> targets_;
    std::vector<Image> retired_[2];
    RenderTarget *color_=nullptr,*depth_=nullptr;
    uint64_t frame_=0;
    unsigned created_=0,retiredCount_=0;
};
}
