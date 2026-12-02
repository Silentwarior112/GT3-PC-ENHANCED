// T462 tire strips, shared by the game and native packet renderer.
#include "tire_geometry.h"
#include "game/enhanced/rendering.h"
#include "libc.h" // Polyphony's single-precision sincosf

/* The tread side: the tread, the shoulder and the sidewall (F1 tyres: both
 * shoulders and sidewalls), textured and lit. */
// FUNC 0x0021FEB8 TirePacket::virtual_3
void TireGeometry::treadSide(TStripBuilder *sb, const TireCircle *c) const
{
    sb->setShader(TIRE_SHADER_TREAD);
    sb->setPrim(PRIM_TRISTRIP | PRIM_IIP | PRIM_TME | PRIM_FGE);
    if (f1) {
        buildTread(sb, c, 1, 0, 0);
        buildShoulder(sb, c, 1, 0, 0, 0);
        buildSidewall(sb, c, 1, 0, 0, 0);
        buildShoulder(sb, c, 1, 0, 0, 1);
        buildSidewall(sb, c, 1, 0, 0, 1);
    } else {
        buildTread(sb, c, 1, 0, 0);
        buildShoulder(sb, c, 1, 0, 0, 0);
        buildSidewall(sb, c, 1, 0, 0, 0);
    }
}

/* The face disc and, if `inside', the inside (the other face, the tread
 * reversed; F1 tyres also the far shoulder and sidewall), in colour.
 * The enhanced engine (ENH_RENDER_TYRE_SHOULDER, rendering.md 9): an
 * ordinary tyre's inside also gets its shoulder, as in Lupo 2 (L2
 * 0x00238870). */
// FUNC 0x00220020 TirePacket::virtual_4
void TireGeometry::faces(TStripBuilder *sb, const TireCircle *c) const
{
    sb->setShader(TIRE_SHADER_NONE);
    sb->setPrim(PRIM_TRISTRIP | PRIM_IIP | PRIM_FGE);
    buildFace(sb, c, 0);
    if (this->inside == 0)
        return;
    if (f1) {
        buildFace(sb, c, 1);
        buildTread(sb, c, 0, 1, 1);
        buildShoulder(sb, c, 0, 1, 1, 1);
        buildSidewall(sb, c, 0, 1, 1, 1);
    } else {
        buildFace(sb, c, 1);
        buildTread(sb, c, 0, 1, 1);
#if ENH_RENDER_TYRE_SHOULDER
        /* Lupo 2 (L2 0x00238994..0x002389AC, rendering.md 9): the ordinary
         * tyre's inside gets its shoulder strip too */
        buildShoulder(sb, c, 0, 1, 1, 0);
#endif
    }
}

// FUNC 0x00220150 TirePacket::virtual_5
void TireGeometry::groundShadow(TStripBuilder *sb, const TireCircle *c) const
{
    sb->setShader(TIRE_SHADER_NONE);
    sb->setPrim(PRIM_TRISTRIP | PRIM_IIP | PRIM_FGE | PRIM_ABE);
    if (this->shadow)
        buildShadow(sb, c);
}

/* The bevel as a fraction of the sidewall height. */
// FUNC 0x002201B8 TirePacket::bevelRatio
f32 TireGeometry::bevelRatio() const
{
    f32 ratio = 0.25f;
    if (f1)
        ratio = 0.3f;
    return ratio;
}

/* The tread: a strip around the circle at radius R, x from x0 (+ bevel)
 * to the width (- bevel on F1 tyres); swap exchanges the two edges.  uv:
 * with texture coordinates; color: with colour 0x80000000 instead of the
 * normals.  The normals lean out at the x0 edge (45 degrees, 22.5 with a
 * bevel) and at the far edge of F1 tyres.
 * 93.3%: the loop head's schedule (retail loads c and tEdge before the
 * colour flags, the pointer flags in s3 / s2 / s1 interleaved with the
 * products).  Tried: the flags before / after the c loads, as addVertex
 * arguments, the c loads in both orders. */
// FUNC 0x002201E8 TirePacket::buildTread
void TireGeometry::buildTread(TStripBuilder *sb, const TireCircle *c, int uv, int color, int swap) const
{
    int pos = position & 1;
    f32 bevelH = (this->outer - this->rim) * bevelRatio();
    f32 s, ds;                              /* the texture's s around the tyre; ds: sp+0x44 */
    int odd = (pos != 0);
    if (mirrored ? (odd ^ 1) != 0 : odd != 0) {
        s = this->texOffset + 0.0f;
        ds = (f32)treadRepeat / (f32)this->nseg;
    } else {
        s = (f32)treadRepeat + this->texOffset;
        ds = -(f32)treadRepeat / (f32)this->nseg;
    }
    f32 tEdge;                              /* sp+0x48 the texture's t at the x0 edge */
    if (this->bevel)
        tEdge = 0.5f;
    else
        tEdge = 1.0f - 0.375f / (1.0f - bevelRatio());
    f32 x0 = this->x0;
    f32 xEdge0;                             /* the x0 edge */
    if (this->bevel)
        xEdge0 = bevelH + x0;
    else
        xEdge0 = x0 + 0.0f;
    f32 xEdgeW;                             /* the width edge */
    if (!f1)
        xEdgeW = this->width;
    else if (this->bevel)
        xEdgeW = this->width - bevelH;
    else
        xEdgeW = this->width;
    f32 inv = 1.0f / this->rim;
    f32 radius = this->outer * inv;
    xEdgeW *= inv;
    xEdge0 *= inv;
    if (swap) {
        f32 t = xEdgeW;
        xEdgeW = xEdge0;
        xEdge0 = t;
    }
    f32 nx = -0.70710677f;                  /* the normal at the x0 edge: x, radial */
    if (this->bevel)
        nx = -0.38268343f;
    f32 nr = 0.70710677f;
    if (this->bevel)
        nr = 0.9238795f;
    sb->endStrip();
    for (int i = 0; i < this->nseg + 1; i++) {
        f32 p[3];                           /* sp+0x00 */
        f32 n[3];                           /* sp+0x10 */
        f32 st[2];                          /* sp+0x20 */
        u32 col;                            /* sp+0x30 */
        f32 cx = c[i].x;
        f32 cy = c[i].y;
        f32 *np = (color == 0) ? n : NULL;
        f32 *stp = (uv != 0) ? st : NULL;
        u32 *colp = (color != 0) ? &col : NULL;
        col = 0x80000000;
        p[0] = xEdge0;
        n[0] = nx;
        n[2] = nr * cy;
        n[1] = nr * cx;
        p[1] = radius * cx;
        p[2] = radius * cy;
        st[0] = s;
        st[1] = tEdge;
        sb->addVertex(p, np, stp, colp);
        p[1] = radius * cx;
        p[2] = radius * cy;
        p[0] = xEdgeW;
        if (f1) {
            n[1] = nr * cx;
            n[2] = nr * cy;
            n[0] = -nx;
        } else {
            n[1] = cx;
            n[2] = cy;
            n[0] = 0.0f;
        }
        st[0] = s;
        st[1] = 0.0f;
        sb->addVertex(p, np, stp, colp);
        s += ds;
    }
    sb->endStrip();
}

/* The sidewall: a flat ring at x0 (mirror: at the width), from the rim
 * radius to R (- bevel).  The circle is walked backwards when mirror and
 * rev differ.
 * 93.0%: FP register pressure differs - retail keeps tTop on the stack
 * (sp+0x48) and loads its 1.0 twice, and schedules the first vertex's
 * stores differently.  Tried: the second vertex's products as locals in
 * several orders, store orders (hill climb), the circle point by pointer /
 * index / per-arm loads. */
// FUNC 0x00220600 TirePacket::buildSidewall
void TireGeometry::buildSidewall(TStripBuilder *sb, const TireCircle *c, int uv, int color, int rev,
                               int mirror) const
{
    f32 bevelH = (this->outer - this->rim) * bevelRatio();
    f32 s, ds;
    if (mirrored) {
        s = this->texOffset + 0.0f;
        ds = (f32)treadRepeat / (f32)this->nseg;
    } else {
        s = (f32)treadRepeat + this->texOffset;
        ds = -(f32)treadRepeat / (f32)this->nseg;
    }
    f32 tTop;                               /* sp+0x48 the texture's t at the top */
    if (this->bevel)
        tTop = 0.625f;
    else
        tTop = 1.0f - 0.375f / (1.0f - bevelRatio());
    f32 x;
    if (mirror)
        x = this->width;
    else
        x = this->x0;
    f32 rTop;
    if (this->bevel)
        rTop = this->outer - bevelH;
    else
        rTop = this->outer - 0.0f;
    f32 nxRim = -0.70710677f;               /* the normals' x at the rim and at the top */
    f32 inv = 1.0f / this->rim;
    f32 nxTop = nxRim;
    f32 rRim = this->rim * inv;
    rTop *= inv;
    x *= inv;
    if (this->bevel)
        nxTop = -0.9238795f;
    f32 nrTop = 0.70710677f;                /* the radial part at the top */
    if (this->bevel)
        nrTop = 0.38268343f;
    if (mirror) {
        nxTop = -nxTop;
        nxRim = 0.70710677f;
    }
    sb->endStrip();
    int backwards = (rev != 0);
    for (int i = 0; i < this->nseg + 1; i++) {
        f32 p[3];                           /* sp+0x00 */
        f32 n[3];                           /* sp+0x10 */
        f32 st[2];                          /* sp+0x20 */
        u32 col;                            /* sp+0x30 */
        col = 0x80000000;
        f32 *np = (color == 0) ? n : NULL;
        f32 *stp = (uv != 0) ? st : NULL;
        u32 *colp = (color != 0) ? &col : NULL;
        f32 cy, cx;
        if (mirror ? (backwards ^ 1) != 0 : backwards != 0) {
            cy = c[this->nseg - i].y;
            cx = c[this->nseg - i].x;
        } else {
            cy = c[i].y;
            cx = c[i].x;
        }
        f32 rimX = rRim * cx;
        f32 rimY = rRim * cy;
        f32 nrX = -0.70710677f * cx;
        f32 nrY = -0.70710677f * cy;
        f32 topX = rTop * cx;
        f32 topY = rTop * cy;
        f32 ntX = nrTop * cx;
        f32 ntY = nrTop * cy;
        st[0] = s;
        p[0] = x;
        n[0] = nxRim;
        p[1] = rimX;
        p[2] = rimY;
        n[1] = nrX;
        n[2] = nrY;
        st[1] = 1.0f;
        sb->addVertex(p, np, stp, colp);
        st[0] = s;
        p[1] = topX;
        p[2] = topY;
        s += ds;
        n[1] = ntX;
        n[2] = ntY;
        p[0] = x;
        n[0] = nxTop;
        st[1] = tTop;
        sb->addVertex(p, np, stp, colp);
    }
    sb->endStrip();
}

/* The shoulder (bevel only): from (x0, R - bevel) to (x0 + bevel, R), or
 * mirrored from (width, R - bevel) to (width - bevel, R).
 * 91.9%: retail keeps this->outer in f20 and a copy (mov.s f4) for rBase, and
 * schedules the loop body's products and stores differently (as in
 * buildSidewall).  Tried: bevelH from the loads or the locals, the products
 * as locals, store orders (hill climb over products and stores). */
// FUNC 0x00220A00 TirePacket::buildShoulder
void TireGeometry::buildShoulder(TStripBuilder *sb, const TireCircle *c, int uv, int color, int rev,
                               int mirror) const
{
    if (this->bevel == 0)
        return;
    int pos = position & 1;
    f32 ratio = bevelRatio();
    f32 outerR = this->outer;
    f32 rim = this->rim;
    f32 bevelH = (outerR - rim) * ratio;
    f32 s, ds;
    int odd = (pos != 0);
    if (mirrored ? (odd ^ 1) != 0 : odd != 0) {
        s = this->texOffset + 0.0f;
        ds = (f32)treadRepeat / (f32)this->nseg;
    } else {
        s = (f32)treadRepeat + this->texOffset;
        ds = -(f32)treadRepeat / (f32)this->nseg;
    }
    f32 xTop;                               /* the tread's edge */
    if (mirror)
        xTop = this->width - bevelH;
    else
        xTop = bevelH + this->x0;
    f32 nxTop = -0.38268343f;               /* sp+0x48 the normal at the top: x, radial */
    f32 nrTop = 0.9238795f;
    f32 xBase;                              /* the sidewall's edge */
    if (mirror)
        xBase = this->width;
    else
        xBase = this->x0;
    f32 rBase = outerR - bevelH;
    f32 inv = 1.0f / rim;
    f32 nxBase = -0.9238795f;               /* sp+0x4C the normal at the base: x, radial */
    f32 nrBase = 0.38268343f;
    f32 rTop = outerR * inv;
    rBase *= inv;
    xTop *= inv;
    xBase *= inv;
    if (mirror) {
        nxBase = 0.9238795f;
        nxTop = -nxTop;
    }
    sb->endStrip();
    int backwards = (rev != 0);
    for (int i = 0; i < this->nseg + 1; i++) {
        f32 p[3];                           /* sp+0x00 */
        f32 n[3];                           /* sp+0x10 */
        f32 st[2];                          /* sp+0x20 */
        u32 col;                            /* sp+0x30 */
        col = 0x80000000;
        f32 *np = (color == 0) ? n : NULL;
        f32 *stp = (uv != 0) ? st : NULL;
        u32 *colp = (color != 0) ? &col : NULL;
        f32 cy, cx;
        if (mirror ? (backwards ^ 1) != 0 : backwards != 0) {
            cy = c[this->nseg - i].y;
            cx = c[this->nseg - i].x;
        } else {
            cy = c[i].y;
            cx = c[i].x;
        }
        f32 baseX = rBase * cx;
        f32 baseY = rBase * cy;
        f32 nbX = nrBase * cx;
        f32 nbY = nrBase * cy;
        f32 topX = rTop * cx;
        f32 topY = rTop * cy;
        f32 ntX = nrTop * cx;
        f32 ntY = nrTop * cy;
        n[0] = nxBase;
        p[1] = baseX;
        p[2] = baseY;
        n[1] = nbX;
        n[2] = nbY;
        st[0] = s;
        p[0] = xBase;
        st[1] = 0.625f;
        sb->addVertex(p, np, stp, colp);
        st[0] = s;
        p[1] = topX;
        s += ds;
        p[2] = topY;
        n[1] = ntX;
        n[2] = ntY;
        p[0] = xTop;
        n[0] = nxTop;
        st[1] = 0.5f;
        sb->addVertex(p, np, stp, colp);
    }
    sb->endStrip();
}

/* The face disc at x = width: one strip zig-zagging over the circle
 * (points 1, n, 2, n-1, ...; rev starts from the other end), colour
 * 0x80000000, radius the rim (F1) or R. */
// FUNC 0x00220DF0 TirePacket::buildFace
void TireGeometry::buildFace(TStripBuilder *sb, const TireCircle *c, int rev) const
{
    f32 x = this->width;
    f32 radius, rim;
    if (f1) {
        radius = this->rim;
        rim = radius;
    } else {
        radius = this->outer;
        rim = this->rim;
    }
    int hi = this->nseg;
    int lo = 1;
    f32 inv = 1.0f / rim;
    x *= inv;
    radius *= inv;
    sb->endStrip();
    for (int i = 0; i < this->nseg; i++) {
        f32 p[3];                           /* sp+0x00 */
        u32 col;                            /* sp+0x10 */
        int k;
        col = 0x80000000;
        int odd = i & 1;
        if (rev ? (odd ^ 1) != 0 : odd != 0)
            k = hi--;
        else
            k = lo++;
        p[0] = x;
        p[1] = radius * c[k].x;
        p[2] = radius * c[k].y;
        sb->addVertex(p, NULL, NULL, &col);
    }
    sb->endStrip();
}

/* The shadow: a strip across the tyre (x = -w/2 - 0.02 .. w/2 + 0.02, not
 * scaled by the rim) along the lower half circle; the alpha of the outer
 * edge is 0, of the inner 256 - (i - q)^2 * 256 / q^2 (q = nseg / 4 + 1),
 * clamped to 0..255, 0 at both ends. */
// FUNC 0x00220F68 TirePacket::buildShadow
void TireGeometry::buildShadow(TStripBuilder *sb, const TireCircle *c) const
{
    int q = this->nseg / 4 + 1;
    f32 outerR = this->outer;
    f32 w = this->width;
    f32 xNear = -w * 0.5f + 0.02f;
    f32 xFar = w * 0.5f + 0.02f;
    f32 falloff = 256.0f / (f32)(q * q);
    f32 zScale = (this->diameter * 0.5f) / outerR;
    f32 lift = 0.003f;                      /* kept in a register (f27) as in retail */
    sb->endStrip();
    for (int i = 0; i < this->nseg / 2 + 1; i++) {
        f32 p[3];                           /* sp+0x00 */
        u32 colNear;                        /* sp+0x10 */
        u32 colFar;                         /* sp+0x14 */
        f32 y = outerR * c[i].x + lift;
        f32 z = outerR * c[i].y * zScale;
        int alpha = 0;
        if (i != 0 && i != this->nseg / 2) {
            int d = i - q;
            alpha = 0x100 - (int)((f32)(d * d) * falloff);
            if (alpha >= 0x100)
                alpha = 0xFF;
            if (alpha < 0)
                alpha = 0;
        }
        colNear = 0;
        colFar = static_cast<u32>(alpha) << 24;
        p[0] = xNear;
        p[1] = y;
        p[2] = z;
        sb->addVertex(p, NULL, NULL, &colNear);
        p[1] = y;
        p[2] = z;
        p[0] = xFar;
        sb->addVertex(p, NULL, NULL, &colFar);
    }
    sb->endStrip();
}

/* nseg + 1 points of the unit circle by rotation: (sin, cos) of
 * i * 2pi / nseg, the last one set to (0, 1) exactly. */
// FUNC 0x002211A0 TirePacket::makeCircle
void TireGeometry::makeCircle(TireCircle *c, int nseg)
{
    f32 sinStep, cosStep;                   /* sp+0x00, sp+0x04 */
    sincosf(6.2831855f / (f32)nseg, &sinStep, &cosStep);
    f32 x = 0.0f;
    f32 y = 1.0f;
    for (int i = 0; i < nseg; i++) {
        c[i].x = x;
        c[i].y = y;
        f32 nextX = sinStep * y + cosStep * x;
        y = cosStep * y - sinStep * x;
        x = nextX;
    }
    c[nseg].y = 1.0f;
    c[nseg].x = 0.0f;
}
