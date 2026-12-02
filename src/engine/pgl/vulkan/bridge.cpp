// Game-facing frame flow for the direct Vulkan backend. Recording entry
// points are shared with Windows; immediate work is ordered on Vulkan's queue.
#include "engine/pgl/native/pgl_commands.h"
#include "engine/pgl/vulkan/host_images.h"
#include "platform/gpu.h"
#include "platform/fpu.h"
#include "platform/frame_monitor.h"
#include "platform/challenge_osd.h"
#include "platform/cockpit_osd.h"
#include "platform/frame_step.h"
#include "platform/osd.h"
#include "platform/settings_menu.h"
#include "platform/system_menu.h"
#include "platform/song_osd.h"
#include "platform/texture_menu.h"
#include "platform/screenshot.h"
#include "platform/settings.h"
#include "platform/scheduler.h"
#include "platform/log.h"
#include "platform/linux/metrics.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <set>
#include <unordered_map>
#include <x86intrin.h>

namespace pglr {
namespace {
CmdList g_frame,g_ready;
CmdList *g_rec=&g_frame;
std::vector<CmdList *> g_recStack;
std::unordered_map<const void *,std::unique_ptr<CmdList>> g_subs;
std::vector<uint32_t> freed;
bool g_readyValid=false,g_inited=false,g_frameReadback=false;
float frameAspect=0,readyAspect=0,menuAspect=0,shownAspect=0;
bool displayOn=true,haveDisplay=false;
uint32_t displayed=0;
VkRect2D displayRectangle{};
double recordBegin=0;
thread_local unsigned int callbackFpu=0x1f80037f;

template<class F>void render(F &&function)
{
    try{
        fpu::DefaultFpuMode normal;callbackFpu=normal.saved();
        std::lock_guard<std::recursive_mutex> lock(gpu::mutex());gpu::ensure_frame();function(gpu::renderer());
    }catch(const std::exception &error){pclog::fatal("Vulkan renderer: %s",error.what());}
}
const CmdList *sub_list(const void *key)
{
    auto found=g_subs.find(key);return found==g_subs.end()?nullptr:found->second.get();
}
}
void log_once(const char *key,const char *format,...)
{
    static std::set<std::string> seen;static std::mutex mutex;
    {std::lock_guard<std::mutex> lock(mutex);if(!seen.insert(key).second)return;}
    va_list args;va_start(args,format);pclog::vwrite(format,args);va_end(args);
}
uint32_t registry_tex1_base(const void *image)
{
    uint16_t value=0;if(image)memcpy(&value,(const uint8_t *)image+0x10,2);return value;
}
size_t registry_tex1_copy_size(const void *image)
{
    if(!image)return 0;
    uint16_t counts[2];uint32_t pointers[2];memcpy(counts,(const uint8_t *)image+0x14,4);memcpy(pointers,(const uint8_t *)image+0x18,8);
    return 0x30+(pointers[0]?(size_t)counts[0]*0x28:0)+(pointers[1]?(size_t)counts[1]*0xc:0);
}
void registry_tex1_copy(const void *image,void *out)
{
    if(!image)return;
    auto source=(const uint8_t *)image;auto dest=(uint8_t *)out;memcpy(dest,source,0x30);dest+=0x30;
    uint16_t counts[2];uint32_t pointers[2];memcpy(counts,source+0x14,4);memcpy(pointers,source+0x18,8);
    if(pointers[0]){size_t bytes=(size_t)counts[0]*0x28;memcpy(dest,(const void *)(uintptr_t)pointers[0],bytes);dest+=bytes;}
    if(pointers[1])memcpy(dest,(const void *)(uintptr_t)pointers[1],(size_t)counts[1]*0xc);
}
void registry_upload(uint32_t base,uint32_t width,uint32_t format,int x,int y,int w,int h,const void *data,size_t)
{
    render([&](gt3vk::GsRenderer &renderer){
        CmdList list;auto command=(CmdUpload *)list.add(CMD_UPLOAD,sizeof(CmdUpload));*command={base,width,format,x,y,w,h,data};renderer.execute(list,sub_list);
    });
}
void registry_tex1_upload(const void *image,uint32_t base,const void *)
{
    render([&](gt3vk::GsRenderer &renderer){
        CmdList list;auto command=(CmdTex1 *)list.add(CMD_TEX1_UPLOAD,sizeof(CmdTex1));*command={image,base,0};renderer.execute(list,sub_list);
    });
}
void registry_tex1_loaded(const void *)
{
    // Uploads read a current snapshot, so a load needs no separate GPU update.
}
void models_written(const void *model)
{
    std::lock_guard<std::recursive_mutex> lock(gpu::mutex());gpu::renderer().model_written(model);
}
void models_loaded(const void *model){models_written(model);}
void models_set_loaded(const void *const *models,int count){for(int i=0;i<count;i++)models_written(models[i]);}
bool flare_log(bool){auto setting=getenv("GT3PC_FLARE_LOG");return setting && atoi(setting);}

void show()
{
    try{
        fpu::DefaultFpuMode normal;frame_monitor::output_begin();
        {
            std::lock_guard<std::recursive_mutex> lock(gpu::mutex());gpu::ensure_frame();
            auto &renderer=gpu::renderer();
            if(displayOn && haveDisplay)renderer.display(displayed,displayRectangle,shownAspect>0?shownAspect:4.0f/3);
            else {const float black[4]{};gpu::clear(black);}
            if(screenshot::take_request()){
                auto picture=haveDisplay?renderer.capture(displayed,displayRectangle):gt3vk::GsRenderer::Capture{};
                if(picture.pixels.empty())screenshot::failed("No game picture is available yet");
                else screenshot::save(std::move(picture.pixels),picture.width,picture.height);
            }
            auto backbuffer=gpu::backbuffer();
            challenge_osd::present(backbuffer);settings_menu::present(backbuffer);system_menu::present(backbuffer);
            frame_monitor::present(backbuffer);frame_step::present(backbuffer);osd::present(backbuffer);song_osd::present(backbuffer);
            cockpit_osd::present(backbuffer);texture_menu::present(backbuffer);
        }
        // Release the GPU lock before Present lends the emulated CPU to
        // other game threads; the outside callback locks only the GPU.
        gpu::present();
    }catch(const std::exception &error){pclog::fatal("Vulkan presentation: %s",error.what());}
}
}
using namespace pglr;
extern "C" {
static void exec_wait(){} // Command execution is synchronous on the calling game thread.
void pglr_init()
{
    if(g_inited)return;
    gpu::renderer().set_host_lookup(pglvk::host_image);
    gpu::renderer().set_readback_callback([](PglrReadbackFunc function,uint32_t address,uint32_t arg){
        fpu::ScopedFpuMode game(callbackFpu);function(address,arg);
    });
    g_inited=true;pclog::write("pgl: direct Vulkan 1.4 renderer up");
}
uint64_t pglr_load64(const volatile uint64_t *value){return __atomic_load_n(value,__ATOMIC_SEQ_CST);}
void pglr_store64(volatile uint64_t *value,uint64_t next){__atomic_store_n(value,next,__ATOMIC_SEQ_CST);}
void pglr_add64(volatile uint64_t *value,uint64_t amount){__atomic_fetch_add(value,amount,__ATOMIC_SEQ_CST);}
uint64_t pglr_cycles(){return __rdtsc();}
void pglr_begin_frame()
{
    g_frame.clear();g_rec=&g_frame;g_recStack.clear();frameAspect=0;g_frameReadback=false;recordBegin=sched::now_seconds();
}
void pglr_set_picture_aspect(float aspect){frameAspect=std::max(0.0f,aspect);}
void pglr_set_picture_multi(int multi){if(multi)gpu::want_split_screen();}
void pglr_set_menu_aspect(float aspect){menuAspect=std::max(0.0f,aspect);}
void pglr_buffer_freed(uint32_t base){if(std::find(freed.begin(),freed.end(),base)==freed.end())freed.push_back(base);}
void pglr_buffer_alloc(uint32_t base){freed.erase(std::remove(freed.begin(),freed.end(),base),freed.end());}
void pglr_end_frame()
{
    for(auto base:freed){auto c=(CmdTarget *)g_frame.add(CMD_TARGET,sizeof(CmdTarget));*c={base,0,0,-1,-1,0,0};}freed.clear();
    std::swap(g_ready,g_frame);g_frame.clear();g_rec=&g_frame;g_recStack.clear();g_readyValid=true;
    readyAspect=frameAspect>0?frameAspect:menuAspect;
    frame_monitor::add(frame_monitor::PART_RECORD,(sched::now_seconds()-recordBegin)*1000);
}
void pglr_kick()
{
    if(!g_readyValid)return;
    auto begin=sched::now_seconds();
    render([](gt3vk::GsRenderer &renderer){
        gpu::configure_resolution(readyAspect);renderer.set_fxaa(settings::anti_aliasing()==settings::AntiAliasing::fxaa);renderer.execute(g_ready,sub_list);
    });
    frame_monitor::add(frame_monitor::PART_EXECUTE,(sched::now_seconds()-begin)*1000);
    metrics::executed(sched::now_seconds()-begin);
    shownAspect=readyAspect;g_ready.clear();g_readyValid=false;
}
void pglr_sync(){}
void pglr_target_stats(int *alive,unsigned *created,unsigned *reused,unsigned *retired)
{
    std::lock_guard<std::recursive_mutex> lock(gpu::mutex());gpu::renderer().target_stats(alive,created,retired);if(reused)*reused=0;
}
void pglr_display(uint32_t base,uint32_t,uint32_t,int x,int y,int width,int height)
{
    displayed=base;displayRectangle={{x,y},{(uint32_t)std::max(0,width),(uint32_t)std::max(0,height)}};
    haveDisplay=true;displayOn=true;show();
}
void pglr_display_enable(int enabled){displayOn=enabled!=0;show();}
void pglr_present_again(){show();}
#include "engine/pgl/native/pgl_record.inc"
}
