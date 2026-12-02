#pragma once
#include "game/car/model/T448_strip_builder.h"
#include "game/car/model/brake_data.h"

extern const f32 brakeCorners[4][3];
extern const f32 brakeNormal[4];

struct BrakeGeometry {
    f32 width, rim, discRadius, discOffset, fitPush, caliperAngle;
    bool flipped;

    void discPositions(f32 spinRad, f32 *xyz) const;
    void caliperPositions(f32 spinRad, const BrakeCaliper &caliper, f32 *xyz) const;
    static void buildDisc(TStripBuilder *sb, bool flip);
    static void buildCaliper(TStripBuilder *sb, bool flip);
};
