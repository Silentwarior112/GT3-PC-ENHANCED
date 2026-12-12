/* pc_dealer_addons.cpp - PC (2026-12-07, ROADMAP 128, no original): the
 * dealer add-ons put into the menus as their files are loaded
 * (pc_dealer_addons.h has the why and the pages; docs/modding.md "Dealer
 * add-ons"). */
#include "libc.h"
#include "game/app/pc_addon_menus.h"            /* the records (before pc_dealer_addons.h: its second part) */
#include "game/app/pc_dealer_addons.h"
#include "game/app/pc_car_addon_image.h"
#include "game/menu/framework/T206_button.h"           /* Button::offPoint */
#include "game/menu/framework/T213_menu_item.h"        /* Item */
#include "game/menu/framework/T244_button_list.h"      /* ButtonList */
#include "engine/pgl/G001_flare.h"              /* Tex1Image, tex1_relocate */
#include "engine/pgl/native/gs_tex1.h"          /* gstex: a picture of the discs decoded */
#include "engine/pdistd/T537_gzip_inflate.h"    /* GZIP::InflateBase */
#include "platform/car_addons.h"                /* game_text */
#include "platform/dealer_addons.h"

#include <math.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

using namespace gt2k_menu;
using namespace pc_addon_menus;

namespace {

namespace da = dealer_addons;

/* The add-ons' pictures: the most pixels each keeps - the discs' own
 * pictures' (platform/dealer_addon_files.h's tables, the launcher's). */
enum {
    EMBLEM_W = 51, EMBLEM_H = 27,
    LOGO_W = 500, LOGO_H = 200,
    BACKDROP_W = 640, BACKDROP_H = 448,
    FLAG_W = 80, FLAG_H = 64,
    LABEL_W = 112, LABEL_H = 64,
    TUNER_W = 320, TUNER_H = 100,
};
const f32 SCREEN_W = 640.0f, SCREEN_H = 448.0f;
/* A row of the regions' list made one picture: twice the size it is shown
 * at, as the discs' own pictures of it are. */
const int ROW_SCALE = 2;
/* Between two names of a line of makers (the discs': three spaces). */
const char *const kGap = "   ";

/* The pages the add-ons' are made from (all three discs have them). */
const char *const kCd = "cd/cd";
const char *const kBel = "cd/cd_bel";
const char *const kGillet = "cd/cd_bel_gillet";
const char *const kGilletCar = "cd/cd_bel_gillet_car";
const char *const kAus = "cd/cd_aus";

/* A button and its two layers, by name: a region page's dealer, cd/cd's
 * row. */
struct Model {
    std::string button, help, help2;
};

/* A button of cd/cd, in its order. */
struct Row {
    std::string name, help;
    int region = -1;                        /* an add-on region's: regions()'s index */
};

/* A dealer add-on shown. */
struct Shown {
    int dealer;                             /* dealers()'s index */
    std::string regionPage;                 /* "cd/cd_itl", "cd/cd_region_<id>" */
};

/* What the dealers' link file made (pc_dealer_addons_link_pages) - the
 * layouts' records follow it.  (The game's threads take turns, as for the
 * add-on cars' state: pc_car_addons.cpp.) */
struct LinkState {
    bool set = false;
    std::vector<Shown> dealers;             /* in their folders' order */
    std::vector<int> regions;               /* the add-on regions shown: regions()'s indices */
    std::map<std::string, Model> regionModels;  /* a region page of the game's: its first dealer */
    Model belModel;                         /* Belgium's first dealer (the add-on regions' pages') */
    std::vector<Row> rows;                  /* cd/cd's buttons, the add-on regions' among them */
    Model rowModel;                         /* the row the add-on regions' copy (Australia's) */
    std::map<std::string, std::vector<std::string>> lineAdds;   /* a layer of cd/cd: the names its line gets */
};
LinkState g_link;
std::map<std::string, std::string> g_models;    /* a dealer add-on's page: its template's */

/* The records the three hooks look for, by loaded layout file (a short
 * lock: read on the menus' threads, nothing in it waits). */
struct Marks {
    std::vector<const MenuLayoutItem *> zero;   /* "menu" objects of lists with no room between rows */
    std::vector<std::pair<const MenuLayer *, f32>> follow;  /* layers that follow their row: the row's centre */
};
std::mutex g_marksLock;
std::map<const MenuLayoutData *, Marks> g_marks;
std::set<const MenuLayoutItem *> g_zero;
std::map<const MenuLayer *, f32> g_follow;

/* ---- helpers --------------------------------------------------------------------------- */

LinkPage *link_page(LinkFile *f, const char *name)
{
    LinkPage **p = bsearch_page(f->pages, f->count, name);
    return p != NULL ? *p : NULL;
}

/* The first button of a region's page that leads to a dealer: the model of
 * an add-on dealer's there (NULL: none). */
const ButtonData *dealer_button(const LinkPage *p)
{
    for (int k = 0; k < p->count; k++) {
        const ButtonData *b = p->items[k];
        if (b->exec[0] == '\0' && strncmp(b->link, "cd/cd_", 6) == 0)
            return b;
    }
    return NULL;
}

bool starts(const std::string &s, const char *prefix)
{
    return s.compare(0, strlen(prefix), prefix) == 0;
}

std::string upper(std::string s)
{
    for (char &c : s)
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
    return s;
}

bool has_lower(const char *s)
{
    for (; s != NULL && *s != '\0'; s++)
        if (*s >= 'a' && *s <= 'z')
            return true;
    return false;
}

/* An add-on's file as the log names it. */
std::string shown_file(const char *kind, const std::string &folder, const char *file)
{
    return std::string("dealer_addons\\") + kind + "\\" + folder + "\\" + file;
}

const PcAddonTexture *picture(const std::wstring &path, const char *kind, const std::string &folder, const char *file,
                              int maxW, int maxH)
{
    if (path.empty())
        return NULL;
    return pc_car_addon_texture(path, shown_file(kind, folder, file).c_str(), maxW, maxH, "dealer add-on picture");
}

bool is_text(const MenuLayoutItem *it)
{
    return !(it->flags & ITEM_HAS_TEXTURE) && (it->flags & ITEM_HAS_TEXT) && it->text != NULL &&
           it->text->text != NULL;
}

bool scrolls(const MenuLayoutItem *it)
{
    return (it->text->flags & 0x10) != 0;   /* (MenuText: 0x10 scroll) */
}

const MenuLayoutItem *first_picture(const MenuLayer *l)
{
    for (int i = 0; i < l->itemCount; i++)
        if (l->items[i]->flags & ITEM_HAS_TEXTURE)
            return l->items[i];
    return NULL;
}

const MenuLayoutItem *first_text(const MenuLayer *l)
{
    for (int i = 0; i < l->itemCount; i++)
        if (is_text(l->items[i]))
            return l->items[i];
    return NULL;
}

/* A new layer of the file: `items' and `objects' (sorted here). */
MenuLayer *new_layer(Merge &m, const std::string &name, std::vector<MenuLayoutItem *> items,
                     std::vector<MenuLayoutItem *> objects)
{
    MenuLayer *l = (MenuLayer *)take(m.own, sizeof(MenuLayer));
    if (l == NULL)
        return NULL;
    set_name(l->name, name);
    add_sorted(m.own, &l->items, &l->itemCount, items);
    add_sorted(m.own, &l->objects, &l->objectCount, objects);
    m.layers++;
    return l;
}

/* A layer's list made again with `items' (a new list; the file's stays). */
void set_items(Merge &m, MenuLayer *l, const std::vector<MenuLayoutItem *> &items)
{
    if (items.empty()) {
        l->itemCount = 0;
        return;
    }
    MenuLayoutItem **list = (MenuLayoutItem **)take(m.own, sizeof(MenuLayoutItem *) * items.size());
    if (list == NULL)
        return;
    std::copy(items.begin(), items.end(), list);
    l->items = list;
    l->itemCount = (int)items.size();
}

/* The names of the dealers of a region page, as a line of makers has them. */
std::string line_of(const std::vector<std::string> &names, bool caps)
{
    std::string s;
    for (const std::string &n : names) {
        if (!s.empty())
            s += kGap;
        s += car_addons::game_text(caps ? upper(n) : n, menus_japanese());
    }
    return s;
}

/* ---- pictures of the discs ------------------------------------------------------------- */

struct Pixels {
    std::vector<uint32_t> px;               /* 0xAABBGGRR, the GS's alpha (0 .. 0x80), rows top down */
    int w = 0, h = 0;
};

/* The picture a record of the file shows (its part of its texture), decoded
 * as Item::setTexture reads it.  false: none. */
bool decode_record(const MenuLayoutData *data, const MenuLayoutItem *it, Pixels *out)
{
    if (!(it->flags & ITEM_HAS_TEXTURE) || it->uv == NULL || it->uv->texture < 0 ||
        it->uv->texture >= data->textureCount)
        return false;
    const MenuTexture *tex = &data->textures[it->uv->texture];
    if (tex->data == NULL || tex->size == 0)
        return false;
    void *buf = NULL;
    const void *img = tex->data;
    if (it->flags & ITEM_GZIPPED) {
        buf = memalign(16, tex->size);
        if (buf == NULL)
            return false;
        {
            GZIP::InflateBase inflater(buf, tex->data, tex->size);
        }
        tex1_relocate((Tex1Image *)buf);
        img = buf;
    }
    gstex::Tex1Set set;
    gstex::DecodedTexture d;
    bool ok = gstex::tex1_from_memory(img, set) && !set.tex.empty();
    if (ok) {
        gstex::TexSpace space;
        gstex::tex1_layout(set, space);
        ok = gstex::tex1_decode(set, space, 0, 0, gstex::Texa(), d);
    }
    if (buf != NULL)
        free(buf);
    if (!ok || d.rect.w == 0 || d.rect.h == 0 || d.rgba.size() < (size_t)d.rect.w * d.rect.h)
        return false;
    /* (the discs' records show their whole texture; a part where the uv
     * says so) */
    const int tw = (int)d.rect.w, th = (int)d.rect.h;
    const MenuUV *uv = it->uv;
    int x0 = 0, y0 = 0, x1 = tw, y1 = th;
    if (uv->u0 >= 0.0f && uv->v0 >= 0.0f && uv->u1 <= 1.0f && uv->v1 <= 1.0f && uv->u0 < uv->u1 && uv->v0 < uv->v1) {
        x0 = (int)lroundf(uv->u0 * tw);
        y0 = (int)lroundf(uv->v0 * th);
        x1 = std::max(x0 + 1, (int)lroundf(uv->u1 * tw));
        y1 = std::max(y0 + 1, (int)lroundf(uv->v1 * th));
    }
    out->w = x1 - x0;
    out->h = y1 - y0;
    out->px.resize((size_t)out->w * out->h);
    for (int y = 0; y < out->h; y++)
        for (int x = 0; x < out->w; x++)
            out->px[(size_t)y * out->w + x] = d.rgba[(size_t)(y0 + y) * tw + (x0 + x)];
    return true;
}

bool png_pixels(const std::wstring &path, Pixels *out)
{
    return !path.empty() && pc_car_addon_png_pixels(path, &out->px, &out->w, &out->h) && out->w > 0 && out->h > 0;
}

/* A record's colours as the game multiplies its texture by them
 * (Item::setVertexColors: 0xFF the texture as it is; the four corners'
 * mean); without colours: white. */
u32 tint_of(const MenuLayoutItem *it)
{
    if (it == NULL || !(it->flags & ITEM_HAS_COLORS) || it->colors == NULL)
        return 0xFFFFFFFFu;
    u32 sum[4] = {0, 0, 0, 0};
    for (int k = 0; k < 4; k++)
        for (int c = 0; c < 4; c++)
            sum[c] += it->colors[k * 4 + c];
    return (sum[0] / 4) | ((sum[1] / 4) << 8) | ((sum[2] / 4) << 16) | ((sum[3] / 4) << 24);
}

/* `src' drawn into the box (bx, by, bw, bh) of `dst': scaled (bilinear, the
 * colours weighed by their alpha), times `tint'. */
void draw(Pixels &dst, int bx, int by, int bw, int bh, const Pixels &src, u32 tint)
{
    if (src.w <= 0 || src.h <= 0 || bw <= 0 || bh <= 0)
        return;
    const float t[4] = {(tint & 0xFF) / 255.0f, ((tint >> 8) & 0xFF) / 255.0f, ((tint >> 16) & 0xFF) / 255.0f,
                        (tint >> 24) / 255.0f};
    for (int y = 0; y < bh; y++) {
        const int ty = by + y;
        if (ty < 0 || ty >= dst.h)
            continue;
        const float sy = std::min(std::max((y + 0.5f) * src.h / bh - 0.5f, 0.0f), (float)(src.h - 1));
        const int ys[2] = {(int)sy, std::min((int)sy + 1, src.h - 1)};
        const float wy[2] = {1.0f - (sy - ys[0]), sy - ys[0]};
        for (int x = 0; x < bw; x++) {
            const int tx = bx + x;
            if (tx < 0 || tx >= dst.w)
                continue;
            const float sx = std::min(std::max((x + 0.5f) * src.w / bw - 0.5f, 0.0f), (float)(src.w - 1));
            const int xs[2] = {(int)sx, std::min((int)sx + 1, src.w - 1)};
            const float wx[2] = {1.0f - (sx - xs[0]), sx - xs[0]};
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    const u32 c = src.px[(size_t)ys[j] * src.w + xs[i]];
                    const float a = (float)(c >> 24) * wx[i] * wy[j];
                    acc[0] += (float)(c & 0xFF) * a;
                    acc[1] += (float)((c >> 8) & 0xFF) * a;
                    acc[2] += (float)((c >> 16) & 0xFF) * a;
                    acc[3] += a;
                }
            u32 out = 0;
            if (acc[3] > 0.0f) {
                const u32 r = (u32)std::min(255.0f, acc[0] / acc[3] * t[0] + 0.5f);
                const u32 g = (u32)std::min(255.0f, acc[1] / acc[3] * t[1] + 0.5f);
                const u32 b = (u32)std::min(255.0f, acc[2] / acc[3] * t[2] + 0.5f);
                const u32 a = (u32)std::min(128.0f, acc[3] * t[3] + 0.5f);
                out = r | (g << 8) | (b << 16) | (a << 24);
            }
            dst.px[(size_t)ty * dst.w + tx] = out;
        }
    }
}

struct Box {
    int x, y, w, h;
};

/* A row of the regions' list as one picture: the flag and the name side by
 * side, the name tinted as its record's colours tint it. */
const PcAddonTexture *row_picture(const std::string &key, const std::string &shown, int w, int h, const Pixels &flag,
                                  const Box &fb, const Pixels &label, const Box &lb, u32 tint)
{
    Pixels c;
    c.w = w;
    c.h = h;
    c.px.assign((size_t)w * h, 0);
    draw(c, fb.x, fb.y, fb.w, fb.h, flag, 0xFFFFFFFFu);
    draw(c, lb.x, lb.y, lb.w, lb.h, label, tint);
    return pc_car_addon_texture_pixels(key, c.px, w, h, shown.c_str(), "region row picture");
}

/* ---- the records ----------------------------------------------------------------------- */

/* A dealer add-on onto a region's page: its button (the emblem) - a copy of
 * the dealer `model''s of the page `from' - and its two layers, copies of
 * that dealer's: "dm_<id>" the backdrop; "ds_<id>" the logo, the scrolling
 * text (the dealer's description.txt; the game's dealers list their cars
 * there) and the name. */
void add_region_dealer(Merge &m, const MenuPage *from, const Model &model, const da::Dealer &d,
                       std::vector<MenuLayoutItem *> *items, std::vector<MenuLayer *> *layers)
{
    MenuLayoutItem **mb = find_item(from->items, from->itemCount, model.button.c_str());
    if (mb == NULL) {
        printf("PC: dealer add-ons: %s: %s has no record %s (its first dealer's button): no button\n",
               d.folder.c_str(), from->name, model.button.c_str());
        return;
    }
    const PcAddonTexture *emblem = picture(d.emblem, "maker", d.folder, "emblem.png", EMBLEM_W, EMBLEM_H);
    MenuLayoutItem *b = clone(m, *mb, "dealer_" + d.id, emblem);
    if (b == NULL)
        return;
    if (((*mb)->flags & ITEM_HAS_ACTIVE) && (*mb)->active != NULL) {
        MenuLayoutItem *a = clone(m, (*mb)->active, "dealer_" + d.id + "_a", emblem);
        if (a != NULL) {
            b->active = a;
            b->flags |= ITEM_HAS_ACTIVE;
        }
    }
    items->push_back(b);

    MenuLayer **h2 = find_layer(from->layers, from->layerCount, model.help2.c_str());
    const MenuLayoutItem *pic = h2 != NULL ? first_picture(*h2) : NULL;
    const PcAddonTexture *backdrop =
        pic != NULL ? picture(d.backdrop, "maker", d.folder, "backdrop.png", BACKDROP_W, BACKDROP_H) : NULL;
    if (backdrop != NULL) {
        MenuLayoutItem *n = clone(m, pic, pic->name, backdrop);
        if (n != NULL)
            if (MenuLayer *l = new_layer(m, "dm_" + d.id, {n}, {}))
                layers->push_back(l);
    }

    MenuLayer **h = find_layer(from->layers, from->layerCount, model.help.c_str());
    if (h == NULL)
        return;
    const MenuLayer *s = *h;
    const std::string text = menu_text(d.texts);
    std::vector<MenuLayoutItem *> its;
    bool logoDone = false, textDone = false, nameDone = false;
    for (int i = 0; i < s->itemCount; i++) {
        const MenuLayoutItem *it = s->items[i];
        MenuLayoutItem *n = NULL;
        if ((it->flags & ITEM_HAS_TEXTURE) && !logoDone) {
            logoDone = true;
            const PcAddonTexture *logo = picture(d.logo, "maker", d.folder, "logo.png", LOGO_W, LOGO_H);
            if (logo != NULL)
                n = clone(m, it, it->name, logo);
        } else if (is_text(it) && scrolls(it) && !textDone) {
            textDone = true;
            if (!text.empty())
                n = clone_text(m, it, it->name, text);
        } else if (is_text(it) && !scrolls(it) && !nameDone) {
            nameDone = true;
            n = clone_text(m, it, it->name, car_addons::game_text(d.name, menus_japanese()));
        }
        if (n != NULL)
            its.push_back(n);
    }
    if (MenuLayer *l = new_layer(m, "ds_" + d.id, its, {}))
        layers->push_back(l);
}

/* An add-on region's page "cd/cd_region_<id>": Belgium's - its default
 * layer's flag the region's flag.png (none without it) - with its dealers. */
MenuPage *region_page(Merge &m, const MenuPage *bel, const da::Region &r, const std::vector<const da::Dealer *> &dealers)
{
    MenuPage *p = (MenuPage *)take(m.own, sizeof(MenuPage));
    if (p == NULL)
        return NULL;
    set_name(p->name, "cd/cd_region_" + r.id);
    std::vector<MenuLayoutItem *> items;
    std::vector<MenuLayer *> layers;
    if (MenuLayer **def = find_layer(bel->layers, bel->layerCount, "defaultLayer")) {
        const MenuLayer *d = *def;
        /* the flag: the record "flag", else the small picture of the layer */
        const MenuLayoutItem *flagRec = NULL;
        if (MenuLayoutItem **f = find_item(d->items, d->itemCount, "flag"))
            flagRec = *f;
        for (int i = 0; i < d->itemCount && flagRec == NULL; i++)
            if ((d->items[i]->flags & ITEM_HAS_TEXTURE) && d->items[i]->w < 100.0f && d->items[i]->h < 100.0f)
                flagRec = d->items[i];
        const PcAddonTexture *flag = flagRec != NULL ? picture(r.flag, "region", r.folder, "flag.png", FLAG_W, FLAG_H)
                                                     : NULL;
        std::vector<MenuLayoutItem *> its, objs;
        for (int i = 0; i < d->itemCount; i++) {
            if (d->items[i] != flagRec) {
                its.push_back(d->items[i]);
            } else if (flag != NULL) {
                if (MenuLayoutItem *n = clone(m, flagRec, flagRec->name, flag))
                    its.push_back(n);
            }
        }
        for (int i = 0; i < d->objectCount; i++)
            objs.push_back(d->objects[i]);
        if (MenuLayer *l = new_layer(m, "defaultLayer", its, objs))
            layers.push_back(l);
    }
    for (const da::Dealer *d : dealers)
        add_region_dealer(m, bel, g_link.belModel, *d, &items, &layers);
    add_sorted(m.own, &p->items, &p->itemCount, items);
    add_sorted(m.own, &p->layers, &p->layerCount, layers);
    printf("PC: dealer add-ons: %s: the region %s's page, %u dealers (Belgium's page its model)\n", p->name,
           r.folder.c_str(), (unsigned)dealers.size());
    return p;
}

/* The dealer add-ons' pages in the file of the template dealer's (Gillet's,
 * its two pages): "cd/cd_dealer_<id>" its default layer (the cars' list's
 * room; the add-on cars' buttons and layers come from pc_car_addons.cpp),
 * "..._car" its records with a "hidden" layer of its own (its cars' logos,
 * pc_car_addons.cpp). */
void dealer_pages(Merge &m)
{
    MenuPage *gp = page_of(m.data, kGillet), *gcp = page_of(m.data, kGilletCar);
    if (gp == NULL || gcp == NULL || g_link.dealers.empty())
        return;
    MenuLayer **gdef = find_layer(gp->layers, gp->layerCount, "defaultLayer");
    std::vector<MenuPage *> adds;
    for (const Shown &s : g_link.dealers) {
        const da::Dealer &d = da::dealers()[(size_t)s.dealer];
        const std::string page = "cd/cd_dealer_" + d.id, carPage = page + "_car";
        if (page_of(m.data, page.c_str()) != NULL)
            continue;
        MenuPage *p = (MenuPage *)take(m.own, sizeof(MenuPage));
        MenuPage *c = (MenuPage *)take(m.own, sizeof(MenuPage));
        if (p == NULL || c == NULL)
            continue;
        set_name(p->name, page);
        std::vector<MenuLayer *> layers;
        if (gdef != NULL)
            layers.push_back(*gdef);
        add_sorted(m.own, &p->layers, &p->layerCount, layers);

        set_name(c->name, carPage);
        std::vector<MenuLayoutItem *> items(gcp->items, gcp->items + gcp->itemCount);
        add_sorted(m.own, &c->items, &c->itemCount, items);
        std::vector<MenuLayer *> carLayers;
        for (int i = 0; i < gcp->layerCount; i++) {
            if (strcmp(gcp->layers[i]->name, "hidden") != 0)
                carLayers.push_back(gcp->layers[i]);
            else if (MenuLayer *h = new_layer(m, "hidden", {}, {}))
                carLayers.push_back(h);
        }
        add_sorted(m.own, &c->layers, &c->layerCount, carLayers);
        adds.push_back(p);
        adds.push_back(c);
    }
    if (adds.empty())
        return;
    add_sorted(m.own, &m.data->pages, &m.data->pageCount, adds);
    printf("PC: dealer add-ons: %u dealers' pages made from %s's\n", (unsigned)adds.size() / 2, kGillet);
}

/* A row of cd/cd off the screen (GT3 Concept's hidden ninth region). */
bool off_screen(const MenuLayoutItem *r)
{
    return r->x >= SCREEN_W || r->x + r->w <= 0.0f || r->y >= SCREEN_H || r->y + r->h <= 0.0f;
}

/* The flag of a row: the picture of the default layer just left of it, on
 * its line. */
const MenuLayoutItem *flag_of(const MenuLayer *def, const MenuLayoutItem *r)
{
    const MenuLayoutItem *best = NULL;
    for (int i = 0; i < def->itemCount; i++) {
        const MenuLayoutItem *it = def->items[i];
        if (!(it->flags & ITEM_HAS_TEXTURE) || fabsf(it->y - r->y) > 2.0f || fabsf(it->h - r->h) > 2.0f ||
            it->x + it->w > r->x + 1.0f || it->x < r->x - 128.0f)
            continue;
        if (best == NULL || it->x > best->x)
            best = it;
    }
    return best;
}

/* The object "menu" of the regions' list: Belgium's page's (its hook ""),
 * else one made. */
MenuLayoutItem *menu_object(Merge &m, const MenuPage *bel, f32 x, f32 y, f32 w, f32 h)
{
    MenuLayoutItem *n = NULL;
    MenuLayer **bd = find_layer(bel->layers, bel->layerCount, "defaultLayer");
    MenuLayoutItem **o = bd != NULL ? find_item((*bd)->objects, (*bd)->objectCount, "menu") : NULL;
    if (o != NULL) {
        n = clone(m, *o, "menu", NULL, true);
    } else {
        n = (MenuLayoutItem *)take(m.own, sizeof(MenuLayoutItem));
        MenuItemType *t = (MenuItemType *)take(m.own, sizeof(MenuItemType));
        if (n == NULL || t == NULL)
            return NULL;
        set_name(n->name, "menu");
        t->name = "";                       /* (createObject: nothing) */
        n->type = t;
        n->flags = ITEM_HAS_TYPE;
        n->z = 32.0f;
        m.items++;
    }
    if (n != NULL) {
        n->x = x;
        n->y = y;
        n->w = w;
        n->h = h;
    }
    return n;
}

/* The lines of makers of the game's regions with add-on dealers: their
 * names at the end (in capitals where the line is). */
void region_lines(Merge &m, MenuPage *cd)
{
    for (const auto &e : g_link.lineAdds) {
        MenuLayer **found = find_layer(cd->layers, cd->layerCount, e.first.c_str());
        if (found == NULL)
            continue;
        MenuLayer *l = *found;
        int at = -1;
        for (int i = 0; i < l->itemCount && at < 0; i++)
            if (is_text(l->items[i]))
                at = i;
        if (at < 0)
            continue;
        const MenuLayoutItem *line = l->items[at];
        std::string s = line->text->text;
        while (!s.empty() && s.back() == ' ')
            s.pop_back();
        s += kGap + line_of(e.second, !has_lower(line->text->text));
        MenuLayoutItem *n = clone_text(m, line, line->name, s);
        if (n == NULL)
            continue;
        std::vector<MenuLayoutItem *> items(l->items, l->items + l->itemCount);
        items[(size_t)at] = n;
        set_items(m, l, items);
        printf("PC: dealer add-ons: %s: the line of makers %s gets %u names\n", cd->name, l->name,
               (unsigned)e.second.size());
    }
}

/* cd/cd with add-on regions: a list that scrolls (pc_dealer_addons.h).  The
 * rows' records become one picture each (the flag and the name; two: the
 * focused row's tint), the default layer loses the rows' flags and gets the
 * object "menu" over the rows' room, the add-on regions' rows and lines of
 * dealers are added; the lists' room and the layers that follow their row
 * go into `marks'. */
void scrolling_regions(Merge &m, MenuPage *cd, const MenuPage *bel, const char *file, Marks *marks)
{
    if (g_link.regions.empty())
        return;
    const std::vector<da::Region> &regions = da::regions();
    MenuLayer **defFound = find_layer(cd->layers, cd->layerCount, "defaultLayer");
    MenuLayoutItem **modelFound = find_item(cd->items, cd->itemCount, g_link.rowModel.button.c_str());
    if (defFound == NULL || modelFound == NULL || off_screen(*modelFound)) {
        printf("PC: dealer add-ons: %s: no default layer or no row %s to copy: the add-on regions are not shown\n",
               cd->name, g_link.rowModel.button.c_str());
        return;
    }
    MenuLayer *def = *defFound;
    const MenuLayoutItem *model = *modelFound;
    const MenuLayoutItem *modelFlag = flag_of(def, model);

    struct RowRec {
        const Row *row;
        const MenuLayoutItem *rec;          /* the game's row's record (NULL: an add-on region's) */
        const MenuLayoutItem *flag;
        bool hidden;
    };
    std::vector<RowRec> recs;
    f32 left = model->x, bottom = 1e9f, top = -1e9f;
    for (const Row &row : g_link.rows) {
        RowRec rr = {&row, NULL, NULL, false};
        if (row.region < 0) {
            MenuLayoutItem **r = find_item(cd->items, cd->itemCount, row.name.c_str());
            if (r == NULL)
                continue;                   /* (a button without its record: the list skips it too) */
            rr.rec = *r;
            rr.hidden = off_screen(rr.rec);
            if (!rr.hidden) {
                rr.flag = flag_of(def, rr.rec);
                if (rr.flag != NULL)
                    left = std::min(left, rr.flag->x);
                bottom = std::min(bottom, rr.rec->y);
                top = std::max(top, rr.rec->y + rr.rec->h);
            }
        }
        recs.push_back(rr);
    }
    if (bottom > top)
        return;
    const f32 rowW = model->x + model->w - left, rowH = model->h;
    const int cw = (int)lroundf(rowW * ROW_SCALE), ch = (int)lroundf(rowH * ROW_SCALE);
    const MenuLayer *modelLine = NULL;
    if (MenuLayer **l = find_layer(cd->layers, cd->layerCount, g_link.rowModel.help.c_str()))
        modelLine = *l;
    const MenuLayoutItem *lineRec = modelLine != NULL ? first_text(modelLine) : NULL;

    std::map<std::string, MenuLayoutItem *> replaced;   /* a record of the page: its new one */
    std::vector<MenuLayoutItem *> newRows;
    std::vector<MenuLayer *> newLayers;
    std::set<const MenuLayoutItem *> flags;
    int pictures = 0;
    for (const RowRec &rr : recs) {
        const std::string &name = rr.row->name;
        if (rr.hidden) {
            /* (in the list, where it was; no room) */
            MenuLayoutItem *n = clone(m, rr.rec, name, NULL, true);
            if (n == NULL)
                continue;
            n->w = n->h = 0.0f;
            if ((rr.rec->flags & ITEM_HAS_ACTIVE) && rr.rec->active != NULL) {
                if (MenuLayoutItem *a = clone(m, rr.rec->active, rr.rec->active->name, NULL, true)) {
                    a->w = a->h = 0.0f;
                    n->active = a;
                    n->flags |= ITEM_HAS_ACTIVE;
                }
            }
            replaced[name] = n;
            continue;
        }
        const MenuLayoutItem *rec = rr.rec != NULL ? rr.rec : model;
        const MenuLayoutItem *flagRec = rr.rec != NULL ? rr.flag : modelFlag;
        Pixels label, flag;
        std::string what;
        if (rr.rec != NULL) {
            if (!decode_record(m.data, rr.rec, &label))
                printf("PC: dealer add-ons: %s: the picture of the row %s does not decode\n", cd->name, name.c_str());
            if (rr.flag != NULL) {
                flags.insert(rr.flag);
                if (!decode_record(m.data, rr.flag, &flag))
                    printf("PC: dealer add-ons: %s: the flag %s does not decode\n", cd->name, rr.flag->name);
            }
            what = std::string(cd->name) + " row " + name;
        } else {
            const da::Region &r = regions[(size_t)rr.row->region];
            if (!png_pixels(r.label, &label) && !r.label.empty())
                printf("PC: dealer add-ons: %s: no picture the game can read\n",
                       shown_file("region", r.folder, "name.png").c_str());
            if (!png_pixels(r.flag, &flag) && !r.flag.empty())
                printf("PC: dealer add-ons: %s: no picture the game can read\n",
                       shown_file("region", r.folder, "flag.png").c_str());
            what = "region " + r.folder;
        }
        const f32 rowTop = rec->y + rec->h;
        const Box lb = {(int)lroundf((rec->x - left) * ROW_SCALE), (int)lroundf((rowTop - (rec->y + rec->h)) * ROW_SCALE),
                        (int)lroundf(rec->w * ROW_SCALE), (int)lroundf(rec->h * ROW_SCALE)};
        Box fb = {0, 0, FLAG_W, FLAG_H};
        if (flagRec != NULL)
            fb = {(int)lroundf((flagRec->x - left) * ROW_SCALE),
                  (int)lroundf((rowTop - (flagRec->y + flagRec->h)) * ROW_SCALE), (int)lroundf(flagRec->w * ROW_SCALE),
                  (int)lroundf(flagRec->h * ROW_SCALE)};
        const std::string key = std::string("dealer_row:") + file + ":" + name;
        const PcAddonTexture *t = row_picture(key, what, cw, ch, flag, fb, label, lb, tint_of(rec));
        MenuLayoutItem *n = clone(m, rec, name, t);
        if (n == NULL)
            continue;
        pictures += t != NULL;
        n->x = left;
        n->w = rowW;
        n->h = rowH;
        n->flags &= ~(u32)ITEM_HAS_COLORS;
        n->colors = NULL;
        if ((rec->flags & ITEM_HAS_ACTIVE) && rec->active != NULL) {
            const PcAddonTexture *ta =
                row_picture(key + ":focused", what + " (focused)", cw, ch, flag, fb, label, lb, tint_of(rec->active));
            pictures += ta != NULL;
            MenuLayoutItem *a = clone(m, rec->active, rr.rec != NULL ? std::string(rec->active->name) : name + "_a", ta);
            if (a != NULL) {
                a->x = left;
                a->w = rowW;
                a->h = rowH;
                a->flags &= ~(u32)ITEM_HAS_COLORS;
                a->colors = NULL;
                n->active = a;
                n->flags |= ITEM_HAS_ACTIVE;
            }
        }
        if (rr.rec != NULL) {
            replaced[name] = n;
            /* its line of makers follows it */
            if (MenuLayer **l = find_layer(cd->layers, cd->layerCount, rr.row->help.c_str()))
                marks->follow.push_back({*l, SCREEN_H - (rec->y + rec->h * 0.5f)});
            continue;
        }
        newRows.push_back(n);
        /* an add-on region's line of dealers: a copy of the model row's
         * line, where that row is - it follows its own row */
        if (lineRec == NULL)
            continue;
        std::vector<std::string> names;
        const std::string page = "cd/cd_region_" + regions[(size_t)rr.row->region].id;
        for (const Shown &s : g_link.dealers)
            if (s.regionPage == page)
                names.push_back(da::dealers()[(size_t)s.dealer].name);
        MenuLayoutItem *line = clone_text(m, lineRec, lineRec->name, line_of(names, !has_lower(lineRec->text->text)));
        if (line == NULL)
            continue;
        if (MenuLayer *l = new_layer(m, rr.row->help, {line}, {})) {
            newLayers.push_back(l);
            marks->follow.push_back({l, SCREEN_H - (model->y + model->h * 0.5f)});
        }
    }

    /* the page's records: the rows' new ones, the add-on regions' */
    std::vector<MenuLayoutItem *> items;
    for (int i = 0; i < cd->itemCount; i++) {
        const auto r = replaced.find(cd->items[i]->name);
        items.push_back(r != replaced.end() ? r->second : cd->items[i]);
    }
    MenuLayoutItem **list = (MenuLayoutItem **)take(m.own, sizeof(MenuLayoutItem *) * items.size());
    if (list == NULL)
        return;
    std::copy(items.begin(), items.end(), list);
    cd->items = list;
    add_sorted(m.own, &cd->items, &cd->itemCount, newRows);
    add_sorted(m.own, &cd->layers, &cd->layerCount, newLayers);
    /* the default layer: no flags (they are in the rows), the list's room */
    std::vector<MenuLayoutItem *> keep;
    for (int i = 0; i < def->itemCount; i++)
        if (flags.count(def->items[i]) == 0)
            keep.push_back(def->items[i]);
    set_items(m, def, keep);
    if (MenuLayoutItem *menu = menu_object(m, bel, left, bottom, rowW, top - bottom)) {
        std::vector<MenuLayoutItem *> objs(1, menu);
        add_sorted(m.own, &def->objects, &def->objectCount, objs);
        marks->zero.push_back(menu);
    }
    /* (whole numbers: the game's printf writes "%.0f" wrong) */
    printf("PC: dealer add-ons: %s: the regions' list made to scroll - %u rows (%u add-on regions), %d row pictures, "
           "its room %d,%d %d x %d\n",
           cd->name, (unsigned)recs.size(), (unsigned)newRows.size(), pictures, (int)lroundf(left), (int)lroundf(bottom),
           (int)lroundf(rowW), (int)lroundf(top - bottom));
}

/* The dealers' and regions' records in the file of the regions' pages
 * (cd/cd and the region pages: gt_mode301). */
void region_records(Merge &m, const char *file, Marks *marks)
{
    MenuPage *cd = page_of(m.data, kCd), *bel = page_of(m.data, kBel);
    if (cd == NULL || bel == NULL)
        return;
    const std::vector<da::Dealer> &all = da::dealers();
    const std::vector<da::Region> &regions = da::regions();
    std::map<std::string, std::vector<const da::Dealer *>> byPage;
    for (const Shown &s : g_link.dealers)
        byPage[s.regionPage].push_back(&all[(size_t)s.dealer]);
    /* the game's regions' pages: their new dealers */
    for (const auto &e : byPage) {
        if (starts(e.first, "cd/cd_region_"))
            continue;
        MenuPage *rp = page_of(m.data, e.first.c_str());
        const auto model = g_link.regionModels.find(e.first);
        if (rp == NULL || model == g_link.regionModels.end()) {
            printf("PC: dealer add-ons: %s: no such page in %s: its add-on dealers have no button there\n",
                   e.first.c_str(), file);
            continue;
        }
        std::vector<MenuLayoutItem *> items;
        std::vector<MenuLayer *> layers;
        for (const da::Dealer *d : e.second)
            add_region_dealer(m, rp, model->second, *d, &items, &layers);
        add_sorted(m.own, &rp->items, &rp->itemCount, items);
        add_sorted(m.own, &rp->layers, &rp->layerCount, layers);
        printf("PC: dealer add-ons: %s: %u add-on dealers after its own\n", rp->name, (unsigned)e.second.size());
    }
    /* the add-on regions' pages */
    std::vector<MenuPage *> pages;
    for (int r : g_link.regions)
        if (page_of(m.data, ("cd/cd_region_" + regions[(size_t)r].id).c_str()) == NULL)
            if (MenuPage *p = region_page(m, bel, regions[(size_t)r], byPage["cd/cd_region_" + regions[(size_t)r].id]))
                pages.push_back(p);
    add_sorted(m.own, &m.data->pages, &m.data->pageCount, pages);
    /* the first screen */
    region_lines(m, cd);
    scrolling_regions(m, cd, bel, file, marks);
}

/* The tune shop's page (an object "tuner_logo": T036 make_tuner_logo shows
 * the item of the ridden car's brand name from the layer "hidden"): the
 * sub-tuners' logos there, copies of the first logo's record. */
void tuner_logos(Merge &m, MenuPage *p)
{
    const std::vector<da::Tuner> &tuners = da::tuners();
    if (tuners.empty())
        return;
    bool shop = false;
    for (int i = 0; i < p->layerCount && !shop; i++)
        for (int k = 0; k < p->layers[i]->objectCount && !shop; k++)
            shop = strcmp(hook_of(p->layers[i]->objects[k]), "tuner_logo") == 0;
    MenuLayer **h = shop ? find_layer(p->layers, p->layerCount, "hidden") : NULL;
    const MenuLayoutItem *model = h != NULL ? first_picture(*h) : NULL;
    if (model == NULL)
        return;
    std::vector<MenuLayoutItem *> adds;
    for (const da::Tuner &t : tuners) {
        if (find_item((*h)->items, (*h)->itemCount, t.brandName.c_str()) != NULL)
            continue;
        const PcAddonTexture *logo = picture(t.logo, "subtuner", t.folder, "logo.png", TUNER_W, TUNER_H);
        if (logo == NULL)
            continue;
        if (MenuLayoutItem *n = clone(m, model, t.brandName, logo))
            adds.push_back(n);
    }
    if (adds.empty())
        return;
    add_sorted(m.own, &(*h)->items, &(*h)->itemCount, adds);
    printf("PC: dealer add-ons: %s: %u sub-tuners' logos\n", p->name, (unsigned)adds.size());
}

} // namespace

/* ---- the link file ------------------------------------------------------------------- */

/* PC (2026-12-08, ROADMAP 131) */
bool pc_layout_record_pixels(const MenuLayoutData *data, const MenuLayoutItem *it, std::vector<uint32_t> *px, int *w,
                             int *h)
{
    Pixels p;
    if (data == NULL || it == NULL || !decode_record(data, it, &p))
        return false;
    px->swap(p.px);
    *w = p.w;
    *h = p.h;
    return true;
}

std::vector<PcAddonDealer> pc_dealer_addons_link_dealers(LinkFile *f)
{
    std::vector<PcAddonDealer> out;
    const std::vector<da::Dealer> &all = da::dealers();
    if (f == NULL || all.empty() || link_page(f, kCd) == NULL)
        return out;                         /* (not the dealers' link file) */
    static bool said;
    LinkPage *gillet = link_page(f, kGillet), *gilletCar = link_page(f, kGilletCar), *bel = link_page(f, kBel);
    const ButtonData *first = NULL;
    for (int k = 0; gillet != NULL && k < gillet->count && first == NULL; k++)
        if (strcmp(gillet->items[k]->exec, "set_car_code") == 0)
            first = gillet->items[k];
    if (first == NULL || gilletCar == NULL || bel == NULL || dealer_button(bel) == NULL) {
        if (!said)
            printf("PC: dealer add-ons: the menus have no %s / %s / %s as the discs have them (the add-ons' "
                   "model): no dealer add-on is shown\n",
                   kGillet, kGilletCar, kBel);
        said = true;
        return out;
    }
    for (const da::Dealer &d : all) {
        if (!d.stockRegion.empty()) {
            const std::string page = "cd/cd_" + d.stockRegion;
            LinkPage *rp = link_page(f, page.c_str());
            if (rp == NULL || dealer_button(rp) == NULL) {
                if (!said)
                    printf("PC: dealer add-ons: maker\\%s: the menus have no region page %s with dealers: not shown\n",
                           d.folder.c_str(), page.c_str());
                continue;
            }
        }
        PcAddonDealer x;
        x.addon = &d;
        x.page = "cd/cd_dealer_" + d.id;
        x.carPage = x.page + "_car";
        x.model = gillet;
        x.first = first;
        out.push_back(x);
    }
    said = true;
    return out;
}

int pc_dealer_addons_named(const std::vector<PcAddonDealer> &dealers, const std::string &name)
{
    const std::string want = da::norm(name);
    if (want.empty())
        return -1;
    for (size_t i = 0; i < dealers.size(); i++)
        if (da::norm(dealers[i].addon->name) == want || da::norm(dealers[i].addon->folder) == want)
            return (int)i;
    return -1;
}

void pc_dealer_addons_link_pages(LinkFile *f, Blocks &own, const std::vector<PcAddonDealer> &dealers,
                                 const std::vector<std::vector<ButtonData *>> &buttons)
{
    LinkPage *cd = f != NULL ? link_page(f, kCd) : NULL;
    if (cd == NULL)
        return;                             /* (not the dealers' link file: the state stays) */
    g_link = LinkState();
    g_models.clear();
    g_link.set = true;
    LinkPage *bel = link_page(f, kBel), *gilletCar = link_page(f, kGilletCar);
    const ButtonData *belButton = bel != NULL ? dealer_button(bel) : NULL;
    if (dealers.empty() || belButton == NULL || gilletCar == NULL)
        return;
    const std::vector<da::Dealer> &all = da::dealers();
    const std::vector<da::Region> &regions = da::regions();
    g_link.belModel = {belButton->name, belButton->help, belButton->help2};

    std::vector<LinkPage *> adds;
    std::map<std::string, std::vector<ButtonData *>> stockButtons;  /* a region page of the game's: its new buttons */
    std::map<int, std::vector<ButtonData *>> regionButtons;         /* an add-on region: its buttons */
    std::vector<int> regionOrder;
    for (size_t i = 0; i < dealers.size(); i++) {
        const PcAddonDealer &d = dealers[i];
        const da::Dealer &a = *d.addon;
        if (i >= buttons.size() || buttons[i].empty()) {
            printf("PC: dealer add-ons: maker\\%s: no add-on car names it (addon.txt's Dealer): not shown\n",
                   a.folder.c_str());
            continue;
        }
        const bool stock = !a.stockRegion.empty();
        const std::string regionPage =
            stock ? "cd/cd_" + a.stockRegion : "cd/cd_region_" + regions[(size_t)a.region].id;
        LinkPage *rp = stock ? link_page(f, regionPage.c_str()) : bel;
        const ButtonData *model = rp != NULL ? dealer_button(rp) : NULL;
        LinkPage *dp = (LinkPage *)take(own, sizeof(LinkPage));
        LinkPage *cp = (LinkPage *)take(own, sizeof(LinkPage));
        ButtonData **list = (ButtonData **)take(own, sizeof(ButtonData *) * buttons[i].size());
        ButtonData *b = (ButtonData *)take(own, sizeof(ButtonData));
        if (model == NULL || dp == NULL || cp == NULL || list == NULL || b == NULL)
            continue;
        /* its page of cars: the template's, its cars' buttons */
        *dp = *d.model;
        set_name(dp->name, d.page);
        set_name(dp->back, regionPage);
        std::copy(buttons[i].begin(), buttons[i].end(), list);
        dp->items = list;
        dp->count = (int)buttons[i].size();
        /* its page of one car: the template's (Spec, Buy) */
        *cp = *gilletCar;
        set_name(cp->name, d.carPage);
        set_name(cp->back, d.page);
        adds.push_back(dp);
        adds.push_back(cp);
        g_models[d.page] = d.model->name;
        g_models[d.carPage] = gilletCar->name;
        /* its button on its region's page: a copy of the page's first dealer's */
        *b = *model;
        set_name(b->name, "dealer_" + a.id);
        set_name(b->help2, "dm_" + a.id);
        set_name(b->help, "ds_" + a.id);
        set_name(b->link, d.page);
        b->unk140 = (u16)d.model->pmb;      /* (the layout file of the page it leads to) */
        b->subCount = 0;
        b->subItems = NULL;
        if (stock) {
            stockButtons[regionPage].push_back(b);
            g_link.regionModels[regionPage] = {model->name, model->help, model->help2};
        } else {
            if (regionButtons.find(a.region) == regionButtons.end())
                regionOrder.push_back(a.region);
            regionButtons[a.region].push_back(b);
        }
        g_link.dealers.push_back({(int)(&a - &all[0]), regionPage});
        printf("PC: dealer add-ons: maker\\%s: page %s, %u cars; its button on %s\n", a.folder.c_str(), d.page.c_str(),
               (unsigned)buttons[i].size(), regionPage.c_str());
    }
    /* the game's regions' pages: the new dealers after their own */
    for (const auto &s : stockButtons) {
        LinkPage *rp = link_page(f, s.first.c_str());
        ButtonData **list = (ButtonData **)take(own, sizeof(ButtonData *) * ((size_t)rp->count + s.second.size()));
        if (list == NULL)
            continue;
        int n = 0;
        for (int k = 0; k < rp->count; k++)
            list[n++] = rp->items[k];
        for (ButtonData *b : s.second)
            list[n++] = b;
        rp->items = list;
        rp->count = n;
    }
    /* the add-on regions' pages: Belgium's, their dealers' buttons; in their
     * folders' names' order (the list's: platform/dealer_addon_files.h
     * folders()), not their first dealers' */
    std::sort(regionOrder.begin(), regionOrder.end());
    for (int r : regionOrder) {
        const std::vector<ButtonData *> &bs = regionButtons[r];
        LinkPage *rp = (LinkPage *)take(own, sizeof(LinkPage));
        ButtonData **list = (ButtonData **)take(own, sizeof(ButtonData *) * bs.size());
        if (rp == NULL || list == NULL)
            continue;
        *rp = *bel;
        set_name(rp->name, "cd/cd_region_" + regions[(size_t)r].id);
        set_name(rp->back, cd->name);
        std::copy(bs.begin(), bs.end(), list);
        rp->items = list;
        rp->count = (int)bs.size();
        adds.push_back(rp);
        g_link.regions.push_back(r);
        printf("PC: dealer add-ons: region\\%s: page %s, %u dealers\n", regions[(size_t)r].folder.c_str(), rp->name,
               (unsigned)bs.size());
    }
    /* cd/cd: the add-on regions' buttons, copies of Australia's, after it
     * (else after the last) */
    int at = cd->count, modelAt = cd->count - 1;
    for (int k = 0; k < cd->count; k++)
        if (strcmp(cd->items[k]->link, kAus) == 0) {
            at = k + 1;
            modelAt = k;
        }
    const ButtonData *rowModel = modelAt >= 0 ? cd->items[modelAt] : NULL;
    std::vector<ButtonData *> rowButtons;
    if (rowModel != NULL) {
        g_link.rowModel = {rowModel->name, rowModel->help, rowModel->help2};
        for (int r : g_link.regions) {
            ButtonData *b = (ButtonData *)take(own, sizeof(ButtonData));
            if (b == NULL)
                continue;
            const std::string &id = regions[(size_t)r].id;
            *b = *rowModel;
            set_name(b->name, "region_" + id);
            set_name(b->help, "layer_" + id);
            set_name(b->help2, "");
            set_name(b->link, "cd/cd_region_" + id);
            b->unk140 = (u16)bel->pmb;
            b->subCount = 0;
            b->subItems = NULL;
            rowButtons.push_back(b);
        }
    }
    if (!rowButtons.empty()) {
        ButtonData **list = (ButtonData **)take(own, sizeof(ButtonData *) * ((size_t)cd->count + rowButtons.size()));
        if (list != NULL) {
            int n = 0;
            for (int k = 0; k <= cd->count; k++) {
                if (k == at)
                    for (ButtonData *b : rowButtons)
                        list[n++] = b;
                if (k < cd->count)
                    list[n++] = cd->items[k];
            }
            cd->items = list;
            cd->count = n;
        } else {
            g_link.regions.clear();         /* (no memory: their pages stay unreachable) */
        }
    }
    for (int k = 0; k < cd->count; k++) {
        Row row;
        row.name = cd->items[k]->name;
        row.help = cd->items[k]->help;
        for (size_t j = 0; j < rowButtons.size(); j++)
            if (cd->items[k] == rowButtons[j])
                row.region = g_link.regions[j];
        g_link.rows.push_back(row);
    }
    /* the game's regions' lines of makers: their new dealers' names */
    for (const Shown &s : g_link.dealers) {
        if (starts(s.regionPage, "cd/cd_region_"))
            continue;
        for (int k = 0; k < cd->count; k++)
            if (strcmp(cd->items[k]->link, s.regionPage.c_str()) == 0) {
                g_link.lineAdds[cd->items[k]->help].push_back(all[(size_t)s.dealer].name);
                break;
            }
    }
    add_sorted(own, &f->pages, &f->count, adds);
}

/* ---- the layout files ---------------------------------------------------------------- */

void pc_dealer_addons_layout(Merge &m, const char *file)
{
    for (int i = 0; i < m.data->pageCount; i++)
        tuner_logos(m, m.data->pages[i]);
    if (!g_link.set)
        return;
    dealer_pages(m);
    Marks marks;
    region_records(m, file, &marks);
    if (marks.zero.empty() && marks.follow.empty())
        return;
    std::lock_guard<std::mutex> hold(g_marksLock);
    for (const MenuLayoutItem *it : marks.zero)
        g_zero.insert(it);
    for (const auto &f : marks.follow)
        g_follow[f.first] = f.second;
    g_marks[m.data] = marks;
}

const char *pc_dealer_addons_model_page(const char *page)
{
    const auto it = g_models.find(page);
    return it != g_models.end() ? it->second.c_str() : NULL;
}

void pc_dealer_addons_layout_unload(const MenuLayoutData *data)
{
    std::lock_guard<std::mutex> hold(g_marksLock);
    const auto it = g_marks.find(data);
    if (it == g_marks.end())
        return;
    for (const MenuLayoutItem *z : it->second.zero)
        g_zero.erase(z);
    for (const auto &f : it->second.follow)
        g_follow.erase(f.first);
    g_marks.erase(it);
}

/* ---- the hooks ----------------------------------------------------------------------- */

f32 pc_menu_list_spacing(const MenuLayoutItem *rect, f32 spacing)
{
    if (rect == NULL)
        return spacing;
    std::lock_guard<std::mutex> hold(g_marksLock);
    return g_zero.count(rect) != 0 ? 0.0f : spacing;
}

void pc_menu_help_item(ButtonList *list, MenuLayer *layer, Item *item)
{
    if (list == NULL || layer == NULL || item == NULL || list->relative == 0 || list->controlType != 0)
        return;
    f32 rowCentre;
    {
        std::lock_guard<std::mutex> hold(g_marksLock);
        const auto it = g_follow.find(layer);
        if (it == g_follow.end())
            return;
        rowCentre = it->second;
    }
    Button *focused = list->focusButton();
    if (focused == NULL)
        return;
    /* where the row will be: Button::update's place for the display's
     * target (ButtonList::scrollTarget) */
    const f32 now = list->y.value + list->scrollTarget() + focused->offPoint;
    item->y.set(item->y.value + (now - rowCentre));
}

const char *pc_dealer_addons_brand_name(int brand)
{
    const da::Tuner *t = da::tuner_of_brand(brand);
    /* (no logo.png: none to show - as a brand past the game's names) */
    return t != NULL && !t->logo.empty() ? t->brandName.c_str() : NULL;
}
