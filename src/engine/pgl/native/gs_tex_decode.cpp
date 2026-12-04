/* gs_tex_decode.cpp - GS texels -> RGBA8 (see the header). */
#include "engine/pgl/native/gs_tex_decode.h"
#include "engine/pgl/native/gs_tex_layout.h"

#include <algorithm>
#include <array>

namespace gstex {

uint32_t expand_ct16(uint32_t c, const Texa &texa)
{
    uint32_t r = (c & 0x1F) << 3;
    uint32_t g = ((c >> 5) & 0x1F) << 3;
    uint32_t b = ((c >> 10) & 0x1F) << 3;
    uint32_t a;
    if (c & 0x8000)
        a = texa.ta1;
    else
        a = (texa.aem && (c & 0x7FFF) == 0) ? 0 : texa.ta0;
    return r | (g << 8) | (b << 16) | (a << 24);
}

uint32_t expand_ct24(uint32_t c, const Texa &texa)
{
    c &= 0x00FFFFFF;
    uint32_t a = (texa.aem && c == 0) ? 0 : texa.ta0;
    return c | (a << 24);
}

uint32_t expand_direct(uint32_t psm, uint32_t raw, const Texa &texa)
{
    switch (psm) {
    case PSMCT32: case PSMZ32:
        return raw;
    case PSMCT24: case PSMZ24:
        return expand_ct24(raw, texa);
    case PSMCT16: case PSMCT16S: case PSMZ16: case PSMZ16S:
        return expand_ct16(raw, texa);
    default:
        return raw;
    }
}

/* ------------------------------------------------------------------------ */

static inline bool psm_t8_family(uint32_t psm) { return psm == PSMT8 || psm == PSMT8H; }

void ClutBuffer::load(const TexSpace &space, const Tex0 &t, const TexClut *texclut)
{
    bool ct32 = (t.cpsm == PSMCT32 || t.cpsm == PSMCT24);
    uint32_t n = psm_t8_family(t.psm) ? 256 : 16;
    uint32_t base = t.csa * 16;

    bool changed = !loaded_;
    loaded_ = true;
    if (t.csm == 0 && (ct32 || t.cpsm == PSMCT16 || t.cpsm == PSMCT16S)) {
        // In CSM1 each 16-entry bank occupies two rows of eight pixels in
        // one block. CT16 uses the same word ordering as CT32 with the
        // selected halfword already included in the address of entry zero.
        static constexpr uint8_t wordOrder[] = {0,1,4,5,8,9,12,13,2,3,6,7,10,11,14,15};
        static constexpr uint8_t emptyBlock[GS_BLOCK_BYTES] = {};
        for (uint32_t i = 0; i < n; i += 16) {
            uint32_t p = clut_csm1_position(i);
            uint32_t byte = pixel_bit_address(ct32 ? PSMCT32 : t.cpsm, t.cbp, 1, p & 15, p >> 4) >> 3;
            const uint8_t *block = space.block(byte / GS_BLOCK_BYTES);
            const uint8_t *bank = (block ? block : emptyBlock) + byte % GS_BLOCK_BYTES;
            uint32_t first = (base + i) & (ct32 ? 255 : 511);
            for (unsigned j = 0; j < 16; ++j) {
                const uint8_t *color = bank + 4 * wordOrder[j];
                uint16_t low = color[0] | ((uint16_t)color[1] << 8);
                changed |= words_[first + j] != low;
                words_[first + j] = low;
                if (ct32) {
                    uint16_t high = color[2] | ((uint16_t)color[3] << 8);
                    changed |= words_[256 + first + j] != high;
                    words_[256 + first + j] = high;
                }
            }
        }
        if (changed) ++revision_;
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t x, y, bw;
        if (t.csm == 0) {
            /* CSM1: 16 x 16 swizzled (T8) or 8 x 2 (T4), buffer width 64 */
            uint32_t p = (n == 256) ? clut_csm1_position(i) : i;
            x = (n == 256) ? (p & 15) : (p & 7);
            y = (n == 256) ? (p >> 4) : (p >> 3);
            bw = 1;
        } else {
            /* CSM2: a line in the palette image */
            x = (texclut ? texclut->cou * 16 : 0) + i;
            y = texclut ? texclut->cov : 0;
            bw = texclut ? texclut->cbw : 1;
        }
        uint32_t v = space.read(ct32 ? PSMCT32 : t.cpsm, t.cbp, bw, x, y);
        uint32_t entry = (base + i) & (ct32 ? 255 : 511);
        changed |= words_[entry] != (uint16_t)v;
        words_[entry] = (uint16_t)v;
        if (ct32) {
            changed |= words_[256 + entry] != (v >> 16);
            words_[256 + entry] = (uint16_t)(v >> 16);
        }
    }
    if (changed) ++revision_;
}

uint32_t ClutBuffer::lookup_raw(const Tex0 &t, uint32_t i) const
{
    uint32_t e = t.csa * 16 + (psm_t8_family(t.psm) ? (i & 255) : (i & 15));
    if (t.cpsm == PSMCT32 || t.cpsm == PSMCT24) {
        e &= 255;
        return words_[e] | ((uint32_t)words_[256 + e] << 16);
    }
    return words_[e & 511];
}

uint32_t ClutBuffer::lookup(const Tex0 &t, uint32_t i, const Texa &texa) const
{
    uint32_t raw = lookup_raw(t, i);
    if (t.cpsm == PSMCT32 || t.cpsm == PSMCT24)
        return raw;
    return expand_ct16(raw, texa);
}

Tex0 pgl_clut_load(const Tex0 &tex0)
{
    Tex0 t2 = tex0;
    if (t2.csa != 0) {
        t2.psm = PSMT8;
        t2.csa = 0;
    }
    return t2;
}

/* ------------------------------------------------------------------------ */

// Indexed textures use the same pixel order within every 256-byte GS block.
// Resolve one block per row segment and expand each palette entry once.
template<uint32_t Psm>
static void decode_indexed(const TexSpace &space, const Tex0 &t, uint32_t tbp, uint32_t tbw,
                           uint32_t x0, uint32_t y0, uint32_t w, uint32_t h,
                           const ClutBuffer *clut, const Texa &texa, uint32_t *out, size_t stride)
{
    constexpr unsigned blockWidth = Psm == PSMT4 ? 32 : 16;
    static const auto positions = [] {
        std::array<uint16_t, blockWidth * 16> table{};
        for (unsigned y = 0; y < 16; ++y)
            for (unsigned x = 0; x < blockWidth; ++x)
                table[y * blockWidth + x] = Psm == PSMT4 ? column_index4(x, y) : column_index8(x, y);
        return table;
    }();
    std::array<uint32_t, Psm == PSMT4 ? 16 : 256> palette;
    for (unsigned i = 0; i < palette.size(); ++i)
        palette[i] = clut ? clut->lookup(t, i, texa) : i * 0x01010101u;

    for (uint32_t y = 0; y < h; ++y) {
        const auto *columns = positions.data() + ((y0 + y) & 15) * blockWidth;
        uint32_t *row = out + size_t(y) * stride;
        for (uint32_t x = 0; x < w;) {
            const unsigned first = (x0 + x) & (blockWidth - 1);
            const unsigned count = std::min(w - x, blockWidth - first);
            const auto *block = space.block(block_number(Psm, tbp, tbw, x0 + x, y0 + y));
            if (block) {
                for (unsigned i = 0; i < count; ++i) {
                    const unsigned offset = columns[first + i];
                    if constexpr (Psm == PSMT4)
                        row[x + i] = palette[(block[offset >> 1] >> ((offset & 1) * 4)) & 15];
                    else
                        row[x + i] = palette[block[offset]];
                }
            } else {
                std::fill_n(row + x, count, palette[0]);
            }
            x += count;
        }
    }
}

void decode_rect(const TexSpace &space, const Tex0 &t, uint32_t tbp, uint32_t tbw,
                 uint32_t x0, uint32_t y0, uint32_t w, uint32_t h,
                 const ClutBuffer *clut, const Texa &texa,
                 uint32_t *out, size_t stride)
{
    // Tiny regions are cheaper to sample directly than to expand a palette.
    if (uint64_t(w) * h >= 256) {
        if (t.psm == PSMT4)
            return decode_indexed<PSMT4>(space, t, tbp, tbw, x0, y0, w, h, clut, texa, out, stride);
        if (t.psm == PSMT8)
            return decode_indexed<PSMT8>(space, t, tbp, tbw, x0, y0, w, h, clut, texa, out, stride);
    }
    bool indexed = psm_indexed(t.psm);
    for (uint32_t y = 0; y < h; y++) {
        uint32_t *row = out + (size_t)y * stride;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t raw = space.read(t.psm, tbp, tbw, x0 + x, y0 + y);
            if (indexed)
                row[x] = clut ? clut->lookup(t, raw, texa) : (raw * 0x01010101u);
            else
                row[x] = expand_direct(t.psm, raw, texa);
        }
    }
}

Rect decode_region(const Tex0 &t, const Clamp &c)
{
    Rect r;
    r.w = t.width();
    r.h = t.height();
    if (c.wms == 2 && c.maxu >= c.minu) {
        r.x = c.minu;
        r.w = std::min(c.maxu - c.minu + 1, t.width() - std::min(c.minu, t.width()));
    }
    if (c.wmt == 2 && c.maxv >= c.minv) {
        r.y = c.minv;
        r.h = std::min(c.maxv - c.minv + 1, t.height() - std::min(c.minv, t.height()));
    }
    if (r.w == 0) r.w = 1;
    if (r.h == 0) r.h = 1;
    return r;
}

void decode_linear(uint32_t psm, const void *data, size_t bytes, uint32_t w, uint32_t h,
                   const uint32_t *palette, const Texa &texa, uint32_t *out, size_t stride)
{
    const uint8_t *s = static_cast<const uint8_t *>(data);
    uint32_t bitsPer = psm_transfer_bits(psm);
    uint64_t totalBits = (uint64_t)bytes * 8;
    uint64_t bitPos = 0;

    for (uint32_t y = 0; y < h; y++) {
        uint32_t *row = out + (size_t)y * stride;
        for (uint32_t x = 0; x < w; x++, bitPos += bitsPer) {
            if (bitPos + bitsPer > totalBits) {
                row[x] = 0;
                continue;
            }
            const uint8_t *p = s + (bitPos >> 3);
            uint32_t v;
            switch (bitsPer) {
            case 32: v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); break;
            case 24: v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16); break;
            case 16: v = (uint32_t)p[0] | ((uint32_t)p[1] << 8); break;
            case 8:  v = p[0]; break;
            default: v = (p[0] >> (bitPos & 4)) & 0xF; break;
            }
            if (psm_indexed(psm))
                row[x] = palette ? palette[v] : v * 0x01010101u;
            else
                row[x] = expand_direct(psm, v, texa);
        }
    }
}

} /* namespace gstex */
