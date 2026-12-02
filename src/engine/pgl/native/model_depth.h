#pragma once
#include "engine/pgl/native/pgl_bridge.h"
#include "engine/pgl/native/pgl_uniforms.h"
#include <cmath>

namespace pglr {
/* PC (docs/renderer.md 4, "Precision"): the GS Z from the clip w.  A
 * perspective projection makes clip z = A w + B, so Z = viewScale.z (A +
 * B / w) + viewCenter.z (rec.zFromW: the draw's record, gs_zw).  A and B from the projection
 * the matrix was sent with (vu.projZ) when the combined matrix agrees (its
 * z column A times its w column, the translation row's + B), else from the
 * combined matrix alone (B then rounded as its translation row: the same
 * for every draw with that matrix), else (not of that form) pc.z as the
 * microcode takes it.  An overlay of `layer` layers (docs/renderer.md
 * "Overlays") is drawn kOverlayRel x its distance nearer per layer from w,
 * else kOverlayUnits GS units per layer. */
constexpr double kOverlayRel = 1e-5;
constexpr float kOverlayUnits = 4.0f;

inline void vu1_depth(const PglrVu1 &vu, int layer, Vu1Inst &rec)
{
    const float *m = vu.m;
    double ww = 0.0, zw = 0.0, zz = 0.0;
    for (int r = 0; r < 3; r++) {
        ww += (double)m[r * 4 + 3] * m[r * 4 + 3];
        zw += (double)m[r * 4 + 2] * m[r * 4 + 3];
        zz += (double)m[r * 4 + 2] * m[r * 4 + 2];
    }
    int mode = 0;
    double a = 0.0, b = 0.0;
    if (ww > 1e-20) {
        const double ac = zw / ww;
        double res = 0.0;
        for (int r = 0; r < 3; r++) {
            const double d = m[r * 4 + 2] - ac * m[r * 4 + 3];
            res += d * d;
        }
        if (res <= 1e-10 * zz) {
            const double tz = m[14], tw = m[15];
            mode = 2;
            a = ac;
            b = tz - ac * tw;
            if (vu.projZ[2] != 0.0f) {
                const double ap = vu.projZ[0], bp = vu.projZ[1];
                if (std::fabs(ac - ap) <= 1e-5 * std::fabs(ap) &&
                    std::fabs((tz - ap * tw) - bp) <= 1e-5 * (std::fabs(tz) + std::fabs(ap * tw) + std::fabs(bp))) {
                    mode = 1;
                    a = ap;
                    b = bp;
                }
            }
        }
    }
    if (mode != 0) {
        const double za = (double)vu.viewScale[2] * a + vu.viewCenter[2];
        double zb = (double)vu.viewScale[2] * b;
        zb += std::fabs(zb) * kOverlayRel * layer;
        rec.zFromW[0] = (float)za;
        rec.zFromW[1] = (float)zb;
        rec.zFromW[3] = 0.0f;
    } else {
        rec.zFromW[0] = rec.zFromW[1] = 0.0f;
        rec.zFromW[3] = kOverlayUnits * (float)layer;
    }
    rec.zFromW[2] = (float)mode;
}

}
