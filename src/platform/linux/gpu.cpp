#include "platform/gpu.h"
#include "platform/frame_monitor.h"
#include "platform/frame_pacing.h"
#include "platform/fpu.h"
#include "platform/log.h"
#include "platform/scheduler.h"
#include "platform/settings.h"
#include "platform/window.h"
#include "platform/linux/host.h"
#include <SDL3/SDL.h>
#include <d3dcompiler.h>
#include <dxgi1_3.h>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace gpu {
namespace {
ID3D11Device *g_device;
ID3D11DeviceContext *g_context;
IDXGIFactory2 *g_factory;
IDXGIAdapter *g_adapter;
IDXGISwapChain1 *g_swap;
ID3D11RenderTargetView *g_rtv;
int g_width,g_height,g_interval,g_vsync=-1;
void (*g_guard)();
double g_lastPresent,g_presentWait;
struct Screen {
    SDL_DisplayID id=0;SDL_Rect bounds{};HWND window=nullptr;
    IDXGISwapChain1 *swap=nullptr;ID3D11RenderTargetView *target=nullptr;
    int width=0,height=0;
};
std::vector<Screen> g_extra;
std::vector<int> g_canvasX,g_canvasW;
bool g_span=false;
int g_canvasWidth=0;
std::atomic<uint64_t> g_splitUntil{0};
uint64_t g_nextScreenCheck=0;
std::atomic<double> g_refresh{60.0};
std::atomic<uint64_t> g_nextRefreshCheck{0};
void guard() {if(g_guard)g_guard();}
DXGI_SWAP_CHAIN_DESC1 swap_desc()
{
    DXGI_SWAP_CHAIN_DESC1 desc{};desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
    desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;desc.Scaling=DXGI_SCALING_STRETCH;
    desc.AlphaMode=DXGI_ALPHA_MODE_IGNORE;return desc;
}
void close_screen(Screen &s)
{
    g_context->OMSetRenderTargets(0,nullptr,nullptr);
    if(s.target)s.target->Release();if(s.swap)s.swap->Release();
    if(s.window)window::destroy_screen(s.window);
}
void screens()
{
    auto now=GetTickCount64();if(now<g_nextScreenCheck)return;g_nextScreenCheck=now+500;
    struct Display {SDL_DisplayID id;SDL_Rect bounds;std::string name;};
    std::vector<Display> displays;SDL_DisplayID primary=0;
    linux_host::on_main([&]{
        primary=SDL_GetDisplayForWindow((SDL_Window *)window::handle());
        int count=0;auto ids=SDL_GetDisplays(&count);
        for(int i=0;ids && i<count;i++){SDL_Rect bounds{};SDL_GetDisplayBounds(ids[i],&bounds);
            auto name=SDL_GetDisplayName(ids[i]);displays.push_back({ids[i],bounds,name?name:""});}
        SDL_free(ids);
    });
    std::vector<Display> wanted;g_span=false;
    auto &display=settings::display();
    if(window::mode()!=settings::DisplayMode::windowed && display.spanMonitors[0]){
        std::string selected=std::string(",")+display.spanMonitors+",";
        for(size_t i=0;i<displays.size();i++){
            auto &d=displays[i];auto index=std::to_string(i+1);
            if(d.id!=primary && (selected.find(","+d.name+",")!=selected.npos ||
                selected.find(","+index+",")!=selected.npos || selected.find(",DISPLAY"+index+",")!=selected.npos))wanted.push_back(d);
        }
        g_span=!wanted.empty();
    }else if(now<g_splitUntil.load()){
        for(auto &d:displays)if(d.id!=primary){
            if(wanted.empty())wanted.push_back(d);
            if(display.splitMonitor[0] && d.name==display.splitMonitor){wanted.assign(1,d);break;}
        }
    }
    for(auto it=g_extra.begin();it!=g_extra.end();){
        bool keep=std::any_of(wanted.begin(),wanted.end(),[&](auto &d){return d.id==it->id;});
        if(!keep){close_screen(*it);it=g_extra.erase(it);}else ++it;
    }
    for(auto &d:wanted){
        if(std::any_of(g_extra.begin(),g_extra.end(),[&](auto &s){return s.id==d.id;}))continue;
        Screen s;s.id=d.id;s.bounds=d.bounds;
        s.window=window::create_screen(d.bounds.x,d.bounds.y,d.bounds.w,d.bounds.h);
        auto desc=swap_desc();ID3D11Texture2D *texture=nullptr;
        if(!s.window || FAILED(g_factory->CreateSwapChainForHwnd(g_device,s.window,&desc,nullptr,nullptr,&s.swap))
           || FAILED(s.swap->GetBuffer(0,__uuidof(ID3D11Texture2D),(void **)&texture))){close_screen(s);continue;}
        D3D11_TEXTURE2D_DESC tex;texture->GetDesc(&tex);s.width=(int)tex.Width;s.height=(int)tex.Height;
        auto hr=g_device->CreateRenderTargetView(texture,nullptr,&s.target);texture->Release();
        if(FAILED(hr)){close_screen(s);continue;}g_extra.push_back(s);
    }
    std::vector<std::pair<int,int>> order;int primaryX=0;
    for(auto &d:displays)if(d.id==primary)primaryX=d.bounds.x;
    order.emplace_back(primaryX,0);
    for(size_t i=0;i<g_extra.size();i++)order.emplace_back(g_span?g_extra[i].bounds.x:primaryX+(int)i+1,(int)i+1);
    if(g_span)std::sort(order.begin(),order.end());
    g_canvasX.assign(order.size(),0);g_canvasW.assign(order.size(),g_width);g_canvasWidth=0;
    for(auto [x,i]:order){
        int width=i?(int)((double)g_extra[i-1].width*g_height/std::max(1,g_extra[i-1].height)):g_width;
        g_canvasX[i]=g_canvasWidth;g_canvasW[i]=width;g_canvasWidth+=width;
    }
}
bool make_backbuffer()
{
    ID3D11Texture2D *texture=nullptr;
    if(FAILED(g_swap->GetBuffer(0,__uuidof(ID3D11Texture2D),(void **)&texture)))return false;
    D3D11_TEXTURE2D_DESC desc;texture->GetDesc(&desc);
    g_width=(int)desc.Width;g_height=(int)desc.Height;
    auto hr=g_device->CreateRenderTargetView(texture,nullptr,&g_rtv);texture->Release();
    return SUCCEEDED(hr);
}
void resize(int w,int h)
{
    g_nextScreenCheck=0;
    if(g_rtv){g_context->OMSetRenderTargets(0,nullptr,nullptr);g_rtv->Release();g_rtv=nullptr;}
    if(FAILED(g_swap->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,0)) || !make_backbuffer())
        pclog::fatal("Vulkan: could not resize the back buffer to %d x %d",w,h);
}
ID3DBlob *compile(const char *name,const char *source,const char *entry,const char *profile)
{
    fpu::DefaultFpuMode normal;
    ID3DBlob *code=nullptr,*errors=nullptr;
    auto hr=D3DCompile(source,strlen(source),name,nullptr,nullptr,entry,profile,0,0,&code,&errors);
    if(FAILED(hr))pclog::fatal("shader %s (%s): %s",name,entry,errors?(const char *)errors->GetBufferPointer():"compiler failed");
    if(errors)errors->Release();return code;
}
}
bool init(HWND window)
{
    fpu::DefaultFpuMode normal;
    setenv("DXVK_WSI_DRIVER","SDL3",1);
    if(FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory2),(void **)&g_factory)))return false;
    D3D_FEATURE_LEVEL level;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
                              &g_device,&level,&g_context)))return false;
    g_factory->EnumAdapters(0,&g_adapter);
    auto desc=swap_desc();
    if(FAILED(g_factory->CreateSwapChainForHwnd(g_device,window,&desc,nullptr,nullptr,&g_swap)))return false;
    pclog::write("graphics: DXVK Native / Vulkan, feature level %x",(unsigned)level);
    return make_backbuffer();
}
ID3D11Device *device(){return g_device;}
ID3D11DeviceContext *context(){guard();return g_context;}
IDXGIAdapter *adapter(){return g_adapter;}
void set_context_guard(void (*fn)()){g_guard=fn;}
ID3D11RenderTargetView *backbuffer()
{
    guard();fpu::DefaultFpuMode normal;
    settings::DisplayMode m;
    if(window::take_mode_request(&m))window::apply_mode(m);
    int w,h;window::client_size(&w,&h);
    if(w>0 && h>0 && (w!=g_width || h!=g_height))resize(w,h);
    screens();
    int vsync=settings::vsync();
    if(vsync!=g_vsync){g_vsync=vsync;g_interval=vsync>0?1:0;
        IDXGIDevice1 *device=nullptr;
        if(SUCCEEDED(g_device->QueryInterface(__uuidof(IDXGIDevice1),(void **)&device))){device->SetMaximumFrameLatency(std::max(1,vsync));device->Release();}}
    return g_rtv;
}
void backbuffer_size(int *w,int *h){*w=g_width;*h=g_height;}
void leave_fullscreen(){window::request_mode(settings::DisplayMode::borderless);}
int screen_count(){return 1+(int)g_extra.size();}
ID3D11RenderTargetView *screen_backbuffer(int i){return i==0?backbuffer():i>0 && (size_t)i<=g_extra.size()?g_extra[i-1].target:nullptr;}
void screen_size(int i,int *w,int *h){if(i>0 && (size_t)i<=g_extra.size()){*w=g_extra[i-1].width;*h=g_extra[i-1].height;}else backbuffer_size(w,h);}
void canvas_size(int *w,int *h){*w=g_canvasWidth?g_canvasWidth:g_width;*h=g_height;}
void canvas_rect(int i,int *x,int *w){*x=i>=0 && (size_t)i<g_canvasX.size()?g_canvasX[i]:0;*w=i>=0 && (size_t)i<g_canvasW.size()?g_canvasW[i]:g_width;}
bool span_active(){return g_span && !g_extra.empty();}
void want_split_screen(){g_splitUntil=GetTickCount64()+4000;}
void present()
{
    guard();fpu::DefaultFpuMode normal;
    frame_monitor::present_begin();
    auto start=sched::now_seconds();
    sched::run_outside([](void *){
        for(auto &s:g_extra)s.swap->Present(0,0);
        auto hr=g_swap->Present(g_interval,0);
        if(FAILED(hr))pclog::fatal("Vulkan present failed: 0x%08x",(unsigned)hr);
    },nullptr);
    g_lastPresent=sched::now_seconds();g_presentWait+=g_lastPresent-start;
    frame_monitor::presented();
}
void set_present_interval(int v){g_interval=v;}
void present_info(int *interval,bool *tearing,bool *exclusive)
{*interval=g_interval;*tearing=g_interval==0;*exclusive=window::mode()==settings::DisplayMode::fullscreen;}
double refresh_hz()
{
    auto now=GetTickCount64(),next=g_nextRefreshCheck.load();
    if(now>=next && g_nextRefreshCheck.compare_exchange_strong(next,now+2000))linux_host::on_main([]{
        auto display=SDL_GetDisplayForWindow((SDL_Window *)window::handle());
        auto mode=SDL_GetCurrentDisplayMode(display);g_refresh=mode && mode->refresh_rate>0?mode->refresh_rate:60.0;
    });
    return g_refresh;
}
ID3D11VertexShader *compile_vs(const char *name,const char *source,const char *entry,ID3DBlob **bytecode)
{
    auto code=compile(name,source,entry,"vs_4_0");ID3D11VertexShader *shader=nullptr;
    if(FAILED(g_device->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader)))
        pclog::fatal("Vulkan: cannot create vertex shader %s",entry);
    if(bytecode)*bytecode=code;else code->Release();return shader;
}
ID3D11PixelShader *compile_ps(const char *name,const char *source,const char *entry)
{
    auto code=compile(name,source,entry,"ps_4_0");ID3D11PixelShader *shader=nullptr;
    if(FAILED(g_device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader)))
        pclog::fatal("Vulkan: cannot create pixel shader %s",entry);
    code->Release();return shader;
}
}
namespace pacing {
bool high_refresh(){return gpu::refresh_hz()>61.0;}
double refresh_hz(){return gpu::refresh_hz();}
void set_vsync(bool on){gpu::set_present_interval(on?1:0);}
double last_present_time(){return gpu::g_lastPresent;}
double present_wait_total(){return gpu::g_presentWait;}
void output_size(int *w,int *h){gpu::backbuffer_size(w,h);}
int screen_count(){return gpu::screen_count();}
void canvas_size(int *w,int *h){gpu::canvas_size(w,h);}
void canvas_rect(int i,int *x,int *w){gpu::canvas_rect(i,x,w);}
bool span_active(){return gpu::span_active();}
void want_split_screen(){gpu::want_split_screen();}
}
