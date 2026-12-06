/* PC (2026-11-15): AGSS (settings.h; SAMPLE_PS, ps_4_1) - the varyings taken
 * at each sample's own place, so the pixel shader runs once per sample: the
 * texture, the colour, the fog and the alpha test at every sample of the
 * GPU's own pattern (supersampling), the resolve their mean.  Empty for
 * every other shader (their code as it was). */
#ifdef SAMPLE_PS
#define SMP sample
#else
#define SMP
#endif
struct PsIn {
    float4 pos : SV_Position;
    noperspective SMP float3 stq : TEXCOORD0;   /* S x 2^TW, T x 2^TH, Q */
    noperspective SMP float4 color : COLOR0;    /* GS bytes */
    noperspective SMP float fog : FOG;          /* F, 0..255 */
    nointerpolation float4 tclamp : TEXCOORD1;  /* PC: a sprite's texel range (GsVtx tu0..tv1) */
    nointerpolation float4 rect : TEXCOORD2;    /* PC: the VU1 draw's texture rectangle (PSF_INST_RECT) */
    /* PC: a merged VU1 draw's part (pgl_d3d.h CbParts): its texture slot and
     * PS texture flags; x 0xFFFF: not merged (tex0, the constants' flags) */
    nointerpolation uint2 tsel : TEXCOORD3;
    /* PC (2026-11-05): the instance (0 / 1) of a C = Ad draw made of two
     * (PSF_AD_INST: pgl_d3d.h) */
    nointerpolation uint rep : TEXCOORD4;
    /* PC (2026-11-07): 1 at a vertex inside the hide box (CbVu1 hideC /
     * hideH: the cockpit camera's driver's head), 0 outside; a pixel where it
     * interpolates above 0.5 is discarded (ps_body).  2 on every vertex of a
     * glass shell: its translucent texels are discarded */
    SMP float hide : TEXCOORD5;
};
struct PsInFlat {
    float4 pos : SV_Position;
    noperspective SMP float3 stq : TEXCOORD0;
    nointerpolation float4 color : COLOR0;  /* the leading (kicking) vertex's */
    noperspective SMP float fog : FOG;
    nointerpolation float4 tclamp : TEXCOORD1;
    nointerpolation float4 rect : TEXCOORD2;
    nointerpolation uint2 tsel : TEXCOORD3;
    nointerpolation uint rep : TEXCOORD4;
    SMP float hide : TEXCOORD5;
};
struct FullOut {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
};

/* ---- GS-space vertices ---------------------------------------------- */
#ifdef SEC_GS
cbuffer CbGs : register(b0) {
    float4 vp;                      /* native target width, height */
};
struct GsIn {
    float4 pos : POSITION;          /* native x, y, depth, Q */
    float2 tc : TEXCOORD0;          /* texels x Q (FST: texels, Q = 1) */
    uint4 color : COLOR0;
    float fog : FOG;
    float4 tclamp : TEXCOORD1;      /* PC: a sprite's texel range */
    uint inst : SV_InstanceID;      /* PC: (a C = Ad draw's two instances, PsIn rep) */
};
PsIn vs_gs(GsIn i)
{
    PsIn o;
    o.pos = float4(i.pos.x / vp.x * 2.0 - 1.0, 1.0 - i.pos.y / vp.y * 2.0, i.pos.z, 1.0);
    o.stq = float3(i.tc, i.pos.w);
    o.color = float4(i.color);
    o.fog = i.fog;
    o.tclamp = i.tclamp;
    o.rect = float4(0, 0, 0, 0);
    o.tsel = uint2(0xFFFF, 0);
    o.rep = i.inst;                         /* PC (2026-11-05): 0 / 1, and the mirror's instance (FOLD_PS) */
    o.hide = 0;
    return o;
}
#endif

/* ---- VU1 programs (docs/models.md 5) --------------------------------- */
#ifdef SEC_VU1
cbuffer CbVu1 : register(b0) {
    float4 C[4];
    float4 viewScale;
    float4 viewCenter;
    float4 limits;
    float4 ndcMap;
    float morph; float zNorm; float flareO; float flareGpu;
    int format; float flareX; float flareY; int pad0;
    /* PC (2026-11-07): the hide box (pgl_d3d.h CbVu1): centre, w 1 on; half sizes */
    float4 hideC; float4 hideH;
    /* PC (2026-11-04): the program, the exponent and the block are read only
     * without the lights' ring (a record's lightBase -1: light_supported) -
     * the draw's record has them (Vu1In inst3, lightBlocks) */
    int program; int specExp; int pad1; int pad2;
    float4 L[16];
};
/* PC (2026-11-03): the records' ring (pgl_d3d.h Vu1Inst, vu1_inst) as a
 * buffer: a merged draw's parts (pgl_d3d.h Vu1Part, inst0.w of them from
 * record inst2.x): each one's first vertex (ascending), texture slot and PS
 * texture flags; 2^TW and 2^TH; texture rectangle; its lighting block,
 * program and exponent - 4 words of 16 bytes */
Buffer<uint4> instRecs : register(t1);
/* PC (2026-11-04): the lighting blocks' ring (pgl_d3d.h light_block): 16
 * float4 a block, a draw's (or a merged draw's part's) from its record */
Buffer<float4> lightBlocks : register(t2);
#define LB(k) (lightBase >= 0 ? lightBlocks.Load(lightBase * 16 + (k)) : L[k])
/* PC: the flare queries' result strip (flareGpu: the glow's texel read
 * here, at (flareX, flareY), instead of flareO: docs/renderer.md 8) */
Texture2D flareStrip : register(t0);
/* A lit vertex in the VU1's clip space, before the projection: what the
 * microcode's polygon clipper works on. */
struct Vu1Clip {
    float4 pc : CLIPPOS;            /* (P, 1) x C */
    float2 st : TEXCOORD0;          /* S x 2^TW, T x 2^TH (not yet x Q) */
    float4 color : COLOR0;          /* GS bytes */
    float4 zw : ZFROMW;             /* PC: the draw's depth from w (gs_zw) */
    float flat : FLATSHADE;         /* PC: the draw's flat shading (1) */
    float4 rect : TEXRECT;          /* PC: the draw's texture rectangle (PsIn rect) */
    uint2 tsel : TEXSEL;            /* PC: its part's texture slot and flags (PsIn tsel) */
    uint rep : REP;                 /* PC: the instance of a C = Ad draw of two (PsIn rep) */
    float hide : HIDE;              /* PC (2026-11-07): inside the hide box (PsIn hide) */
};
struct Vu1In {
    float3 pos : POSITION0;  float3 pos2 : POSITION1;
    float3 nrm : NORMAL0;    float3 nrm2 : NORMAL1;
    float2 st  : TEXCOORD0;  float2 st2  : TEXCOORD1;
    uint4  rgba : COLOR0;    uint4  rgba2 : COLOR1;
    /* PC: the draw's record (instance data, slot 1: Vu1Inst) - 2^TW, 2^TH,
     * flat shading, the parts of a merged draw; the depth from w; the
     * texture's rectangle */
    float4 inst0 : INST0;    float4 inst1 : INST1;    float4 inst2 : INST2;
    float4 inst3 : INST3;    /* PC: its lighting block (lightBlocks; -1: L), program, exponent; w: the record's
                              * place among the draw's copies (PsIn rep: a C = Ad draw's instance, or the pass of
                              * a pair of draws - vu1_inst's copies) */
    uint batch : BATCH;      /* PC: its batch in the mesh (a merged draw's part: slot 2) */
    uint vid : SV_VertexID;  /* PC (2026-11-06): the vertex's number - past the mesh's count, the doubled stream's
                              * second copy: the second pass (rep) */
};
/* PC (2026-11-06): the pass a vertex is drawn for (PsIn rep): the record's
 * copy (bits 0..1 of inst3.w: a C = Ad draw's instance, a pair's draw, the
 * fold's), plus one for a vertex of the doubled index stream's second half
 * (inst3.w holds 4 x the mesh's vertices above the copy's place) */
uint vu1_rep(float padw, uint vid)
{
    uint p = (uint)padw;
    uint nv = p >> 2;
    return (p & 3) + ((nv != 0 && vid >= nv) ? 1 : 0);
}
float pow_e(float x, int e)
{
    float x2 = x * x;
    float x4 = x2 * x2;
    if (e <= 4) return x4;
    float x8 = x4 * x4;
    if (e <= 8) return x8;
    return x8 * x8;
}
float4 pow_e4(float4 x, int e)
{
    return float4(pow_e(x.x, e), pow_e(x.y, e), pow_e(x.z, e), pow_e(x.w, e));
}
Vu1Clip vs_vu1(Vu1In i)
{
    Vu1Clip o;
    /* PC: a merged draw's part by the vertex (CbParts, first vertices
     * ascending), else the draw's own record */
    float2 texWH = i.inst0.xy;
    float4 rect = i.inst2;
    float4 lp = i.inst3;
    uint2 tsel = uint2(0xFFFF, 0);
    uint nParts = (uint)i.inst0.w;          /* (Vu1Inst parts) */
    if (nParts != 0) {
        /* (the part of its batch: the draw's parts by batch from inst2.y,
         * their records from inst2.x) */
        uint at = 4 * ((uint)i.inst2.x + (i.batch - (uint)i.inst2.y));
        uint4 a = instRecs.Load(at);
        texWH = asfloat(instRecs.Load(at + 1).xy);
        rect = asfloat(instRecs.Load(at + 2));
        lp = asfloat(instRecs.Load(at + 3));
        tsel = a.yz;
    }
    /* PC (2026-11-04): the lighting from the record: its block (LB: the
     * lights' ring, or the constants' L), program and exponent */
    int lightBase = (int)lp.x;
    int prog = (int)lp.y;
    int e = (int)lp.z;
    if (lightBase < 0) {
        prog = program;
        e = specExp;
    }
    float3 P = i.pos;
    float3 N = i.nrm;
    float2 ST = i.st;
    float4 c = float4(i.rgba);
    if (format == 1 || format == 2) {
#ifdef GT3_VULKAN
        /* (as o.pc below: the difference scaled and added in one fused step) */
        P = mad(morph, i.pos2 - i.pos, i.pos);
#else
        P = lerp(i.pos, i.pos2, morph);
#endif
        N = lerp(i.nrm, i.nrm2, morph);
        ST = lerp(i.st, i.st2, morph);
        if (format == 1)
            c = trunc(lerp(float4(i.rgba), float4(i.rgba2), morph));
    }
    /* PC (2026-11-07): 1 inside the hide box (the model's space); 2 the
     * whole part's translucent texels (hideC.w 2: a glass shell) */
    const float hide = hideC.w == 2 ? 2.0 : (hideC.w != 0 && all(abs(P - hideC.xyz) <= hideH.xyz)) ? 1.0 : 0.0;
    if (prog == 1) {                /* DIFFUSE */
        float4 d = max(LB(0) * N.x + LB(1) * N.y + LB(2) * N.z, 0);
        c = clamp(LB(3) + LB(4) * d.x + LB(5) * d.y + LB(6) * d.z + LB(7) * d.w, 0, LB(8));
    } else if (prog == 2) {         /* SPEC2* */
        float4 t = max(LB(0) * N.x + LB(1) * N.y + LB(2) * N.z, 0);
        c = clamp(LB(3) + LB(4) * t.x + LB(5) * t.y + LB(6) * pow_e(t.z, e) + LB(7) * pow_e(t.w, e), 0, LB(8));
    } else if (prog == 3) {         /* SPEC4* */
        float4 dl = max(LB(0) * N.x + LB(1) * N.y + LB(2) * N.z, 0);
        float4 dh = pow_e4(max(LB(8) * N.x + LB(9) * N.y + LB(10) * N.z, 0), e);
        c = clamp(LB(3) + LB(4) * dl.x + LB(5) * dl.y + LB(6) * dl.z + LB(7) * dl.w
                  + LB(11) * dh.x + LB(12) * dh.y + LB(13) * dh.z + LB(14) * dh.w, 0, LB(15));
    } else if (prog == 4) {         /* LOCAL* */
        float4 L0 = LB(0), L1 = LB(1), L2 = LB(2), L3 = LB(3), L4 = LB(4);
        float3 V = P - L3.xyz;
        float3 R = V - 2 * dot(V, N) * N;
        float r = max(dot(float3(L0.x, L1.x, L2.x), R) * rsqrt(max(dot(V, V), 1e-30)), 0);
        /* alpha 0x80: the program's vf09 = vf00 + I (127), w = 1 + 127, and
         * FTOI0.xyz replaces only the colour (0x1BF / 0x22C, 0x1D6 / 0x24A) */
        c = float4(trunc(L4.rgb * pow_e(r, e)), 128);
    } else if (prog == 5) {         /* ENVMTX */
        float4 L0 = LB(0), L1 = LB(1), L2 = LB(2), L3 = LB(3), L4 = LB(4), L5 = LB(5);
        float3 V = P - L3.xyz;
        float iv = rsqrt(max(dot(V, V), 1e-30));
        float3 R = (V - 2 * dot(V, N) * N) * iv;
        float3 Rv = R.x * L0.xyz + R.y * L1.xyz + R.z * L2.xyz;
        float m = 0.5 * rsqrt(max(Rv.x * Rv.x + Rv.y * Rv.y + (Rv.z + 1) * (Rv.z + 1), 1e-30));
        ST = float2(0.5 + Rv.x * m, 0.5 - Rv.y * m);
        c = trunc(c * (L4 + L5 * min(dot(V, N) * iv, 0)));
    } else if (prog == 6) {         /* ENVMAP */
        float4 L0 = LB(0), L1 = LB(1), L2 = LB(2), L3 = LB(3), L4 = LB(4), L5 = LB(5);
        float3 V = P - L3.xyz;
        float iv = rsqrt(max(dot(V, V), 1e-30));
        float3 Re = V - 2 * dot(V, N) * N;
        Re = Re.x * L0.xyz + Re.y * L1.xyz + Re.z * L2.xyz;
        float th;
        if (Re.x >= Re.z)
            th = (Re.x >= -Re.z) ? Re.z / Re.x : 6 - Re.x / Re.z;
        else
            th = (Re.x >= -Re.z) ? 2 - Re.x / Re.z : 4 + Re.z / Re.x;
        float y = Re.y * iv;
        ST = float2(L0.w * th + L1.w, L2.w * (y * y * y + 2 * y) + L3.w);
        c = trunc(c * (L4 + L5 * min(dot(V, N) * iv, 0)));
    } else if (prog == 7) {         /* CONST */
        c = clamp(c * LB(0) + LB(2), 0, LB(1));
    } else if (prog == 8) {         /* the flare program */
        /* the occlusion texel's R byte: from the strip on the GPU (the
         * queries just before wrote it), or flareO; 0: not drawn (beyond the
         * far plane: gs_vu1 drops the triangle) */
        float occ = flareO;
        if (flareGpu != 0)
            occ = round(flareStrip.Load(int3(flareX, flareY, 0)).r * 255.0);
        c = min(c * float4(LB(0).rgb, occ / 255.0), 255);
        if (occ == 0) {
            o.pc = float4(0, 0, 2, 1);
            o.st = float2(0, 0);
            o.color = float4(0, 0, 0, 0);
            o.zw = i.inst1;
            o.flat = i.inst0.z;
            o.rect = rect;
            o.tsel = tsel;
            o.rep = vu1_rep(i.inst3.w, i.vid);
            o.hide = hide;
            return o;
        }
    }
#ifdef GT3_VULKAN
    /* The y and z products each fused onto the sum, then the translation:
     * what the compiler makes of the expression below when a geometry stage
     * follows.  Written out, because a vertex stage that produces the
     * position itself (vs_vu1_direct) is held to the unfused products and
     * would place the same vertex a rounding step away. */
    o.pc = mad(P.zzzz, C[2], mad(P.yyyy, C[1], P.x * C[0])) + C[3];
#else
    o.pc = P.x * C[0] + P.y * C[1] + P.z * C[2] + C[3];
#endif
    o.st = ST * texWH;
    o.color = c;
    o.zw = i.inst1;
    o.flat = i.inst0.z;
    o.rect = rect;
    o.tsel = tsel;
    o.rep = vu1_rep(i.inst3.w, i.vid);      /* PC (2026-11-05): the record's copy: 0 / 1 (C = Ad), 2 the fold's;
                                             * PC (2026-11-06): or the doubled stream's half */
    o.hide = hide;
    return o;
}

/* The transform programs' projection of a clip-space vertex (docs/models.md
 * 3.3): q = 1 / w, STQ = (st q, q), XYZ through viewScale / viewCenter (here
 * to the target's NDC), F = min(w, fog start) q viewScale.w + viewCenter.w. */
/* PC: the GS Z times w.  The microcode's is pc.z through the viewport:
 * pc.z / w, scaled by about 2^23, kept the rounding of a course vertex's
 * products (hundreds of metres from the origin) as centimetres of depth a
 * few tens of metres away - a sign's arm through the sign, flickering as
 * the view moved.  A perspective projection makes Z a function of w, as
 * exact as the eye distance: zw.z != 0, Z = zw.x + zw.y / w (vu1_depth;
 * docs/renderer.md 4, "Precision"); else pc.z as the microcode takes it,
 * an overlay's offset zw.w on top (docs/renderer.md "Overlays").  (zw: the
 * draw's record, Vu1Clip) */
float gs_zw(float4 pc, float4 zw)
{
    if (zw.z != 0)
        return zw.y + zw.x * pc.w;
    return pc.z * viewScale.z + pc.w * viewCenter.z + pc.w * zw.w;
}
PsIn project_vu1(Vu1Clip v)
{
    PsIn o;
    float4 pc = v.pc;
    o.pos.x = ndcMap.x * pc.x + ndcMap.y * pc.w - pc.w;
    o.pos.y = pc.w - (ndcMap.z * pc.y + ndcMap.w * pc.w);
    o.pos.z = gs_zw(pc, v.zw) * zNorm;
    o.pos.w = pc.w;
    float q = 1.0 / pc.w;
    o.fog = clamp(viewCenter.w + viewScale.w * min(pc.w, limits.w) * q, 0, 255);
    o.color = v.color;
    o.stq = float3(v.st * q, q);
    o.tclamp = float4(-1e30, -1e30, 1e30, 1e30);
    o.rect = v.rect;
    o.tsel = v.tsel;
    o.rep = v.rep;
    o.hide = v.hide;
    return o;
}

/* The clipper's planes, as distances (inside >= 0): the guard band |x|,
 * |y| <= 2w (x, y x vBB0 = 0.5 against w) and |z| <= w. */
float clip_dist(float4 p, int k)
{
    if (k == 0) return 2 * p.w - p.x;
    if (k == 1) return 2 * p.w + p.x;
    if (k == 2) return 2 * p.w - p.y;
    if (k == 3) return 2 * p.w + p.y;
    if (k == 4) return p.w - p.z;
    return p.w + p.z;
}

Vu1Clip clip_lerp(Vu1Clip a, Vu1Clip b, float t)
{
    Vu1Clip o;
    o.pc = lerp(a.pc, b.pc, t);
    o.st = lerp(a.st, b.st, t);
    o.color = lerp(a.color, b.color, t);
    o.zw = a.zw;
    o.flat = a.flat;
    o.rect = a.rect;
    o.tsel = a.tsel;
    o.rep = a.rep;
    o.hide = lerp(a.hide, b.hide, t);
    return o;
}

/* PC: the VU1 microcode's polygon clipper (0x57A..0x762, Sutherland-Hodgman
 * over the six planes, docs/models.md 3.3).  The GS gets STQ = ST x Q and
 * Gouraud colours / fog interpolated linearly on the screen (noperspective
 * here); a triangle reaching past the camera (w <= 0) has no meaningful
 * screen-space values, and Direct3D's own clipping of such already
 * projected attributes gave the road under the bumper camera garbage
 * texture coordinates.  As on the PS2 the clipping is done first, in clip
 * space on the raw ST and colours, and every vertex is projected after it.
 * A triangle inside all six planes is projected unchanged; one outside one
 * plane entirely is dropped (the microcode's ADC). */
[maxvertexcount(21)]
void gs_vu1(triangle Vu1Clip t[3], inout TriangleStream<PsIn> outStream)
{
    bool inside = true;
    [unroll] for (int k = 0; k < 6; k++) {
        float d0 = clip_dist(t[0].pc, k), d1 = clip_dist(t[1].pc, k), d2 = clip_dist(t[2].pc, k);
        if (d0 < 0 && d1 < 0 && d2 < 0)
            return;
        if (d0 < 0 || d1 < 0 || d2 < 0)
            inside = false;
    }
    if (inside) {
        outStream.Append(project_vu1(t[0]));
        outStream.Append(project_vu1(t[1]));
        outStream.Append(project_vu1(t[2]));
        return;
    }

    Vu1Clip poly[9], next[9];
    [unroll] for (int z = 0; z < 9; z++) {
        poly[z] = t[0];
        next[z] = t[0];
    }
    poly[1] = t[1];
    poly[2] = t[2];
    int n = 3;
    [unroll] for (int p = 0; p < 6; p++) {
        int m = 0;
        for (int i = 0; i < n; i++) {
            Vu1Clip a = poly[i];
            Vu1Clip b = poly[i + 1 < n ? i + 1 : 0];
            float da = clip_dist(a.pc, p), db = clip_dist(b.pc, p);
            if (da >= 0)
                next[m++] = a;
            if ((da >= 0) != (db >= 0))
                next[m++] = clip_lerp(a, b, da / (da - db));
        }
        n = m;
        for (int j = 0; j < n; j++)
            poly[j] = next[j];
        if (n < 3)
            return;
    }
    /* flat shading: the triangle's provoking (kicking) colour on every piece */
    if (t[0].flat != 0)
        for (int f = 0; f < n; f++)
            poly[f].color = t[0].color;
    for (int v = 1; v + 1 < n; v++) {
        outStream.Append(project_vu1(poly[0]));
        outStream.Append(project_vu1(poly[v]));
        outStream.Append(project_vu1(poly[v + 1]));
        outStream.RestartStrip();
    }
}
/* PC (GPU time, 2026-11-03): a batch whose box lies inside all six planes
 * (vu1_draw: its corners through C) needs no clipper - every triangle takes
 * gs_vu1's inside path, its vertices projected unchanged: here, in the
 * vertex stage (a geometry stage of 21 vertices out ran for every triangle
 * of every model part) */
PsIn vs_vu1_direct(Vu1In i)
{
    return project_vu1(vs_vu1(i));
}
#endif

/* ---- Full-screen passes ------------------------------------------------- */
#ifdef SEC_FULL
FullOut vs_full(uint id : SV_VertexID)
{
    FullOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = uv;
    return o;
}
#endif

/* ---- The GS pixel pipeline ---------------------------------------------- */
#ifdef SEC_PS
Texture2D tex0 : register(t0);
Texture2D dstCopy : register(t1);           /* DATE, C = Ad: the target as the draw state found it */
#ifdef FB_INPUT
/* Vulkan: the same copy, attached to the pass beside the target (TargetStore::bind)
 * and read at the pixel being drawn - no pass ends to refresh it */
[[vk::input_attachment_index(1)]] [[vk::binding(34)]] SubpassInput<float4> dstInput;
#define DST_LOAD(p) dstInput.SubpassLoad()
#else
#define DST_LOAD(p) dstCopy.Load(int3((p).xy, 0))
#endif
SamplerState samp0 : register(s0);
cbuffer CbPs : register(b0) {
    float4 texRect;                 /* x0, y0, 1 / w, 1 / h (GS texels) */
    uint flags; float aref; float fix; float rowScale;
    float4 fogTa0;                  /* FOGCOL, TEXA.TA0 */
    float4 ta1;                     /* TEXA.TA1; y: PSF_BLEND_AD's selectors (A | B << 2 | D << 6) */
#ifdef GT3_VULKAN
    uint4 regionRepeat;             /* packed GS AND/OR for U/V, linear sampling, unused */
#endif
};
/* PC (2026-11-04): the mirror pass (MIRROR_PS: pgl_d3d.h mirror_ps) - the
 * bit the mirror already holds where this draw wrote: a pixel whose alpha
 * has it is discarded, the stencil op marks the others */
cbuffer CbMirror : register(b1) {
    uint4 mirrorKeep;
};
struct PsOut {
#ifdef GT3_VULKAN
    [[vk::location(0)]]
#endif
    float4 c0 : SV_Target0;
#ifdef GT3_VULKAN
    [[vk::location(0)]] [[vk::index(1)]]
#endif
    float4 c1 : SV_Target1;
#ifdef FOLD_PS
    float depth : SV_Depth;                 /* PC (2026-11-05): the mirror folded in (ps_body, pgl_d3d.h PSF_MIRROR) */
#endif
};
#ifdef FOLD_PS
Texture2D<float> zBuf : register(t17);      /* the depth buffer (bound read-only as the depth-stencil view) */
#endif
bool compare(float a, float ref, uint f)
{
    if (f == 0) return false;
    if (f == 1) return true;
    if (f == 2) return a < ref;
    if (f == 3) return a <= ref;
    if (f == 4) return a == ref;
    if (f == 5) return a >= ref;
    if (f == 6) return a > ref;
    return a != ref;
}
/* PC (2026-11-03): a merged VU1 draw's textures (pgl_d3d.h CbParts): its
 * part's slot - 0 tex0 / samp0 as ever, 1..15 these */
Texture2D mt1 : register(t2);   Texture2D mt2 : register(t3);   Texture2D mt3 : register(t4);
Texture2D mt4 : register(t5);   Texture2D mt5 : register(t6);   Texture2D mt6 : register(t7);
Texture2D mt7 : register(t8);   Texture2D mt8 : register(t9);   Texture2D mt9 : register(t10);
Texture2D mt10 : register(t11); Texture2D mt11 : register(t12); Texture2D mt12 : register(t13);
Texture2D mt13 : register(t14); Texture2D mt14 : register(t15); Texture2D mt15 : register(t16);
SamplerState ms1 : register(s1);   SamplerState ms2 : register(s2);   SamplerState ms3 : register(s3);
SamplerState ms4 : register(s4);   SamplerState ms5 : register(s5);   SamplerState ms6 : register(s6);
SamplerState ms7 : register(s7);   SamplerState ms8 : register(s8);   SamplerState ms9 : register(s9);
SamplerState ms10 : register(s10); SamplerState ms11 : register(s11); SamplerState ms12 : register(s12);
SamplerState ms13 : register(s13); SamplerState ms14 : register(s14); SamplerState ms15 : register(s15);
#ifdef MERGED_PS
float4 sample_slot(uint slot, float2 uv)
{
    [forcecase] switch (slot) {
    case 1: return mt1.SampleLevel(ms1, uv, 0);
    case 2: return mt2.SampleLevel(ms2, uv, 0);
    case 3: return mt3.SampleLevel(ms3, uv, 0);
    case 4: return mt4.SampleLevel(ms4, uv, 0);
    case 5: return mt5.SampleLevel(ms5, uv, 0);
    case 6: return mt6.SampleLevel(ms6, uv, 0);
    case 7: return mt7.SampleLevel(ms7, uv, 0);
    case 8: return mt8.SampleLevel(ms8, uv, 0);
    case 9: return mt9.SampleLevel(ms9, uv, 0);
    case 10: return mt10.SampleLevel(ms10, uv, 0);
    case 11: return mt11.SampleLevel(ms11, uv, 0);
    case 12: return mt12.SampleLevel(ms12, uv, 0);
    case 13: return mt13.SampleLevel(ms13, uv, 0);
    case 14: return mt14.SampleLevel(ms14, uv, 0);
    case 15: return mt15.SampleLevel(ms15, uv, 0);
    default: return tex0.SampleLevel(samp0, uv, 0);
    }
}
/* PC (2026-11-13): a replacement texture's sample (pgl_texrepl.h; the alpha
 * mode 3): through its mip levels, by the footprint's derivatives */
float4 sample_slot_grad(uint slot, float2 uv, float2 dx, float2 dy)
{
    [forcecase] switch (slot) {
    case 1: return mt1.SampleGrad(ms1, uv, dx, dy);
    case 2: return mt2.SampleGrad(ms2, uv, dx, dy);
    case 3: return mt3.SampleGrad(ms3, uv, dx, dy);
    case 4: return mt4.SampleGrad(ms4, uv, dx, dy);
    case 5: return mt5.SampleGrad(ms5, uv, dx, dy);
    case 6: return mt6.SampleGrad(ms6, uv, dx, dy);
    case 7: return mt7.SampleGrad(ms7, uv, dx, dy);
    case 8: return mt8.SampleGrad(ms8, uv, dx, dy);
    case 9: return mt9.SampleGrad(ms9, uv, dx, dy);
    case 10: return mt10.SampleGrad(ms10, uv, dx, dy);
    case 11: return mt11.SampleGrad(ms11, uv, dx, dy);
    case 12: return mt12.SampleGrad(ms12, uv, dx, dy);
    case 13: return mt13.SampleGrad(ms13, uv, dx, dy);
    case 14: return mt14.SampleGrad(ms14, uv, dx, dy);
    case 15: return mt15.SampleGrad(ms15, uv, dx, dy);
    default: return tex0.SampleGrad(samp0, uv, dx, dy);
    }
}
#else
float4 sample_slot(uint slot, float2 uv)
{
    return tex0.SampleLevel(samp0, uv, 0);
}
float4 sample_slot_grad(uint slot, float2 uv, float2 dx, float2 dy)
{
    return tex0.SampleGrad(samp0, uv, dx, dy);
}
#endif
#ifdef GT3_VULKAN
float4 region_tap(uint slot, int2 texel, float4 rect)
{
    if (regionRepeat.x != 0) texel.x = (texel.x & int(regionRepeat.x & 1023)) | int((regionRepeat.x >> 10) & 1023);
    if (regionRepeat.y != 0) texel.y = (texel.y & int(regionRepeat.y & 1023)) | int((regionRepeat.y >> 10) & 1023);
    return sample_slot(slot, (float2(texel) + 0.5 - rect.xy) * rect.zw);
}
float4 region_sample(uint slot, float2 tc, float4 rect)
{
    if (regionRepeat.z == 0) return region_tap(slot, int2(floor(tc)), rect);
    // Apply the GS AND/OR addressing to each bilinear tap, including the
    // two taps across a discontinuity in a non-contiguous region mask.
    float2 p = tc - 0.5, f = frac(p); int2 t = int2(floor(p));
    return lerp(lerp(region_tap(slot,t,rect),region_tap(slot,t+int2(1,0),rect),f.x),
                lerp(region_tap(slot,t+int2(0,1),rect),region_tap(slot,t+int2(1,1),rect),f.x),f.y);
}
#endif
/* PC (2026-11-10): [Graphics] AnisotropicFiltering (pgl_d3d.h PSF_ANISO): the
 * colour over the pixel's footprint along its long axis - up to ta1.w
 * (CbPs::pad2) taps across it, each the GS's own sample (the draw's sampler
 * at level 0: bilinear), weighted by its alpha, so a texel the alpha hides
 * adds nothing and its colour never shows (user: "a texture might have
 * negative space that's transparent, but it has latent RGB values that
 * suddenly become visible while anisotropic filtering is active" - PCSX2's,
 * whose hardware filter averages the colours alone).  The textures have one
 * level (no mipmaps), so the footprint's short axis stays the GS's.  None
 * taken - the footprint no longer than a texel across, the long axis less
 * than twice the short, or the check (ta1.z 1: CbPs::pad1, GT3PC_PGL_ANISO_ZERO;
 * 2 the taps unweighted, a comparison) - the centre's colour.  tcU: the unclamped GS texel coordinates; gxT, gyT:
 * their screen derivatives (ps_body, before any branch). */
float3 aniso_rgb(uint slot, uint fl, float2 tcU, float2 gxT, float2 gyT, float4 tclamp, float4 tr, float3 centre)
{
    const float lx = length(gxT), ly = length(gyT);
    const float minor = max(min(lx, ly), 1.0);
    const int n = (int)min(ceil(max(lx, ly) / minor), ta1.w);
    if (n <= 1 || ta1.z == 1)
        return centre;
    const float2 axis = lx >= ly ? gxT : gyT;
    const float2 across = lx >= ly ? gyT : gxT;     /* PC (2026-11-13): (a replacement's taps: their footprint) */
    const uint am = (fl >> 12) & 3;
    const bool tcc = (fl & 8) != 0;
    float3 sum = 0;
    float wsum = 0;
    [loop] for (int i = 0; i < 16; i++) {
        if (i >= n)
            break;
        const float2 tc = clamp(tcU + axis * ((i + 0.5) / n - 0.5), tclamp.xy, tclamp.zw);
        /* PC (2026-11-13): a replacement texture's tap (the alpha mode 3)
         * through its mip levels, its footprint a tap's share of the long
         * axis by the short one */
        float4 s;
        [branch] if (am == 3)
            s = sample_slot_grad(slot, (tc - tr.xy) * tr.zw, axis / n * tr.zw, across * tr.zw);
        else
            s = sample_slot(slot, (tc - tr.xy) * tr.zw);
        /* (the texel's alpha as ps_body takes it: the stored one, CT16's bit
         * 7 choosing TA1 / TA0, CT24's TA0 alike everywhere; TCC 0 none) */
        float w = 1;
        if (tcc && (am == 0 || am == 3))
            w = s.a;
        else if (tcc && am == 2)
            w = s.a >= 0.5 ? ta1.x : fogTa0.w;
        if (ta1.z == 2)
            w = 1;                          /* (GT3PC_PGL_ANISO_ZERO=2, a comparison: the colours alone averaged,
                                             * as a hardware anisotropic filter does - the latent colours shown) */
        sum += s.rgb * w;
        wsum += w;
    }
    return wsum > 0 ? sum / wsum : centre;
}
PsOut ps_body(float4 pos, float3 stq, float4 col, float fog, float4 tclamp, float4 rect, uint2 tsel, uint rep,
              float hide)
{
    PsOut o;
    /* PC (2026-11-07): inside the hide box (vs_vu1: the cockpit camera's
     * driver's head): a triangle wholly inside goes, one across it is cut
     * where the flag interpolates past a half.  (2: a glass shell's
     * translucent texels, below, once the texture has given the alpha) */
    if (hide > 0.5 && hide < 1.5)
        discard;
#ifdef MERGED_PS
    /* PC: a merged draw's part has its own texture flags (TME, TFX, TCC,
     * the alpha mode, full colours: pgl_d3d.h kPsTexFlags) - the merged
     * draws' variant only (ps_main_merged: the others keep the shader of
     * one texture, the slots' switch cost every pixel ~5 % of the GPU) */
    uint fl = tsel.x != 0xFFFF ? ((flags & ~0x80302Fu) | tsel.y) : flags;     /* (kPsTexFlags; PC 2026-11-10 PSF_ANISO) */
#else
    uint fl = flags;
#endif
    /* PC (2026-11-10): (PSF_ANISO: aniso_rgb) the GS texel coordinates and
     * their screen derivatives, here before any discard or branch
     * (unclamped: the clamp's edge is no edge of the footprint) */
    const float2 tcU = stq.xy / stq.z;
    const float2 gxT = ddx(tcU), gyT = ddy(tcU);
    uint scan = (fl >> 18) & 3;
    if (scan >= 2) {
        uint row = (uint)floor(pos.y / rowScale);
        if ((row & 1) == (scan & 1))
            discard;
    }
    if (fl & (1u << 20)) {
        /* DATE: bit 7 of the destination alpha must equal DATM, else the
         * pixel is not written (colour nor depth) */
        bool set = round(DST_LOAD(pos).a * 255.0) >= 128.0;
        if (set != ((fl & (1u << 21)) != 0))
            discard;
    }
#ifdef MODEL_PS
    /* A model's smooth colours (ps_model): the bias is added to the
     * interpolated colour, here.  Unmarked, a driver linking this shader
     * straight to a vertex shader may add it to the vertices' colours
     * instead and interpolate the sums, which rounds differently from the
     * same draw with the clipper's geometry stage in between (vs_vu1_direct
     * and gs_vu1 must give the same pixels). */
    precise float4 biased = col + 0.001;
    float4 c = floor(biased);
#else
    float4 c = floor(col + 0.001);
#endif
    if (fl & 1) {
        float2 tc = clamp(stq.xy / stq.z, tclamp.xy, tclamp.zw);
        /* PC: a VU1 draw's rectangle from its record (PSF_INST_RECT) */
        float4 tr = (fl & (1u << 24)) ? rect : texRect;
        float2 uv = (tc - tr.xy) * tr.zw;
        uint am = (fl >> 12) & 3;
        /* PC (2026-11-13): a replacement texture (the alpha mode 3,
         * pgl_texrepl.h): its colours through its mip levels, its alpha
         * from the first level as the game's own textures give theirs - the
         * alpha is a mask as often as a transparency here (the reflection
         * test reads its bit 7), and a mip level's mean of 128 and 125 is
         * neither.  The game's own have one level, as ever */
        float4 t0;
#ifdef GT3_VULKAN
        if (any(regionRepeat.xy != 0)) t0 = region_sample(tsel.x, tc, tr);
        else
#endif
        [branch] if (am == 3) {
            t0 = sample_slot_grad(tsel.x, uv, gxT * tr.zw, gyT * tr.zw);
            t0.a = sample_slot(tsel.x, uv).a;
        } else {
            t0 = sample_slot(tsel.x, uv);
        }
        float4 t = round(t0 * 255.0);
        /* PC (2026-11-10): (PSF_ANISO) the colour over the footprint; the
         * alpha the centre's, the GS's own */
        if (fl & 32u)
            t.rgb = round(aniso_rgb(tsel.x, fl, tcU, gxT, gyT, tclamp, tr, t0.rgb) * 255.0);
        if (am == 1) t.a = fogTa0.w;
        else if (am == 2) t.a = t.a >= 128 ? ta1.x : fogTa0.w;
        else if (am == 3) t.a = round(t0.a * 128.0);    /* PC (2026-11-13): the usual alpha -> the GS's (255 -> 0x80) */
        uint tfx = (fl >> 1) & 3;
        float3 rgb;
        float a;
        if (tfx == 1) rgb = t.rgb;
        else if (fl & (1u << 23)) rgb = floor(t.rgb * c.rgb / 255.0 + 0.5);
        else rgb = floor(t.rgb * c.rgb / 128.0);
        if (tfx >= 2) rgb += c.a;
        if ((fl & 8) == 0) a = c.a;
        else if (tfx == 0) a = floor(t.a * c.a / 128.0);
        else if (tfx == 2) a = t.a + c.a;
        else a = t.a;
        c = min(float4(rgb, a), 255.0);
    }
    /* PC (2026-11-07): a glass shell wound to face the eye (hide 2, the
     * cockpit camera): its translucent texels - the tint - go, its opaque
     * ones (the pillars drawn in the same batch) stay */
    if (hide > 1.5 && c.a < 112.0)
        discard;
    if (fl & 16) {
        float f = clamp(floor(fog), 0, 255);
        c.rgb = floor((f * c.rgb + (255.0 - f) * fogTa0.rgb) / 255.0);
    }
    c = clamp(c, 0, 255);
    uint gate = (fl >> 10) & 3;
    if (gate != 0) {
        bool ok = compare(c.a, aref, (fl >> 6) & 7);
        if (gate == 1 && !ok) discard;
        if (gate == 2 && ok) discard;
    }
    float cf = (fl & (1u << 17)) ? fix / 128.0 : c.a / 128.0;
    float aOut = c.a;
    if ((fl & (1u << 9)) && aOut < 128) aOut += 128;
    uint premul = (fl >> 14) & 7;
    float3 rgbOut = c.rgb / 255.0;
    if (premul == 1) rgbOut = saturate(c.rgb * (1.0 + min(cf, 1.0)) / 255.0);
    else if (premul == 2) rgbOut = saturate(c.rgb / 128.0);
    else if (premul == 3) rgbOut = min(cf, 1.0).xxx;
    else if (premul == 4) rgbOut = 0;
    else if (premul == 5) rgbOut = min(floor(c.rgb * cf), 255.0) / 255.0;   /* (Cs C) >> 7, C up to 2.0 */
    if (fl & (1u << 22)) {
        /* C = Ad (AdMode::Shader, blending off): the GS's ((A - B) Ad >> 7)
         * + D, clamped, with Cd and Ad from the copy of the target (t1) */
        float4 d = round(DST_LOAD(pos) * 255.0);
        uint s = (uint)ta1.y;
        uint sa = s & 3, sb = (s >> 2) & 3, sd = (s >> 6) & 3;
        float3 A = sa == 0 ? c.rgb : (sa == 1 ? d.rgb : 0);
        float3 B = sb == 0 ? c.rgb : (sb == 1 ? d.rgb : 0);
        float3 D = sd == 0 ? c.rgb : (sd == 1 ? d.rgb : 0);
        rgbOut = clamp(floor((A - B) * d.a / 128.0) + D, 0, 255) / 255.0;
    }
#ifdef MIRROR_PS
    /* (the mirror pass: nothing written but the stencil, where the alpha's
     * bit 7 is not the one held) */
    if ((aOut >= 128) == (mirrorKeep.x != 0))
        discard;
#endif
#ifdef FOLD_PS
    /* PC (2026-11-05): the mirror pass as the draw's last instance (pgl_d3d.h
     * PSF_MIRROR): the depth test done here against the depth buffer's own
     * value (the same floats and function as the fixed test: a draw with no
     * depth writes), a fragment that fails it discarded; a colour instance's
     * fragment then writes that value as its depth (the fixed test is EQUAL:
     * it passes, its stencil op as ever); the mirror instance's fragment,
     * where the alpha's bit 7 is not the one held, writes another value,
     * fails it, and the depth-fail stencil op marks the mirror (the rest
     * discarded).  The same fragments, tests and marks as the draw and its
     * mirror pass made, in one draw. */
    {
        const float stored = zBuf.Load(int3(pos.xy, 0));
        if ((fl & (1u << 31)) && !compare(pos.z, stored, (fl >> 28) & 7))
            discard;
        const uint mrep = (fl & (1u << 25)) ? 2 : 1;
        if (rep == mrep) {
            if ((aOut >= 128) == ((fl & (1u << 27)) != 0))
                discard;
            o.depth = stored == 1.0 ? 0.0 : 1.0;
        } else {
            o.depth = stored;
        }
    }
#endif
    float a1 = saturate(cf);
    if (fl & (1u << 25)) {
        /* PC (2026-11-05): a C = Ad draw as two instances (PSF_AD_INST): both
         * add Cs x DEST_ALPHA (Ad / 255 each, Ad / 128 together); the alpha
         * equation (o0.a + Ad (1 - o1.a)) leaves Ad for the first instance
         * and writes As for the second - as the two draws did.  (Or as two
         * draws of one instance each with the same state, the second drawn
         * from the record's second copy: rep 1 from it, draw_passes's pairs) */
        if (rep == 0) {
            aOut = 0;
            a1 = 0;
        } else {
            a1 = 1;
        }
    }
    o.c0 = float4(rgbOut, aOut / 255.0);
    o.c1 = float4(0, 0, 0, a1);
    return o;
}
PsOut ps_main(PsIn i) { return ps_body(i.pos, i.stq, i.color, i.fog, i.tclamp, i.rect, i.tsel, i.rep, i.hide); }
PsOut ps_main_flat(PsInFlat i)
{
    return ps_body(i.pos, i.stq, i.color, i.fog, i.tclamp, i.rect, i.tsel, i.rep, i.hide);
}
#ifdef FB_INPUT
PsOut ps_main_fb(PsIn i) { return ps_body(i.pos, i.stq, i.color, i.fog, i.tclamp, i.rect, i.tsel, i.rep, i.hide); }
PsOut ps_main_flat_fb(PsInFlat i)
{
    return ps_body(i.pos, i.stq, i.color, i.fog, i.tclamp, i.rect, i.tsel, i.rep, i.hide);
}
#endif
#ifdef MODEL_PS
/* Vulkan: the smooth-shaded VU1 draws' (the bias above) */
PsOut ps_model(PsIn i) { return ps_body(i.pos, i.stq, i.color, i.fog, i.tclamp, i.rect, i.tsel, i.rep, i.hide); }
PsOut ps_model_fb(PsIn i) { return ps_body(i.pos, i.stq, i.color, i.fog, i.tclamp, i.rect, i.tsel, i.rep, i.hide); }
#endif
/* PC (2026-11-04): the alpha mirror brought up to date from the target's
 * copy (t1): a pixel whose alpha has bit 7 set is kept (the stencil op
 * writes 1 there), the others discarded (the stencil cleared to 0 before) */
float4 ps_mirror_sync(float4 pos : SV_Position) : SV_Target0
{
    if (round(dstCopy.Load(int3(pos.xy, 0)).a * 255.0) < 128.0)
        discard;
    return float4(0, 0, 0, 0);
}
/* A Z-format frame drawn from a depth texture (graphics.md 8.3). */
float ps_depth_copy(PsIn i) : SV_Depth
{
    float2 tc = clamp(i.stq.xy / i.stq.z, i.tclamp.xy, i.tclamp.zw);
    float2 uv = (tc - texRect.xy) * texRect.zw;
    return tex0.SampleLevel(samp0, uv, 0).r;
}
float ps_depth_color(PsIn i) : SV_Depth
{
    uint4 c = (uint4)clamp(floor(i.color + 0.001), 0, 255);
    uint bits = (uint)ta1.z;
    uint z = c.r | (c.g << 8) | (c.b << 16) | (c.a << 24);
    if (bits == 24) z &= 0xFFFFFF;
    if (bits == 16) z = (c.r >> 3) | ((c.g >> 3) << 5) | ((c.b >> 3) << 10) | ((c.a >> 7) << 15);
    return (float)z * exp2(-(float)bits);
}
#endif

/* ---- The snapshot of a target, refreshed inside its pass (Vulkan) ---------- */
#ifdef SEC_SNAPSHOT
/* The target read at this pixel, written to the snapshot attached beside it
 * (location 1): the bytes a copy of the same rectangle would hold. */
[[vk::input_attachment_index(0)]] [[vk::binding(35)]] SubpassInput<float4> targetInput;
float4 ps_snapshot(float4 pos : SV_Position) : SV_Target1
{
    return targetInput.SubpassLoad();
}
#endif

/* ---- Presentation ---------------------------------------------------------- */
#ifdef SEC_PRESENT
Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);
cbuffer CbPresent : register(b0) {
    float4 srcRect;                 /* u0, v0, u1, v1 */
    float4 taps;                    /* the step between taps (u, v), the taps a side (x, y; 0 / 1: one) */
};
float4 ps_present(FullOut i) : SV_Target
{
    float2 uv = lerp(srcRect.xy, srcRect.zw, i.uv);
    int nx = max(1, (int)taps.z), ny = max(1, (int)taps.w);
    if (nx == 1 && ny == 1)
        return float4(tex0.SampleLevel(samp0, uv, 0).rgb, 1);
    /* the screen pixel's part of a larger picture, averaged (supersampling) */
    float2 o = uv - taps.xy * (float2(nx, ny) - 1.0) * 0.5;
    float3 sum = 0;
    [loop] for (int y = 0; y < ny; y++)
        [loop] for (int x = 0; x < nx; x++)
            sum += tex0.SampleLevel(samp0, o + taps.xy * float2(x, y), 0).rgb;
    return float4(sum / (nx * ny), 1);
}
#endif

/* ---- pfx_color_correction (graphics.md 8.5) ----------------------------- */
#ifdef SEC_PFX
Texture2D tex0 : register(t0);
Texture2D curveTex : register(t1);
cbuffer CbPfx : register(b0) {
    float4 colR;                    /* the matrix column of the R input (bytes) */
    float4 colG;
    float4 colB;
    float4 srcScale;                /* source pixels per destination pixel */
};
float3 curve(float i) { return round(curveTex.Load(int3((int)i, 0, 0)).rgb * 255.0); }
float4 ps_pfx_color(FullOut i) : SV_Target
{
    int2 sp = int2(i.pos.xy * srcScale.xy);
    float3 s = round(tex0.Load(int3(sp, 0)).rgb * 255.0);
    /* three sprite passes, each clamped (R, then + B, then + G) */
    float3 p1 = min(floor(curve(s.r) * colR.rgb / 128.0), 255.0);
    float3 p2 = min(p1 + floor(curve(s.b) * colB.rgb / 128.0), 255.0);
    float3 p3 = min(p2 + floor(curve(s.g) * colG.rgb / 128.0), 255.0);
    return float4(p3 / 255.0, 0);
}
#endif

/* ---- A byte plane read through a palette (graphics.md 8.6) -------------- */
#ifdef SEC_PLANE
Texture2D capTex : register(t0);            /* the captured frame (GS bytes) */
Texture2D palTex : register(t1);            /* the palette, n x 1 */
cbuffer CbPlane : register(b0) {
    int4 sel;                               /* channel, shift, mask */
};
float4 ps_plane(FullOut i) : SV_Target
{
    float4 s = capTex.Load(int3(i.pos.xy, 0));
    float b = sel.x == 0 ? s.r : sel.x == 1 ? s.g : sel.x == 2 ? s.b : s.a;
    uint idx = ((uint)round(b * 255.0) >> (uint)sel.y) & (uint)sel.z;
    return palTex.Load(int3((int)idx, 0, 0));
}
#endif

/* ---- A lens-flare occlusion query (pgl_flare.cpp, docs/renderer.md 8) --- */
#ifdef SEC_FLARE
Texture2D zTex : register(t0);              /* the screen's depth target (Z x zNorm) */
cbuffer CbFlare : register(b0) {
    int4 box;                               /* the copy's origin x0, y0; columns, rows */
    int4 rect[5];                           /* the shape's rectangles, x1 / y1 exclusive */
    int4 misc;                              /* nRects, ztest, Cs, halfY */
    float4 zs;                              /* native per GS pixel x / y, the shape's Z, - */
    int4 scr;                               /* the screen's GS width, height */
    float4 wx4[17];                         /* each copied column's weight in the final texel */
    float4 wy4[17];                         /* each copied row's */
};
/* The shape's alpha at a screen pixel after its depth-tested draw: 255
 * where it passed, 0 where it did not or outside it (the cleared box). */
float shape_alpha(int gx, int gy)
{
    gx = clamp(gx, 0, scr.x - 1);
    gy = clamp(gy, 0, scr.y - 1);
    bool inside = false;
    for (int r = 0; r < misc.x; r++)
        inside = inside || (gx >= rect[r].x && gx < rect[r].z && gy >= rect[r].y && gy < rect[r].w);
    if (!inside)
        return 0;
    int fy = misc.w != 0 ? gy / 2 : gy;
    float sz = zTex.Load(int3(int((gx + 0.5) * zs.x), int((fy + 0.5) * zs.y), 0)).r;
    bool ok = misc.y == 1 || (misc.y == 2 && zs.z >= sz) || (misc.y == 3 && zs.z > sz);
    return ok ? 255 : 0;
}
/* The reduction updates only alpha in a texel initialized to (255, 0, 0, 0).
 * The store modulates that red by the sprite colour, then blends
 * it against zero with the reduced alpha. Each GS operation truncates. */
float4 flare_result(uint vertexRed, float sum)
{
    uint a = (uint)clamp(floor(sum + 0.5), 0, 255);
    uint sourceRed = min((255u * vertexRed) >> 7, 255u);
    uint red = min((sourceRed * a) >> 7, 255u);
    return float4(red, 0, 0, a) / 255.0;
}

/* PC: the query as the GS computed it, without its emulation.  On the PS2 the
 * box's alpha is cleared, the shape drawn depth-tested at alpha 2.0 (0xFF),
 * the box copied 1:1 into the work buffer, halved in place to one texel by
 * bilinear sprites, and Cs x As >> 7 stored into the result texel.  The
 * halvings are linear: the final alpha is a weighted sum of the copied
 * pixels, the weights (exec_flare_query, the GS's own sequence, odd sizes and
 * in-place reads included) per axis.  Here each pixel's alpha is the depth
 * test at its GS pixel centre in the native depth, whatever the output
 * scale.  RGB = (Cs A) >> 7, alpha A, the texel the game reads back. */
float4 ps_flare(FullOut i) : SV_Target
{
    float sum = 0;
    for (int y = 0; y < box.w; y++) {
        float wy = wy4[y >> 2][y & 3];
        if (wy == 0)
            continue;
        for (int x = 0; x < box.z; x++) {
            float wx = wx4[x >> 2][x & 3];
            if (wx != 0)
                sum += wx * wy * shape_alpha(box.x + x, box.y + y);
        }
    }
    return flare_result((uint)misc.z, sum);
}

/* PC (2026-11-05): a frame's queries as one batch (pgl_d3d.h FlareRec,
 * flare_batch_draw; pgl_exec.cpp flare_queries_flush) instead of ps_flare's
 * loop in one pixel a query: a point per GS pixel of each query's box, its
 * weighted term added into the query's texel of a float scratch (the points
 * blend in primitive order - the loop's order: the same sums), then a point
 * per query converting its sum into the strip's texel as ps_flare does.
 * (ps_flare took 37 us of a GTX 1660 SUPER for one 10 x 10 lamp query,
 * serial in one thread with the next sprite's depth test waiting for it:
 * 5.7 ms of a night race's frame; the batch of the same queries 0.06 ms.) */
cbuffer CbFlareBatch : register(b1) {
    float4 fzs;                             /* native depth pixels per GS pixel x, y */
    int4 fscr;                              /* the screen's GS width, height, halfY; the draw's first record */
    int4 fstrip;                            /* the strip's width, height */
};
Texture2D flareZ : register(t3);            /* the screen's depth target */
Buffer<float4> flareWts : register(t4);     /* FlareWeights: 16 float4 of wx, 16 of wy a set */
Buffer<float4> flareRecs : register(t5);    /* FlareRec: 8 float4 a query */
Texture2D<float> flareSum : register(t6);   /* the sums */
struct FlarePt { float4 pos : SV_Position; float term : TEXCOORD0; };
struct FlareConv { float4 pos : SV_Position; float4 color : COLOR0; };
float4 flare_texel_pos(float2 t)
{
    return float4((t + 0.5) / float2(fstrip.xy) * float2(2, -2) + float2(-1, 1), 0, 1);
}
FlarePt vs_flare_pt(uint id : SV_VertexID, uint inst : SV_InstanceID)
{
    const int at = (fscr.w + (int)inst) * 8;
    const int4 box = asint(flareRecs.Load(at));
    const int4 m = asint(flareRecs.Load(at + 6));          /* nRects, ztest, Cs, weights */
    const float4 zt = flareRecs.Load(at + 7);               /* Z, texel x, texel y */
    const int x = (int)id % box.z, y = (int)id / box.z;     /* row by row, as the loop */
    FlarePt o;
    o.pos = flare_texel_pos(zt.yz);
    o.term = 0;
    const int gx = clamp(box.x + x, 0, fscr.x - 1), gy = clamp(box.y + y, 0, fscr.y - 1);
    bool inside = false;
    for (int r = 0; r < m.x; r++) {
        const int4 rc = asint(flareRecs.Load(at + 1 + r));
        inside = inside || (gx >= rc.x && gx < rc.z && gy >= rc.y && gy < rc.w);
    }
    if (!inside)
        return o;
    const int fy = fscr.z != 0 ? gy / 2 : gy;
    const float sz = flareZ.Load(int3(int((gx + 0.5) * fzs.x), int((fy + 0.5) * fzs.y), 0)).r;
    const bool ok = m.y == 1 || (m.y == 2 && zt.x >= sz) || (m.y == 3 && zt.x > sz);
    const float wx = flareWts.Load(m.w * 32 + (x >> 2))[x & 3];
    const float wy = flareWts.Load(m.w * 32 + 16 + (y >> 2))[y & 3];
    o.term = wx * wy * (ok ? 255.0 : 0.0);
    return o;
}
float4 ps_flare_pt(FlarePt i) : SV_Target
{
    return float4(i.term, 0, 0, 0);
}
FlareConv vs_flare_conv(uint id : SV_VertexID)
{
    const int at = (fscr.w + (int)id) * 8;
    const int4 m = asint(flareRecs.Load(at + 6));
    const float4 zt = flareRecs.Load(at + 7);
    FlareConv o;
    o.pos = flare_texel_pos(zt.yz);
    const float sum = flareSum.Load(int3(int2(zt.yz), 0));
    o.color = flare_result((uint)m.z, sum);
    return o;
}
float4 ps_flare_conv(FlareConv i) : SV_Target
{
    return i.color;
}
#endif

/* ---- A multisampled depth target's resolve (docs/renderer.md "Anti-aliasing") */
#ifdef SEC_DRESOLVE
Texture2DMS<float> zMs : register(t0);
float ps_depth_resolve(FullOut i) : SV_Depth
{
    return zMs.Load(int2(i.pos.xy), 0);     /* sample 0 */
}
#endif

/* ---- A multisampled colour target's resolve where the scissor lets it (the
 * part written since its copy: target_copy_srv): the samples' mean, as
 * ResolveSubresource gives it */
#ifdef SEC_CRESOLVE
Texture2DMS<float4> cMs : register(t0);
float4 ps_color_resolve(FullOut i) : SV_Target
{
    uint w, h, n;
    cMs.GetDimensions(w, h, n);
    float4 s = 0;
    for (uint k = 0; k < n; k++)
        s += cMs.Load(int2(i.pos.xy), k);
    return s / (float)n;
}
#endif

/* ---- FXAA over a race view's 3D picture (docs/renderer.md "Anti-aliasing") --
 * FXAA 3.11's quality algorithm (Timothy Lottes, NVIDIA): luma edges found
 * from the 3 x 3 neighbourhood, the edge's span searched both ways along it
 * (steps 1, 1.5, 2, 2, 2, 2, 4, 8 pixels), the pixel resampled across the
 * edge by its place in the span; sub-pixel aliasing blended by 1/2 (FXAA's
 * default 3/4 softens textures more).  Luma from the colour (the alpha byte
 * is the GS's own: kept). */
#ifdef SEC_FXAA
Texture2D tex0 : register(t0);              /* a copy of the picture */
SamplerState samp0 : register(s0);          /* linear, clamped */
cbuffer CbFxaa : register(b0) {
    float4 rcpFrame;                        /* 1 / width, 1 / height (native pixels) */
};
static const float3 kLuma = float3(0.299, 0.587, 0.114);
float fxaa_luma(float2 uv) { return dot(tex0.SampleLevel(samp0, uv, 0).rgb, kLuma); }
float4 ps_fxaa(FullOut i) : SV_Target
{
    const float subpix = 0.5, edgeThreshold = 0.125, edgeThresholdMin = 0.0625;
    float2 posM = i.uv;
    float4 rgbaM = tex0.SampleLevel(samp0, posM, 0);
    float lumaM = dot(rgbaM.rgb, kLuma);
    float lumaS = dot(tex0.SampleLevel(samp0, posM, 0, int2(0, 1)).rgb, kLuma);
    float lumaE = dot(tex0.SampleLevel(samp0, posM, 0, int2(1, 0)).rgb, kLuma);
    float lumaN = dot(tex0.SampleLevel(samp0, posM, 0, int2(0, -1)).rgb, kLuma);
    float lumaW = dot(tex0.SampleLevel(samp0, posM, 0, int2(-1, 0)).rgb, kLuma);
    float rangeMax = max(max(lumaN, lumaW), max(lumaE, max(lumaS, lumaM)));
    float rangeMin = min(min(lumaN, lumaW), min(lumaE, min(lumaS, lumaM)));
    float range = rangeMax - rangeMin;
    if (range < max(edgeThresholdMin, rangeMax * edgeThreshold))
        return rgbaM;
    float lumaNW = dot(tex0.SampleLevel(samp0, posM, 0, int2(-1, -1)).rgb, kLuma);
    float lumaSE = dot(tex0.SampleLevel(samp0, posM, 0, int2(1, 1)).rgb, kLuma);
    float lumaNE = dot(tex0.SampleLevel(samp0, posM, 0, int2(1, -1)).rgb, kLuma);
    float lumaSW = dot(tex0.SampleLevel(samp0, posM, 0, int2(-1, 1)).rgb, kLuma);
    float lumaNS = lumaN + lumaS, lumaWE = lumaW + lumaE;
    float subpixRcpRange = 1.0 / range;
    float subpixNSWE = lumaNS + lumaWE;
    float edgeHorz1 = -2.0 * lumaM + lumaNS, edgeVert1 = -2.0 * lumaM + lumaWE;
    float lumaNESE = lumaNE + lumaSE, lumaNWNE = lumaNW + lumaNE;
    float edgeHorz2 = -2.0 * lumaE + lumaNESE, edgeVert2 = -2.0 * lumaN + lumaNWNE;
    float lumaNWSW = lumaNW + lumaSW, lumaSWSE = lumaSW + lumaSE;
    float edgeHorz4 = abs(edgeHorz1) * 2.0 + abs(edgeHorz2);
    float edgeVert4 = abs(edgeVert1) * 2.0 + abs(edgeVert2);
    float edgeHorz3 = -2.0 * lumaW + lumaNWSW, edgeVert3 = -2.0 * lumaS + lumaSWSE;
    float edgeHorz = abs(edgeHorz3) + edgeHorz4, edgeVert = abs(edgeVert3) + edgeVert4;
    float subpixNWSWNESE = lumaNWSW + lumaNESE;
    float lengthSign = rcpFrame.x;
    bool horzSpan = edgeHorz >= edgeVert;
    float subpixA = subpixNSWE * 2.0 + subpixNWSWNESE;
    if (!horzSpan) lumaN = lumaW;
    if (!horzSpan) lumaS = lumaE;
    if (horzSpan) lengthSign = rcpFrame.y;
    float subpixB = subpixA * (1.0 / 12.0) - lumaM;
    float gradientN = lumaN - lumaM, gradientS = lumaS - lumaM;
    float lumaNN = lumaN + lumaM, lumaSS = lumaS + lumaM;
    bool pairN = abs(gradientN) >= abs(gradientS);
    float gradient = max(abs(gradientN), abs(gradientS));
    if (pairN) lengthSign = -lengthSign;
    float subpixC = saturate(abs(subpixB) * subpixRcpRange);
    float2 posB = posM;
    float2 offNP = horzSpan ? float2(rcpFrame.x, 0.0) : float2(0.0, rcpFrame.y);
    if (!horzSpan) posB.x += lengthSign * 0.5;
    if (horzSpan) posB.y += lengthSign * 0.5;
    float2 posN = posB - offNP, posP = posB + offNP;
    float subpixD = -2.0 * subpixC + 3.0;
    float subpixE = subpixC * subpixC;
    if (!pairN) lumaNN = lumaSS;
    float gradientScaled = gradient * 0.25;
    float lumaMM = lumaM - lumaNN * 0.5;
    float subpixF = subpixD * subpixE;
    bool lumaMLTZero = lumaMM < 0.0;
    float lumaEndN = fxaa_luma(posN) - lumaNN * 0.5;
    float lumaEndP = fxaa_luma(posP) - lumaNN * 0.5;
    bool doneN = abs(lumaEndN) >= gradientScaled;
    bool doneP = abs(lumaEndP) >= gradientScaled;
    const float steps[7] = {1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0};
    [loop] for (int s = 0; s < 7 && !(doneN && doneP); s++) {
        if (!doneN) {
            posN -= offNP * steps[s];
            lumaEndN = fxaa_luma(posN) - lumaNN * 0.5;
            doneN = abs(lumaEndN) >= gradientScaled;
        }
        if (!doneP) {
            posP += offNP * steps[s];
            lumaEndP = fxaa_luma(posP) - lumaNN * 0.5;
            doneP = abs(lumaEndP) >= gradientScaled;
        }
    }
    float dstN = horzSpan ? posM.x - posN.x : posM.y - posN.y;
    float dstP = horzSpan ? posP.x - posM.x : posP.y - posM.y;
    bool goodSpanN = (lumaEndN < 0.0) != lumaMLTZero;
    bool goodSpanP = (lumaEndP < 0.0) != lumaMLTZero;
    float spanLength = dstP + dstN;
    bool directionN = dstN < dstP;
    float dst = min(dstN, dstP);
    bool goodSpan = directionN ? goodSpanN : goodSpanP;
    float subpixG = subpixF * subpixF;
    float pixelOffset = dst * (-1.0 / spanLength) + 0.5;
    float subpixH = subpixG * subpix;
    float pixelOffsetGood = goodSpan ? pixelOffset : 0.0;
    float pixelOffsetSubpix = max(pixelOffsetGood, subpixH);
    if (!horzSpan) posM.x += pixelOffsetSubpix * lengthSign;
    if (horzSpan) posM.y += pixelOffsetSubpix * lengthSign;
    return float4(tex0.SampleLevel(samp0, posM, 0).rgb, rgbaM.a);
}
#endif
