/* Shared recording entry points. The backend supplies the immediate-transfer
 * hooks and owns the frame/subpacket lists. Included inside extern "C". */
void pglr_regs(uint64_t mask, const uint64_t *reg, const uint64_t *gen)
{
    CmdRegs *c = (CmdRegs *)g_rec->add(CMD_REGS, sizeof(CmdRegs));
    c->mask = mask;
    memcpy(c->reg, reg, sizeof(c->reg));
    memcpy(c->gen, gen, sizeof(c->gen));
#if !defined(GT3PC_NATIVE_VULKAN)
    c->key = cmd_regs_key(mask, reg, gen);
    g_rec->set_last_key(c->key);
#else
    c->key = 0;
#endif
}

void pglr_ad(uint32_t gsReg, uint64_t value)
{
    CmdAd *c = (CmdAd *)g_rec->add(CMD_AD, sizeof(CmdAd));
    c->addr = gsReg;
    c->value = value;
#if !defined(GT3PC_NATIVE_VULKAN)
    g_rec->set_last_key(cmd_ad_key(gsReg, value));
#endif
}

void pglr_target(uint32_t baseBlock, uint32_t fbw, uint32_t psm, int width, int height)
{
    CmdTarget *c = (CmdTarget *)g_rec->add(CMD_TARGET, sizeof(CmdTarget));
    c->base = baseBlock;
    c->fbw = fbw;
    c->psm = psm;
    c->w = width;
    c->h = height;
    c->dx = 0.0f;
    c->dy = 0.0f;
}

/* PC (2026-11-14): pgl_bridge.h */
void pglr_target_detail(uint32_t baseBlock, int width, int height, float dx, float dy)
{
    CmdTarget *c = (CmdTarget *)g_rec->add(CMD_TARGET, sizeof(CmdTarget));
    c->base = baseBlock;
    c->fbw = 0;
    c->psm = 0;
    c->w = width;
    c->h = height;
    c->dx = dx > 0.0f ? dx : 1.0f;
    c->dy = dy > 0.0f ? dy : 1.0f;
}

void pglr_prim(uint32_t prim, const pgl::prim::GsVertex *v, int n, uint32_t flags)
{
    if (n <= 0)
        return;
    CmdPrim *c = (CmdPrim *)g_rec->add(CMD_PRIM, sizeof(CmdPrim) + sizeof(pgl::prim::GsVertex) * n);
    c->prim = prim;
    c->flags = flags;
    c->n = n;
    memcpy(c + 1, v, sizeof(pgl::prim::GsVertex) * n);
}

void pglr_gif(const void *data, uint32_t qwc, uint32_t flags)
{
    CmdGif *c = (CmdGif *)g_rec->add(CMD_GIF, sizeof(CmdGif));
    c->data = data;
    c->qwc = qwc;
    c->flags = flags;
}

void pglr_strip(const PglrVu1 *vu, uint32_t prim, const float *xyz, const float *st, const uint32_t *rgba,
                uint32_t constRgba, int n, const uint8_t *lengths, int nStrips, uint32_t flags)
{
    if (n < 3 || xyz == nullptr)
        return;
    CmdStrip *c = (CmdStrip *)g_rec->add(CMD_STRIP, sizeof(CmdStrip));
    c->vu = *vu;
    c->prim = prim;
    c->xyz = xyz;
    c->st = st;
    c->rgba = rgba;
    c->constRgba = constRgba;
    c->n = n;
    c->flags = flags;
    if (lengths != nullptr && nStrips > 0) {
        if (nStrips > 64)
            nStrips = 64;
        c->nStrips = nStrips;
        memcpy(c->lengths, lengths, nStrips);
    } else {
        c->nStrips = 1;
        c->lengths[0] = (uint8_t)n;
    }
}

void pglr_tri16(const PglrVu1 *vu, uint32_t prim, const int16_t *xyzw, const int16_t *st, const uint32_t *rgba,
                int nTris, uint32_t flags)
{
    CmdTri16 *c = (CmdTri16 *)g_rec->add(CMD_TRI16, sizeof(CmdTri16));
    c->vu = *vu;
    c->prim = prim;
    c->xyzw = xyzw;
    c->st = st;
    c->rgba = rgba;
    c->nTris = nTris;
    c->flags = flags;
}

void pglr_model_part(const PglrVu1 *vu, const PglrModelPart *part, uint32_t flags)
{
    CmdModel *c = (CmdModel *)g_rec->add(CMD_MODEL, sizeof(CmdModel));
    c->vu = *vu;
    c->part = *part;
    c->flags = flags;
    c->pad = 0;
#if !defined(GT3PC_NATIVE_VULKAN)
    c->key = cmd_model_key(*vu, *part, flags);
    g_rec->set_last_key(c->key);
#else
    c->key = 0;
#endif
}

void pglr_upload(uint32_t dbp, uint32_t dbw, uint32_t dpsm, int dx, int dy, int w, int h, const void *data,
                 int immediate)
{
    if (immediate) {
        exec_wait();                        /* PC: (the registry: the executor thread's) */
        fpu::DefaultFpuMode fpuMode;
        registry_upload(dbp, dbw, dpsm, dx, dy, w, h, data,
                        gstex::image_bytes(dpsm, (uint32_t)w, (uint32_t)h));
        return;
    }
    CmdUpload *c = (CmdUpload *)g_rec->add(CMD_UPLOAD, sizeof(CmdUpload));
    c->dbp = dbp;
    c->dbw = dbw;
    c->dpsm = dpsm;
    c->dx = dx;
    c->dy = dy;
    c->w = w;
    c->h = h;
    c->data = data;
}

/* tex1_upload_packet wrote each transfer's BITBLTBUF (DBP) into the packet
 * when it was called and only referenced the pixels; the set can be linked
 * for another block (tex1_set_vram_base) before the list executes - the
 * VRAM allocator evicts and reloads sets within a frame, TexSet::load moves
 * a wheel face for every wheel - so the base is taken now. */
void pglr_tex1_upload(const void *tex1Image, int immediate)
{
    const uint32_t base = registry_tex1_base(tex1Image);
    if (immediate) {
        exec_wait();                        /* PC: (the registry: the executor thread's) */
        fpu::DefaultFpuMode fpuMode;
        registry_tex1_upload(tex1Image, base, nullptr);
        return;
    }
    /* PC: the set's header and tables as they are now, with the base (the
     * executor reads them a frame later; the game relinks them in place) */
    const size_t n = registry_tex1_copy_size(tex1Image);
    CmdTex1 *c = (CmdTex1 *)g_rec->add(CMD_TEX1_UPLOAD, sizeof(CmdTex1) + n);
    c->img = tex1Image;
    c->vramBase = base;
    c->copyBytes = (uint32_t)n;
    registry_tex1_copy(tex1Image, c + 1);
}

void pglr_texture_source(const void *tex1Image, uint32_t vramBase, uint64_t tex0)
{
    const size_t n = registry_tex1_copy_size(tex1Image);   /* (as pglr_tex1_upload's) */
    CmdTexSource *c = (CmdTexSource *)g_rec->add(CMD_TEX_SOURCE, sizeof(CmdTexSource) + n);
    c->img = tex1Image;
    c->vramBase = vramBase;
    c->tex0 = tex0;
    c->copyBytes = (uint32_t)n;
    registry_tex1_copy(tex1Image, c + 1);
}

void pglr_tex1_loaded(void *tex1Image)
{
    exec_wait();                            /* PC: (the registry: the executor thread's) */
    registry_tex1_loaded(tex1Image);
}

void pglr_model_written(const void *model)
{
    models_written(model);
}

void pglr_model_loaded(const void *model)
{
    models_loaded(model);
}

void pglr_modelset_loaded(const void *const *packets, int n)
{
    models_set_loaded(packets, n);
}

static bool g_nextReadbackFlare;            /* pglr_readback_flare */

void pglr_readback_flare(void)
{
    g_nextReadbackFlare = true;
}

void pglr_readback(uint32_t sbp, uint32_t sbw, uint32_t spsm, int sx, int sy, int w, int h, void *dst,
                   PglrReadbackFunc callback, uint32_t madr, uint32_t arg)
{
    CmdReadback *c = (CmdReadback *)g_rec->add(CMD_READBACK, sizeof(CmdReadback));
    c->flags = g_nextReadbackFlare ? READBACK_FLARE : 0;
    g_nextReadbackFlare = false;
    /* PC: a readback the game reads (or calls back for) executes the frame
     * at the kick (the flare strip's is read on the GPU, unless logged) */
    if (!(c->flags & READBACK_FLARE) || callback != nullptr || flare_log(false))
        g_frameReadback = true;
    c->sbp = sbp;
    c->sbw = sbw;
    c->spsm = spsm;
    c->sx = sx;
    c->sy = sy;
    c->w = w;
    c->h = h;
    c->dst = dst;
    c->cb = callback;
    c->madr = madr;
    c->arg = arg;
}

void pglr_sub_begin(const void *header)
{
    exec_wait();                            /* PC: (the sub-lists: the executor thread may call this one) */
    std::unique_ptr<CmdList> &l = g_subs[header];
    if (!l)
        l.reset(new CmdList());
    l->clear();
    g_recStack.push_back(g_rec);
    g_rec = l.get();
}

void pglr_sub_end(void)
{
    if (g_recStack.empty())
        return;
    g_rec = g_recStack.back();
    g_recStack.pop_back();
}

void pglr_sub_call(const void *header)
{
    CmdSubcall *c = (CmdSubcall *)g_rec->add(CMD_SUBCALL, sizeof(CmdSubcall));
    c->key = header;
}

void pglr_pfx_color_correction(uint32_t srcBlock, uint32_t dstBlock, uint32_t fbw, int w, int h,
                               const uint8_t *curve, uint32_t colR, uint32_t colG, uint32_t colB)
{
    CmdPfxColor *c = (CmdPfxColor *)g_rec->add(CMD_PFX_COLOR, sizeof(CmdPfxColor));
    c->src = srcBlock;
    c->dst = dstBlock;
    c->fbw = fbw;
    c->w = w;
    c->h = h;
    c->colR = colR;
    c->colG = colG;
    c->colB = colB;
    memcpy(c->curve, curve, sizeof(c->curve));
}

void pglr_pfx_split_rgb(uint32_t srcBlock, uint32_t blockR, uint32_t blockG, uint32_t blockB, int w, int h)
{
    CmdPfxSplit *c = (CmdPfxSplit *)g_rec->add(CMD_PFX_SPLIT, sizeof(CmdPfxSplit));
    c->src = srcBlock;
    c->r = blockR;
    c->g = blockG;
    c->b = blockB;
    c->w = w;
    c->h = h;
}

void pglr_flare_query(const PglrFlareQuery *query)
{
    PglrFlareQuery *c = (PglrFlareQuery *)g_rec->add(CMD_FLARE_QUERY, sizeof(PglrFlareQuery));
    *c = *query;
}

void pglr_set_design_scale(float kx, float ky)
{
    CmdDesign *c = (CmdDesign *)g_rec->add(CMD_DESIGN, sizeof(CmdDesign));
    c->kx = kx > 0.0f ? kx : 1.0f;
    c->ky = ky > 0.0f ? ky : 1.0f;
}

void pglr_set_line_width(float px)
{
    CmdLineWidth *c = (CmdLineWidth *)g_rec->add(CMD_LINE_WIDTH, sizeof(CmdLineWidth));
    c->px = px > 1.0f ? px : 1.0f;
}

void pglr_post_aa(uint32_t block, int w, int h)
{
    CmdPostAa *c = (CmdPostAa *)g_rec->add(CMD_POST_AA, sizeof(CmdPostAa));
    c->base = block;
    c->w = w;
    c->h = h;
}

void pglr_half_blend(int begin, uint32_t block, uint32_t fbw, uint32_t psm, int w, int h)
{
    CmdHalfBlend *c = (CmdHalfBlend *)g_rec->add(CMD_HALF_BLEND, sizeof(CmdHalfBlend));
    c->begin = begin;
    c->base = block;
    c->fbw = fbw;
    c->psm = psm;
    c->w = w;
    c->h = h;
}

void pglr_gpu_section(int id)
{
    CmdSection *c = (CmdSection *)g_rec->add(CMD_GPU_SECTION, sizeof(CmdSection));
    c->id = id;
}

void pglr_log_once(const char *key, const char *message)
{
    log_once(key, "%s", message);
}

