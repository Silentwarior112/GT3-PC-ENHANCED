/* pc_car_addon_image.cpp - PC (2026-12-04, ROADMAP 120, no original): an
 * add-on car's picture as a texture of the menus (pc_car_addon_image.h). */
#include "libc.h"
#include "game/app/pc_car_addon_image.h"
#include "game/app/pc_hires_picture.h"      /* PC (2026-12-05, ROADMAP 121): a large PNG's own pixels */
#include "engine/pgl/G001_flare.h"           /* Tex1Image, tex1_relocate */
#include "engine/pgl/native/gs_imgs.h"       /* gstex::tex1_build */
#include "platform/modscript.h"             /* modscript::read_text: a file's bytes */
#include "platform/png_image.h"
#include "platform/scheduler.h"

#include <math.h>

#include <algorithm>
#include <atomic>                           /* PC (2026-12-08, ROADMAP 131): pictures read ahead */
#include <chrono>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

struct Entry {
    PcAddonTexture tex;
    bool ok;
};
std::map<std::wstring, Entry> g_cache;      /* by the file's path (a game thread's: one runs at a time) */

/* The work outside the game's CPU: the PNG decoded, fitted, its colours
 * reduced, the set made. */
struct Job {
    const std::string *file;                /* the PNG file's bytes */
    int maxW, maxH;
    std::vector<uint8_t> out;               /* the set, the file's form */
    int w = 0, h = 0;                       /* the texture's size */
    int srcW = 0, srcH = 0;                 /* the PNG's */
    int colors = 0;                         /* the PNG's colours when they were reduced (0: not) */
    std::string why;
    bool ok = false;
    /* PC (2026-12-05, ROADMAP 121): a PNG with more pixels than maxW x maxH -
     * its pixels for the screen (game/app/pc_hires_picture.h), at most
     * fine_side() of them a side; fineOnly: these alone (the set is there) */
    bool fineOnly = false;
    std::vector<uint8_t> fine;
    int fineW = 0, fineH = 0;
};

/* PC (2026-12-05, ROADMAP 121): the most pixels a picture keeps for the
 * screen along a side the game's own picture has `own' of: four times -
 * the dealer's 640 x 448 is 2560 x 1792 then, what a 4K screen shows of it -
 * and eight times for the small ones (the dealers' lists' 51 x 27, the
 * licence tests' 72 x 32). */
int fine_side(int own)
{
    return own * (own <= 128 ? 8 : 4);
}

/* w x h rows of R, G, B, A bytes scaled down to nw x nh (nw <= w, nh <= h):
 * each pixel the mean of the pixels it covers, the colours weighted by
 * their alpha. */
void scale_down(std::vector<uint8_t> &rgba, int w, int h, int nw, int nh)
{
    std::vector<uint8_t> out((size_t)nw * nh * 4);
    for (int y = 0; y < nh; y++) {
        const int y0 = (int)((long long)y * h / nh);
        const int y1 = std::max(y0 + 1, (int)((long long)(y + 1) * h / nh));
        for (int x = 0; x < nw; x++) {
            const int x0 = (int)((long long)x * w / nw);
            const int x1 = std::max(x0 + 1, (int)((long long)(x + 1) * w / nw));
            unsigned long long r = 0, g = 0, b = 0, a = 0;
            for (int sy = y0; sy < y1; sy++) {
                const uint8_t *p = &rgba[((size_t)sy * w + x0) * 4];
                for (int sx = x0; sx < x1; sx++, p += 4) {
                    r += (unsigned)p[0] * p[3];
                    g += (unsigned)p[1] * p[3];
                    b += (unsigned)p[2] * p[3];
                    a += p[3];
                }
            }
            const unsigned n = (unsigned)((x1 - x0) * (y1 - y0));
            uint8_t *d = &out[((size_t)y * nw + x) * 4];
            if (a != 0) {
                d[0] = (uint8_t)((r + a / 2) / a);
                d[1] = (uint8_t)((g + a / 2) / a);
                d[2] = (uint8_t)((b + a / 2) / a);
            }
            d[3] = (uint8_t)((a + n / 2) / n);
        }
    }
    rgba.swap(out);
}

/* ---- 256 colours ------------------------------------------------------------- */

struct Color {
    uint32_t rgba;                          /* 0xAABBGGRR, the GS's alpha (0 .. 0x80) */
    uint32_t count;
    uint8_t index;                          /* its palette entry */
};

/* A colour's four parts as the cuts measure them (the alpha's 0 .. 0x80
 * doubled: a step of alpha as wide as a step of a colour). */
inline int part(uint32_t c, int k)
{
    const int v = (int)((c >> (8 * k)) & 0xFF);
    return k == 3 ? std::min(255, v * 2) : v;
}

struct Box {
    size_t lo, hi;                          /* its colours: [lo, hi) of the list */
    unsigned long long pop;                 /* their pixels */
    int axis, range;                        /* its longest side */
    double score;
};

void measure(const std::vector<Color> &colors, Box *b)
{
    int mn[4] = {255, 255, 255, 255}, mx[4] = {0, 0, 0, 0};
    b->pop = 0;
    for (size_t i = b->lo; i < b->hi; i++) {
        for (int k = 0; k < 4; k++) {
            const int v = part(colors[i].rgba, k);
            mn[k] = std::min(mn[k], v);
            mx[k] = std::max(mx[k], v);
        }
        b->pop += colors[i].count;
    }
    b->axis = 0;
    b->range = 0;
    for (int k = 0; k < 4; k++)
        if (mx[k] - mn[k] > b->range) {
            b->range = mx[k] - mn[k];
            b->axis = k;
        }
    /* (the widest boxes first, the crowded ones among them) */
    b->score = b->hi - b->lo > 1 ? (double)b->range * b->range * sqrt((double)b->pop) : 0.0;
}

/* The picture's colours brought to 256 or fewer: a median cut of its
 * colours (by their pixels), each box's mean its palette entry, each
 * colour its box's entry.  PC (2026-12-08, the user: "is there some
 * post-processing on the images? I'm seeing noise / dithering on them which
 * we should not be doing"): no dithering (an opaque picture was dithered,
 * Floyd-Steinberg, which put a grain on the shadows and the paint) - a
 * picture of more than 256 colours is drawn from its own pixels in true
 * colour (build), these 256 only when there is no room for those.  *found:
 * the colours it had. */
void reduce_colors(std::vector<uint32_t> &px, int *found)
{
    std::vector<uint32_t> sorted(px);
    std::sort(sorted.begin(), sorted.end());
    std::vector<Color> colors;
    for (size_t i = 0; i < sorted.size();) {
        size_t j = i;
        while (j < sorted.size() && sorted[j] == sorted[i])
            j++;
        Color c;
        c.rgba = sorted[i];
        c.count = (uint32_t)(j - i);
        c.index = 0;
        colors.push_back(c);
        i = j;
    }
    *found = (int)colors.size();
    if (colors.size() <= 256)
        return;

    std::vector<Box> boxes;
    Box all;
    all.lo = 0;
    all.hi = colors.size();
    measure(colors, &all);
    boxes.push_back(all);
    while (boxes.size() < 256) {
        size_t pick = boxes.size();
        double best = 0.0;
        for (size_t i = 0; i < boxes.size(); i++)
            if (boxes[i].score > best) {
                best = boxes[i].score;
                pick = i;
            }
        if (pick == boxes.size())
            break;
        Box b = boxes[pick];
        const int axis = b.axis;
        std::sort(colors.begin() + (ptrdiff_t)b.lo, colors.begin() + (ptrdiff_t)b.hi,
                  [axis](const Color &x, const Color &y) { return part(x.rgba, axis) < part(y.rgba, axis); });
        unsigned long long half = 0;
        size_t mid = b.lo + 1;
        for (size_t i = b.lo; i < b.hi - 1; i++) {
            half += colors[i].count;
            mid = i + 1;
            if (half * 2 >= b.pop)
                break;
        }
        Box lo = b, hi = b;
        lo.hi = mid;
        hi.lo = mid;
        measure(colors, &lo);
        measure(colors, &hi);
        boxes[pick] = lo;
        boxes.push_back(hi);
    }
    std::vector<uint32_t> palette(boxes.size());
    for (size_t bi = 0; bi < boxes.size(); bi++) {
        unsigned long long sum[4] = {0, 0, 0, 0};
        for (size_t i = boxes[bi].lo; i < boxes[bi].hi; i++) {
            for (int k = 0; k < 4; k++)
                sum[k] += (unsigned long long)((colors[i].rgba >> (8 * k)) & 0xFF) * colors[i].count;
            colors[i].index = (uint8_t)bi;
        }
        uint32_t c = 0;
        for (int k = 0; k < 4; k++)
            c |= (uint32_t)((sum[k] + boxes[bi].pop / 2) / boxes[bi].pop) << (8 * k);
        palette[bi] = c;
    }

    std::sort(colors.begin(), colors.end(), [](const Color &x, const Color &y) { return x.rgba < y.rgba; });
    for (uint32_t &p : px) {
        size_t lo = 0, hi = colors.size();
        while (hi - lo > 1) {
            const size_t mid = (lo + hi) / 2;
            if (colors[mid].rgba <= p)
                lo = mid;
            else
                hi = mid;
        }
        p = palette[colors[lo].index];
    }
}

void build(void *arg)
{
    Job &j = *static_cast<Job *>(arg);
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    if (!png_image::decode(j.file->data(), j.file->size(), &rgba, &w, &h) || w <= 0 || h <= 0) {
        j.why = "not a PNG the game can read";
        return;
    }
    j.srcW = w;
    j.srcH = h;
    if (w > j.maxW || h > j.maxH) {
        /* PC (2026-12-05, ROADMAP 121): its own pixels first, for the screen */
        j.fine = rgba;
        j.fineW = std::min(w, fine_side(j.maxW));
        j.fineH = std::min(h, fine_side(j.maxH));
        if (j.fineW < w || j.fineH < h)
            scale_down(j.fine, w, h, j.fineW, j.fineH);
        pc_hires_picture_prepare(j.fine, j.fineW, j.fineH);
        if (j.fineOnly) {
            j.ok = true;
            return;
        }
        const int nw = std::min(w, j.maxW), nh = std::min(h, j.maxH);
        scale_down(rgba, w, h, nw, nh);
        w = nw;
        h = nh;
    } else if (j.fineOnly) {
        /* PC (2026-12-08): a picture of the game's size (or smaller) whose
         * true-colour copy went - it had more than 256 colours (below) */
        j.fine.swap(rgba);
        j.fineW = w;
        j.fineH = h;
        pc_hires_picture_prepare(j.fine, w, h);
        j.ok = true;
        return;
    }
    gstex::ImgsImage img;
    img.w = (uint32_t)w;
    img.h = (uint32_t)h;
    img.rgba.resize((size_t)w * h);
    for (size_t i = 0; i < img.rgba.size(); i++)
        img.rgba[i] = (uint32_t)rgba[i * 4] | ((uint32_t)rgba[i * 4 + 1] << 8) | ((uint32_t)rgba[i * 4 + 2] << 16) |
                      (gstex::imgs_alpha_from_png(rgba[i * 4 + 3]) << 24);
    int found = 0;
    reduce_colors(img.rgba, &found);
    if (found > 256) {
        j.colors = found;
        /* PC (2026-12-08, the user: "I'm seeing noise / dithering on them
         * which we should not be doing"): a picture of the game's size (or
         * smaller) is drawn from its own pixels in true colour as well - the
         * set's 256 colours are what the PlayStation 2's memory held, drawn
         * only when there is no room for these (pc_hires_picture.h) */
        if (j.fine.empty()) {
            j.fine.swap(rgba);
            j.fineW = w;
            j.fineH = h;
            pc_hires_picture_prepare(j.fine, w, h);
        }
    }
    j.w = w;
    j.h = h;
    j.ok = gstex::tex1_build(img, j.out, &j.why);
}

/* The finer pixels of a picture read again (a Job of fineOnly) given to its
 * set, when it still has none and there is room for them now. */
void fine_again(const Tex1Image *set, Job &j, const char *shown, const char *what)
{
    /* (another game thread may have read it meanwhile) */
    const int fw = j.fineW, fh = j.fineH;
    if (j.ok && pc_hires_picture_state(set) == 2 && pc_hires_picture_set(set, j.fine, fw, fh))
        printf("PC: %s %s: its %d x %d pixels read again (there is room for them now)\n", what, shown, fw, fh);
}

/* PC (2026-12-09): the finer pixels of the PNG `path' read again for the
 * screen (pc_hires_picture_source: on a thread of their own) */
PcHiresReader reader_of(const std::wstring &path, int maxW, int maxH)
{
    return [path, maxW, maxH](std::vector<u8> &rgba, int *w, int *h) {
        std::string file;
        if (!modscript::read_text(path, &file))
            return false;
        Job j;
        j.file = &file;
        j.maxW = maxW;
        j.maxH = maxH;
        j.fineOnly = true;
        build(&j);
        if (!j.ok || j.fine.empty())
            return false;
        rgba.swap(j.fine);
        *w = j.fineW;
        *h = j.fineH;
        return true;
    };
}

/* A picture built (Job j: `read' - the file was read, else not) kept in the
 * cache for `path' and said in the log; `ms': the time it took.  (PC
 * 2026-12-08, ROADMAP 131: pc_car_addon_texture's end, the pictures read
 * ahead's too.) */
const PcAddonTexture *keep_built(const std::wstring &path, Job &j, bool read, long long ms, const char *shown,
                                 const char *what)
{
    Entry e;
    e.tex.set = NULL;
    e.tex.size = 0;
    e.tex.w = e.tex.h = 0;
    e.ok = false;
    if (!read) {
        printf("PC: %s %s: could not be read\n", what, shown);
    } else {
        /* (another game thread may have built it meanwhile: its set stays) */
        const auto it = g_cache.find(path);
        if (it != g_cache.end())
            return it->second.ok ? &it->second.tex : NULL;
        void *block = j.ok ? memalign(16, j.out.size()) : NULL;
        if (!j.ok) {
            printf("PC: %s %s: left out - %s\n", what, shown, j.why.c_str());
        } else if (block == NULL) {
            printf("PC: %s %s: no memory for %u bytes\n", what, shown, (unsigned)j.out.size());
        } else {
            memcpy(block, j.out.data(), j.out.size());
            tex1_relocate((Tex1Image *)block);
            e.tex.set = (Tex1Image *)block;
            e.tex.size = (u32)j.out.size();
            e.tex.w = j.w;
            e.tex.h = j.h;
            e.ok = true;
            /* PC (2026-12-05, ROADMAP 121): and its own pixels, which the menus draw in place of the set
             * (first: it has lines of its own for the log) */
            const int fw = j.fineW, fh = j.fineH;
            const bool hadFine = !j.fine.empty();
            const bool fine = hadFine && pc_hires_picture_set(e.tex.set, j.fine, fw, fh);
            if (hadFine)                    /* PC (2026-12-09): read again when looked at after it went */
                pc_hires_picture_source(e.tex.set, reader_of(path, j.maxW, j.maxH),
                                        (std::string(what) + " " + shown).c_str());
            printf("PC: %s %s: %d x %d", what, shown, j.srcW, j.srcH);
            if (j.w != j.srcW || j.h != j.srcH)
                printf(", scaled down to %d x %d (the size the game shows it at)", j.w, j.h);
            if (j.colors != 0)
                printf(", %d colours brought to 256", j.colors);
            /* (PC 2026-12-08: a copy of the set's own size - its colours) */
            if (fine && (fw != j.w || fh != j.h))
                printf("; drawn from its %d x %d pixels in true colour", fw, fh);
            else if (fine)
                printf("; drawn in true colour");
            printf(" (%d ms)\n", (int)ms);
        }
    }
    const auto put = g_cache.emplace(path, e);
    return put.first->second.ok ? &put.first->second.tex : NULL;
}

/* PC (2026-12-08, ROADMAP 131): a picture read ahead (fineOnly: of a set
 * that is there, `set'). */
struct Ahead {
    std::wstring path;
    const std::string *shown;
    const Tex1Image *set;                   /* fineOnly: the set (else NULL) */
    std::string file;
    bool read = false;
    long long ms = 0;
    Job job;
};

/* Pictures read and built side by side, a thread a core (the calling one
 * too). */
void build_ahead(void *arg)
{
    std::vector<Ahead> &list = *static_cast<std::vector<Ahead> *>(arg);
    std::atomic<size_t> next(0);
    const auto work = [&list, &next] {
        for (size_t i; (i = next++) < list.size();) {
            Ahead &a = list[i];
            const auto start = std::chrono::steady_clock::now();
            a.read = modscript::read_text(a.path, &a.file);
            if (a.read) {
                a.job.file = &a.file;
                build(&a.job);
            }
            std::string().swap(a.file);     /* (its bytes are built: room for the next ones') */
            a.ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start)
                       .count();
        }
    };
    const size_t cores = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> threads;
    for (size_t k = 1; k < std::min(cores, list.size()); k++)
        threads.emplace_back(work);
    work();
    for (std::thread &t : threads)
        t.join();
}

} // namespace

const PcAddonTexture *pc_car_addon_texture(const std::wstring &path, const char *shown, int maxW, int maxH,
                                           const char *what)
{
    if (path.empty())
        return NULL;
    {
        const auto it = g_cache.find(path);
        if (it != g_cache.end()) {
            /* PC (2026-12-05, ROADMAP 121): its pixels for the screen went
             * for the room of other pictures' (pc_hires_picture.h): the
             * file read again for them */
            if (it->second.ok && pc_hires_picture_state(it->second.tex.set) == 2) {
                const Tex1Image *set = it->second.tex.set;
                std::string again;
                Job j;
                j.file = &again;
                j.maxW = maxW;
                j.maxH = maxH;
                j.fineOnly = true;
                if (modscript::read_text(path, &again)) {
                    sched::run_outside(build, &j);
                    fine_again(set, j, shown, what);
                }
                const auto now = g_cache.find(path);
                return now != g_cache.end() && now->second.ok ? &now->second.tex : NULL;
            }
            return it->second.ok ? &it->second.tex : NULL;
        }
    }
    std::string file;
    Job j;
    j.file = &file;
    j.maxW = maxW;
    j.maxH = maxH;
    const bool read = modscript::read_text(path, &file);
    long long ms = 0;
    if (read) {
        const auto start = std::chrono::steady_clock::now();
        sched::run_outside(build, &j);
        ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    }
    return keep_built(path, j, read, ms, shown, what);
}

void pc_car_addon_textures_ahead(const std::vector<PcAddonTextureWant> &wants, int maxW, int maxH, const char *what)
{
    /* a batch a core at a time: a large picture holds some 10 MB while it
     * is built (its file, its pixels, its finer copy) */
    const size_t batch = std::max(1u, std::thread::hardware_concurrency());
    std::vector<Ahead> list;
    for (size_t at = 0; at < wants.size();) {
        list.clear();
        for (; at < wants.size() && list.size() < batch; at++) {
            const PcAddonTextureWant &w = wants[at];
            if (w.path.empty())
                continue;
            const auto it = g_cache.find(w.path);
            const Tex1Image *set = NULL;
            if (it != g_cache.end()) {
                if (!it->second.ok || pc_hires_picture_state(it->second.tex.set) != 2)
                    continue;               /* (read before: as it was) */
                set = it->second.tex.set;
            }
            bool twice = false;
            for (const Ahead &a : list)
                twice = twice || a.path == w.path;
            if (twice)
                continue;
            list.emplace_back();
            Ahead &a = list.back();
            a.path = w.path;
            a.shown = &w.shown;
            a.set = set;
            a.job.maxW = maxW;
            a.job.maxH = maxH;
            a.job.fineOnly = set != NULL;
        }
        if (list.empty())
            continue;
        sched::run_outside(build_ahead, &list);
        for (Ahead &a : list) {
            if (a.set != NULL) {
                if (a.read)
                    fine_again(a.set, a.job, a.shown->c_str(), what);
            } else {
                keep_built(a.path, a.job, a.read, a.ms, a.shown->c_str(), what);
            }
        }
    }
}

/* PC (2026-12-07, ROADMAP 128): the regions' rows of the dealers' first
 * screen, a flag and a name put side by side (game/app/pc_dealer_addons.cpp). */
const PcAddonTexture *pc_car_addon_texture_pixels(const std::string &key, const std::vector<uint32_t> &rgba, int w,
                                                  int h, const char *shown, const char *what)
{
    const std::wstring cacheKey = L"pixels:" + std::wstring(key.begin(), key.end());
    /* PC (2026-12-08): the pixels in true colour (as build's: no dithering) -
     * R, G, B, A bytes, the alpha already the GS's */
    const auto fine_of = [&rgba, w, h](const Tex1Image *set) {
        std::vector<u8> bytes((size_t)w * h * 4);
        for (size_t i = 0; i < (size_t)w * h; i++)
            for (int k = 0; k < 4; k++)
                bytes[i * 4 + k] = (u8)(rgba[i] >> (8 * k));
        pc_hires_picture_bleed(bytes, w, h);
        return pc_hires_picture_set(set, bytes, w, h);
    };
    {
        const auto it = g_cache.find(cacheKey);
        if (it != g_cache.end()) {
            /* (its copy went for the room of others: these pixels again) */
            if (it->second.ok && pc_hires_picture_state(it->second.tex.set) == 2 && rgba.size() == (size_t)w * h &&
                fine_of(it->second.tex.set))
                printf("PC: %s %s: its %d x %d pixels read again (there is room for them now)\n", what, shown, w, h);
            return it->second.ok ? &it->second.tex : NULL;
        }
    }
    Entry e;
    e.tex.set = NULL;
    e.tex.size = 0;
    e.tex.w = e.tex.h = 0;
    e.ok = false;
    gstex::ImgsImage img;
    img.w = (uint32_t)w;
    img.h = (uint32_t)h;
    img.rgba = rgba;
    std::vector<uint8_t> out;
    std::string why = "no pixels";
    int found = 0;
    bool ok = false;
    if (w > 0 && h > 0 && rgba.size() == (size_t)w * h) {
        reduce_colors(img.rgba, &found);
        ok = gstex::tex1_build(img, out, &why);
    }
    void *block = ok ? memalign(16, out.size()) : NULL;
    if (!ok) {
        printf("PC: %s %s: left out - %s\n", what, shown, why.c_str());
    } else if (block == NULL) {
        printf("PC: %s %s: no memory for %u bytes\n", what, shown, (unsigned)out.size());
    } else {
        memcpy(block, out.data(), out.size());
        tex1_relocate((Tex1Image *)block);
        e.tex.set = (Tex1Image *)block;
        e.tex.size = (u32)out.size();
        e.tex.w = w;
        e.tex.h = h;
        e.ok = true;
        const bool fine = found > 256 && fine_of(e.tex.set);
        if (found > 256) {
            /* PC (2026-12-09): read again when looked at after it went (its pixels kept: a row is small) */
            const std::vector<uint32_t> keep = rgba;
            pc_hires_picture_source(
                e.tex.set,
                [keep, w, h](std::vector<u8> &bytes, int *ow, int *oh) {
                    bytes.resize((size_t)w * h * 4);
                    for (size_t i = 0; i < (size_t)w * h; i++)
                        for (int k = 0; k < 4; k++)
                            bytes[i * 4 + k] = (u8)(keep[i] >> (8 * k));
                    pc_hires_picture_bleed(bytes, w, h);
                    *ow = w;
                    *oh = h;
                    return true;
                },
                (std::string(what) + " " + shown).c_str());
        }
        printf("PC: %s %s: %d x %d%s%s\n", what, shown, w, h,
               found > 256 ? (", " + std::to_string(found) + " colours brought to 256").c_str() : "",
               fine ? "; drawn in true colour" : "");
    }
    const auto put = g_cache.emplace(cacheKey, e);
    return put.first->second.ok ? &put.first->second.tex : NULL;
}

bool pc_car_addon_png_pixels(const std::wstring &path, std::vector<uint32_t> *rgba, int *w, int *h)
{
    std::string file;
    std::vector<uint8_t> bytes;
    if (path.empty() || !modscript::read_text(path, &file) ||
        !png_image::decode(file.data(), file.size(), &bytes, w, h) || *w <= 0 || *h <= 0)
        return false;
    rgba->resize((size_t)*w * *h);
    for (size_t i = 0; i < rgba->size(); i++)
        (*rgba)[i] = (uint32_t)bytes[i * 4] | ((uint32_t)bytes[i * 4 + 1] << 8) | ((uint32_t)bytes[i * 4 + 2] << 16) |
                     (gstex::imgs_alpha_from_png(bytes[i * 4 + 3]) << 24);
    return true;
}
