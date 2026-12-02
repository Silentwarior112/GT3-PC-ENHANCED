#pragma once
#include "types.h"

/* VIF codes (CMD << 24 | NUM << 16 | IMMEDIATE). */
#define VIF_NOP             0x00000000u
#define VIF_STCYCL(cl, wl)  (0x01000000u | ((wl) << 8) | (cl))
#define VIF_ITOP(a)         (0x04000000u | (a))
#define VIF_FLUSH           0x11000000u
#define VIF_FLUSHA          0x13000000u
#define VIF_MSCAL(a)        (0x14000000u | (a))
#define VIF_STMASK          0x20000000u
#define VIF_DIRECT(qwc)     (0x50000000u | (qwc))
#define VIF_DIRECTHL(qwc)   (0x51000000u | (qwc))
/* UNPACK with FLG (addresses relative to the double-buffer base) and USN;
 * _M: with the STMASK write mask. */
#define VIF_UNPACK(fmt, num, addr)   (((u32)(fmt) << 24) | ((u32)(num) << 16) | 0xC000u | (addr))
#define VIF_UNPACK_M(fmt, num, addr) (VIF_UNPACK(fmt, num, addr) | 0x10000000u)

/* GIF tags: the low dword (NLOOP | EOP), the high dword (PRE, PRIM, FLG,
 * NREG) and its register list; GIF_HI_*: the same fields in the high
 * dword's upper word (as a u32). */
#define GIF_EOP             0x8000u
#define GIF_PRE             (1ull << 46)
#define GIF_FLG_REGLIST     (1ull << 58)
#define GIF_FLG_IMAGE       (2ull << 58)
#define GIF_NREG(n)         ((u64)(n) << 60)
#define GIF_REG(i, r)       ((u64)(r) << (4 * (i)))
#define GIF_REG_AD          0xEull          /* PACKED A+D: the data, then the register address */
#define GIF_HI_PRE          0x00004000u
#define GIF_HI_PRIM(p)      ((u32)(p) << 15)
#define GIF_HI_NREG(n)      ((u32)(n) << 28)
