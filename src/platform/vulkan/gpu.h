#pragma once
#include "platform/render_target.h"
#include "platform/vulkan/context.h"
#include "engine/pgl/vulkan/gs.h"
#include <mutex>

namespace gpu {
using OverlayVertex=gt3vk::OverlayVertex;
bool init(void *window);
void shutdown();
void set_context_guard(void (*guard)());
PcRenderTarget *backbuffer();
void backbuffer_size(int *w,int *h);
void leave_fullscreen();
int screen_count();
PcRenderTarget *screen_backbuffer(int index);
void screen_size(int index,int *w,int *h);
void canvas_size(int *w,int *h);
void canvas_rect(int index,int *x,int *w);
bool span_active();
void want_split_screen();
void present();
void set_present_interval(int interval);
void present_info(int *interval,bool *tearing,bool *exclusive);
double refresh_hz();
std::recursive_mutex &mutex();
gt3vk::Context &vk_context();
gt3vk::GsRenderer &renderer();
void invalidate_model(const void *model, bool reloaded = false);
void model_set_loaded(const void *const *packets, int count);
void ensure_frame();
void configure_resolution(float aspect);
float text_scale();
float text_scale_x();
void clear(const float color[4]);
void draw_overlay(const OverlayVertex *vertices,size_t count,int width,int height);
std::vector<uint8_t> capture();
}
