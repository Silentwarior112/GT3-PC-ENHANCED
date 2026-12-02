// Diagnostic geometry traversal for mdldump and the Vulkan car fixture.
// T451 part commands with caller-selected LOD, switch and morph choices.
#pragma once
#include "engine/gfx/model_set_view.h"
#include <cmath>
#include <vector>

namespace gt3::tool {
inline uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
inline uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
inline int16_t rds16(const uint8_t *p) { return (int16_t)rd16(p); }
inline float rdf(const uint8_t *p) { float v; memcpy(&v, p, 4); return v; }
/* ------------------------------------------------------------------------ */
/* Matrices (pgl: row vectors, v' = v * M, row 3 the translation)           */
/* ------------------------------------------------------------------------ */

struct Mat { float m[4][4]; };

inline Mat identity()
{
    Mat r = {};
    for (int i = 0; i < 4; i++)
        r.m[i][i] = 1.0f;
    return r;
}

/* a * b: a applied first */
inline Mat mul(const Mat &a, const Mat &b)
{
    Mat r = {};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            for (int k = 0; k < 4; k++)
                r.m[i][j] += a.m[i][k] * b.m[k][j];
    return r;
}

inline void xformPoint(const Mat &M, const float in[3], float out[3])
{
    for (int j = 0; j < 3; j++)
        out[j] = in[0] * M.m[0][j] + in[1] * M.m[1][j] + in[2] * M.m[2][j] + M.m[3][j];
}

inline void xformDir(const Mat &M, const float in[3], float out[3])
{
    for (int j = 0; j < 3; j++)
        out[j] = in[0] * M.m[0][j] + in[1] * M.m[1][j] + in[2] * M.m[2][j];
}

/* glRotate in the row-vector layout (pgl_rotate 0x00257CBC, vu0_rotate_x
 * / _y / _z): R applied first, M' = R * M. */
inline Mat rotation(float deg, float x, float y, float z)
{
    float len = sqrtf(x * x + y * y + z * z);
    Mat r = identity();
    if (len == 0.0f)
        return r;
    x /= len; y /= len; z /= len;
    float a = deg * 3.14159265f / 180.0f;
    float c = cosf(a), s = sinf(a), t = 1.0f - c;
    /* the column-vector GL matrix, transposed */
    float g[3][3] = {
        { t * x * x + c,     t * x * y - s * z, t * x * z + s * y },
        { t * x * y + s * z, t * y * y + c,     t * y * z - s * x },
        { t * x * z - s * y, t * y * z + s * x, t * z * z + c     },
    };
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r.m[i][j] = g[j][i];
    return r;
}

/* ------------------------------------------------------------------------ */
/* The command interpreter (modelset_run_part / modelset_exec, T451)        */
/* ------------------------------------------------------------------------ */

struct PoseOptions {
    int lod = 0;            /* command 0x07: the branch taken (0: the most detailed) */
    int sw = 0;             /* command 0x06: the branch taken */
    float morph = 0.0f;     /* command 0x35's position */
};

struct DrawCall {
    int set;                /* model set index in the file */
    int packet;
    Mat mtx;
    int texTable;           /* the ModelSet texture chosen by command 0x2B / 0x2C (-1 none) */
    float morphWeight;
    int part;               /* the command stream that drew it */
    int externalTexture = 0; /* register block in the second texture table (0x29) */
};

// Branch offsets are signed and relative to the operand itself.
struct Cursor {
    gt3::AssetView file;
    size_t pos;

    const uint8_t *take(size_t bytes)
    {
        const uint8_t *p = file.at(pos, bytes);
        if (!p)
            throw std::runtime_error("truncated model command stream");
        pos += bytes;
        return p;
    }

    void jump(int delta)
    {
        if (delta >= 0)
            take(static_cast<size_t>(delta));
        else if (static_cast<size_t>(-delta) <= pos)
            pos -= static_cast<size_t>(-delta);
        else
            throw std::runtime_error("model command branch outside file");
    }

    void branch16()
    {
        const int delta = rds16(take(2));
        jump(delta - 2);
    }
};

struct Interp {
    const PoseOptions &opt;
    std::vector<DrawCall> &calls;
    int setIndex;
    ModelSetView ms;
    Mat stack[3][64];
    int sp[3] = { 0, 0, 0 };
    int matrixMode = 0;
    int texTable = -1;
    int externalTexture = 0;
    int depth = 0;
    int unknownOps = 0;

    Interp(const PoseOptions &o, std::vector<DrawCall> &c, int set, ModelSetView view)
        : opt(o), calls(c), setIndex(set), ms(view)
    {
        for (int i = 0; i < 3; i++)
            stack[i][0] = identity();
    }
    Mat &cur() { return stack[matrixMode][sp[matrixMode]]; }

    void draw(int packet, float w, int part)
    {
        if (packet < 0 || packet >= ms.nPackets())
            return;
        DrawCall d;
        d.set = setIndex;
        d.packet = packet;
        d.mtx = stack[0][sp[0]];
        d.texTable = texTable;
        d.morphWeight = w;
        d.part = part;
        d.externalTexture = externalTexture;
        calls.push_back(d);
    }

    void runPart(int part)
    {
        if (part < 0 || part >= ms.nParts() || depth > 16)
            return;
        const auto *start = ms.part(part);
        if (!start)
            return;
        Cursor stream{ms.file, static_cast<size_t>(start - ms.file.data)};
        depth++;
        int saveTex = texTable;
        for (int guard = 0; guard < 1000000; guard++) {
            uint8_t op = *stream.take(1);
            if (op == 0)
                break;
            switch (op) {
            case 0x02: runPart(*stream.take(1)); break;
            case 0x03: runPart(rd16(stream.take(2))); break;
            case 0x04: draw(*stream.take(1), 0.0f, part); break;
            case 0x05: draw(rd16(stream.take(2)), 0.0f, part); break;
            case 0x35: {
                const auto *p = stream.take(4);
                int first = rd16(p), count = rd16(p + 2);
                float pos = opt.morph * (float)count;
                int k = (int)pos;
                if (!(k < count))
                    k = count - 1;
                draw(first + k, pos - (float)k, part);
                break;
            }
            case 0x34: stream.take(4); break;
            case 0x0A: {                        /* frustum test: taken as passed */
                int n = *stream.take(1);
                stream.take(n * 12 + 2);
                break;
            }
            case 0x0B: break;
            case 0x2B: texTable = *stream.take(1); break;
            case 0x2C: texTable = rd16(stream.take(2)); break;
            case 0x21: stream.take(4); break;
            case 0x22: case 0x23: break;
            /* modelset_exec */
            case 0x08: stream.jump(static_cast<int8_t>(*stream.take(1)) - 1); break;
            case 0x09: stream.branch16(); break;
            case 0x06: {
                stream.take(2);
                unsigned n = *stream.take(1);
                unsigned k = (unsigned)opt.sw;
                if (k >= n)
                    stream.take(n * 2);
                else {
                    stream.take(k * 2);
                    stream.branch16();
                }
                break;
            }
            case 0x07: {
                stream.take(0x10);
                int n = *stream.take(1);
                if (n == 0 || opt.lod < 0)
                    throw std::runtime_error("invalid LOD branch");
                int k = opt.lod;
                if (!(k < n))
                    k = n - 1;
                stream.take(k * 2);
                stream.branch16();
                break;
            }
            case 0x0C:
                if (sp[matrixMode] < 63) {
                    stack[matrixMode][sp[matrixMode] + 1] = cur();
                    sp[matrixMode]++;
                }
                break;
            case 0x0D: if (sp[matrixMode] > 0) sp[matrixMode]--; break;
            case 0x0E:
                matrixMode = *stream.take(1);
                if (matrixMode >= 3)
                    matrixMode = 0;
                break;
            case 0x0F: {
                const auto *p = stream.take(0x40);
                Mat m;
                for (int i = 0; i < 16; i++)
                    m.m[i / 4][i % 4] = rdf(p + 4 * i);
                cur() = m;
                break;
            }
            case 0x10: {
                const auto *p = stream.take(0x40);
                Mat m;
                for (int i = 0; i < 16; i++)
                    m.m[i / 4][i % 4] = rdf(p + 4 * i);
                cur() = mul(m, cur());              /* pgl_mult_matrix: m applied first */
                break;
            }
            case 0x11: {
                const auto *p = stream.take(12);
                Mat t = identity();
                t.m[3][0] = rdf(p); t.m[3][1] = rdf(p + 4); t.m[3][2] = rdf(p + 8);
                cur() = mul(t, cur());
                break;
            }
            case 0x12: {
                const auto *p = stream.take(12);
                Mat s = identity();
                s.m[0][0] = rdf(p); s.m[1][1] = rdf(p + 4); s.m[2][2] = rdf(p + 8);
                cur() = mul(s, cur());
                break;
            }
            case 0x13: {
                const auto *p = stream.take(16);
                cur() = mul(rotation(rdf(p), rdf(p + 4), rdf(p + 8), rdf(p + 12)), cur());
                break;
            }
            case 0x14: cur() = mul(rotation(rdf(stream.take(4)), 1, 0, 0), cur()); break;
            case 0x15: cur() = mul(rotation(rdf(stream.take(4)), 0, 1, 0), cur()); break;
            case 0x16: cur() = mul(rotation(rdf(stream.take(4)), 0, 0, 1), cur()); break;
            case 0x29: externalTexture = *stream.take(1); break;
            case 0x19: case 0x1F: case 0x2A: case 0x2F:
                stream.take(1);
                break;
            case 0x1C: case 0x20: stream.take(2); break;
            case 0x24: case 0x27: case 0x32: case 0x36: stream.take(4); break;
            case 0x31: stream.take(12); break;
            case 0x28: case 0x33: case 0x37: stream.take(16); break;
            default:
                if (op > 0x37 || op == 0x01 || op == 0x30)
                    unknownOps++;
                break;                          /* the rest: no operands */
            }
        }
        texTable = saveTex;
        depth--;
    }
};
} // namespace gt3::tool
