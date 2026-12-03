/* Game commands recorded for the Vulkan renderer. */
#pragma once
#include "engine/pgl/vulkan/fsr4_types.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include "engine/pgl/native/pgl_bridge.h"
#include "engine/pgl/native/asset_view.h"
namespace pglr {
enum CmdType : uint8_t {
    CMD_REGS,           /* pgl's register flush */
    CMD_AD,             /* one A+D write */
    CMD_TARGET,         /* a render target's size */
    CMD_PRIM,           /* GS vertices */
    CMD_GIF,            /* a GIF block in the packet buffer */
    CMD_STRIP,          /* VU1 primitive program */
    CMD_TRI16,          /* tri_draw16 */
    CMD_MODEL,          /* a VU1 model part */
    CMD_UPLOAD,         /* an image upload */
    CMD_TEX1_UPLOAD,    /* a Tex1 set upload */
    CMD_READBACK,       /* a download */
    CMD_SUBCALL,        /* a recorded sub-list */
    CMD_PFX_COLOR,      /* the colour correction recipe */
    CMD_PFX_SPLIT,      /* the plane split recipe */
    CMD_FLARE_QUERY,    /* a lens-flare occlusion query (PglrFlareQuery) */
    CMD_HALF_BLEND,     /* the begin / end of draws at half strength (pglr_half_blend) */
    CMD_DESIGN,         /* the 2D design squeeze of the draws that follow (pglr_set_design_scale) */
    CMD_LINE_WIDTH,     /* the width of the lines that follow (pglr_set_line_width) */
    CMD_POST_AA,        /* a race view's 3D picture done: FXAA over it when chosen (pglr_post_aa) */
    CMD_GPU_SECTION,    /* GPU timing: the draws after it are this section's (pglr_gpu_section) */
    CMD_FSR_BEGIN, CMD_FSR_RESOLVE,
    CMD_CAPTURE_AFTERIMAGE,
    CMD_TEX_SOURCE      /* PC: the texture selected is a VRAM-less Tex1 set's (pglr_texture_source) */
};

/* PC (2026-11-05): key - the command's structure hashed as it is recorded
 * (cmd_regs_key / cmd_model_key, on the game thread, which has the time):
 * the resolved runs (pgl_exec.cpp run_scan_key) mix the keys of a run's
 * commands instead of reading their fields again. */
struct CmdRegs   { uint64_t mask; uint64_t reg[13]; uint64_t gen[10]; uint64_t key; };
struct CmdAd     { uint32_t addr; uint32_t pad; uint64_t value; };
/* (PC 2026-11-14: dx, dy above 0 - a buffer's detail, pglr_target_detail;
 * 0 for a size, w -1 for a buffer freed) */
struct CmdTarget { uint32_t base, fbw, psm; int32_t w, h; float dx, dy; };
struct CmdPrim   { uint32_t prim, flags; int32_t n; /* GsVertex[n] follow */ };
struct CmdGif    { const void *data; uint32_t qwc, flags; };
struct CmdStrip  {
    PglrVu1 vu; uint32_t prim; const float *xyz; const float *st; const uint32_t *rgba;
    uint32_t constRgba; int32_t n; int32_t nStrips; uint32_t flags; uint8_t lengths[64];
};
struct CmdTri16  { PglrVu1 vu; uint32_t prim; const int16_t *xyzw; const int16_t *st; const uint32_t *rgba; int32_t nTris; uint32_t flags; };
// A file-backed draw or upload borrows the entire asset through execution.
// The standalone x86 game supplies an empty span for its relocated data.
struct CmdModel {
    PglrVu1 vu;
    PglrModelPart part;
    uint32_t flags, pad;
    uint64_t key;
    gt3::AssetView file;
    // Preloaded VU positions follow the payload so moving or copying the list keeps the pose.
    const float *positions() const { return part.preXyzCount ? reinterpret_cast<const float *>(this + 1) : nullptr; }
};
struct CmdUpload { uint32_t dbp, dbw, dpsm; int32_t dx, dy, w, h; const void *data; };
/* vramBase: the block the set was linked for when the upload was recorded
 * (tex1_upload_packet baked its BITBLTBUF headers into the packet then; only
 * the pixels are DMA references, read when the list runs).  PC: followed by
 * copyBytes bytes containing the recorded header and tables. The game
 * relinks the live tables while the executor runs the list. */
struct CmdTex1   { const void *img; uint32_t vramBase; uint32_t copyBytes; gt3::AssetView file; };
/* flags: READBACK_FLARE, the flare result strip's (pglr_readback_flare) */
struct CmdReadback {
    uint32_t sbp, sbw, spsm; int32_t sx, sy, w, h; void *dst;
    PglrReadbackFunc cb; uint32_t madr, arg;
    uint32_t flags;
};
enum : uint32_t { READBACK_FLARE = 1u };
struct CmdSubcall { const void *key; };
struct CmdPfxColor { uint32_t src, dst, fbw; int32_t w, h; uint32_t colR, colG, colB; uint8_t curve[768]; };
struct CmdPfxSplit { uint32_t src, r, g, b; int32_t w, h; };
struct CmdCaptureAfterimage { uint32_t base; };
struct CmdHalfBlend { int32_t begin; uint32_t base, fbw, psm; int32_t w, h; };
struct CmdDesign { float kx, ky; };
struct CmdLineWidth { float px; };
struct CmdFsrBegin {float ratio;};
struct CmdFsrResolve {uint32_t color,depth;gt3vk::FsrCamera camera;};
struct CmdPostAa { uint32_t base; int32_t w, h; };
struct CmdSection { int32_t id; };
struct CmdTexSource { const void *img; uint32_t vramBase; uint64_t tex0; uint32_t copyBytes; gt3::AssetView file; };  /* (+ as CmdTex1) */

/* A command list: commands in an arena, in program order. */
class CmdList {
public:
    using File = std::shared_ptr<const std::vector<uint8_t>>;
    // Keep an immutable file alive across queued execution, including copies
    // of this list. Legacy commands can still borrow their game arena.
    gt3::AssetView retainFile(const File &file);
    const File *fileOwner(gt3::AssetView view) const;
    void clear() { data_.clear(); offs_.clear(); keys_.clear(); files_.clear(); }
    bool empty() const { return offs_.empty(); }
    size_t size() const { return offs_.size(); }
    /* Appends a command of type t with `bytes' of payload; returns it. */
    void *add(CmdType t, size_t bytes);
    CmdModel &addModel(const PglrModelPart &part);
    // Snapshot the header and tables now. The executor reads pixel bytes later.
    // Returns false for an invalid asset, leaving the list untouched.
    bool addTex1(const void *image, uint32_t base, gt3::AssetView file, std::optional<uint64_t> sourceTex0 = {});
    CmdType type(size_t i) const { return (CmdType)data_[offs_[i]]; }
    const void *payload(size_t i) const { return &data_[offs_[i] + 16]; }
    /* PC (2026-11-05): a command's structure key (CmdRegs::key, CmdModel::key)
     * beside the types, so the resolved runs' scan (pgl_exec.cpp
     * run_scan_key) reads a packed array instead of each command's payload
     * (a cache line each: 6 % of the executor) */
    uint64_t key(size_t i) const { return keys_[i]; }
    void set_last_key(uint64_t k) { keys_.back() = k; }

private:
    std::vector<File> files_;
    std::vector<uint8_t> data_;
    std::vector<size_t> offs_;
    std::vector<uint64_t> keys_;
};

} // namespace pglr
