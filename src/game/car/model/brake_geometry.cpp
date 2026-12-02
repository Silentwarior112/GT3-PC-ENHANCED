#include "brake_geometry.h"
#include "libc.h" // Polyphony's single-precision sincosf

const f32 brakeCorners[4][3] = {       /* 0x00341080 */
    { 0.0f,  1.0f,  1.0f },
    { 0.0f,  1.0f, -1.0f },
    { 0.0f, -1.0f,  1.0f },
    { 0.0f, -1.0f, -1.0f },
};
/* The normal of the hexagon and the disc / caliper strips. */
const f32 brakeNormal[4] = { -1.0f, 0.0f, 0.0f };          /* 0x003410B0 */

void BrakeGeometry::discPositions(f32 spinRad, f32 *xyz) const
{
    f32 s, c;                               /* sp+0x00, sp+0x04 */
    sincosf(-spinRad, &s, &c);
    f32 invRim = 1.0f / rim;
    f32 scale = invRim * discRadius;
    /* PC (2026-11-13): + pcBrakePush, the disc behind the wheel (pc_brake_fit.h) */
    f32 x = (discOffset + fitPush + width * 0.5f) * invRim;
    s = s * scale;
    c = c * scale;
    if (flipped)
        s = -s;
    /* corner (a, b): y = a sin + b cos, z = a cos - b sin.  (s and c live
     * in memory, sincosf has their addresses: each f32 store may alias them,
     * so they are reloaded for every component, as in retail.) */
    xyz[0] = x;                             /* ( 1,  1) */
    xyz[1] = s + c;
    xyz[2] = c - s;
    xyz[3] = x;                             /* (-1,  1) */
    xyz[4] = -s + c;
    xyz[5] = -c - s;
    xyz[6] = x;                             /* ( 1, -1) */
    xyz[7] = s - c;
    xyz[8] = c + s;
    xyz[9] = x;                             /* (-1, -1) */
    xyz[10] = -s - c;
    xyz[11] = -c + s;
}

void BrakeGeometry::caliperPositions(f32 spinRad, const BrakeCaliper &caliper, f32 *xyz) const
{
    f32 s, c;                               /* sp+0x00, sp+0x04 */
    sincosf(-(spinRad + caliperAngle), &s, &c);
    f32 invRim = 1.0f / rim;
    f32 scale = invRim * discRadius;
    f32 halfU = caliper.halfU;
    f32 halfV = caliper.halfV;
    /* PC (2026-11-13): + pcBrakePush, as the disc */
    f32 x = ((discOffset + fitPush + width * 0.5f) - 0.005f) * invRim;
    s = s * scale;
    c = c * scale;
    f32 centerV = caliper.centerV;
    f32 centerU = caliper.centerU;
    if (flipped) {
        centerU = -centerU;
        s = -s;
    }
    /* corner (a, b): y = a sin + b cos, z = a cos - b sin */
    xyz[0] = x;
    f32 b = centerV + halfV;
    f32 a = centerU + halfU;
    xyz[1] = a * s + b * c;
    xyz[2] = a * c - b * s;
    xyz[3] = x;
    a = centerU - halfU;
    xyz[4] = a * s + b * c;
    xyz[5] = a * c - b * s;
    xyz[6] = x;
    b = centerV - halfV;
    a = centerU + halfU;
    xyz[7] = a * s + b * c;
    xyz[8] = a * c - b * s;
    xyz[9] = x;
    a = centerU - halfU;
    xyz[10] = a * s + b * c;
    xyz[11] = a * c - b * s;
}

void BrakeGeometry::buildDisc(TStripBuilder *sb, bool flip)
{
    f32 uv[2];                              /* sp+0x00 */
    sb->endStrip();
    /* brakeCorners[i][k] at each use: retail's one address giv at the y
     * component (y at 0, z at +4) and the counter reversed (bgez). */
    for (int i = 0; i < 4; i++) {
        if (flip != 0)
            uv[0] = 0.5f - brakeCorners[i][2] * 0.5f;
        else
            uv[0] = brakeCorners[i][2] * 0.5f + 0.5f;
        uv[1] = 0.5f - brakeCorners[i][1] * 0.5f;
        sb->addVertex(NULL, brakeNormal, uv, NULL);
    }
    sb->endStrip();
}

void BrakeGeometry::buildCaliper(TStripBuilder *sb, bool flip)
{
    f32 uv[2];                              /* sp+0x00 */
    sb->endStrip();
    for (int i = 0; i < 4; i++) {
        if (flip != 0)
            uv[1] = brakeCorners[i][2] * 0.5f + 0.5f;
        else
            uv[1] = 0.5f - brakeCorners[i][2] * 0.5f;
        uv[0] = 0.5f - brakeCorners[i][1] * 0.5f;
        sb->addVertex(NULL, brakeNormal, uv, NULL);
    }
    sb->endStrip();
}
