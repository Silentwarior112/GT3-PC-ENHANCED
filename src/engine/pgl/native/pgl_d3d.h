/* pgl_d3d.h - the Direct3D 11 objects of the pgl renderer: shaders, input
 * layouts, state-object caches, dynamic buffers (pgl_d3d.cpp). */
#ifndef PGL_NATIVE_PGL_D3D_H
#define PGL_NATIVE_PGL_D3D_H

#include <cstddef>
#include <cstdint>

#include <d3d11.h>

#include "engine/pgl/native/pgl_render.h"
#include "engine/pgl/native/pgl_state_gs.h"
#include "engine/pgl/native/pgl_uniforms.h"

namespace pglr {

ID3D11Device *dev();
/* The immediate context: everything queued for the D3D thread is run first
 * (pgl_queue.h; nothing to wait for on the D3D thread itself). */
ID3D11DeviceContext *dc();
/* The immediate context as it is: for the calls queued (q::run's closures,
 * on the D3D thread) only. */
ID3D11DeviceContext *qdc();

void d3d_init();
enum class Vs { Gs, Vu1, Full, Vu1Direct };    /* PC: Vu1Direct - vs_vu1 without the clipper (vu1_draw) */
enum class Ps { Main, MainFlat, DepthCopy, Present, PfxColor, Plane, Flare, DepthResolve, Fxaa, ColorResolve,
                MirrorSync,                 /* PC: MirrorSync - the alpha mirror from a copy (mirror_sync) */
                MainFold, MainFlatFold,     /* PC (2026-11-05): ps_main / ps_main_flat with the mirror pass folded in (FOLD_PS) */
                /* PC (2026-11-15): ps_main / ps_main_flat shaded at every
                 * sample (SAMPLE_PS: AGSS, settings.h - a multisampled
                 * target's 3D draws, draw_passes) */
                MainSs, MainFlatSs };
inline bool ps_per_sample(Ps ps)
{
    return ps == Ps::MainSs || ps == Ps::MainFlatSs;
}
void bind_vs(Vs vs);
void bind_ps(Ps ps);
/* PC (2026-11-04): the mirror pass's pixel shader (docs/renderer.md 3,
 * "DATE"): ps_main / ps_main_flat (merged: the merged draws' variant) that
 * discards where the alpha it would write has the bit the mirror holds
 * (CbMirror keep, mirror_cb: 0 / 1) - the stencil op marks the rest; the
 * shader bound, the depth state and the blend state as the executor's cache
 * has them (the pass puts them back after itself).  PC (2026-11-15):
 * perSample, the variant shaded at every sample (a per-sample draw's pass:
 * the samples it marks are the ones the draw wrote). */
ID3D11PixelShader *mirror_ps(bool flat, bool merged, bool perSample = false);
/* PC (2026-11-15): the per-sample shaders were made (ps_4_1: feature level
 * 10.1, which MSAA needs too). */
bool per_sample_shaders();
ID3D11Buffer *mirror_cb(bool keep1);
ID3D11PixelShader *bound_ps();
const char *ps_name(ID3D11PixelShader *ps);     /* PC (2026-11-06): its name (the frame capture's notes) */
ID3D11DepthStencilState *bound_depth(uint8_t *stencilRef);
ID3D11BlendState *bound_blend();
/* Constant buffer contents (b0); skipped when equal to what is bound. */
void bind_vs_cb(const void *data, size_t bytes);
/* ps_flare's constants, in their own buffer (bound to slot b0 of the pixel
 * stage; the next bind_ps / bind_ps_cb puts cbPs back). */
void bind_flare_cb(const CbFlare &cb);
/* PC (2026-11-05): a batch of flare queries drawn (FlareRec; on the D3D
 * thread, in order with the draws, the records and weights copied along):
 * zSrv the screen's depth (null: no depth test), stripRtv the result strip's
 * view.  The caller forgets its bindings around it (d3d_invalidate). */
void flare_batch_draw(const FlareBatch &b, const FlareRec *recs, const FlareWeights *weights,
                      ID3D11ShaderResourceView *zSrv, ID3D11RenderTargetView *stripRtv, uint32_t capId);
void bind_ps_cb(const void *data, size_t bytes);
/* Forgets the bindings (another module bound its own). */
void d3d_invalidate();
/* The same without the geometry stage's reset queued: after a module that
 * used the context directly (and left no geometry shader bound). */
void d3d_forget();

/* Pipeline bindings through a cache of what is bound (redundant calls
 * skipped).  set_targets also unbinds PS slot 0 when the targets change
 * (D3D11 drops an SRV of a resource bound as output).
 * PC (2026-11-05): the cache is the submit stage's (pgl_queue.h sq; docs/
 * renderer.md 3, "The submit thread"): these, bind_vs .. bind_flare_cb and
 * d3d_invalidate / d3d_forget, called from the executor's thread while a
 * frame pipelines (q::t_forward: the passes - target copies and resolves,
 * the alpha mirror's sync, the effect recipes), go through the submit
 * thread's ring, in order with the draws, and take effect there.  What reads
 * the cache (vs_cb_bound, bound_*, d3d_check_bound) and the records' and
 * lighting rings (vu1_inst*, light_*) are the submit stage's alone. */
void set_targets(ID3D11RenderTargetView *rtv, ID3D11DepthStencilView *dsv, int w, int h);
void set_scissor(const D3D11_RECT &r);
void set_raster(ID3D11RasterizerState *s);
void set_blend(ID3D11BlendState *s);
void set_depth(ID3D11DepthStencilState *s, uint8_t stencilRef = 0);
void set_srv0(ID3D11ShaderResourceView *srv);
/* PS slot 1: the copy of the target a DATE draw reads its destination alpha
 * from (never a resource bound as output). */
void set_srv1(ID3D11ShaderResourceView *srv);
/* PC (2026-11-05): PS slot 17, the depth buffer's texture for a draw with its
 * mirror pass folded in (PSF_MIRROR; bound read-only as the depth-stencil
 * view then: Target::dsvRead); null for every other draw. */
void set_srv_z(ID3D11ShaderResourceView *srv);
void set_sampler0(ID3D11SamplerState *s);
void set_topology(D3D11_PRIMITIVE_TOPOLOGY t);
void set_vb(ID3D11Buffer *vb, UINT stride);
void set_ib(ID3D11Buffer *ib);
/* PC (2026-11-03): input slot 2, the VU1 vertices' batches (pgl_models.cpp
 * make_batch_buffer; null: streamed vertices - a buffer of zeros at stride
 * 0, read by no merged draw). */
void set_batch_vb(ID3D11Buffer *bvb);

/* PC (2026-11-03): the VU1 draws' records (Vu1Inst).  vu1_inst: the record's
 * number (the last one's again when equal), written to the executor's ring
 * of kVu1Insts (it waits for the D3D thread when that is full) and the
 * stream bound to input slot 1.  vu1_inst_upload (in the draw's call, on the
 * D3D thread): the records written so far copied into the GPU's ring - in
 * one map, the first draw of each run that needs one (NO_OVERWRITE, DISCARD
 * at the start of each cycle of the ring) - then the draw takes its record
 * as its first instance (vu1_inst_slot). */
constexpr uint32_t kVu1Insts = 1u << 16;
/* PC (2026-11-05): the rings a submitting thread writes - the records', the
 * lighting blocks', the constants' (pgl_d3d.cpp Rings) - are the thread's
 * own (the executor's when it submits itself, the submit thread's, the
 * submit workers'): made as the thread starts (d3d_thread_init), named to
 * the D3D thread by the draws' calls (thread_rings). */
struct Rings;
Rings *thread_rings();
void d3d_thread_init();
/* PC (2026-11-05): copies - the record `copies' times in consecutive places
 * (2: a C = Ad draw's two instances read places seq and seq + 1) */
uint32_t vu1_inst(const Vu1Inst &rec, uint32_t copies = 1);
void vu1_inst_upload(Rings *rg, uint32_t seq);
inline uint32_t vu1_inst_slot(uint32_t seq) { return seq & (kVu1Insts - 1); }
/* PC (2026-11-03): a merged draw's n part records and its own record rec
 * (Vu1Part, its texRect[0] set here), one after the other in one cycle of
 * the ring: rec's number (PC, 2026-11-05: rec `copies' times, as vu1_inst). */
uint32_t vu1_inst_parts(const Vu1Part *parts, uint32_t n, Vu1Inst rec, uint32_t copies = 1);
/* PC (2026-11-03): draws may be merged (the records' ring read as a buffer:
 * Direct3D 11.1's NO_OVERWRITE maps of a buffer a shader reads). */
bool merge_supported();
/* PC (2026-11-03): the VS constants bound are these bytes (a merged draw's
 * part needs its batch's to be the draw's). */
bool vs_cb_bound(const void *data, size_t bytes);
/* PC (2026-11-03): a merged VU1 draw queued: slots 1.. of its textures and
 * samplers (slot 0 bound as ever; the others where they changed), the
 * merged variant of the pixel shader bound (ps: the one bound, Main or
 * MainFlat) for the draw with record inst (vu1_inst_parts), the bound one
 * back after it; instances: 1, or 2 for a C = Ad draw (PSF_AD_INST). */
void draw_merged(ID3D11ShaderResourceView *const *srv, ID3D11SamplerState *const *samp, uint32_t nSlots, Ps ps,
                 uint32_t count, uint32_t first, int32_t base, uint32_t inst, uint32_t lights, uint32_t instances,
                 uint32_t capId);           /* (PC, 2026-11-06: capId - the frame capture's record, ~0u none) */
/* PC (2026-11-04): the lighting blocks' ring (pgl_d3d.cpp LightRing; docs/
 * renderer.md 4, "Lighting blocks"): a VU1 draw's block (CbVu1's L, 16
 * float4) goes in when it is not the last one or one still in the ring
 * (light_block: its number - the draw's record's lightBase; -1 without the
 * ring), read by vs_vu1 as a buffer (t2 of the vertex stage, lightBlocks);
 * the D3D thread copies the blocks published to the GPU's ring as draws
 * need them (light_upload, up to the number light_mark gave when the draw
 * was queued: a draw's blocks are all before it, and a new cycle of the
 * ring - a DISCARD map - takes nothing from the one before).  Without the
 * ring (light_supported false: no NO_OVERWRITE maps of a buffer a shader
 * reads) the block stays in CbVu1 and the constants are written whole. */
constexpr uint32_t kLightBlocks = 1u << 14;
bool light_supported();
int32_t light_block(const float (*L)[4]);
uint32_t light_mark();
void light_upload(Rings *rg, uint32_t upTo);

/* State objects.  PC (2026-11-05): adInst - the alpha equation of a C = Ad
 * draw of two instances (above): o0.a + Ad (1 - o1.a). */
ID3D11BlendState *blend_state(const pgl::gs::Blend &b, uint8_t writeMask, bool adInst = false);
ID3D11BlendState *blend_plain(uint8_t writeMask);
/* PC (2026-11-04): the stencil's part of a depth state (the alpha mirror of
 * the DATE draws, docs/renderer.md 3): None - off; Replace - every fragment
 * drawn writes ref (an alpha write whose bit 7 is known, or the mirror
 * pass's 1, or 0 before a mirror pass); DateKeep - the DATE test (equal to
 * ref, DATM), the mirror kept; DateInvert - the DATE test, the bit flipped
 * where drawn (an alpha write of the other value, or a DATE draw's mirror
 * pass).  PC (2026-11-05): the mirror
 * pass folded into its draw (PSF_MIRROR, the depth function EQUAL): the
 * colour instances pass the depth test and FoldReplace writes 0 where they
 * draw / FoldDate (the DATE test) keeps; the mirror instance's fragments fail
 * it and the depth-fail op writes ref 1 / flips the bit.
 * PC (2026-11-06): the mirror is stencil bit 1 (kMirrorBit); a ref of 1 in
 * the plans means that bit (stencil_ref_byte).  DatePair - a C = Ad draw of
 * two instances that flips the bit (the cars' env passes): the DATE test on
 * bit 1 and the op INCREMENT through bits 0..1.  The first instance passes
 * on a clear bit and counts 0 -> 1 (bit 1 still clear: the second instance
 * passes too) and the second counts 1 -> 2 (the bit set) - the keep of the
 * first draw and the invert of the second of the pair this replaces, in one
 * draw (pgl_exec.cpp draw_passes).  Both instances pass or fail together
 * (the same fragments, no depth writes between), so bit 0 is 0 after every
 * pair; Replace writes bits 0..1 (ref 0 / 2: bit 0 cleared as well), the
 * inverts and the fold's ops bit 1 alone. */
enum class StencilOp : uint8_t { None, Replace, DateKeep, DateInvert, FoldReplace, FoldDate, DatePair };
constexpr uint8_t kMirrorBit = 0x02;
inline uint8_t stencil_ref_byte(uint8_t ref) { return ref != 0 ? kMirrorBit : 0; }
ID3D11DepthStencilState *depth_state(bool test, pgl::gs::Compare func, bool write, StencilOp op = StencilOp::None,
                                     uint8_t ref = 0);
ID3D11RasterizerState *raster_state(int cull /* 0 none, 1 back, 2 front */, bool scissor);
ID3D11SamplerState *sampler_state(bool magLinear, bool minLinear, int wrapU, int wrapV);
/* PC (2026-11-13): a replacement texture's (pgl_texrepl.h): through its mip
 * levels - trilinear (aniso 1: the draws' use; the anisotropic taps are the
 * shader's, aniso_rgb), or the hardware's anisotropic filter at level aniso. */
ID3D11SamplerState *sampler_state_repl(int wrapU, int wrapV, int aniso);

/* GT3PC_FLICKER: the state the binding cache believes is bound for a draw
 * against what the context holds (texture: the draw samples slot 0, date:
 * slot 1; indexed: it reads the index buffer).  The bits that differ
 * (D3DB_*), described into what. */
enum : uint32_t {
    D3DB_RTV = 1u << 0, D3DB_DSV = 1u << 1, D3DB_VIEWPORT = 1u << 2, D3DB_SCISSOR = 1u << 3,
    D3DB_RASTER = 1u << 4, D3DB_BLEND = 1u << 5, D3DB_DEPTH = 1u << 6, D3DB_PS = 1u << 7, D3DB_VS = 1u << 8,
    D3DB_TOPO = 1u << 9, D3DB_VB = 1u << 10, D3DB_IB = 1u << 11, D3DB_SRV0 = 1u << 12, D3DB_SAMP0 = 1u << 13,
    D3DB_SRV1 = 1u << 14, D3DB_PSCB = 1u << 15, D3DB_VSCB = 1u << 16
};
uint32_t d3d_check_bound(bool texture, bool date, bool indexed, char *what, size_t n);
/* GT3PC_FLICKER: right after a draw, copies of what the GPU holds for it
 * (the constant buffers; the vertex range, an indexed draw's first `count'
 * vertices from baseVertex, and its index range) into slot `slot' of
 * staging set `set' (0..3, one per frame in flight), with hashes of what
 * was written.  Resolved once the GPU is done with that frame: bits per
 * slot, 1 VS constants, 2 PS constants, 4 vertices, 8 indices differ. */
void d3d_verify_copy(int set, uint32_t slot, bool indexed, uint32_t first, uint32_t count, int32_t baseVertex);
void d3d_verify_resolve(int set, uint32_t used, uint32_t *bits);

/* Dynamic vertex / index streams: copies data in, returns the first
 * element's index in the buffer. */
uint32_t stream_vertices(const void *data, uint32_t stride, uint32_t count, ID3D11Buffer **vb);
uint32_t stream_indices(const uint32_t *data, uint32_t count, ID3D11Buffer **ib);

/* A small RGBA8 texture with initial data (the colour filter's curve). */
bool make_texture(int w, int h, const uint32_t *rgba, Com<ID3D11Texture2D> &tex,
                  Com<ID3D11ShaderResourceView> &srv);

}  /* namespace pglr */

#endif /* PGL_NATIVE_PGL_D3D_H */
