// Force-included in translation units that originally ran on the EE FPU.
// Clang's replay arithmetic pass selects these before it optimizes the physics.
#pragma once

#include "engine/pdistd/ee_float.h"
#include <cmath>

extern "C" {
float gt3_ee_div(float a, float b);
float gt3_ee_sqrt(float value);
float gt3_ee_to_float(double value);

// Keep the definitions available to the pass even without a source-level caller.
[[gnu::used, gnu::always_inline, gnu::visibility("hidden")]]
inline float gt3_replay_add(bool pal, float a, float b)
{
    return pal ? ee::add_s(a, b) : a + b;
}
[[gnu::used, gnu::always_inline, gnu::visibility("hidden")]]
inline float gt3_replay_sub(bool pal, float a, float b)
{
    return pal ? ee::add_s(a, -b) : a - b;
}
[[gnu::used, gnu::always_inline, gnu::visibility("hidden")]]
inline float gt3_replay_div(bool pal, float a, float b)
{
    return pal ? gt3_ee_div(a, b) : a / b;
}
[[gnu::used, gnu::always_inline, gnu::visibility("hidden")]]
inline float gt3_replay_sqrt(bool pal, float a)
{
    return pal ? gt3_ee_sqrt(a) : ::sqrtf(a);
}
[[gnu::used, gnu::always_inline, gnu::visibility("hidden")]]
inline float gt3_replay_to_float(bool pal, double value)
{
    return pal ? gt3_ee_to_float(value) : static_cast<float>(value);
}
}
