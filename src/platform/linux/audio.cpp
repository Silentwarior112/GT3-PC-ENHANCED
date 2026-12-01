#include "platform/audio.h"
#include "platform/frame_step.h"
#include "platform/log.h"
#include "platform/scheduler.h"
#include "platform/settings.h"
#include "engine/sound/native/sound_native.h"
#include <windows.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

namespace audio {
namespace {
constexpr int kRate=48000,kMaxFrames=16384;
constexpr float kMasterGain=0.63f,kDcPole=0.9995f,kLimit=1.0f,kLimitRelease=2.08e-4f;
constexpr float kVolumeGlide=0.005f,kPauseFade=1.0f/240.0f;
std::atomic<float> g_volume{1.0f};
std::atomic<bool> g_quit{false},g_playing{false};
std::atomic<double> g_latency{0};
std::thread g_thread;
bool g_sdlReady;
#include "platform/audio_stage.inc"
void trace(const char *line){pclog::write("%s",line);}
void run()
{
    SDL_AudioStream *stream=nullptr;int generation=-1,block=240;
    std::vector<float> mix(2*kMaxFrames);
    double nextSilent=sched::now_seconds(),retry=0;
    while(!g_quit) {
        auto now=sched::now_seconds();int gen=settings::audio_generation();
        if(gen!=generation){if(stream)SDL_DestroyAudioStream(stream);stream=nullptr;generation=gen;retry=0;g_playing=false;}
        if(!stream && g_sdlReady && now>=retry) {
            block=std::clamp((int)std::ceil(settings::audio_buffer_ms()*48),48,960);
            char period[32];snprintf(period,sizeof(period),"%d",block);SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES,period);
            SDL_AudioSpec spec{SDL_AUDIO_F32,2,kRate};
            stream=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
            if(stream && !SDL_ResumeAudioStreamDevice(stream)){SDL_DestroyAudioStream(stream);stream=nullptr;}
            if(stream){
                int hardware=0;SDL_AudioSpec actual{};
                SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream),&actual,&hardware);
                g_latency=1000.0*(2.0*block/kRate+(actual.freq>0?(double)hardware/actual.freq:0));
                snd_native_set_output_latency((int)(g_latency*48));g_playing=true;
                pclog::write("audio: SDL / %s, %.1f ms queued and device latency",SDL_GetCurrentAudioDriver(),g_latency.load());
            }else{retry=now+2;pclog::write("audio: %s; retrying in two seconds",SDL_GetError());}
        }
        if(stream) {
            int queued=SDL_GetAudioStreamQueued(stream);
            if(queued<0){SDL_DestroyAudioStream(stream);stream=nullptr;g_playing=false;retry=now+2;continue;}
            int frames=queued/(2*(int)sizeof(float));
            while(frames<2*block && !g_quit) {
                g_stage.render(mix.data(),block,now+(double)frames/kRate);
                if(!SDL_PutAudioStreamData(stream,mix.data(),block*2*sizeof(float))){
                    SDL_DestroyAudioStream(stream);stream=nullptr;g_playing=false;retry=now+2;break;
                }
                frames+=block;
            }
            nextSilent=now;
        }else if(now>=nextSilent) {
            g_stage.render(mix.data(),240,now);nextSilent=now+0.005;
        }
        SDL_Delay(1);
    }
    if(stream)SDL_DestroyAudioStream(stream);
    g_playing=false;
}
}
void init()
{
    snd_native_init();snd_native_set_scheduled(1,sched::now_seconds);
    if(auto value=getenv("GT3PC_SND_TRACE"))snd_native_set_trace(atoi(value),trace);
    g_stage.open_dump();g_sdlReady=SDL_InitSubSystem(SDL_INIT_AUDIO);g_quit=false;
    g_thread=std::thread(run);
}
void shutdown()
{
    g_quit=true;if(g_thread.joinable())g_thread.join();
    if(g_stage.dump){g_stage.write_header();fclose(g_stage.dump);g_stage.dump=nullptr;}
    if(g_sdlReady)SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
void describe(char *out,size_t n)
{
    SndNativeScheduleInfo info{};snd_native_schedule_info(&info);
    snprintf(out,n,g_playing?"SDL %.1f + %.1f MS":"NONE",g_latency.load(),info.delayMs);
}
}
