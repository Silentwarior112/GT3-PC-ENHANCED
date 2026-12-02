// Geometry inputs used by T462 after the wheel files and tire profile are resolved.
#pragma once
#include "game/car/model/T448_strip_builder.h"
#include "game/car/model/T462_tire_packet.h"

/* GS PRIM: a triangle strip and its attributes. */
enum {
    PRIM_TRISTRIP = 0x04,
    PRIM_IIP      = 0x08,               /* Gouraud */
    PRIM_TME      = 0x10,               /* textured */
    PRIM_FGE      = 0x20,               /* fogged */
    PRIM_ABE      = 0x40                /* alpha blended */
};

/* Shaders (TStripBuilder::setShader): a block's VifPart.tex, given to the
 * part-texture callback (tire_packet_pass_callback -> virtual_2) when the
 * packet is drawn; 0 calls nothing, so the state set before stays. */
enum {
    TIRE_SHADER_NONE  = 0,                  /* the faces, the shadow */
    TIRE_SHADER_1     = 1,                  /* known to virtual_2, nothing to set (no builder of u100 uses it) */
    TIRE_SHADER_TREAD = 2                   /* the tread side: its texture wrap, blend and material */
};

struct TireGeometry {
    static constexpr f32 defaultWidth = 0.235f;
    static constexpr f32 defaultRim = 0.21335f;
    static constexpr f32 defaultAspect = 0.3f;

    f32 width, rim, outer, diameter;
    int position;
    bool mirrored, f1;
    u32 treadRepeat;
    int nseg, bevel, inside, shadow;
    f32 x0, texOffset;

    static void makeCircle(TireCircle *c, int nseg);
    void treadSide(TStripBuilder *sb, const TireCircle *c) const;
    void faces(TStripBuilder *sb, const TireCircle *c) const;
    void groundShadow(TStripBuilder *sb, const TireCircle *c) const;

private:
    f32 bevelRatio() const;
    void buildTread(TStripBuilder *sb, const TireCircle *c, int uv, int color, int swap) const;
    void buildSidewall(TStripBuilder *sb, const TireCircle *c, int uv, int color, int rev, int mirror) const;
    void buildShoulder(TStripBuilder *sb, const TireCircle *c, int uv, int color, int rev, int mirror) const;
    void buildFace(TStripBuilder *sb, const TireCircle *c, int rev) const;
    void buildShadow(TStripBuilder *sb, const TireCircle *c) const;
};
