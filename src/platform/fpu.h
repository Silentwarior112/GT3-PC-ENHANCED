/* fpu.h - the FPU mode of native code called from game threads.
 *
 * Game threads run in the EE's FPU mode (scheduler.cpp set_game_fpu_mode:
 * round toward zero, denormals flushed), which keeps the game's float
 * results closest to the PS2's.  Driver code (Direct3D 11, DXGI, the shader
 * compiler) expects the default mode: round to nearest, denormals kept.
 * Every block of such calls made on a game thread is wrapped in a
 * DefaultFpuMode guard, which switches to the default mode and restores the
 * caller's mode when it goes out of scope.  The guards nest. */
#pragma once

#include <float.h>
#if defined(__linux__)
#include <fpu_control.h>
#include <xmmintrin.h>
#endif

namespace fpu {

#if defined(__linux__)
// Keep both units: SSE handles normal arithmetic, but library code can
// still use x87. Packing their control words also lets callbacks restore
// the precise mode of their caller.
inline unsigned int mode()
{
    fpu_control_t cw;
    _FPU_GETCW(cw);
    return (unsigned int)cw | (_mm_getcsr() << 16);
}
inline void set_mode(unsigned int value)
{
    fpu_control_t cw = (fpu_control_t)value;
    _FPU_SETCW(cw);
    _mm_setcsr(value >> 16);
}
inline void set_game_mode()
{
    unsigned int value = mode();
    value = (value & ~0x0f00u) | 0x0e00u; // x87: truncate, 53-bit precision as on MSVC x86.
    value |= 0xffc00000u; // SSE: exceptions masked, truncate, flush/DAZ.
    set_mode(value);
}
class DefaultFpuMode {
public:
    DefaultFpuMode() : saved_(mode()) { set_mode(0x1f80037fu); }
    ~DefaultFpuMode() { set_mode(saved_); }
    DefaultFpuMode(const DefaultFpuMode &) = delete;
    DefaultFpuMode &operator=(const DefaultFpuMode &) = delete;
    unsigned int saved() const { return saved_; }
private:
    unsigned int saved_;
};
class ScopedFpuMode {
public:
    explicit ScopedFpuMode(unsigned int value) : saved_(mode()) { set_mode(value); }
    ~ScopedFpuMode() { set_mode(saved_); }
    ScopedFpuMode(const ScopedFpuMode &) = delete;
    ScopedFpuMode &operator=(const ScopedFpuMode &) = delete;
private:
    unsigned int saved_;
};
#else

class DefaultFpuMode {
public:
    DefaultFpuMode()
    {
        unsigned int cw = 0;
        _controlfp_s(&cw, 0, 0);
        saved_ = cw & (_MCW_RC | _MCW_DN);
        _controlfp_s(&cw, _RC_NEAR | _DN_SAVE, _MCW_RC | _MCW_DN);
    }
    ~DefaultFpuMode()
    {
        unsigned int cw = 0;
        _controlfp_s(&cw, saved_, _MCW_RC | _MCW_DN);
    }
    DefaultFpuMode(const DefaultFpuMode &) = delete;
    DefaultFpuMode &operator=(const DefaultFpuMode &) = delete;

    /* The caller's mode (rounding and denormal bits). */
    unsigned int saved() const { return saved_; }

private:
    unsigned int saved_ = 0;
};

/* Inside a DefaultFpuMode block: a call back into game code (a readback
 * callback) runs in the game's mode again, given as DefaultFpuMode::saved()
 * returned it. */
class ScopedFpuMode {
public:
    explicit ScopedFpuMode(unsigned int mode)
    {
        unsigned int cw = 0;
        _controlfp_s(&cw, 0, 0);
        saved_ = cw & (_MCW_RC | _MCW_DN);
        _controlfp_s(&cw, mode & (_MCW_RC | _MCW_DN), _MCW_RC | _MCW_DN);
    }
    ~ScopedFpuMode()
    {
        unsigned int cw = 0;
        _controlfp_s(&cw, saved_, _MCW_RC | _MCW_DN);
    }
    ScopedFpuMode(const ScopedFpuMode &) = delete;
    ScopedFpuMode &operator=(const ScopedFpuMode &) = delete;

private:
    unsigned int saved_ = 0;
};

#endif

} // namespace fpu
