#pragma once
#include "platform/vulkan/context.h"
#include "engine/pgl/vulkan/fsr4_types.h"
#include <memory>
#include <string>

namespace gt3vk {
#ifdef GT3PC_FSR4
class Fsr4 {
public:
    Fsr4(Context &context,std::string directory,const std::vector<uint32_t> &motionShader);
    ~Fsr4();
    bool available();
    void disable(const char *reason);
    const Image *dispatch(Image &color,Image &depth,VkExtent2D output,const FsrCamera &camera,uint64_t sequence);
private:
    struct State;
    std::unique_ptr<State> state_;
};
#endif
}
