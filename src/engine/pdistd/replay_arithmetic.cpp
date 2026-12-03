#include "engine/pdistd/replay_arithmetic.h"
#include <cfenv>
#include <cmath>
#include <limits>

#pragma STDC FENV_ACCESS ON

extern "C" {
thread_local unsigned char gt3_ee_replay_math = 0;

// PCSX2 2.8.2 runs DIV.S and SQRT.S in round-to-nearest mode. The rest
// of the game thread runs toward zero. Restore the caller's mode before
// returning to multiplication or accumulation.
float gt3_ee_div(float a, float b)
{
    int saved = std::fegetround();
    std::fesetround(FE_TONEAREST);
    float value = a / b;
    std::fesetround(saved);
    if (std::isinf(value))
        return std::copysign(std::numeric_limits<float>::max(), value);
    return value;
}

float gt3_ee_sqrt(float a)
{
    int saved = std::fegetround();
    std::fesetround(FE_TONEAREST);
    float value = std::sqrt(std::fabs(a));
    std::fesetround(saved);
    return value;
}

// GT3's double-precision software library rounds to nearest on conversion
// to single precision. Car setup uses this for the distance between wheels.
float gt3_ee_to_float(double a)
{
    int saved = std::fegetround();
    std::fesetround(FE_TONEAREST);
    float value = static_cast<float>(a);
    std::fesetround(saved);
    return value;
}
}
