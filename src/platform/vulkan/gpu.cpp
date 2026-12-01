#include "platform/vulkan/gpu.h"
#include "platform/fpu.h"
#include "platform/frame_monitor.h"
#include "platform/frame_pacing.h"
#include "platform/linux/host.h"
#include "platform/log.h"
#include "platform/scheduler.h"
#include "platform/settings.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace gpu {
namespace {
std::recursive_mutex renderMutex;
std::unique_ptr<gt3vk::Context> context;
std::unique_ptr<gt3vk::GsRenderer> gameRenderer;
PcRenderTarget target;
bool active=false;
int interval=0,settingVsync=-1;
double refresh=60,lastPresent=0,presentWait=0;
void (*guard)()=nullptr;

std::filesystem::path shader_folder()
{
    if(auto path=getenv("GT3PC_VULKAN_SHADERS"))return path;
    auto root=std::filesystem::path(linux_host::exe_folder())/"..";
    auto build=root/"vulkan-shaders";
    if(std::filesystem::exists(build/"vs_gs.spv"))return build;
    return root/"share"/"gt3pc"/"vulkan-shaders";
}
std::vector<uint32_t> code(const std::filesystem::path &folder,const char *name)
{
    auto path=folder/name;std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file)throw std::runtime_error("Cannot open Vulkan shader: "+path.string());
    auto bytes=file.tellg();if(bytes<=0 || bytes%4)throw std::runtime_error("Invalid SPIR-V size: "+path.string());
    std::vector<uint32_t> result((size_t)bytes/4);file.seekg(0);
    if(!file.read((char *)result.data(),bytes))throw std::runtime_error("Cannot read Vulkan shader: "+path.string());
    return result;
}
}
std::recursive_mutex &mutex(){return renderMutex;}
gt3vk::Context &vk_context(){return *context;}
gt3vk::GsRenderer &renderer(){return *gameRenderer;}
bool init(void *window)
{
    try{
        auto mode=SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow((SDL_Window *)window));
        if(mode && mode->refresh_rate>0)refresh=mode->refresh_rate;
        settingVsync=settings::vsync();interval=settingVsync>0?1:0;
        auto validation=getenv("GT3PC_VULKAN_VALIDATION");
        context=std::make_unique<gt3vk::Context>();context->init((SDL_Window *)window,validation && atoi(validation),interval>0);
        gameRenderer=std::make_unique<gt3vk::GsRenderer>(*context);
        auto folder=shader_folder();auto read=[&](const char *name){return code(folder,name);};
        gameRenderer->init(read("vs_gs.spv"),read("ps_main.spv"));
        gameRenderer->init_vu1(read("vs_vu1.spv"),read("gs_vu1.spv"),read("vs_vu1_direct.spv"),read("ps_main_flat.spv"));
        gameRenderer->init_effects(read("vs_full.spv"),{{gt3vk::Effect::Present,read("ps_present.spv")},
            {gt3vk::Effect::Color,read("ps_pfx_color.spv")},{gt3vk::Effect::Plane,read("ps_plane.spv")},
            {gt3vk::Effect::Flare,read("ps_flare.spv")},{gt3vk::Effect::Fxaa,read("ps_fxaa.spv")}});
        gameRenderer->init_overlay(read("overlay.vert.spv"),read("overlay.frag.spv"));
        gameRenderer->init_depth(read("ps_depth_copy.spv"),read("ps_depth_color.spv"));
        pclog::write("Vulkan: direct 1.4 backend, %s",context->properties().deviceName);
        return true;
    }catch(const std::exception &error){pclog::write("Vulkan initialization: %s",error.what());gameRenderer.reset();context.reset();return false;}
}
void ensure_frame()
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);if(guard)guard();
    if(active)return;
    int vsync=settings::vsync();if(vsync!=settingVsync){settingVsync=vsync;interval=vsync>0?1:0;}
    context->set_vsync(interval>0);context->begin_frame();gameRenderer->begin_frame();active=true;
    VkClearColorValue black{};context->begin_rendering(black);context->end_rendering();
}
void set_context_guard(void (*callback)()){guard=callback;}
PcRenderTarget *backbuffer(){ensure_frame();return &target;}
void backbuffer_size(int *width,int *height)
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);auto size=context?context->extent():VkExtent2D{};
    *width=size.width;*height=size.height;
}
void leave_fullscreen(){} // A direct KMS display has no desktop mode to leave to.
int screen_count(){return 1;}
PcRenderTarget *screen_backbuffer(int index){return index==0?backbuffer():nullptr;}
void screen_size(int,int *width,int *height){backbuffer_size(width,height);}
void canvas_size(int *width,int *height){backbuffer_size(width,height);}
void canvas_rect(int,int *x,int *width){int height;*x=0;backbuffer_size(width,&height);}
bool span_active(){return false;}
void want_split_screen()
{
    static std::once_flag once;std::call_once(once,[]{pclog::write("Vulkan: multiple KMS outputs are not connected yet; using the main display");});
}
void clear(const float color[4])
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);ensure_frame();context->end_rendering();
    VkClearColorValue value;std::copy(color,color+4,value.float32);context->begin_rendering(value);context->end_rendering();
}
void draw_overlay(const OverlayVertex *vertices,size_t count,int,int)
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);ensure_frame();gameRenderer->overlay(vertices,count);
}
std::vector<uint8_t> capture()
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);ensure_frame();context->end_rendering();
    gt3vk::Image image;image.image=context->image();image.view=context->image_view();image.extent=context->extent();
    image.format=context->color_format();image.layout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    auto pixels=context->read_image(image,{{0,0},image.extent});
    gt3vk::image_barrier(context->commands(),image,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);return pixels;
}
void present()
{
    fpu::DefaultFpuMode normal;frame_monitor::present_begin();double begin=sched::now_seconds();
    sched::run_outside([](void *){
        std::lock_guard<std::recursive_mutex> lock(renderMutex);ensure_frame();context->end_frame();active=false;
    },nullptr);
    lastPresent=sched::now_seconds();presentWait+=lastPresent-begin;frame_monitor::presented();
}
void set_present_interval(int value){std::lock_guard<std::recursive_mutex> lock(renderMutex);interval=value>0?1:0;}
void present_info(int *value,bool *tearing,bool *exclusive){*value=interval;*tearing=interval==0;*exclusive=true;}
double refresh_hz(){return refresh;}
}
namespace pacing {
bool high_refresh(){return gpu::refresh_hz()>61;}
double refresh_hz(){return gpu::refresh_hz();}
void set_vsync(bool enabled){gpu::set_present_interval(enabled?1:0);}
double last_present_time(){return gpu::lastPresent;}
double present_wait_total(){return gpu::presentWait;}
void output_size(int *w,int *h){gpu::backbuffer_size(w,h);}
int screen_count(){return gpu::screen_count();}
bool span_active(){return gpu::span_active();}
void canvas_size(int *w,int *h){gpu::canvas_size(w,h);}
void canvas_rect(int index,int *x,int *w){gpu::canvas_rect(index,x,w);}
void want_split_screen(){gpu::want_split_screen();}
}
