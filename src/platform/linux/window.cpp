#include <windows.h>
#include <SDL3/SDL.h>
#include "platform/window.h"
#include "platform/cockpit_osd.h"
#include "platform/debug_camera.h"
#include "platform/frame_monitor.h"
#include "platform/frame_step.h"
#include "platform/input_map.h"
#include "platform/log.h"
#include "platform/screenshot.h"
#include "platform/settings_menu.h"
#include "platform/song_osd.h"
#include "platform/system_menu.h"
#include "platform/texture_menu.h"
#include "platform/linux/host.h"
#include "platform/linux/video.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <climits>
#include <chrono>
#include <csignal>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <vector>
#include <unistd.h>

namespace window {
namespace {
SDL_Window *g_window;
std::vector<int> g_refreshRates{0}; // Zero selects the display default.
// One snapshot so the render thread never combines dimensions from different events.
std::atomic<uint64_t> g_pixelSize{(uint64_t{640} << 32) | 480};
std::atomic<int> g_desktopMillihz{0};
bool g_wayland=false; // Set before starting any render or input worker.
void set_pixel_size(int w, int h)
{
    if (w > 0 && h > 0)
        g_pixelSize.store((uint64_t{static_cast<uint32_t>(w)} << 32) | static_cast<uint32_t>(h));
}
void update_desktop_refresh()
{
    const auto *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_window));
    if (!mode) return;
    double hz = mode->refresh_rate_denominator > 0 && mode->refresh_rate_numerator > 0
        ? double(mode->refresh_rate_numerator) / mode->refresh_rate_denominator : mode->refresh_rate;
    if (hz > 0) {
        const int millihz = static_cast<int>(std::lround(hz * 1000));
        const int previous = g_desktopMillihz.exchange(millihz);
        if (previous && previous != millihz)
            pclog::write("display: Wayland refresh changed to %.3f Hz", hz);
    }
}
std::atomic<bool> g_closing{false}, g_focus{true};
volatile std::sig_atomic_t g_stopRequested=0;
volatile std::sig_atomic_t g_captureRequested=0;
void capture_signal(int){g_captureRequested=1;}
void stop_signal(int){g_stopRequested=1;}
std::atomic<uint8_t> g_keys[256], g_keyPressed[256], g_hotPressed[input_map::kHotkeyCount];
std::atomic<uint32_t> g_wheelUp{0}, g_wheelDown{0}, g_motionX{0}, g_motionY{0};
std::atomic<int> g_mode{(int)settings::DisplayMode::windowed}, g_request{-1};
std::atomic<void *> g_fullMonitor{nullptr};
std::mutex g_commandsMutex;
std::deque<std::function<void()>> g_commands;
bool g_relative;
settings::DisplayMode cur_mode() { return (settings::DisplayMode)g_mode.load(); }
void clear_keys() { for (auto &k:g_keys) k=0; for (auto &k:g_keyPressed) k=0; }
void update_mouse(HWND, bool)
{
    bool relative=g_focus && debug_camera::wants_mouse();
    if (relative!=g_relative) { SDL_SetWindowRelativeMouseMode(g_window,relative); g_relative=relative; }
    if (relative || cur_mode()!=settings::DisplayMode::windowed) SDL_HideCursor(); else SDL_ShowCursor();
}
#include "platform/window_hotkeys.inc"

void on_main(std::function<void()> fn)
{
    if (SDL_IsMainThread()) { fn(); return; }
    auto done=std::make_shared<std::promise<void>>(); auto wait=done->get_future();
    {
        std::lock_guard<std::mutex> lock(g_commandsMutex);
        if (g_closing) return;
        g_commands.emplace_back([fn=std::move(fn),done] { fn(); done->set_value(); });
    }
    wait.wait();
}
void key_event(int vk, bool down, bool repeat, SDL_Keymod mod)
{
    if (!vk || vk>=256) return;
    if (!down) { g_keys[vk]=0; return; }
    bool ctrl=(mod&SDL_KMOD_CTRL)!=0, alt=(mod&SDL_KMOD_ALT)!=0, shift=(mod&SDL_KMOD_SHIFT)!=0;
    if (alt && vk==VK_F4) { g_closing=true; return; }
    auto hot=[&](int h) { return input_map::is_hotkey(h,vk,ctrl,alt,shift); };
    const int first[]={input_map::kHotSettingsMenu,input_map::kHotPause,input_map::kHotResume,
        input_map::kHotFullscreen,input_map::kHotFrameMonitor,input_map::kHotDebugCamera,
        input_map::kHotFlickerCapture,input_map::kHotTrace,input_map::kHotFrameCapture,
        input_map::kHotTextureMenu,input_map::kHotTextureRefresh,input_map::kHotTextureToggle,input_map::kHotScreenshot};
    for (int h:first) if (hot(h)) { run_hotkey(g_window,h,repeat); return; }
    if (texture_menu::shown() && texture_menu::key(vk,repeat)) return;
    if (settings_menu::shown()) { settings_menu::key(vk,repeat); return; }
    if (hot(input_map::kHotSystemMenu)) { run_hotkey(g_window,input_map::kHotSystemMenu,repeat); return; }
    if (system_menu::shown()) { system_menu::key(vk,repeat); return; }
    for (int h=0; h<input_map::kHotkeyCount; ++h)
        if (panel_hotkey(h) && hot(h) && (!input_map::hotkey_shares_keys(h) || cockpit_osd::active())) {
            run_hotkey(g_window,h,repeat); return;
        }
    g_keys[vk]=1; if (!repeat) g_keyPressed[vk]=1;
}
void event(const SDL_Event &e)
{
    switch (e.type) {
    case SDL_EVENT_QUIT: g_closing=true; break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (e.window.windowID==SDL_GetWindowID(g_window)) g_closing=true;
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        if (e.window.windowID==SDL_GetWindowID(g_window)) set_pixel_size(e.window.data1,e.window.data2);
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        if (g_wayland) update_desktop_refresh();
        break;
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        if (g_wayland && e.window.windowID == SDL_GetWindowID(g_window))
            g_mode = (int)(e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN ? settings::DisplayMode::borderless : settings::DisplayMode::windowed);
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: g_focus=true; clear_keys(); break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: g_focus=false; clear_keys(); break;
    case SDL_EVENT_WINDOW_MINIMIZED: g_focus=false; break;
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
        key_event(linux_host::virtual_key(e.key.scancode),e.type==SDL_EVENT_KEY_DOWN,e.key.repeat,e.key.mod); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
        const int keys[]={0,VK_LBUTTON,VK_MBUTTON,VK_RBUTTON,VK_XBUTTON1,VK_XBUTTON2};
        if (e.button.button<6 && g_focus) {
            auto key=keys[e.button.button]; bool down=e.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
            g_keys[key]=down; if(down) g_keyPressed[key]=1;
        }
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        if(g_focus) { if(e.wheel.y>0) g_wheelUp+=(uint32_t)e.wheel.y; else g_wheelDown+=(uint32_t)-e.wheel.y; }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if(g_focus) {g_motionX+=(uint32_t)(int32_t)e.motion.xrel;g_motionY+=(uint32_t)(int32_t)e.motion.yrel;}
        break;
    }
}
}
bool create(const char *title)
{
    linux_host::set_close_handler([]{g_closing=true;});
    std::signal(SIGINT,stop_signal);std::signal(SIGTERM,stop_signal);
    std::signal(SIGUSR1,capture_signal);
    if(!linux_host::init_video()) {pclog::write("SDL video: %s",SDL_GetError());return false;}
    g_wayland = std::strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0;
    auto display=SDL_GetPrimaryDisplay();
    auto desktop=SDL_GetDesktopDisplayMode(display);
    if(!desktop){pclog::write("SDL display mode: %s",SDL_GetError());return false;}
    const auto &d = settings::display();
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN;
    if (g_wayland) {
        flags |= SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        if (d.mode != settings::DisplayMode::windowed) flags |= SDL_WINDOW_FULLSCREEN;
    }
    g_window=SDL_CreateWindow(title,g_wayland ? d.windowW : desktop->w,g_wayland ? d.windowH : desktop->h,flags);
    if(!g_window) {pclog::write("SDL window: %s",SDL_GetError());return false;}
    if (g_wayland) {
        SDL_SetWindowMinimumSize(g_window,320,240);
        g_mode = static_cast<int>(SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN
            ? settings::DisplayMode::borderless : settings::DisplayMode::windowed);
    } else {
        apply_mode(settings::DisplayMode::fullscreen);
    }
    int w,h;
    if (!SDL_GetWindowSizeInPixels(g_window,&w,&h)) return false;
    set_pixel_size(w,h);
    if (g_wayland) {
        update_desktop_refresh();
        pclog::write("display: Wayland, %s, %d x %d",SDL_GetDisplayName(display),w,h);
        return true;
    }
    int count = 0;
    auto modes = SDL_GetFullscreenDisplayModes(display, &count);
    for (int i = 0; i < count; ++i) {
        if (modes[i]->w == w && modes[i]->h == h && modes[i]->refresh_rate > 0)
            g_refreshRates.push_back((int)std::lround(modes[i]->refresh_rate));
    }
    SDL_free(modes);
    std::sort(g_refreshRates.begin(), g_refreshRates.end());
    g_refreshRates.erase(std::unique(g_refreshRates.begin(), g_refreshRates.end()), g_refreshRates.end());
    pclog::write("display: KMS/DRM, %s, %d x %d",SDL_GetDisplayName(display),w,h);
    SDL_HideCursor();return true;
}
HWND handle() {return g_window;}
bool uses_wayland() {return g_wayland;}
double desktop_refresh_hz()
{
    const int rate = g_desktopMillihz.load();
    return rate > 0 ? rate / 1000.0 : 60.0;
}
int next_refresh_rate(int rate, int direction)
{
    if (direction > 0) {
        auto next = std::upper_bound(g_refreshRates.begin(), g_refreshRates.end(), rate);
        return next == g_refreshRates.end() ? rate : *next;
    }
    auto current = std::lower_bound(g_refreshRates.begin(), g_refreshRates.end(), rate);
    return current == g_refreshRates.begin() ? rate : *std::prev(current);
}
int run_message_loop()
{
    double limit=0;
    if(auto value=getenv("GT3PC_RUN_FOR"))limit=strtod(value,nullptr);
    const auto started=std::chrono::steady_clock::now();bool capture=false;
    struct Pulse {double at;int key;bool down=false,up=false;};
    std::vector<Pulse> pulses;
    if(limit>0)if(auto value=getenv("GT3PC_TEST_KEYS")){
        std::string sequence=value;size_t at=0;
        while(at<sequence.size()){
            auto end=sequence.find(',',at);auto part=sequence.substr(at,end==sequence.npos?end:end-at);
            auto split=part.find(':');
            if(split!=part.npos){auto code=SDL_GetScancodeFromName(part.substr(split+1).c_str());
                int key=linux_host::virtual_key(code);if(key)pulses.push_back({strtod(part.c_str(),nullptr),key});}
            if(end==sequence.npos)break;at=end+1;
        }
    }
    pclog::write("window: loop started (pid %ld, limit %.1f)",(long)getpid(),limit);
    while(!g_closing) {
        if(g_stopRequested){g_closing=true;break;}
        if(g_captureRequested){g_captureRequested=0;screenshot::request();}
        SDL_PumpEvents();
        SDL_Event e;
        // Controllers have their own consumer. Do not remove their events
        // while processing the keyboard/window queue on SDL's main thread.
        while(SDL_PeepEvents(&e,1,SDL_GETEVENT,SDL_EVENT_FIRST,SDL_EVENT_JOYSTICK_AXIS_MOTION-1)>0) event(e);
        std::deque<std::function<void()>> commands;
        {std::lock_guard<std::mutex> lock(g_commandsMutex);commands.swap(g_commands);}
        for(auto &command:commands) command();
        settings::DisplayMode requested;
        if (take_mode_request(&requested) && g_wayland) {
            if (requested != settings::DisplayMode::windowed && mode() == settings::DisplayMode::windowed) {
                int w,h;
                if (SDL_GetWindowSize(g_window,&w,&h)) settings::save_window(INT_MIN,INT_MIN,w,h);
            }
            apply_mode(requested);
        }
        if(limit>0){
            double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
            for(auto &pulse:pulses){
                if(!pulse.down && elapsed>=pulse.at){key_event(pulse.key,true,false,SDL_KMOD_NONE);pulse.down=true;}
                if(pulse.down && !pulse.up && elapsed>=pulse.at+0.2){key_event(pulse.key,false,false,SDL_KMOD_NONE);pulse.up=true;}
            }
            if(!capture && getenv("GT3PC_CAPTURE_ON_EXIT") && elapsed>=std::max(0.0,limit-2.0)){
                screenshot::request();capture=true;
            }
            if(elapsed>=limit)g_closing=true;
        }
        update_mouse(g_window,false);
        SDL_Delay(2);
    }
    // Finish requests already queued so another thread cannot remain
    // blocked on a window operation while shutdown joins it.
    std::deque<std::function<void()>> commands;
    {std::lock_guard<std::mutex> lock(g_commandsMutex);commands.swap(g_commands);}
    for(auto &command:commands) command();
    pclog::write("window: message loop stopped");
    if(mode()==settings::DisplayMode::windowed) {
        int w,h;
        if (SDL_GetWindowSize(g_window,&w,&h)) settings::save_window(INT_MIN,INT_MIN,w,h);
    }
    return 0;
}
void client_size(int *w,int *h)
{
    const auto size = g_pixelSize.load();
    *w = int(size >> 32);
    *h = int(uint32_t(size));
}
bool closing() {return g_closing;}
bool active() {return g_focus && !g_closing;}
bool key_down(int key)
{
    if(!active()) return false;
    if(key==VK_SHIFT) return g_keys[VK_LSHIFT]||g_keys[VK_RSHIFT];
    if(key==VK_CONTROL) return g_keys[VK_LCONTROL]||g_keys[VK_RCONTROL];
    if(key==VK_MENU) return g_keys[VK_LMENU]||g_keys[VK_RMENU];
    return key>=0 && key<256 && g_keys[key];
}
bool take_key_press(int key) {return key>=0 && key<256 && g_keyPressed[key].exchange(0) && active();}
bool take_hotkey(int h) {return h>=0 && h<input_map::kHotkeyCount && g_hotPressed[h].exchange(0) && active();}
void press_hotkey(int h)
{
    on_main([h] {
        if(h<0 || h>=input_map::kHotkeyCount) return;
        if(panel_hotkey(h) && (settings_menu::shown()||system_menu::shown())) return;
        if(h==input_map::kHotSystemMenu) settings_menu::hide();
        run_hotkey(g_window,h,false);
    });
}
void mouse_wheel(uint32_t *up,uint32_t *down) {*up=g_wheelUp;*down=g_wheelDown;}
void mouse_motion(uint32_t *x,uint32_t *y) {*x=g_motionX;*y=g_motionY;}
settings::DisplayMode mode() {return cur_mode();}
bool take_mode_request(settings::DisplayMode *m) {int v=g_request.exchange(-1);if(v<0)return false;*m=(settings::DisplayMode)v;return true;}
void request_mode(settings::DisplayMode m) {g_request=(int)m;}
void apply_mode(settings::DisplayMode m)
{
    on_main([m] {
        if (g_wayland) {
            const bool fullscreen = m != settings::DisplayMode::windowed;
            if (!SDL_SetWindowFullscreen(g_window, fullscreen))
                pclog::write("Wayland fullscreen: %s",SDL_GetError());
            return;
        }
        auto &d=settings::display();
        const auto display = SDL_GetDisplayForWindow(g_window);
        const auto desktop = SDL_GetDesktopDisplayMode(display);
        const SDL_DisplayMode *mode = nullptr;
        SDL_DisplayMode closest;
        if (desktop && ((d.width > 0 && d.height > 0) || d.refresh > 0)) {
            const bool use_size = d.width > 0 && d.height > 0;
            if (SDL_GetClosestFullscreenDisplayMode(display, use_size ? d.width : desktop->w,
                    use_size ? d.height : desktop->h, (float)d.refresh, false, &closest))
                mode = &closest;
            else
                pclog::write("KMS mode unavailable: %s; using desktop mode", SDL_GetError());
        }
        if (!SDL_SetWindowFullscreenMode(g_window, mode))
            pclog::write("SDL fullscreen mode: %s", SDL_GetError());
        if(!SDL_SetWindowFullscreen(g_window,true))
            pclog::write("SDL fullscreen: %s",SDL_GetError());
        g_mode=(int)settings::DisplayMode::fullscreen;
    });
}
HWND create_screen(int x,int y,int w,int h)
{
    SDL_Window *screen=nullptr;
    on_main([&] {
        auto props=SDL_CreateProperties();
        SDL_SetStringProperty(props,SDL_PROP_WINDOW_CREATE_TITLE_STRING,"Open Tourist 3");
        SDL_SetNumberProperty(props,SDL_PROP_WINDOW_CREATE_X_NUMBER,x);
        SDL_SetNumberProperty(props,SDL_PROP_WINDOW_CREATE_Y_NUMBER,y);
        SDL_SetNumberProperty(props,SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER,w);
        SDL_SetNumberProperty(props,SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER,h);
        SDL_SetBooleanProperty(props,SDL_PROP_WINDOW_CREATE_VULKAN_BOOLEAN,true);
        SDL_SetBooleanProperty(props,SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN,true);
        screen=SDL_CreateWindowWithProperties(props);SDL_DestroyProperties(props);
    });
    return screen;
}
void destroy_screen(HWND screen) {on_main([screen] {SDL_DestroyWindow((SDL_Window *)screen);});}
void set_full_monitor(void *monitor) {g_fullMonitor=monitor;}
void activate() {on_main([] {SDL_RaiseWindow(g_window);});}
}
namespace linux_host {
void on_main(std::function<void()> fn){window::on_main(std::move(fn));}
}
