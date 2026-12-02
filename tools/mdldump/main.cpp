/* mdldump - reads a GT3 model file as extracted from gt3.vol and decodes its prebuilt VU1 packets with the native
 * decoder (src/engine/pgl/native/vif_model.cpp) and writes
 *   <out>.obj / <out>.mtl  the geometry the model's command streams draw
 *                          (LOD / switch / morph choices below), in the
 *                          model's space (the matrices of the streams applied)
 *   <out>.txt              statistics: per packet the header's nVerts /
 *                          nPrims against the decoded vertices / triangles,
 *                          modes, PRIMs, warnings
 *
 *   mdldump FILE [-o OUTBASE] [--lod N] [--switch N] [--morph T] [--raw]
 *               [--set NAME] [--part N] [--no-obj]
 *
 * --raw draws every packet once (no command streams); --set / --part keep
 * one model set (by name) / one part; --no-obj writes the statistics only.
 *
 * File kinds (by their headers): a ModelSet "GTM1" (gadget/*.mdl), a wheel
 * file "GTTW" (wheel/*, menu/wheel/*), a car model file (cars/day|eve|night/*,
 * menu/cars/*: CarModelFile, the body ModelSet and the wheel file), a course
 * (courses/<region>/*: CourseData, its ModelSets and the SpriteModel's
 * packets), a course preview (menu/course/*.cdt: the ModelSet at +4), a
 * bare VifModel (race/flare.bin).  "GTTR" tyre files only hold
 * the tread texture: the tyre geometry is built at run time (T462).
 *
 * GTM1, sprite and VIF addresses are resolved against the original file
 * using each header's saved self address.  The command interpreter is modelset_run_part /
 * modelset_exec (T451) without the frustum tests and render states. */
#include "game/car/model/car_file_view.h"
#include "../model/model_pose.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using namespace gt3vif;

/* ------------------------------------------------------------------------ */
/* Little helpers                                                           */
/* ------------------------------------------------------------------------ */

using namespace gt3::tool;
using gt3::ModelSetView;

struct Options : PoseOptions {
    bool raw = false;       /* every packet once, no command streams */
    bool noObj = false;     /* statistics only */
    int onlyPart = -1;
};

struct ModelSetInfo {
    std::string name;
    const uint8_t *m;
    bool sprite;            /* a SpriteModel (packets only) */
};

/* ------------------------------------------------------------------------ */
/* The file                                                                 */
/* ------------------------------------------------------------------------ */

static std::vector<ModelSetInfo> openFile(gt3::AssetView file, std::string &kind,
                                          std::vector<const uint8_t *> &bareModels)
{
    const auto *buf = file.data;
    auto magic = [&](size_t offset, const char *tag) {
        const auto *p = file.at(offset, 4);
        return p && memcmp(p, tag, 4) == 0;
    };
    std::vector<ModelSetInfo> sets;
    auto addSet = [&](const char *name, size_t offset) {
        if (!file.at(offset, 0x40) || !magic(offset, "GTM1"))
            throw std::runtime_error(std::string("invalid GTM1 header for ") + name);
        sets.push_back({name, buf + offset, false});
    };
    if (!file.at(0, 0x10))
        throw std::runtime_error("truncated model file");
    if (magic(0, "GTM1")) {
        kind = "ModelSet (GTM1)";
        addSet("model", 0);
    } else if (magic(0, "GTTW")) {
        kind = "wheel file (GTTW)";
        const auto *model = gt3::CarFileView::wheelModel(file);
        if (!model)
            throw std::runtime_error("invalid wheel model");
        addSet("wheel", model - buf);
    } else if (magic(0, "GTTR")) {
        kind = "tyre file (GTTR): the tread texture only, the geometry is built at run time (T462)";
    } else if (gt3::CarFileView car(file); car.hasInfo()) {
        kind = "car model file (CarModelFile)";
        if (car.hasBodyAddress()) {
            if (!car.body())
                throw std::runtime_error("invalid car body header");
            addSet("body", car.body() - buf);
        }
        if (car.hasWheelAddress()) {
            const auto *wheel = gt3::CarFileView::wheelModel(car.wheelFile());
            if (!wheel)
                throw std::runtime_error("invalid embedded wheel model");
            addSet("wheel", wheel - buf);
        }
    } else if (rd32(buf) == 0 && rd32(buf + 4) == 0x40 && magic(0x40, "GTM1")) {
        kind = "course preview (.cdt: +4 ModelSet)";
        addSet("preview", 0x40);
    } else if (rd32(buf) == 0 && rd32(buf + 4) >= 0xA4 && magic(rd32(buf + 4), "GTM1")) {
        kind = "course (CourseData)";
        static const struct { uint32_t ofs; const char *name; } courseSets[] = {
            { 0x04, "model04" }, { 0x14, "envModel" }, { 0x24, "model24" }, { 0x34, "model34" },
            { 0x54, "model54" }, { 0x58, "model58" }, { 0x5C, "envSky" }, { 0x60, "model60" },
            { 0x6C, "model6C" },
        };
        for (const auto &c : courseSets)
            if (rd32(buf + c.ofs))
                addSet(c.name, rd32(buf + c.ofs));
        size_t spr = rd32(buf + 0x78);
        if (spr) {
            if (!file.at(spr, 0x2C))
                throw std::runtime_error("truncated sprite header");
            sets.push_back({"model78 (SpriteModel)", buf + spr, true});
        }
    } else if (rd32(buf) == 0 && rd16(buf + 0x0A) > 0 && rd16(buf + 0x0A) < 256) {
        kind = "bare VifModel";
        bareModels.push_back(buf);
    } else {
        kind = "unknown";
    }
    return sets;
}

/* ------------------------------------------------------------------------ */
/* Output                                                                   */
/* ------------------------------------------------------------------------ */

struct PacketStats {
    uint32_t verts = 0, tris = 0, batches = 0, flags = 0;
};

/* --exact: the positions as stored (before the draw's matrix) at full
 * precision, and each draw's matrix as hex floats ("# mtx"): what decides
 * whether two draws give the GPU bit-identical vertices (two copies of a
 * triangle tie in depth only then) */
static bool g_exact = false;

static void writeObj(FILE *obj, FILE *mtl, const std::vector<DrawCall> &calls,
                     const std::vector<ModelSetInfo> &sets, std::map<uint64_t, Mesh> &cache,
                     uint32_t &vOut, uint32_t &tOut)
{
    std::map<std::string, bool> mtls;
    uint32_t base = 1;
    vOut = tOut = 0;
    int callNo = 0;
    for (const DrawCall &d : calls) {
        uint64_t key = ((uint64_t)d.set << 32) | (uint32_t)d.packet;
        const Mesh &mesh = cache[key];
        if (mesh.vertices.empty())
            continue;
        fprintf(obj, "g set%d_part%d_pk%d_%d\n", d.set, d.part, d.packet, callNo++);
        if (g_exact) {
            /* --exact: the draw's matrix, as hex floats (two draws give the
             * GPU bit-identical vertices only with the same matrix and positions) */
            fprintf(obj, "# mtx");
            for (int i = 0; i < 16; i++)
                fprintf(obj, " %a", d.mtx.m[i / 4][i % 4]);
            fprintf(obj, "\n");
        }
        for (const Vertex &v : mesh.vertices) {
            float p[3], q[3];
            /* the morph weight as the program blends: (1 - w) a + w b */
            for (int c = 0; c < 3; c++)
                q[c] = v.pos[c] * (1.0f - d.morphWeight) + v.pos2[c] * d.morphWeight;
            xformPoint(d.mtx, q, p);
            if (g_exact)                    /* (the positions as stored: the GPU's input) */
                fprintf(obj, "v %.9g %.9g %.9g\n", q[0], q[1], q[2]);
            else if (mesh.attribs & ATTR_COLOR)
                fprintf(obj, "v %.6f %.6f %.6f %.4f %.4f %.4f\n", p[0], p[1], p[2],
                        std::min(1.0f, v.rgba[0] / 128.0f), std::min(1.0f, v.rgba[1] / 128.0f),
                        std::min(1.0f, v.rgba[2] / 128.0f));
            else
                fprintf(obj, "v %.6f %.6f %.6f\n", p[0], p[1], p[2]);
        }
        for (const Vertex &v : mesh.vertices)
            fprintf(obj, "vt %.6f %.6f\n", v.st[0], 1.0f - v.st[1]);
        for (const Vertex &v : mesh.vertices) {
            float n[3];
            xformDir(d.mtx, v.nrm, n);
            fprintf(obj, "vn %.5f %.5f %.5f\n", n[0], n[1], n[2]);
        }
        for (const Batch &b : mesh.batches) {
            char name[96];
            /* the part's texture (texmat_select: bits 0..8 the texture of
             * the table chosen by 0x2B / 0x2C, 9..15 the material) */
            snprintf(name, sizeof(name), "m%02X_t%d_tex%d_mat%d_prim%03X",
                     mesh.mode, d.texTable, b.tex & 0x1FF, b.tex >> 9, b.prim);
            if (!mtls[name]) {
                mtls[name] = true;
                fprintf(mtl, "newmtl %s\n# set %s mode %s prim %s\nKd 0.8 0.8 0.8\n\n", name,
                        sets[d.set].name.c_str(), modeToString(mesh.mode).c_str(),
                        primToString(b.prim).c_str());
            }
            fprintf(obj, "usemtl %s\n", name);
            for (uint32_t i = 0; i < b.indexCount; i += 3) {
                uint32_t a = mesh.indices[b.firstIndex + i] + base;
                uint32_t bb = mesh.indices[b.firstIndex + i + 1] + base;
                uint32_t c = mesh.indices[b.firstIndex + i + 2] + base;
                fprintf(obj, "f %u/%u/%u %u/%u/%u %u/%u/%u\n", a, a, a, bb, bb, bb, c, c, c);
            }
            tOut += b.indexCount / 3;
        }
        base += (uint32_t)mesh.vertices.size();
        vOut += (uint32_t)mesh.vertices.size();
    }
}

/* ------------------------------------------------------------------------ */
/* --selftest: synthetic packets for the VIF paths the files do not use     */
/* ------------------------------------------------------------------------ */

struct PacketWriter {
    std::vector<uint32_t> w;
    void code(uint32_t c) { w.push_back(c); }
    void f(float v) { uint32_t u; memcpy(&u, &v, 4); w.push_back(u); }
    void u(uint32_t v) { w.push_back(v); }
    /* GIF tag: NLOOP n, EOP, PRE, prim, PACKED, NREG 3, REGS ST RGBAQ XYZF2 */
    void giftag(uint32_t n, uint32_t prim)
    {
        code(0x6C01C0C0);                                   /* UNPACK V4-32 1 -> 0xC0 (FLG USN) */
        u(n | 0x8000);
        u(0x30004000 | (prim << 15));
        u(0x412);
        u(0);
    }
    void strips(std::initializer_list<int> lens)
    {
        uint32_t n = (uint32_t)lens.size();
        code(0x6200C040 | ((n + 1) << 16));                 /* UNPACK S-8 n+1 -> 0x40 */
        std::vector<uint8_t> b;
        b.push_back((uint8_t)n);
        for (int l : lens)
            b.push_back((uint8_t)((l - 2) * 3));
        while (b.size() % 4)
            b.push_back(0);
        for (size_t i = 0; i < b.size(); i += 4)
            u(b[i] | b[i + 1] << 8 | b[i + 2] << 16 | (uint32_t)b[i + 3] << 24);
    }
    uint32_t qwc()
    {
        while (w.size() % 4)
            w.push_back(0);
        return (uint32_t)(w.size() / 4);
    }
};

static int g_fails = 0;
#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); g_fails++; } } while (0)

static bool near(float a, float b) { return fabsf(a - b) < 1e-4f; }

static int selftest()
{
    DecodeOptions opt;
    /* 1. pgl_put_const_color's constant colour: STCYCL 0/4 (a filling write
     * without data), STROW, STMASK 0x55555555, UNPACK_M V4-32 -> 0x80 */
    {
        PacketWriter p;
        p.giftag(4, PRIM_TRISTRIP | PRIM_IIP);
        p.code(0x6804C000);                                 /* V3-32 4 -> 0 */
        float xyz[12] = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0 };
        for (float v : xyz) p.f(v);
        p.strips({ 4 });
        p.code(0x01000400);                                 /* STCYCL cl 0, wl 4 */
        p.code(0x30000000); p.u(0x10); p.u(0x20); p.u(0x30); p.u(0x80);    /* STROW */
        p.code(0x20000000); p.u(0x55555555);                /* STMASK: every field from the row */
        p.code(0x7C04C080);                                 /* UNPACK_M V4-32 4 -> 0x80, no data */
        p.code(0x01000404);                                 /* STCYCL 4 / 4 */
        Mesh m;
        bool ok = decodePart(p.w.data(), p.qwc(), 0, 0, 0x00, opt, m);
        CHECK(ok && m.vertices.size() == 4 && m.triangleCount() == 2);
        for (const Vertex &v : m.vertices)
            CHECK(v.rgba[0] == 0x10 && v.rgba[1] == 0x20 && v.rgba[2] == 0x30 && v.rgba[3] == 0x80);
        CHECK(m.warnings.empty());
        printf("const colour fill: %s\n", g_fails ? "fail" : "ok");
    }
    /* 2. format 3 (tri_draw16): V4-16 xyzw signed, V2-16 S T signed / 4096,
     * PRIM TRIANGLE, strips of 3 */
    {
        int before = g_fails;
        PacketWriter p;
        p.giftag(6, PRIM_TRIANGLE | PRIM_IIP | PRIM_TME);
        p.code(0x6D068000);                                 /* UNPACK V4-16 6 -> 0 (FLG, signed: USN clear) */
        int16_t xyzw[24] = { -100, 200, 300, 0, 1, 2, 3, 0, 4, 5, 6, 0,
                             7, 8, 9, 0, 10, 11, 12, 0, 13, 14, 15, 0 };
        for (int i = 0; i < 24; i += 2)
            p.u((uint16_t)xyzw[i] | (uint32_t)(uint16_t)xyzw[i + 1] << 16);
        p.strips({ 3, 3 });
        p.code(0x75068040);                                 /* UNPACK_M V2-16 6 -> 0x40 (signed) */
        int16_t st[12] = { 4096, 2048, -4096, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        for (int i = 0; i < 12; i += 2)
            p.u((uint16_t)st[i] | (uint32_t)(uint16_t)st[i + 1] << 16);
        p.code(0x6E06C080);                                 /* V4-8 6 -> 0x80 */
        for (int i = 0; i < 6; i++) p.u(0x80808080);
        Mesh m;
        decodePart(p.w.data(), p.qwc(), 0, 0, 0x60, opt, m);
        CHECK(m.vertices.size() == 6 && m.triangleCount() == 2);
        CHECK(near(m.vertices[0].pos[0], -100) && near(m.vertices[0].pos[1], 200) && near(m.vertices[0].pos[2], 300));
        CHECK(near(m.vertices[0].st[0], 1.0f) && near(m.vertices[0].st[1], 0.5f) && near(m.vertices[1].st[0], -1.0f));
        CHECK(m.vertices[0].rgba[0] == 0x80);
        /* the strip winding / kick order: list triangle (0 1 2) as (2 0 1) */
        CHECK(m.indices.size() == 6 && m.indices[0] == 2 && m.indices[1] == 0 && m.indices[2] == 1);
        printf("format 3 / TRIANGLE: %s\n", g_fails > before ? "fail" : "ok");
    }
    /* 3. morph format 1: xyz at 0 / 0x20, colours at 0x80 / 0xA0; a strip of
     * 5: triangles (0 1 2) (2 1 3) (2 3 4) in kick-first order */
    {
        int before = g_fails;
        PacketWriter p;
        p.giftag(5, PRIM_TRISTRIP | PRIM_IIP);
        p.code(0x6805C000);
        for (int i = 0; i < 15; i++) p.f((float)i);
        p.code(0x6805C020);
        for (int i = 0; i < 15; i++) p.f((float)(100 + i));
        p.strips({ 5 });
        p.code(0x6E05C080);
        for (int i = 0; i < 5; i++) p.u(0x01020304u * (i + 1));
        p.code(0x6E05C0A0);
        for (int i = 0; i < 5; i++) p.u(0xFFFFFFFF);
        Mesh m;
        decodePart(p.w.data(), p.qwc(), 0, 0, 0x20, opt, m);
        CHECK(m.vertices.size() == 5 && m.triangleCount() == 3 && (m.attribs & ATTR_MORPH));
        CHECK(near(m.vertices[1].pos[0], 3) && near(m.vertices[1].pos2[0], 103));
        CHECK(m.vertices[1].rgba[0] == 0x08 && m.vertices[1].rgba2[3] == 0xFF);
        static const uint32_t want[9] = { 2, 0, 1, 3, 2, 1, 4, 2, 3 };
        for (int i = 0; i < 9 && i < (int)m.indices.size(); i++)
            CHECK(m.indices[i] == want[i]);
        printf("morph format 1 / strip order: %s\n", g_fails > before ? "fail" : "ok");
    }
    /* 4. V4-5, a skipping write (STCYCL cl 2 wl 1), a fan */
    {
        int before = g_fails;
        PacketWriter p;
        p.giftag(3, PRIM_TRIFAN | PRIM_IIP);
        p.code(0x6803C000);                                 /* V3-32 3 -> 0: w from the next element */
        for (int i = 0; i < 9; i++) p.f((float)(i + 1));
        p.strips({ 3 });
        p.code(0x01000102);                                 /* STCYCL cl 2, wl 1: every other qword */
        p.code(0x6F02C080);                                 /* V4-5 2 -> 0x80, 0x82 */
        p.u(0x7FFF | 0x8000u << 16);
        p.code(0x01000404);
        p.code(0x6F01C081);                                 /* V4-5 1 -> 0x81 */
        p.u(0x001F);
        Mesh m;
        decodePart(p.w.data(), p.qwc(), 0, 0, 0x00, opt, m);
        CHECK(m.vertices.size() == 3 && m.triangleCount() == 1);
        CHECK(m.vertices[0].rgba[0] == 0xF8 && m.vertices[0].rgba[3] == 0);
        CHECK(m.vertices[2].rgba[0] == 0 && m.vertices[2].rgba[3] == 0x80);
        CHECK(m.vertices[1].rgba[0] == 0xF8 && m.vertices[1].rgba[1] == 0);
        printf("V4-5 / skipping write / fan: %s\n", g_fails > before ? "fail" : "ok");
    }
    /* 5. positions from vu1_unpack_xyz (preXyz) */
    {
        int before = g_fails;
        PacketWriter p;
        p.giftag(4, PRIM_TRISTRIP | PRIM_IIP | PRIM_TME);
        p.strips({ 4 });
        p.code(0x6804C080);
        for (int i = 0; i < 12; i++) p.f(i == 1 || i == 4 || i == 7 || i == 10 ? 1.0f : 0.0f);
        p.code(0x7404C040);                                 /* UNPACK_M V2-32 4 -> 0x40 */
        for (int i = 0; i < 8; i++) p.f(0.25f * i);
        float pre[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
        DecodeOptions o2;
        o2.preXyz = pre;
        o2.preXyzCount = 4;
        Mesh m;
        decodePart(p.w.data(), p.qwc(), 0, 0, 0x01, o2, m);
        CHECK(m.vertices.size() == 4 && (m.attribs & ATTR_EXT_POS) && near(m.vertices[3].pos[2], 12));
        CHECK(near(m.vertices[1].nrm[1], 1.0f) && near(m.vertices[3].st[1], 1.75f));
        CHECK(m.warnings.empty());
        printf("preXyz (disc / caliper quads): %s\n", g_fails > before ? "fail" : "ok");
    }
    printf("selftest: %d failure(s)\n", g_fails);
    return g_fails ? 1 : 0;
}

static int usage()
{
    fprintf(stderr,
            "usage: mdldump FILE [-o OUTBASE] [--lod N] [--switch N] [--morph T] [--raw]\n"
            "               [--set NAME] [--part N] [--no-obj]\n"
            "       mdldump --selftest\n");
    return 2;
}

int main(int argc, char **argv) try
{
    Options opt;
    const char *in = nullptr;
    std::string outBase;
    std::string onlySet;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "-o" && i + 1 < argc) outBase = argv[++i];
        else if (a == "--lod" && i + 1 < argc) opt.lod = atoi(argv[++i]);
        else if (a == "--switch" && i + 1 < argc) opt.sw = atoi(argv[++i]);
        else if (a == "--morph" && i + 1 < argc) opt.morph = (float)atof(argv[++i]);
        else if (a == "--raw") opt.raw = true;
        else if (a == "--no-obj") opt.noObj = true;
        else if (a == "--exact") g_exact = true;
        else if (a == "--set" && i + 1 < argc) onlySet = argv[++i];
        else if (a == "--part" && i + 1 < argc) opt.onlyPart = atoi(argv[++i]);
        else if (a == "--selftest") return selftest();
        else if (a[0] == '-') return usage();
        else in = argv[i];
    }
    if (in == nullptr)
        return usage();
    if (outBase.empty())
        outBase = in;

    FILE *f = fopen(in, "rb");
    if (f == nullptr) {
        fprintf(stderr, "cannot open %s\n", in);
        return 1;
    }
    if (fseek(f, 0, SEEK_END) != 0)
        throw std::runtime_error("cannot seek input file");
    long length = ftell(f);
    if (length < 0 || fseek(f, 0, SEEK_SET) != 0)
        throw std::runtime_error("cannot measure input file");
    size_t size = static_cast<size_t>(length);
    std::vector<uint8_t> storage(size);
    if (fread(storage.data(), 1, size, f) != size)
        throw std::runtime_error("read error");
    fclose(f);
    gt3::AssetView file{storage.data(), size};
    std::string kind;
    std::vector<const uint8_t *> bare;
    auto sets = openFile(file, kind, bare);

    std::string txtPath = outBase + ".txt";
    FILE *txt = fopen(txtPath.c_str(), "w");
    if (txt == nullptr) {
        fprintf(stderr, "cannot write %s\n", txtPath.c_str());
        return 1;
    }
    fprintf(txt, "file %s (%zu bytes): %s\n", in, size, kind.c_str());

    /* a bare VifModel: one pseudo set */
    std::map<uint64_t, Mesh> cache;
    std::vector<DrawCall> calls;
    uint32_t totalPk = 0, okPk = 0, totalWarn = 0;
    uint32_t sumHdrV = 0, sumHdrP = 0, sumV = 0, sumT = 0;

    auto decodePacket = [&](int set, int index, const uint8_t *vm, const char *setName) {
        uint64_t key = ((uint64_t)set << 32) | (uint32_t)index;
        Mesh &mesh = cache[key];
        ModelView model;
        if (!model.open(vm, file))
            throw std::runtime_error("truncated VIF part table");
        decodeModel(model, mesh);
        uint32_t nloop = 0, flags = 0;
        for (const Batch &b : mesh.batches) {
            nloop += b.nloop;
            flags |= b.flags;
        }
        bool match = nloop == mesh.nVertsHeader && mesh.triangleCount() == mesh.nPrimsHeader;
        totalPk++;
        okPk += match;
        sumHdrV += mesh.nVertsHeader;
        sumHdrP += mesh.nPrimsHeader;
        sumV += nloop;
        sumT += mesh.triangleCount();
        fprintf(txt, "  %s packet %4d: %-18s parts %3zu  verts %5u/%5u  tris %5u/%5u %s",
                setName, index, modeToString(mesh.mode).c_str(), mesh.batches.size(), nloop,
                mesh.nVertsHeader, mesh.triangleCount(), mesh.nPrimsHeader, match ? "ok" : "MISMATCH");
        if (mesh.scaleFlags)
            fprintf(txt, " scale %u", mesh.scaleFlags);
        std::map<uint16_t, int> prims;
        for (const Batch &b : mesh.batches)
            prims[b.prim]++;
        for (auto &pr : prims)
            fprintf(txt, " [%s x%d]", primToString(pr.first).c_str(), pr.second);
        if (flags)
            fprintf(txt, " flags %X", flags);
        fprintf(txt, "\n");
        for (const std::string &w : mesh.warnings) {
            fprintf(txt, "      ! %s\n", w.c_str());
            totalWarn++;
        }
    };

    for (size_t s = 0; s < sets.size(); s++) {
        const ModelSetInfo &si = sets[s];
        const auto *m = si.m;
        ModelSetView v{m, file};
        if (!onlySet.empty() && si.name.find(onlySet) == std::string::npos)
            continue;
        if (si.sprite) {
            uint16_t n = rd16(m + 0x16);
            fprintf(txt, "set %zu %s: %u packets\n", s, si.name.c_str(), n);
            for (int i = 0; i < n; i++) {
                const auto *vm = v.entry(0x28, n, i, sizeof(VifModelHeader));
                if (!vm)
                    continue;
                decodePacket((int)s, i, vm, si.name.c_str());
                /* spriteset_draw_part draws its packets in the current
                 * matrix: each once, as they are */
                DrawCall d = { (int)s, i, identity(), -1, 0.0f, -1 };
                calls.push_back(d);
            }
            continue;
        }
        fprintf(txt, "set %zu %s: parts %u packets %u materials %u tex %u texSets %u materialSets %u anim %s\n",
                s, si.name.c_str(), v.nParts(), v.nPackets(), v.nMaterials(), v.nTex(), v.nTexSets(),
                v.nMaterialSets(), v.anim() ? "yes" : "no");
        for (int i = 0; i < v.nPackets(); i++) {
            const auto *vm = v.packet(i);
            if (vm != nullptr)
                decodePacket((int)s, i, vm, si.name.c_str());
        }
        if (opt.raw) {
            for (int i = 0; i < v.nPackets(); i++) {
                DrawCall d = { (int)s, i, identity(), -1, 0.0f, -1 };
                calls.push_back(d);
            }
        } else {
            Interp it(opt, calls, (int)s, v);
            for (int p = 0; p < v.nParts(); p++) {
                if (opt.onlyPart >= 0 && p != opt.onlyPart)
                    continue;
                it.runPart(p);
            }
            if (it.unknownOps)
                fprintf(txt, "  (%d commands without a known operand size)\n", it.unknownOps);
        }
    }
    for (size_t b = 0; b < bare.size(); b++) {
        int s = (int)sets.size();
        sets.push_back({ "vifmodel", bare[b], false });
        decodePacket(s, 0, bare[b], "vifmodel");
        DrawCall d = { s, 0, identity(), -1, 0.0f, -1 };
        calls.push_back(d);
    }

    fprintf(txt, "packets %u, header counts matched %u; header verts %u prims %u, decoded verts %u tris %u; warnings %u\n",
            totalPk, okPk, sumHdrV, sumHdrP, sumV, sumT, totalWarn);

    if (opt.noObj) {
        fclose(txt);
        printf("%s: %s; %u packets (%u match their header counts), %u warnings\n", in, kind.c_str(),
               totalPk, okPk, totalWarn);
        return 0;
    }
    std::string objPath = outBase + ".obj", mtlPath = outBase + ".mtl";
    FILE *obj = fopen(objPath.c_str(), "w");
    FILE *mtl = fopen(mtlPath.c_str(), "w");
    if (obj == nullptr || mtl == nullptr) {
        fprintf(stderr, "cannot write %s\n", objPath.c_str());
        return 1;
    }
    size_t cut = mtlPath.find_last_of("/\\");
    std::string mtlName = cut == std::string::npos ? mtlPath : mtlPath.substr(cut + 1);
    fprintf(obj, "# mdldump %s: %s (lod %d, switch %d, morph %.2f%s)\nmtllib %s\n", in, kind.c_str(),
            opt.lod, opt.sw, opt.morph, opt.raw ? ", every packet" : "", mtlName.c_str());
    uint32_t vOut, tOut;
    writeObj(obj, mtl, calls, sets, cache, vOut, tOut);
    fclose(obj);
    fclose(mtl);
    fprintf(txt, "obj: %zu draws, %u vertices, %u triangles\n", calls.size(), vOut, tOut);
    fclose(txt);
    printf("%s: %s; %u packets (%u match their header counts), %u warnings; obj %zu draws, %u vertices, %u triangles\n",
           in, kind.c_str(), totalPk, okPk, totalWarn, calls.size(), vOut, tOut);
    return 0;
} catch (const std::exception &error) {
    fprintf(stderr, "mdldump: %s\n", error.what());
    return 1;
}
