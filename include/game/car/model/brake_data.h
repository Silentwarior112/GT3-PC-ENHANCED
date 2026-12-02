#pragma once
#include "game/game.h"

/* "race/brake.bin": a disc record (stride 0x10). */
struct BrakeDisc {
    u32 flags;                              /* 0x00 bit 0: a heat brake (glows) */
    u8  unk_04[0xC];                        /* 0x04 */
};
EGCS_SIZE(BrakeDisc, 0x10);

/* A caliper record (stride 0x20). */
struct BrakeCaliper {
    f32 halfU;                              /* 0x00 the half size of the quad */
    f32 halfV;                              /* 0x04 */
    f32 centerU;                            /* 0x08 its centre on the disc plane */
    f32 centerV;                            /* 0x0C */
    u8  unk_10[0x10];                       /* 0x10 */
};
EGCS_SIZE(BrakeCaliper, 0x20);

/* Brake disc and caliper IDs, radius, offset and caliper angle for one axle. */
struct CarAxleSpec {
    s32 caliperNumber;
    s32 discNumber;
    f32 discRadius;
    f32 discOffset;
    f32 caliperAngleDegrees;
};
EGCS_SIZE(CarAxleSpec, 0x14);
