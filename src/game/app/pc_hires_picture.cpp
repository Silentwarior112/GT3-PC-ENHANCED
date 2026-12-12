/* pc_hires_picture.cpp - PC (2026-12-05, ROADMAP 121, no original): the
 * menu pictures' finer copies (pc_hires_picture.h). */
#include "libc.h"
#include "game/app/pc_hires_picture.h"
#include "engine/pgl/G001_flare.h"           /* Tex1Image, GsTexRegs */
#include "engine/pgl/native/gs_imgs.h"       /* gstex::imgs_alpha_from_png */
#include "engine/pgl/native/pgl_bridge.h"    /* PglrHostImage */
#include "platform/scheduler.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>

namespace {

/* The memory of all the copies together: 192 MB - ten dealer pictures of
 * four times the game's own (2560 x 1792), forty of twice.  (The game is a
 * 32-bit program: what it may hold is not what the PC has.)  PC (2026-12-09,
 * the user: "Dealer replacement images still getting low res after loading
 * enough of them"): 256 MB - a dealer's page of 45 cars at twice the game's
 * size (1280 x 896, 4.6 MB each) all at once (the game is large address
 * aware: 4 GB on a 64-bit Windows). */
constexpr size_t kBudget = 256u << 20;
/* A copy drawn or read this long ago or less is on the screen (or about to
 * be: the pictures of a menu file being loaded): it does not go for the room
 * of another. */
constexpr double kShownSeconds = 2.0;
/* PC (2026-12-09): a copy read again for the screen that found no room is
 * not read again before this */
constexpr double kRetrySeconds = 10.0;

/* The budget in use.  A debug aid: GT3PC_FINE_PICTURES_MB=<megabytes> in the
 * environment gives another one - 0 keeps no copy (the menus' own sizes, as
 * before the copies), a small one tests the copies' coming and going. */
size_t budget()
{
    static size_t value = 0;
    static bool known = false;
    if (!known) {
        value = kBudget;
        const char *e = getenv("GT3PC_FINE_PICTURES_MB");
        if (e != NULL && e[0] >= '0' && e[0] <= '9') {
            const unsigned long mb = strtoul(e, NULL, 10);
            value = (size_t)(mb > 1024 ? 1024 : mb) << 20;
            printf("PC: finer menu pictures: GT3PC_FINE_PICTURES_MB: %u MB for them\n", (unsigned)(value >> 20));
        }
        known = true;
    }
    return value;
}

/* A host image and its pixels.  The renderer keeps the image's address and
 * never lets one go, so a slot whose picture went is the next picture's of
 * the same texel space (its TEX0 names the space's size). */
struct Slot {
    PglrHostImage image;
    uint64_t tex0;
    int tw, th;
    std::vector<u8> pixels;
    bool used;
};

struct Copy {
    GsTexRegs regs;                         /* what the draw sets in place of the set's */
    Slot *slot;                             /* NULL: it went */
    int tw, th, gsW, gsH;
    size_t bytes;                           /* its pixels' (the last ones given, kept or not) */
    double drawn;                           /* sched::now_seconds() of its last draw, with or without the copy (0: never) */
    /* PC (2026-12-09): sched::now_seconds() of its last pixels given (its
     * menu file loaded, or read again); its pixels read again (none: not
     * read again for the screen - pc_hires_picture_source), what the log
     * calls it, and no reading again before `retry' */
    double loaded;
    PcHiresReader source;
    std::string what;
    double retry;
};

std::unordered_map<const Tex1Image *, Copy> g_copies;   /* (a game thread's: one runs at a time) */
std::vector<Slot *> g_slots;
size_t g_bytes = 0;
bool g_fullSaid = false;

/* PC (2026-12-09): a copy's pixels being read again for the screen, on a
 * thread of its own (one at a time: a large picture holds some 40 MB while it
 * is read), given to its set by the next draw of any picture (a game
 * thread's). */
struct Reading {
    const Tex1Image *set = NULL;
    PcHiresReader read;
    std::vector<u8> rgba;
    int w = 0, h = 0;
    bool ok = false;
    long long ms = 0;
    std::atomic<bool> done{false};
};
std::shared_ptr<Reading> g_reading;
int g_readSaid = 0;                         /* the log's lines of it (at most kReadLines) */
constexpr int kReadLines = 100;

/* The last time a copy was used: drawn, or its pixels given. */
double last_use(const Copy &c)
{
    return c.drawn > c.loaded ? c.drawn : c.loaded;
}

void let_go(Copy &c)
{
    Slot *s = c.slot;
    if (s == NULL)
        return;
    pglr_host_image_lock(&s->image);
    s->image.w = s->image.h = 0;            /* (nothing in it: not drawn) */
    s->image.pixels = NULL;
    s->image.generation++;
    s->image.dirtyY0 = s->image.dirtyY1 = 0;
    pglr_host_image_unlock(&s->image);
    g_bytes -= s->pixels.size();
    std::vector<u8>().swap(s->pixels);
    s->used = false;
    c.slot = NULL;
}

/* Room for `bytes' more: the copies not used for the longest go first (used:
 * drawn, or their pixels given), none that was used within kShownSeconds (on
 * the screen, or of the menu file being loaded) - when that makes the room
 * (`apply' off: only whether it would).  PC (2026-12-09, the user: "Dealer
 * replacement images still getting low res after loading enough of them"):
 * before, only copies last drawn before the asking one could go - a picture
 * read for the first time (drawn: never) took no room from any, so once the
 * budget was full no new dealer's page had its finer pictures. */
bool make_room(size_t bytes, bool apply)
{
    if (bytes > budget())
        return false;
    if (g_bytes + bytes <= budget())
        return true;
    const double now = sched::now_seconds();
    size_t could = 0;
    for (const auto &it : g_copies)
        if (it.second.slot != NULL && now - last_use(it.second) > kShownSeconds)
            could += it.second.slot->pixels.size();
    if (g_bytes - could + bytes > budget())
        return false;
    while (apply && g_bytes + bytes > budget()) {
        Copy *oldest = NULL;
        for (auto &it : g_copies)
            if (it.second.slot != NULL && now - last_use(it.second) > kShownSeconds &&
                (oldest == NULL || last_use(it.second) < last_use(*oldest)))
                oldest = &it.second;
        if (oldest == NULL)
            return false;                   /* (not reached: `could' counted them) */
        let_go(*oldest);
    }
    return true;
}

Slot *slot_for(int tw, int th)
{
    for (Slot *s : g_slots)
        if (!s->used && s->tw == tw && s->th == th)
            return s;
    Slot *s = new Slot();
    memset(&s->image, 0, sizeof(s->image));
    s->image.id = -1;
    s->tex0 = pglr_host_image_add(&s->image, (uint32_t)tw, (uint32_t)th);
    if (s->tex0 == 0) {                     /* (no more host images: said by the renderer) */
        delete s;
        return NULL;
    }
    s->tw = tw;
    s->th = th;
    s->used = false;
    g_slots.push_back(s);
    return s;
}

} // namespace

bool pc_hires_picture_set(const Tex1Image *set, std::vector<u8> &rgba, int w, int h)
{
    if (set == NULL || set->nTex < 1 || w <= 0 || h <= 0 || rgba.size() != (size_t)w * h * 4)
        return false;
    if (rgba.size() > budget())             /* (never: no copy of it is known, and it is not read again) */
        return false;
    Copy &c = g_copies[set];
    if (c.slot == NULL && c.tw == 0 && c.gsW == 0) {
        /* the texel space and the texels of the set's texture: its TEX0's TW / TH, its CLAMP's MAXU / MAXV (T257) */
        const GsTexRegs &own = set->tex[0];
        c.tw = (int)((own.tex0 >> 26) & 0xF);
        c.th = (int)((own.tex0 >> 30) & 0xF);
        c.gsW = (int)(((own.clamp >> 14) & 0x3FF) + 1);
        c.gsH = (int)(((own.clamp >> 34) & 0x3FF) + 1);
        c.drawn = 0.0;
    }
    let_go(c);
    c.bytes = rgba.size();
    c.loaded = sched::now_seconds();        /* PC (2026-12-09): a use (make_room) */
    Slot *s = make_room(rgba.size(), true) ? slot_for(c.tw, c.th) : NULL;
    if (s == NULL) {
        if (!g_fullSaid)
            printf("PC: finer menu pictures: no room for one more (%u MB are held, of %u): the menus' own size is "
                   "drawn for the ones that do not fit\n",
                   (unsigned)(g_bytes >> 20), (unsigned)(budget() >> 20));
        g_fullSaid = true;
        return false;
    }
    pglr_host_image_lock(&s->image);
    s->pixels.swap(rgba);
    s->image.gsW = c.gsW;
    s->image.gsH = c.gsH;
    s->image.w = w;
    s->image.h = h;
    s->image.pixels = reinterpret_cast<uint32_t *>(s->pixels.data());
    s->image.generation++;
    s->image.dirtyY0 = s->image.dirtyY1 = 0;
    pglr_host_image_unlock(&s->image);
    std::vector<u8>().swap(rgba);
    s->used = true;
    g_bytes += s->pixels.size();
    c.slot = s;
    /* the image's TEX0 (PSMCT32, TBW 0, RGBA, MODULATE - as the menus' own
     * pictures are drawn), bilinear both ways without mipmaps, clamped */
    memset(&c.regs, 0, sizeof(c.regs));
    c.regs.tex0 = s->tex0;
    c.regs.tex1 = (1u << 5) | (1u << 6);
    c.regs.clamp = 1u | (1u << 2);
    return true;
}

int pc_hires_picture_state(const Tex1Image *set)
{
    const auto it = g_copies.find(set);
    if (it == g_copies.end())
        return 0;
    if (it->second.slot != NULL)
        return 1;
    return make_room(it->second.bytes, false) ? 2 : 3;
}

void pc_hires_picture_source(const Tex1Image *set, PcHiresReader read, const char *what)
{
    const auto it = g_copies.find(set);
    if (it == g_copies.end())
        return;                             /* (no copy was ever given: nothing to read again) */
    it->second.source = std::move(read);
    it->second.what = what != NULL ? what : "a picture";
}

namespace {

/* PC (2026-12-09): a copy read again for the screen given to its set, once
 * its thread is done (on a game thread: the next draw's). */
void take_reading()
{
    if (!g_reading || !g_reading->done.load(std::memory_order_acquire))
        return;
    const std::shared_ptr<Reading> r = g_reading;
    g_reading.reset();
    const auto it = g_copies.find(r->set);
    if (it == g_copies.end() || it->second.slot != NULL)
        return;                             /* (given meanwhile, by its menu file loaded again) */
    Copy &c = it->second;
    const int w = r->w, h = r->h;
    if (r->ok && pc_hires_picture_set(r->set, r->rgba, w, h)) {
        if (g_readSaid < kReadLines) {
            g_readSaid++;
            printf("PC: finer menu pictures: %s: its %d x %d pixels read again for the screen (%d ms; %u MB of %u "
                   "held)\n",
                   c.what.c_str(), w, h, (int)r->ms, (unsigned)(g_bytes >> 20), (unsigned)(budget() >> 20));
        }
        return;
    }
    c.retry = sched::now_seconds() + kRetrySeconds;
    if (g_readSaid < kReadLines) {
        g_readSaid++;
        printf("PC: finer menu pictures: %s: %s - the menus' own size meanwhile\n", c.what.c_str(),
               r->ok ? "no room for its pixels next to the ones on the screen" : "its pixels could not be read again");
    }
}

/* PC (2026-12-09): a copy that went (or found no room) being looked at: its
 * pixels read again on a thread of their own, when none is being read. */
void read_again(const Tex1Image *set, Copy &c, double now)
{
    if (g_reading || !c.source || now < c.retry || !make_room(c.bytes, false))
        return;
    std::shared_ptr<Reading> r = std::make_shared<Reading>();
    r->set = set;
    r->read = c.source;
    g_reading = r;
    std::thread([r] {
        const auto start = std::chrono::steady_clock::now();
        r->ok = r->read(r->rgba, &r->w, &r->h) && r->w > 0 && r->h > 0 && r->rgba.size() == (size_t)r->w * r->h * 4;
        r->ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        r->done.store(true, std::memory_order_release);
    }).detach();                            /* (its state is the Reading's: kept by both until given) */
}

} // namespace

const GsTexRegs *pc_hires_picture_regs(const Tex1Image *set, int index)
{
    if (index != 0 || g_copies.empty())
        return NULL;
    take_reading();                         /* PC (2026-12-09) */
    const auto it = g_copies.find(set);
    if (it == g_copies.end())
        return NULL;
    const double now = sched::now_seconds();
    it->second.drawn = now;                 /* (also of one that went: it is looked at - make_room) */
    if (it->second.slot == NULL)
        read_again(set, it->second, now);   /* PC (2026-12-09): for the screen */
    return it->second.slot != NULL ? &it->second.regs : NULL;
}

void pc_hires_picture_prepare(std::vector<u8> &rgba, int w, int h)
{
    const size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; i++)
        rgba[i * 4 + 3] = (u8)gstex::imgs_alpha_from_png(rgba[i * 4 + 3]);
    pc_hires_picture_bleed(rgba, w, h);
}

/* PC (2026-12-08): pc_hires_picture_prepare's second half on its own (a
 * picture whose alpha is the GS's already: the dealer add-ons' region rows) */
void pc_hires_picture_bleed(std::vector<u8> &rgba, int w, int h)
{
    const size_t n = (size_t)w * h;
    bool clear = false;
    for (size_t i = 0; i < n && !clear; i++)
        clear = rgba[i * 4 + 3] == 0;
    if (!clear)
        return;
    /* twice: a transparent pixel beside pixels that show (or that the first
     * pass coloured) takes the mean of their colours - two pixels of edge,
     * what the bilinear samples of an enlarged picture reach */
    std::vector<u8> known(n), next;
    for (size_t i = 0; i < n; i++)
        known[i] = rgba[i * 4 + 3] != 0;
    for (int pass = 0; pass < 2; pass++) {
        next = known;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                const size_t at = (size_t)y * w + x;
                if (known[at])
                    continue;
                unsigned r = 0, g = 0, b = 0, k = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        const int sx = x + dx, sy = y + dy;
                        if (sx < 0 || sy < 0 || sx >= w || sy >= h)
                            continue;
                        const size_t from = (size_t)sy * w + sx;
                        if (!known[from])
                            continue;
                        r += rgba[from * 4];
                        g += rgba[from * 4 + 1];
                        b += rgba[from * 4 + 2];
                        k++;
                    }
                if (k == 0)
                    continue;
                rgba[at * 4] = (u8)(r / k);
                rgba[at * 4 + 1] = (u8)(g / k);
                rgba[at * 4 + 2] = (u8)(b / k);
                next[at] = 1;
            }
        known.swap(next);
    }
}
