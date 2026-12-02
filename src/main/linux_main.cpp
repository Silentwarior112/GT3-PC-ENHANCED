#include "platform/linux/kms_scanout.h"
#include <windows.h>
#include <SDL3/SDL.h>
#include "pc_static_init.h"
#include "platform/audio.h"
#include "platform/crash.h"
#include "platform/gamepad.h"
#include "platform/gpu.h"
#include "platform/heap_arena.h"
#include "platform/log.h"
#include "platform/overlay.h"
#include "platform/png_image.h"
#include "platform/linux/host.h"
#include "platform/paths.h"
#include "platform/play_time.h"
#include "platform/scheduler.h"
#include "platform/settings.h"
#include "platform/system_menu.h"
#include "platform/window.h"
#include "engine/media/native/still_cache.h"
#include "engine/pgl/native/pgl_bridge.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>
#include <poll.h>
#include <sys/syscall.h>
#include <unistd.h>

int gt3_main(int,char **);
namespace {
int exit_status=EXIT_FAILURE;
std::atomic<int> replay_status{0};
int video_info()
{
    bool kms=false,other=false;
    puts("GT3 PC native Linux video backends:");
    for(int i=0;i<SDL_GetNumVideoDrivers();i++){
        auto driver=SDL_GetVideoDriver(i);printf("  %s\n",driver);
        if(strcmp(driver,"kmsdrm")==0)kms=true;else other=true;
    }
    std::ifstream active("/sys/class/tty/tty0/active");std::string terminal;
    if(active>>terminal)printf("Active console: %s\n",terminal.c_str());
    std::error_code ec;
    for(auto &entry:std::filesystem::directory_iterator("/dev/dri",ec)){
        if(entry.path().filename().string().compare(0,4,"card")==0)
            printf("DRM device: %s (%s)\n",entry.path().c_str(),access(entry.path().c_str(),R_OK|W_OK)==0?"read/write access":"no read/write access");
    }
    puts("Run from an active text console with DRM master and input-device access.");
    return kms && !other?0:1;
}
void game_main(void *replay)
{
    char arg0[]="cdrom0:\\CORE.GT3;1";
    char option[]="--test-replay";
    char *argv[]={arg0,replay ? option : nullptr,static_cast<char *>(replay),nullptr};
    pc_run_static_inits();
    int code=gt3_main(replay ? 3 : 1,argv);
    if(replay)replay_status.store(code);
    pclog::write("game: main returned %d",code);
    PostMessageW(window::handle(),WM_CLOSE,0,0);
}
void wait_previous(int argc,char **argv)
{
    for(int i=1;i+1<argc;i++)if(strcmp(argv[i],"--restart-after")==0){
        int fd=(int)syscall(SYS_pidfd_open,atoi(argv[i+1]),0);
        if(fd>=0){pollfd p{fd,POLLIN,0};poll(&p,1,15000);close(fd);}break;
    }
}
void restart(int argc,char **argv)
{
    std::vector<std::string> args;
    for(int i=0;i<argc;i++){
        if(strcmp(argv[i],"--restart-after")==0){++i;continue;}
        if(strcmp(argv[i],"--new-game")!=0)args.emplace_back(argv[i]);
    }
    if(system_menu::restart_as_new_game())args.emplace_back("--new-game");
    args.emplace_back("--restart-after");args.push_back(std::to_string(getpid()));
    std::vector<char *> values;for(auto &arg:args)values.push_back(arg.data());values.push_back(nullptr);
    if(fork()==0){execv("/proc/self/exe",values.data());_exit(127);}
}
void renderer_test()
{
    pglr_init();
    pglr_begin_frame();pglr_target(0,64,0,64,64);
    pglr_ad(0x1a,1);                         // PRMODECONT
    pglr_ad(0x4c,1ull<<16);                 // FRAME: 64 pixels wide, CT32
    pglr_ad(0x18,0);                        // XYOFFSET
    pglr_ad(0x40,(63ull<<16)|(63ull<<48));   // SCISSOR
    pglr_ad(0x47,2);                        // TEST: no alpha/depth rejection
    pglr_ad(0x4e,1ull<<32);                 // ZBUF: no depth writes
    pglr_ad(0x46,1);                        // COLCLAMP
    pgl::prim::GsVertex vertices[2]{};
    vertices[0].x=vertices[0].y=8*16;vertices[1].x=vertices[1].y=48*16;
    for(auto &v:vertices){v.rgba=0x80463c28;v.f=255;v.kick=true;}
    pglr_prim(6,vertices,2,0);
    uint32_t gsPixel=0;pglr_readback(0,64,0,16,16,1,1,&gsPixel,nullptr,0,0);
    pglr_end_frame();pglr_kick();pglr_sync();
    pclog::write("renderer test: GS sprite pixel 0x%08x",gsPixel);
    if((gsPixel&0x00ffffff)!=0x00463c28)pclog::fatal("renderer test: game sprite shader output is incorrect");
    auto backbuffer=gpu::backbuffer();const float clear[]={0.04f,0.08f,0.15f,1.0f};
#if defined(GT3PC_NATIVE_VULKAN)
    gpu::clear(clear);
#else
    gpu::context()->ClearRenderTargetView(backbuffer,clear);
#endif
    if(!overlay::begin())pclog::fatal("renderer test: overlay initialization failed");
    overlay::rect(32,32,440,100,overlay::rgba(20,40,70,255));
    overlay::text(48,55,3,"GT3 PC / NATIVE LINUX",overlay::rgba(240,245,255,255));
    overlay::end(backbuffer);
    unsigned width,height;
#if defined(GT3PC_NATIVE_VULKAN)
    int outputWidth,outputHeight;gpu::backbuffer_size(&outputWidth,&outputHeight);
    width=outputWidth;height=outputHeight;auto pixels=gpu::capture();
#else
    ID3D11Resource *resource=nullptr;ID3D11Texture2D *texture=nullptr,*staging=nullptr;
    backbuffer->GetResource(&resource);resource->QueryInterface(__uuidof(ID3D11Texture2D),(void **)&texture);resource->Release();
    D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
    if(FAILED(gpu::device()->CreateTexture2D(&desc,nullptr,&staging)))pclog::fatal("renderer test: could not create readback texture");
    gpu::context()->CopyResource(staging,texture);texture->Release();D3D11_MAPPED_SUBRESOURCE map{};
    if(FAILED(gpu::context()->Map(staging,0,D3D11_MAP_READ,0,&map)))pclog::fatal("renderer test: could not map readback texture");
    std::vector<uint8_t> pixels((size_t)desc.Width*desc.Height*4);
    for(unsigned y=0;y<desc.Height;y++)memcpy(pixels.data()+(size_t)y*desc.Width*4,(const char *)map.pData+(size_t)y*map.RowPitch,desc.Width*4);
    gpu::context()->Unmap(staging,0);staging->Release();
    width=desc.Width;height=desc.Height;
#endif
    std::filesystem::create_directories(paths::screenshots_dir());
    auto file=paths::screenshots_dir()+"renderer-test.png";
    png_image::encode_file(linux_host::wide(file),pixels.data(),width,height);
    auto pixel=pixels.data()+((size_t)110*width+40)*4;
    pclog::write("renderer test: panel pixel %u,%u,%u; capture %s",pixel[0],pixel[1],pixel[2],file.c_str());
    if(abs((int)pixel[0]-20)>1 || abs((int)pixel[1]-40)>1 || abs((int)pixel[2]-70)>1)
        pclog::fatal("renderer test: overlay shader output did not match the expected panel colour");
    gpu::present();
    pclog::write("renderer test: shaders compiled and a frame presented through Vulkan");
    PostMessageW(window::handle(),WM_CLOSE,0,0);
}
}
int main(int argc,char **argv)
{
    bool test=false;
    char *replay=nullptr;
    for(int i=1;i<argc;i++){
        if(strcmp(argv[i],"--help")==0){puts("GT3 PC (native Linux, KMS/DRM only)\nRun from an active text console with DRM master and input-device access.\n  --data <folder>       installed game data\n  --shared <folder>     settings directory\n  --new-game            skip save autoload\n  --video-info          list built video backends and DRM devices\n  --renderer-test       compile shaders and present a KMS test frame\n  --test-replay <file>  play a recorded replay from the disc\n  --run-for <seconds>   close after a bounded test run\n  --capture-on-exit     request a screenshot before the test ends");return 0;}
        if(strcmp(argv[i],"--test-replay")==0){
            if(i+1==argc || !argv[i+1][0] || argv[i+1][0]=='-'){fputs("--test-replay requires a disc file\n",stderr);return 2;}
            replay=argv[++i];
            continue;
        }
        if(strcmp(argv[i],"--video-info")==0)return video_info();
        if(strcmp(argv[i],"--renderer-test")==0)test=true;
        if(strcmp(argv[i],"--run-for")==0 && i+1<argc)setenv("GT3PC_RUN_FOR",argv[++i],1);
        if(strcmp(argv[i],"--capture-on-exit")==0)setenv("GT3PC_CAPTURE_ON_EXIT","1",1);
        if(strcmp(argv[i],"--test-keys")==0 && i+1<argc)setenv("GT3PC_TEST_KEYS",argv[++i],1);
    }
    linux_host::configure_kms_scanout();
    // Native workers live until process exit. A library calling exit()
    // must not destroy condition variables while those workers wait on them.
    std::atexit([]{std::_Exit(exit_status);});
    wait_previous(argc,argv);crash::install();
    bool data=paths::init(argc,argv);
    if(!data && !test){fprintf(stderr,"%s\n",paths::init_error().c_str());return 1;}
    std::error_code ec;std::filesystem::rename(paths::game_dir()+"gt3pc.log",paths::game_dir()+"gt3pc.prev.log",ec);
    pclog::open((paths::game_dir()+"gt3pc.log").c_str());pclog::write("Gran Turismo 3 A-Spec (native Linux)");
    uint32_t heapSize;heap_arena(&heapSize);
    for(int i=1;i<argc;i++)if(strcmp(argv[i],"--new-game")==0)system_menu::set_new_game_run();
    settings::load();sched::init();
    if(!test){play_time::start();gt3media::still_cache_prepare();}
    if(!window::create("Gran Turismo 3 A-Spec"))pclog::fatal("Could not open the KMS/DRM display: %s. Run from an active text console with DRM master and input-device access.",SDL_GetError());
    if(!gpu::init(window::handle()))pclog::fatal("could not initialize the native Vulkan renderer");
    std::thread diagnostic;
    if(test)diagnostic=std::thread(renderer_test);
    else {gamepad::init();audio::init();sched::start_main_thread(game_main,replay,1,16*1024*1024);}
    int code=window::run_message_loop();
    if(!code && replay)code=replay_status.load();
    if(test)diagnostic.join();
    else {gamepad::shutdown();audio::shutdown();play_time::stop();}
    if(system_menu::restart_requested())restart(argc,argv);
#if defined(GT3PC_NATIVE_VULKAN)
    // Game workers live until process exit. Finish their GPU work and keep
    // them outside Vulkan while exit handlers tear down the driver and layers.
    std::lock_guard<std::recursive_mutex> stopRendering(gpu::mutex());
    gpu::vk_context().wait_idle();
#endif
    pclog::close();fflush(nullptr);exit_status=code;std::exit(code);
}
