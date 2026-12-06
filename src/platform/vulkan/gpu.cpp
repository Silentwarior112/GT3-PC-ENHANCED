#include "platform/vulkan/gpu.h"
#include "platform/fpu.h"
#include "platform/frame_monitor.h"
#include "platform/frame_pacing.h"
#include "platform/linux/host.h"
#include "platform/linux/metrics.h"
#include "platform/log.h"
#include "platform/scheduler.h"
#include "platform/settings.h"
#include "platform/window.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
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
std::atomic<float> fontScaleX{1},fontScaleY{1};
float resolutionX=0,resolutionY=0;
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
void invalidate_model(const void *model, bool reloaded)
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);
    if (gameRenderer) {
        if (reloaded)
            gameRenderer->model_loaded(model);
        else
            gameRenderer->model_written(model);
    }
}

void model_set_loaded(const void *const *packets, int count)
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);
    if (gameRenderer)
        gameRenderer->model_set_loaded(packets, count);
}

bool init(void *window)
{
    try{
        settingVsync=settings::vsync();interval=settingVsync>0?1:0;
        auto validation=getenv("GT3PC_VULKAN_VALIDATION");
        context=std::make_unique<gt3vk::Context>();context->init((SDL_Window *)window,validation && atoi(validation),interval>0);
        const auto props = SDL_GetWindowProperties(static_cast<SDL_Window *>(window));
        const auto millihz = SDL_GetNumberProperty(props, "opentourist3.kms.refresh_millihz", 0);
        if (millihz > 0)
            refresh = millihz / 1000.0;
        if (window::uses_wayland())
            pclog::write("Vulkan: Wayland display %.3f Hz", window::desktop_refresh_hz());
        else
            pclog::write("Vulkan: KMS scanout %.3f Hz", refresh);
        gameRenderer=std::make_unique<gt3vk::GsRenderer>(*context);
        auto folder=shader_folder();auto read=[&](const char *name){return code(folder,name);};
        gameRenderer->init(read("vs_gs.spv"),read("ps_main.spv"));
        gameRenderer->init_vu1(read("vs_vu1.spv"),read("gs_vu1.spv"),read("vs_vu1_direct.spv"),read("ps_main_flat.spv"),
            read("ps_model.spv"));
        gameRenderer->init_effects(read("vs_full.spv"),{{gt3vk::Effect::Present,read("ps_present.spv")},
            {gt3vk::Effect::Color,read("ps_pfx_color.spv")},{gt3vk::Effect::Plane,read("ps_plane.spv")},
            {gt3vk::Effect::Flare,read("ps_flare.spv")},{gt3vk::Effect::Fxaa,read("ps_fxaa.spv")}});
        gameRenderer->init_overlay(read("overlay.vert.spv"),read("overlay.frag.spv"));
        gameRenderer->init_depth(read("ps_depth_copy.spv"),read("ps_depth_color.spv"));
        gameRenderer->init_feedback(read("vs_full.spv"),read("ps_main_fb.spv"),read("ps_main_flat_fb.spv"),read("ps_snapshot.spv"),
            read("ps_model_fb.spv"));
#ifdef GT3PC_FSR4
        gameRenderer->init_fsr((folder.parent_path()/"fsr4").string(),read("fsr_motion.spv"));
#endif
        configure_resolution(4.0f/3);
        pclog::write("Vulkan: direct 1.4 backend, %s",context->properties().deviceName);
        if(context->hiz_disabled())
            pclog::write("Vulkan: hierarchical Z is off for RADV on RDNA 4 (GT3PC_RADV_HIZ=native keeps the driver's default)");
        return true;
    }catch(const std::exception &error){pclog::write("Vulkan initialization: %s",error.what());gameRenderer.reset();context.reset();return false;}
}
void shutdown()
{
    gameRenderer.reset();
    context.reset();
}
void configure_resolution(float aspect)
{
    auto extent=context->extent();float width=extent.width,height=extent.height;
    if(aspect<=0)aspect=4.0f/3;
    if(width/height>aspect)width=height*aspect;else height=width/aspect;
    float percent=settings::render_scale()/100.0f;
    float x=std::max(0.05f,width/640*percent),y=std::max(0.05f,height/448*percent);
    constexpr float maximumPixels=64.0f*1024*1024;
    if(x*y*640*448>maximumPixels){float factor=std::sqrt(maximumPixels/(x*y*640*448));x*=factor;y*=factor;}
    if(std::fabs(x-resolutionX)<0.001f && std::fabs(y-resolutionY)<0.001f)return;
    resolutionX=x;resolutionY=y;fontScaleX.store(x);fontScaleY.store(y);gameRenderer->set_resolution(x,y);
    pclog::write("Vulkan: internal picture %d x %d, resolution scale %d%%",(int)std::lround(640*x),(int)std::lround(448*y),settings::render_scale());
}
float text_scale(){return fontScaleY.load();}
float text_scale_x(){return fontScaleX.load();}
void ensure_frame()
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);if(guard)guard();
    if(active)return;
    int vsync=settings::vsync();if(vsync!=settingVsync){settingVsync=vsync;interval=vsync>0?1:0;}
    int w,h;
    window::client_size(&w,&h);
    context->set_presentation(interval>0,{static_cast<uint32_t>(w),static_cast<uint32_t>(h)});
    context->begin_frame();gameRenderer->begin_frame();active=true;
    VkClearColorValue black{};context->begin_rendering(black);context->end_rendering();
}
void set_context_guard(void (*callback)()){guard=callback;}
PcRenderTarget *backbuffer(){ensure_frame();return &target;}
void backbuffer_size(int *width,int *height)
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);auto size=context?context->extent():VkExtent2D{};
    *width=size.width;*height=size.height;
}
void leave_fullscreen(){if(window::uses_wayland())window::request_mode(settings::DisplayMode::windowed);}
int screen_count(){return 1;}
PcRenderTarget *screen_backbuffer(int index){return index==0?backbuffer():nullptr;}
void screen_size(int,int *width,int *height){backbuffer_size(width,height);}
void canvas_size(int *width,int *height){backbuffer_size(width,height);}
void canvas_rect(int,int *x,int *width){int height;*x=0;backbuffer_size(width,&height);}
bool span_active(){return false;}
void want_split_screen()
{
    static std::once_flag once;std::call_once(once,[]{pclog::write("Vulkan: multiple outputs are not connected yet; using the main display");});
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
    {
        std::lock_guard<std::recursive_mutex> lock(renderMutex);auto s=gameRenderer->stats();int targets=0;
        gameRenderer->target_stats(&targets,nullptr,nullptr);
        metrics::Frame frame{s.draws,s.requests,s.hits,s.misses,s.uploads,s.entries,s.bytes,s.hashHits,s.hashMisses,
            (unsigned)std::lround(640*resolutionX),(unsigned)std::lround(448*resolutionY),(unsigned)targets,
            context->validation_errors(),context->validation_warnings()};
        metrics::presented(frame,lastPresent-begin);
    }
}
void set_present_interval(int value){std::lock_guard<std::recursive_mutex> lock(renderMutex);interval=value>0?1:0;}
void present_info(int *value,bool *tearing,bool *exclusive)
{
    std::lock_guard<std::recursive_mutex> lock(renderMutex);
    *value=interval;*tearing=context && context->immediate_present();*exclusive=!window::uses_wayland();
}
double refresh_hz(){return window::uses_wayland()?window::desktop_refresh_hz():refresh;}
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
