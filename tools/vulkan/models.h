#pragma once
#include "platform/vulkan/context.h"
std::vector<uint8_t> model_test(gt3vk::Context &context,bool &correct);
namespace gt3vk { class GsRenderer; }
void init_model_renderer(gt3vk::GsRenderer &renderer);
std::vector<uint8_t> car_reload_test(gt3vk::Context &context, const char *first, const char *second, const char *brakes, bool &correct);
