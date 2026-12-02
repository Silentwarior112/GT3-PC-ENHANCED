/* types.h - the common types of the game and the engine (Open Tourist 3).
 *
 * The PS2 EE uses 32-bit addresses, 64-bit general registers and 128-bit
 * packet loads and stores. The x86-64 game keeps compact EE address fields
 * in binary records. Host objects use native pointers and packet code uses
 * a 16-byte aligned pair of words for a 128-bit general register. */
#ifndef BOOT_TYPES_H
#define BOOT_TYPES_H

#define BOOT_CAT_(a, b) a##b
#define BOOT_CAT(a, b)  BOOT_CAT_(a, b)

/* Relocated EE address fields in game-owned binary records. The x64 game
 * places those records in a checked low arena. All other pointers are native. */
#if defined(GT3PC_X64_GAME)
#define EE_PTR __ptr32 __uptr
#ifdef __cplusplus
// Clang cannot emit a static relocation into a compact pointer field.
template<class T> [[clang::noinline]] inline T * EE_PTR ee_static_address(T *p) { return p; }
#endif
#else
#define EE_PTR
#define ee_static_address(p) (p)
#endif

/* Attributes of the GCC builds that have no meaning here. */
#define BOOT_USED
#define BOOT_MAY_ALIAS

#include <math.h>

/* EE sqrt.s / abs.s (the decomp kept them as asm for matching). */
#define boot_sqrtf(x)    sqrtf(x)
#define boot_sqrtf_v(x)  sqrtf(x)
#define boot_fabsf(x)    fabsf((float)(x))

typedef unsigned char       u8;
typedef unsigned short      u16;
typedef unsigned int        u32;
#if defined(__linux__)
// Serialized EE data aligns 64-bit words to eight bytes. Apply that alignment
// to the game types so host libraries retain their platform ABI.
typedef __UINT64_TYPE__ u64 __attribute__((aligned(8)));
#else
typedef unsigned long long  u64;
#endif
typedef signed char         s8;
typedef signed short        s16;
typedef signed int          s32;
#if defined(__linux__)
typedef __INT64_TYPE__ s64 __attribute__((aligned(8)));
#else
typedef signed long long    s64;
#endif
typedef float               f32;
typedef double              f64;

/* An EE 128-bit register value (a quadword in memory: lq / sq). */
#ifdef __cplusplus
struct alignas(16) u128 { u64 lo, hi; };
struct alignas(16) s128 { u64 lo, hi; };
#else
typedef struct { _Alignas(16) u64 lo; u64 hi; } u128;
typedef struct { _Alignas(16) u64 lo; u64 hi; } s128;
#endif

#ifndef NULL
#ifdef __cplusplus
#define NULL 0
#else
#define NULL ((void *)0)
#endif
#endif

#ifdef __cplusplus
#define EXTERN_C extern "C"
#else
#define EXTERN_C extern
#endif

#endif /* BOOT_TYPES_H */
