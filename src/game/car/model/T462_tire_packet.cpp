/* T462 - TirePacket: the geometry of a tyre, built once into strip
 * packets.  0x0021FB00..0x002212D8.
 *
 * virtual_1 builds, with a TStripBuilder on the stack, three packets from
 * a table of nseg + 1 points of the unit circle (x = sin, y = cos):
 *   packetOut     shader 2, PRIM 0x3C (textured strips), lit: the tread
 *                 (from x0 to the width, radius R), the shoulder bevel (45
 *                 degrees, if bevel), the sidewall (rim radius to R -
 *                 bevel); F1 tyres get both shoulders and sidewalls.
 *   packetIn      shader 0, PRIM 0x2C: the face disc (zig-zag over the
 *                 circle) and, if `inside', the inner faces drawn in
 *                 colour 0x80000000 instead of with normals.
 *   packetShadow  shader 0, PRIM 0x6C (alpha): a strip under the tyre, its
 *                 alpha a parabola along the contact.
 * All coordinates except the shadow's are divided by the rim radius (the
 * tyre is drawn scaled by it; x0 is 0.001 for the menu tyres, u101).  The
 * texture: s runs around the tyre (texHeight repeats, from a random offset,
 * backwards on one side unless the wheel is mirrored there), t across it
 * (the tread 0 .. 0.5, the shoulder .. 0.625, the sidewall .. 1).  The
 * packets are G001 VifModels; their shader numbers go to the part-texture
 * callback (virtual_2), which sets up the tread's texture wrap, blend and
 * material. */
#include "game/car/model/car_model_internal.h"

/* The packet tire_packet_pass_callback forwards to (T462 .sdata: a global
 * without an initialiser, zeros at the end of the file's data). */
TirePacket *g_00352AC8;                     /* 0x00352AC8 */

// FUNC 0x0021FB00 tire_packet_pass_callback
int tire_packet_pass_callback(int pass)
{
    return g_00352AC8->virtual_2(pass);
}

// FUNC 0x0021FB30 TirePacket::TirePacket
TirePacket::TirePacket()
{
    this->packetOut = NULL;
    this->packetIn = NULL;
    this->packetShadow = NULL;
    this->shadow = 0;
    this->nseg = 30;
    this->bevel = 1;
    this->texOffset = (f32)rand() * 4.6566128730773926e-10f;   /* rand() / 2^31: 0 .. 1 */
}

// FUNC 0x0021FBA0 TirePacket::~TirePacket
TirePacket::~TirePacket()
{
    /* implicit: operator delete (compiler-generated: bases, members, deleting form) */
    /* the vptr; the deleting form (flags & 1) calls operator delete(this) */
}

// FUNC 0x0021FBD0 TirePacket::setup
void TirePacket::setup(TireModelBase *model, int nseg, int bevel, int inside, int shadow,
                       f32 x0)
{
    this->model = model;
    this->nseg = nseg;
    this->bevel = bevel;
    this->shadow = shadow;
    this->inside = inside;
    this->x0 = x0;
}

/* Draws the tyre: the tread texture made resident and sent, the two
 * packets, then the wheel when the outer
 * face is seen. */
// FUNC 0x0021FBF0 TirePacket::draw
void TirePacket::draw()
{
    TireModelBase *m = this->model;
    bindPassCallback();
    tire_file_load_texture(m->tireFile);
    tire_file_send_texture(m->tireFile);
    model_draw(this->packetOut);
    model_draw(this->packetIn);
    if (m->faceVisible)
        m->drawWheel();
}

/* The shadow strip: alpha blended over the ground, depth tested, without
 * depth writes. */
// FUNC 0x0021FC58 TirePacket::drawShadow
void TirePacket::drawShadow()
{
    if (this->packetShadow == NULL)
        return;
    gfx_disable(PGL_CAP_ALPHA_TEST);
    gfx_disable(PGL_CAP_DEST_ALPHA);
    gfx_enable(PGL_CAP_DEPTH_TEST);
    gfx_depth_mask(0);
    gfx_blend_func(PGL_BLEND_ALPHA, 1.0f);
    model_draw(this->packetShadow);
    gfx_depth_mask(1);
}

/* The tyre material (T462 .data): ambient 0.3, diffuse 0.15, specular 0.9,
 * emission (0, 0, 0, 1), shininess 16 (virtual_2 replaces it with the tyre
 * file's power). */
GsMaterial g_002E5E90 = {                   /* 0x002E5E90 */
    { 0.3f, 0.3f, 0.3f, 0.0f },
    { 0.15f, 0.15f, 0.15f, 0.0f },
    { 0.9f, 0.9f, 0.9f, 0.0f },
    { 0.0f, 0.0f, 0.0f, 1.0f },
    16.0f,
};

/* The part-texture callback: shader 1, nothing; shader 2 (the tread side):
 * the texture repeats around the tyre and is clamped across it, additive
 * by destination alpha, the tyre material with the tyre file's power.
 * 1 if the shader is known. */
// FUNC 0x0021FCC8 TirePacket::virtual_2
int TirePacket::virtual_2(int pass)
{
    switch (pass) {
    case TIRE_SHADER_1:
        return 1;
    case TIRE_SHADER_TREAD:
        gfx_tex_param(PGL_TEXPARAM_WMS, PGL_WRAP_REPEAT);
        gfx_tex_param(PGL_TEXPARAM_WMT, PGL_WRAP_CLAMP);
        gfx_blend_func(PGL_BLEND_ADD_DEST_A, 1.0f);
        g_002E5E90.shininess = this->model->tireFile->power;
        material_load(&g_002E5E90);
        return 1;
    }
    return 0;
}

// FUNC 0x0021FD48 TirePacket::bindPassCallback
void TirePacket::bindPassCallback()
{
    g_00352AC8 = this;
    /* G001 calls it as a void (*)(s32) and drops the result: the same
     * call on the EE (h03). */
    pgl_set_part_tex_func((PglPartTexFunc)tire_packet_pass_callback);
}

static TireGeometry geometry(const TirePacket &packet)
{
    const TireModelBase &m = *packet.model;
    return {m.width, m.rim, m.outer, m.diameter, m.position,
            wheel_file_mirrored(m.wheelFile, m.position) != 0, m.tireFile->isF1() != 0,
            m.tireFile->texHeight, packet.nseg, packet.bevel, packet.inside, packet.shadow,
            packet.x0, packet.texOffset};
}

/* Builds the packets into buf; returns the end of what was written. */
// FUNC 0x0021FD70 TirePacket::virtual_1
void *TirePacket::virtual_1(void *buf)
{
    TireCircle *circle = (TireCircle *)__builtin_alloca((this->nseg + 1) * sizeof(TireCircle));
    makeCircle(circle);
    TStripBuilder sb(buf);                  /* fp+0x000; ~TStripBuilder at the end (and on a throw) */
    virtual_3(&sb, circle);
    this->packetOut = sb.finish(1, 0);      /* lit */
    virtual_4(&sb, circle);
    this->packetIn = sb.finish(0, 0);
    if (this->shadow) {
        virtual_5(&sb, circle);
        this->packetShadow = sb.finish(0, 0);
    }
    this->built = 1;
    return sb.cur;                          /* getCurrentAddress, inline */
}

void TirePacket::makeCircle(TireCircle *c)
{
    TireGeometry::makeCircle(c, nseg);
}

void TirePacket::virtual_3(TStripBuilder *sb, TireCircle *c)
{
    geometry(*this).treadSide(sb, c);
}

void TirePacket::virtual_4(TStripBuilder *sb, TireCircle *c)
{
    geometry(*this).faces(sb, c);
}

void TirePacket::virtual_5(TStripBuilder *sb, TireCircle *c)
{
    geometry(*this).groundShadow(sb, c);
}

/* The prebuilt packet's one part (a block as TStripBuilder::flush writes it,
 * from its +0x10, the strip table after the positions): a hexagonal prism
 * x 0..1, radius 1, as two strips, the side (14 vertices) and the cap at
 * x = 0 (6), all in colour 0x80000000.  Only g_00340CE0 points at it (T462
 * .rodata, after the vtable and the type name: an internal-linkage const,
 * deferred to the end of the file's .rodata). */
struct TirePrismPart {
    u32 unpackTag;                          /* +0x000 UNPACK V4-32 1 to 0x0C0 */
    u32 tag[4];                             /* +0x004 the GIF tag */
    u32 unpackPos;                          /* +0x014 UNPACK V3-32 20 to 0x000 */
    f32 pos[20][3];                         /* +0x018 */
    u32 unpackStrips;                       /* +0x108 UNPACK S-8 3 to 0x040 */
    u8  strips[4];                          /* +0x10C the strip count, 3 * (vertices - 2) per strip */
    u32 unpackCol;                          /* +0x110 UNPACK V4-8 20 to 0x080 */
    u32 col[20];                            /* +0x114 */
    u32 pad[3];                             /* +0x164 to the quadword */
};
EGCS_SIZE(TirePrismPart, 0x170);

alignas(16) static const TirePrismPart g_00340D40 = {   /* 0x00340D40 */
    0x6C01C0C0,
    { 0x00008014, 0x30164000, 0x00000412, 0x00000000 },   /* NLOOP 20, EOP; PRE, PRIM 0x2C, NREG 3; ST RGBAQ XYZF2 */
    0x6814C000,
    {
        { 0.0f, -0.5f,  0.8660254f }, { 1.0f, -0.5f,  0.8660254f },
        { 0.0f,  0.5f,  0.8660254f }, { 1.0f,  0.5f,  0.8660254f },
        { 0.0f,  1.0f,  0.0f       }, { 1.0f,  1.0f,  0.0f       },
        { 0.0f,  0.5f, -0.8660254f }, { 1.0f,  0.5f, -0.8660254f },
        { 0.0f, -0.5f, -0.8660254f }, { 1.0f, -0.5f, -0.8660254f },
        { 0.0f, -1.0f,  0.0f       }, { 1.0f, -1.0f,  0.0f       },
        { 0.0f, -0.5f,  0.8660254f }, { 1.0f, -0.5f,  0.8660254f },
        { 0.0f, -0.5f,  0.8660254f }, { 0.0f,  0.5f,  0.8660254f },
        { 0.0f, -1.0f,  0.0f       }, { 0.0f,  1.0f,  0.0f       },
        { 0.0f, -0.5f, -0.8660254f }, { 0.0f,  0.5f, -0.8660254f },
    },
    0x6203C040,
    { 2, 36, 12, 0 },
    0x6E14C080,
    {
        0x80000000, 0x80000000, 0x80000000, 0x80000000, 0x80000000,
        0x80000000, 0x80000000, 0x80000000, 0x80000000, 0x80000000,
        0x80000000, 0x80000000, 0x80000000, 0x80000000, 0x80000000,
        0x80000000, 0x80000000, 0x80000000, 0x80000000, 0x80000000,
    },
    { 0, 0, 0 },
};

/* The prebuilt packet (T462 .rodata, before the vtable): one part of 0x17
 * quadwords, 20 vertices, 16 triangles, unlit. */
const VifModel g_00340CE0 = {               /* 0x00340CE0 */
    NULL, NULL, 0, 0, 1, 20, 16,
    { { ee_static_address((u32 *)&g_00340D40), 0x17, 0 } },
};

/* Draws the prebuilt packet g_00340CE0 (a coarse unit tyre) with gfx state
 * 0xF (cullEnable) off. */
// FUNC 0x00221260 F_00221260
void F_00221260(void)
{
    gfx_disable(PGL_CAP_CULL_FACE);
    model_draw((VifModel *)&g_00340CE0);
    gfx_enable(PGL_CAP_CULL_FACE);
}

// FUNC 0x00221290 TirePacket::isBuilt
int TirePacket::isBuilt()
{
    return this->built;
}

