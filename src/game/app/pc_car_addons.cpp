/* pc_car_addons.cpp - PC (2026-12-04, ROADMAP 120, no original): the add-on
 * cars put into the menus as their files are loaded (pc_car_addons.h). */
#include "libc.h"
#include "game/app/pc_car_addons.h"
#include "game/app/pc_car_addon_image.h"
#include "game/app/pc_addon_menus.h"            /* PC (2026-12-07, ROADMAP 128): the records, shared with the dealers */
#include "game/app/pc_dealer_addons.h"          /* PC (2026-12-07, ROADMAP 128): the dealer add-ons */
#include "game/app/pc_wheel_addons.h"           /* PC (2026-12-11, ROADMAP 153): the wheel add-ons */
#include "game/data/T481_car_data_base.h"       /* g_002EBD88 (getRecord), nameToCode */
#include "game/data/T482_car_equipments.h"      /* CarRecord, CARDB_CAR */
#include "game/data/T484_race_database.h"       /* PC (2026-12-05): RaceDataBase - a licence test's car */
#include "game/car/model/T446_car_model.h"      /* PC (2026-12-05): car_list_name - its model's name */
#include "game/data/T516_country.h"             /* g_00352FD8: the menus' language */
#include "platform/car_addons.h"
#include "platform/dealer_addons.h"             /* PC (2026-12-07, ROADMAP 128): a dealer by its name */
#include "platform/gcf_tables.h"                /* PC (2026-12-06, ROADMAP 124): the arcade's car lists */

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using namespace gt2k_menu;
using namespace pc_addon_menus;

namespace {

/* The sizes the game shows a car's pictures at (the original pictures'). */
enum { LOGO_W = 320, LOGO_H = 100, MINI_W = 51, MINI_H = 27, DEALER_W = 640, DEALER_H = 448 };
/* The logo on the dealer's page: drawn 256 x 80, here unless addon.txt's
 * LogoPlace says (the place of most of the original cars': its left, and its
 * top from the screen's top). */
enum { DEALER_LOGO_W = 256, DEALER_LOGO_H = 80, DEALER_LOGO_X = 197, DEALER_LOGO_TOP = 28, SCREEN_H = 448 };
/* A name of a record holds 0x40 bytes; the longest made of a car's is
 * "<label>_price". */
enum { NAME_MAX = 0x3F - 6 };
/* PC (2026-12-05, ROADMAP 121): a licence test's car (the disc's picture's
 * size), and the most of them a file has (six licences of eight tests; room
 * in its texture table) */
enum { LICENSE_W = 72, LICENSE_H = 32, LICENSE_PICTURES = 64 };
/* PC (2026-12-08, ROADMAP 131): the most dealers' pictures a file has (the
 * GT3 Concept data's largest dealers' file: 45 cars) */
enum { DEALER_PICTURES = 48 };

/* An add-on car the car database has. */
struct AddonCar {
    const car_addons::Addon *addon;
    std::string label;                      /* the car's label: the dealer's button */
    std::string name;                       /* its pictures' name: CAR.ShortName (the garage's and the arcade's) */
    int brand, maker, shopFlags;
    int price;                              /* PC (2026-12-06, ROADMAP 124): CAR.Price - its place at the dealer */
    /* its dealer, from the link file (pc_car_addons_links_loaded) */
    std::string dealerPage;                 /* "": none */
    std::string dealerCarPage;              /* the page its button leads to: the dealer's page of one car */
    std::string templateCar;                /* the page's first car: its records are copied */
    std::string templateHelp, templateHelp2;
    /* PC (2026-12-07, ROADMAP 128): a dealer add-on's page is new - the
     * records copied are its template's (pc_dealer_addons.h), the page
     * named here ("": the dealer's page itself) */
    std::string modelPage;
    bool said;                              /* its dealer was said in the log */
};

std::vector<AddonCar> g_cars;
bool g_carsRead;
/* The dealers' pages of one car, from the link file ("cd/cd_jpn_mazda_car":
 * where the cars' buttons lead).  Such a page shows the cars of its dealer
 * only: it gets the logos of the add-on cars sold there, not every one's. */
std::vector<std::string> g_dealerCarPages;
/* PC (2026-12-08, ROADMAP 131): the dealers' own buttons, from the link file
 * - the car, the layer of its logo and price (help), the layer of its
 * picture (help2) - by their dealer's page; the dealers' pictures of
 * car_dealerbg\ go there (dealer_pictures). */
struct StockButton {
    std::string label, help, help2;
};
std::map<std::string, std::vector<StockButton>> g_stockButtons;

/* The add-on cars of the folders switched on that the car database has
 * (their modscripts' rows are in it by now: the menus load after it). */
std::vector<AddonCar> &addon_cars()
{
    if (g_carsRead)
        return g_cars;
    g_carsRead = true;
    for (const car_addons::Addon &a : car_addons::list()) {
        if (a.car.empty())
            continue;
        const CarRecord *rec = (const CarRecord *)g_002EBD88.getRecord(CARDB_CAR, nameToCode(a.car.c_str()));
        if (rec == NULL) {
            printf("PC: car add-on %s: the car database has no CAR %s (no modscript added it): no menu entries\n",
                   a.name.c_str(), a.car.c_str());
            continue;
        }
        AddonCar c;
        c.addon = &a;
        c.label = a.car;
        c.name = a.shortName.empty() ? a.car : a.shortName;
        if (c.label.size() > NAME_MAX || c.name.size() > NAME_MAX) {
            printf("PC: car add-on %s: the car's label is longer than %d characters: no menu entries\n", a.name.c_str(),
                   (int)NAME_MAX);
            continue;
        }
        c.brand = rec->brand;
        c.maker = rec->maker;
        c.shopFlags = rec->flags;
        c.price = rec->price;
        c.said = false;
        /* PC (2026-12-06): a model with no model files (RACINGMODIFY's Model
         * not the name of the add-on's day\ / menu\ files, nor of the
         * game's) - the game finds a model by its day file's name and,
         * finding none, shows the first model of its list (T446
         * car_list_find gives 0): said, the car kept (as the game would) */
        const RacingModifyRecord *rm =
            (const RacingModifyRecord *)g_002EBD88.getRecord(CARDB_RACING_MODIFY, rec->parts.racingModify);
        if (rm == NULL)
            printf("PC: car add-on %s: CAR %s names no RACINGMODIFY row there is: the game would stop at its "
                   "model\n", a.name.c_str(), a.car.c_str());
        else if (!car_list_has(rm->model))
            printf("PC: car add-on %s: CAR %s's model (its RACINGMODIFY row's Model) has no model files - the "
                   "add-on's day\\ and menu\\ files are named by it: the game shows its first model, %s, in its "
                   "place\n", a.name.c_str(), a.car.c_str(), car_list_name(rm->model));
        g_cars.push_back(c);
    }
    return g_cars;
}

/* ---- the records made for a loaded file ----------------------------------------- */

/* (PC 2026-12-07, ROADMAP 128: Blocks, take, name_cmp, set_name, add_sorted
 * - and Merge, texture_index, clone, hook_of below - are pc_addon_menus.h's,
 * the dealer add-ons' too) */
std::map<const void *, Blocks> g_owned;     /* by the loaded file's block */

void release(const void *file)
{
    const auto it = g_owned.find(file);
    if (it == g_owned.end())
        return;
    for (void *p : it->second.list)
        free(p);
    g_owned.erase(it);
}

} // namespace

namespace pc_addon_menus {

void *take(Blocks &own, size_t bytes)
{
    void *p = malloc(bytes);
    if (p == NULL) {
        printf("PC: car add-ons: no memory for %u bytes of menu records\n", (unsigned)bytes);
        return NULL;
    }
    memset(p, 0, bytes);
    own.list.push_back(p);
    return p;
}

int name_cmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        if ((s8)*a != (s8)*b)
            return (s8)*a < (s8)*b ? -1 : 1;
        if (*a == '\0')
            return 0;
    }
}

void set_name(char *dst, const std::string &name)
{
    memset(dst, 0, 0x40);
    strncpy(dst, name.c_str(), 0x3F);
}

} // namespace pc_addon_menus

namespace {

bool is_car(const char *name)
{
    return g_002EBD88.getRecord(CARDB_CAR, nameToCode(name)) != NULL;
}

std::string shown(const car_addons::Addon &a, const char *file)
{
    return a.name + "\\" + file;
}

/* PC (2026-12-06, ROADMAP 126): the small picture of the car `code' from the
 * folder car_mini\ - <model>.png, its model (its RACINGMODIFY row's Model:
 * the name of its model files) in its first colour - NULL when the engine
 * has no such folder or it no such picture. */
/* PC (2026-12-08, ROADMAP 131): the name of the model files of the car
 * `code' - its RACINGMODIFY row's Model - "" when the database or the game
 * has none (library_mini's, the dealers' pictures' too). */
std::string model_file_name(u64 code)
{
    const CarRecord *rec = (const CarRecord *)g_002EBD88.getRecord(CARDB_CAR, code);
    if (rec == NULL)
        return std::string();
    const RacingModifyRecord *rm =
        (const RacingModifyRecord *)g_002EBD88.getRecord(CARDB_RACING_MODIFY, rec->parts.racingModify);
    if (rm == NULL || !car_list_has(rm->model))
        return std::string();
    return car_list_name(rm->model);
}

const PcAddonTexture *library_mini(u64 code)
{
    const std::wstring &dir = car_addons::mini_folder();
    if (dir.empty())
        return NULL;
    const std::string name = model_file_name(code);
    if (name.empty())
        return NULL;
    const std::wstring path = dir + std::wstring(name.begin(), name.end()) + L".png";  /* (a model file's name: ASCII) */
    if (!car_addons::file_there(path))
        return NULL;
    return pc_car_addon_texture(path, (std::string("car_mini\\") + name + ".png").c_str(), MINI_W, MINI_H,
                                "small car picture");
}

/* An add-on car's small picture: its mini.png, else (PC 2026-12-06, ROADMAP
 * 126) car_mini\'s picture of its model; NULL: neither. */
const PcAddonTexture *addon_mini(const car_addons::Addon &a, const std::string &label)
{
    const PcAddonTexture *t = pc_car_addon_texture(a.mini, shown(a, "mini.png").c_str(), MINI_W, MINI_H);
    return t != NULL ? t : library_mini(nameToCode(label.c_str()));
}

/* ---- a layout file ------------------------------------------------------------------- */

} // namespace

namespace pc_addon_menus {

/* (a set that is relocated already, as the file's own unpacked textures are
 * after relocate_archive) */
int texture_index(Merge &m, const PcAddonTexture *t)
{
    const auto it = m.index.find(t->set);
    if (it != m.index.end())
        return it->second;
    if (m.table == NULL || m.data->textureCount >= m.room) {
        /* (three pictures a car at the most; PC 2026-12-05: and the licence
         * tests' cars - m.expect.  PC 2026-12-06, ROADMAP 126: a table that
         * is full - the arcade's car choice gets a small picture for each of
         * its 242 cars - is made again, larger: the records name a texture
         * by its index, T229 getTexture) */
        const int room = m.table == NULL ? m.data->textureCount + m.expect : m.room + m.room / 2 + 64;
        MenuTexture *table = (MenuTexture *)take(m.own, sizeof(MenuTexture) * (size_t)room);
        if (table == NULL)
            return -1;
        memcpy(table, m.data->textures, sizeof(MenuTexture) * (size_t)m.data->textureCount);
        m.table = table;
        m.room = room;
        m.data->textures = m.table;
    }
    const int at = m.data->textureCount++;
    m.table[at].size = t->size;
    m.table[at].data = t->set;
    m.index[t->set] = at;
    return at;
}

/* (PC 2026-12-06: the licence tests' and the small pictures' own; PC
 * 2026-12-11, ROADMAP 154: here, shared - the wheels' pictures too) */
bool replace_picture(Merge &m, MenuLayoutItem *it, const PcAddonTexture *t, int *sets)
{
    const size_t before = m.index.size();
    const int at = texture_index(m, t);
    *sets += (int)(m.index.size() - before);  /* (a car of two records: one set) */
    MenuUV *uv = at >= 0 ? (MenuUV *)take(m.own, sizeof(MenuUV)) : NULL;
    if (uv == NULL)
        return false;
    *uv = *it->uv;
    uv->texture = at;
    uv->u0 = 0.0f;
    uv->v0 = 0.0f;
    uv->u1 = 1.0f;
    uv->v1 = 1.0f;
    it->uv = uv;
    it->flags &= ~(u32)ITEM_GZIPPED;
    return true;
}

/* (the button's "active" record is added by its caller) */
MenuLayoutItem *clone(Merge &m, const MenuLayoutItem *from, const std::string &name, const PcAddonTexture *t,
                      bool keep)
{
    MenuLayoutItem *n = (MenuLayoutItem *)take(m.own, sizeof(MenuLayoutItem));
    if (n == NULL)
        return NULL;
    *n = *from;
    set_name(n->name, name);
    n->flags &= ~(u32)ITEM_HAS_ACTIVE;
    n->active = NULL;
    if ((from->flags & ITEM_HAS_TEXTURE) && !keep) {
        MenuUV *uv = NULL;
        const int at = t != NULL ? texture_index(m, t) : -1;
        if (at >= 0)
            uv = (MenuUV *)take(m.own, sizeof(MenuUV));
        if (uv != NULL) {
            *uv = *from->uv;
            uv->texture = at;
            uv->u0 = 0.0f;                  /* (the whole picture: Item::setUVExtents) */
            uv->v0 = 0.0f;
            uv->u1 = 1.0f;
            uv->v1 = 1.0f;
            n->uv = uv;
            n->flags &= ~(u32)ITEM_GZIPPED;
        } else {
            n->uv = NULL;
            n->flags &= ~(u32)(ITEM_HAS_TEXTURE | ITEM_GZIPPED);
        }
    }
    m.items++;
    return n;
}

MenuLayoutItem *clone_text(Merge &m, const MenuLayoutItem *from, const std::string &name, const std::string &bytes)
{
    char *b = (char *)take(m.own, bytes.size() + 1);
    MenuText *t = (MenuText *)take(m.own, sizeof(MenuText));
    MenuLayoutItem *n = b != NULL && t != NULL ? clone(m, from, name, NULL, true) : NULL;
    if (n == NULL)
        return NULL;
    memcpy(b, bytes.c_str(), bytes.size() + 1);
    if (from->text != NULL)
        *t = *from->text;
    t->text = b;
    n->text = t;
    n->flags |= ITEM_HAS_TEXT;
    return n;
}

bool menus_japanese()
{
    const char *code = g_00352FD8.code();
    return code != NULL && strcmp(code, "JP") == 0;
}

/* (PC 2026-12-07, ROADMAP 128: the add-on car's dealer text, dealer_text,
 * made the dealer add-ons' too) */
std::string menu_text(const std::vector<car_addons::Text> &texts)
{
    const char *code = g_00352FD8.code();
    const std::string lang = code != NULL ? code : "";
    const car_addons::Text *text = NULL;
    for (const car_addons::Text &t : texts)
        if (!t.lang.empty() && _stricmp(t.lang.c_str(), lang.c_str()) == 0)
            text = &t;
    if (text == NULL)
        for (const car_addons::Text &t : texts)
            if (t.lang.empty())
                text = &t;
    if (text == NULL)
        return std::string();
    std::string s = car_addons::game_text(text->utf8, lang == "JP");
    while (!s.empty() && s.back() == ' ')
        s.pop_back();
    return s.empty() ? s : s + "  ";        /* (the originals' end: the gap before the text comes round again) */
}

const char *hook_of(const MenuLayoutItem *it)
{
    return (it->flags & ITEM_HAS_TYPE) && it->type != NULL && it->type->name != NULL ? it->type->name : "";
}

MenuPage *page_of(MenuLayoutData *data, const char *name)
{
    MenuPage **p = find_page(data->pages, data->pageCount, name);
    return p != NULL ? *p : NULL;
}

} // namespace pc_addon_menus

namespace {

/* The dealer's text of an add-on in the menus' language, as a layout holds
 * a text ("": none). */
std::string dealer_text(const car_addons::Addon &a)
{
    return menu_text(a.texts);
}

/* What a dealer's page shows of one car while its button is focused, as the
 * page's own records have it: the models of an add-on car's records. */
struct CarRecords {
    const MenuLayoutItem *text;             /* the text under the buttons (NULL: none found) */
    const MenuLayoutItem *logo;             /* the name logo */
    const MenuLayoutItem *price;            /* the price: an object of the hook "goods_car_price" */
    const MenuLayoutItem *image;            /* the dealer's picture of the car */
};

const MenuLayoutItem *price_object(const MenuLayer *l)
{
    for (int i = 0; i < l->objectCount; i++)
        if (strcmp(hook_of(l->objects[i]), "goods_car_price") == 0)
            return l->objects[i];
    return NULL;
}

/* A car's text, logo and price of layer `l' into *r, where it has none yet. */
void car_records(const MenuLayer *l, CarRecords *r)
{
    for (int i = 0; i < l->itemCount; i++) {
        const MenuLayoutItem *it = l->items[i];
        if (it->flags & ITEM_HAS_TEXTURE) {
            if (r->logo == NULL)
                r->logo = it;
        } else if ((it->flags & ITEM_HAS_TEXT) && it->text != NULL) {
            if (r->text == NULL)
                r->text = it;
        }
    }
    if (r->price == NULL)
        r->price = price_object(l);
}

/* The one picture of a layer that holds nothing but a picture: the dealer's
 * picture of a car (NULL: no such layer). */
const MenuLayoutItem *lone_picture(const MenuLayer *l)
{
    if (l->itemCount != 1 || l->objectCount != 0 || !(l->items[0]->flags & ITEM_HAS_TEXTURE))
        return NULL;
    return l->items[0];
}

bool is_text(const MenuLayoutItem *it)
{
    return !(it->flags & ITEM_HAS_TEXTURE) && (it->flags & ITEM_HAS_TEXT) && it->text != NULL;
}

/* A dealer with one car may have that car's text in the page's
 * "defaultLayer" - shown whatever is focused - and not in the car's own
 * layer `carLayer', where its logo and price are (the US and JP discs' Fiat
 * and Lister; the GT3 Concept data's Dome, Isuzu, Lamborghini and Lister).
 * With an add-on car on the page it would stay on the screen under that
 * car's text: so the text record moves to its car's layer, shown as before
 * while that car is focused.  New lists for the two layers; the records are
 * the file's.  Only the plain case: one car on the page, one text in the
 * default layer, none in the car's. */
void text_to_car_layer(Merge &m, MenuPage *p, const std::string &carLayer)
{
    MenuLayer **o = find_layer(p->layers, p->layerCount, carLayer.c_str());
    MenuLayer **d = find_layer(p->layers, p->layerCount, "defaultLayer");
    if (o == NULL || d == NULL || *o == *d || price_object(*o) == NULL)
        return;
    MenuLayer *own = *o, *def = *d;
    for (int i = 0; i < own->itemCount; i++)
        if (is_text(own->items[i]))
            return;                         /* (the car has its text) */
    for (int i = 0; i < p->layerCount; i++)
        if (p->layers[i] != own && price_object(p->layers[i]) != NULL)
            return;                         /* (another car: the text is not this one's alone) */
    int at = -1;
    for (int i = 0; i < def->itemCount; i++)
        if (is_text(def->items[i])) {
            if (at >= 0)
                return;                     /* (two texts: which is the car's is not known) */
            at = i;
        }
    if (at < 0)
        return;
    MenuLayoutItem *text = def->items[at];
    for (int i = 0; i < own->itemCount; i++)
        if (name_cmp(own->items[i]->name, text->name) == 0)
            return;                         /* (a record of its name there already) */
    MenuLayoutItem **rest = (MenuLayoutItem **)take(m.own, sizeof(MenuLayoutItem *) * (size_t)def->itemCount);
    std::vector<MenuLayoutItem *> adds(1, text);
    if (rest == NULL || !add_sorted(m.own, &own->items, &own->itemCount, adds))
        return;
    int n = 0;
    for (int i = 0; i < def->itemCount; i++)
        if (i != at)
            rest[n++] = def->items[i];
    def->items = rest;
    def->itemCount = n;
    printf("PC: car add-ons: %s: the text \"%s\" of the page's one car from the default layer to the car's layer %s "
           "(another car comes beside it)\n",
           p->name, text->name, own->name);
}

/* An add-on car into its dealer's page `p': the button's picture among the
 * page's items, and its two layers - the text, the name logo and the price;
 * the dealer's picture - each record a copy of one of a car of the page.
 * The page's first car is the model (c.template*); what its layers lack
 * (several of the game's cars have no text) comes from another car's.  A
 * one-car dealer's text is in its car's layer by now (text_to_car_layer,
 * run before this).  A page without any car text gets the text as the
 * dealers' pages have it (the record made below: no page of the three
 * layouts looked at needs it).  PC (2026-12-07, ROADMAP 128): the records
 * copied are those of the page `model' - `p' itself, or a dealer add-on's
 * template page (its own page is new, no car of its own). */
void add_dealer_car(Merge &m, MenuPage *p, const MenuPage *model, const AddonCar &c,
                    std::vector<MenuLayoutItem *> *pageItems, std::vector<MenuLayer *> *pageLayers)
{
    const car_addons::Addon &a = *c.addon;
    if (find_item(p->items, p->itemCount, c.label.c_str()) != NULL)
        return;
    /* the button's model: the first car's page item, else any car's */
    const MenuLayoutItem *first = NULL;
    if (MenuLayoutItem **found = find_item(model->items, model->itemCount, c.templateCar.c_str()))
        first = *found;
    for (int i = 0; i < model->itemCount && first == NULL; i++)
        if (is_car(model->items[i]->name))
            first = model->items[i];
    if (first == NULL)
        return;

    CarRecords r = {NULL, NULL, NULL, NULL};
    if (MenuLayer **own = find_layer(model->layers, model->layerCount, c.templateHelp.c_str()))
        car_records(*own, &r);
    for (int i = 0; i < model->layerCount && (r.text == NULL || r.logo == NULL || r.price == NULL); i++)
        if (price_object(model->layers[i]) != NULL)
            car_records(model->layers[i], &r);
    if (MenuLayer **own = find_layer(model->layers, model->layerCount, c.templateHelp2.c_str()))
        r.image = lone_picture(*own);
    for (int i = 0; i < model->layerCount && r.image == NULL; i++)
        if (strcmp(model->layers[i]->name, "hidden") != 0)
            r.image = lone_picture(model->layers[i]);

    const PcAddonTexture *mini = addon_mini(a, c.label);  /* (PC 2026-12-06, ROADMAP 126: else car_mini\'s) */
    const PcAddonTexture *logo = pc_car_addon_texture(a.logo, shown(a, "logo.png").c_str(), LOGO_W, LOGO_H);
    const PcAddonTexture *picture =
        pc_car_addon_texture(a.dealerPicture, shown(a, "dealer.png").c_str(), DEALER_W, DEALER_H);

    /* the button: the car's small picture, and its highlighted copy */
    MenuLayoutItem *button = clone(m, first, c.label, mini);
    if (button == NULL)
        return;
    if ((first->flags & ITEM_HAS_ACTIVE) && first->active != NULL) {
        MenuLayoutItem *active = clone(m, first->active, c.label + "_a", mini);
        if (active != NULL) {
            button->active = active;
            button->flags |= ITEM_HAS_ACTIVE;
        }
    }
    pageItems->push_back(button);

    /* the layer of its text, logo and price */
    MenuLayer *l = (MenuLayer *)take(m.own, sizeof(MenuLayer));
    if (l != NULL) {
        set_name(l->name, "sx_" + c.label);
        std::vector<MenuLayoutItem *> items, objects;
        const std::string s = dealer_text(a);
        if (!s.empty()) {
            char *bytes = (char *)take(m.own, s.size() + 1);
            MenuText *t = (MenuText *)take(m.own, sizeof(MenuText));
            MenuLayoutItem *n = NULL;
            if (bytes != NULL && t != NULL) {
                memcpy(bytes, s.c_str(), s.size() + 1);
                if (r.text != NULL) {
                    if ((n = clone(m, r.text, "descript", NULL)) != NULL)
                        *t = *r.text->text;
                } else if ((n = (MenuLayoutItem *)take(m.own, sizeof(MenuLayoutItem))) != NULL) {
                    /* the text of the game's own dealers' pages: its place
                     * (20, 56 from the bottom, 600 x 32), its flags
                     * (menulayout's "gzip linear fade_in 1 fade_out 1"),
                     * its font and colour, scrolling from the left */
                    set_name(n->name, "descript");
                    n->flags = ITEM_HAS_TEXT | ITEM_GZIPPED | ITEM_LINEAR_FILTER | (1u << 20) | (1u << 24);
                    n->x = 20.0f;
                    n->y = 56.0f;
                    n->z = 32.0f;
                    n->w = 600.0f;
                    n->h = 32.0f;
                    t->unk0 = 0;
                    t->flags = 3 | (1 << 4);    /* (anchor left, mode scroll) */
                    t->color = 0x7FCCCCCCu;
                    t->font = "sw_16#1";
                    m.items++;
                }
            }
            if (n != NULL) {
                t->text = bytes;
                n->text = t;
                items.push_back(n);
            }
        }
        if (logo != NULL && r.logo != NULL) {
            MenuLayoutItem *n = clone(m, r.logo, "logo", logo);
            if (n != NULL) {
                n->w = (f32)DEALER_LOGO_W;
                n->h = (f32)DEALER_LOGO_H;
                n->x = (f32)(a.logoX >= 0 ? a.logoX : DEALER_LOGO_X);
                n->y = (f32)(SCREEN_H - (a.logoY >= 0 ? a.logoY : DEALER_LOGO_TOP) - DEALER_LOGO_H);
                items.push_back(n);
            }
        }
        if (r.price != NULL) {
            /* "<car>_price": the price object reads its car from its name */
            MenuLayoutItem *n = clone(m, r.price, c.label + "_price", NULL, true);
            if (n != NULL)
                objects.push_back(n);
        }
        add_sorted(m.own, &l->items, &l->itemCount, items);
        add_sorted(m.own, &l->objects, &l->objectCount, objects);
        pageLayers->push_back(l);
        m.layers++;
    }

    /* the layer of the dealer's picture of it */
    l = picture != NULL && r.image != NULL ? (MenuLayer *)take(m.own, sizeof(MenuLayer)) : NULL;
    if (l != NULL) {
        set_name(l->name, "mx_" + c.label);
        std::vector<MenuLayoutItem *> items;
        MenuLayoutItem *n = clone(m, r.image, "image", picture);
        if (n != NULL)
            items.push_back(n);
        add_sorted(m.own, &l->items, &l->itemCount, items);
        pageLayers->push_back(l);
        m.layers++;
    }
}

/* The add-on cars' name logos and small pictures into a page's "hidden"
 * layer, where the page has those of the game's cars: a logo an item named
 * by its car (the car pages' "car_logo", the arcade's car choice), a small
 * picture "<car>_mini" (the arcade's).  PC (2026-12-07, ROADMAP 128): the
 * records copied are those of `model''s "hidden" - `p''s own, or a dealer
 * add-on's template car page's (its own "hidden" new, empty). */
void add_hidden_pictures(Merge &m, MenuPage *p, const std::vector<AddonCar> &cars, const MenuPage *model)
{
    MenuLayer **found = find_layer(p->layers, p->layerCount, "hidden");
    MenuLayer **modelFound = find_layer(model->layers, model->layerCount, "hidden");
    if (found == NULL || modelFound == NULL)
        return;
    MenuLayer *hidden = *found;
    const MenuLayer *modelHidden = *modelFound;
    const MenuLayoutItem *logoOf = NULL, *miniOf = NULL;
    for (int i = 0; i < modelHidden->itemCount && (logoOf == NULL || miniOf == NULL); i++) {
        const MenuLayoutItem *it = modelHidden->items[i];
        if (!(it->flags & ITEM_HAS_TEXTURE))
            continue;
        const size_t len = strlen(it->name);
        if (len > 5 && strcmp(it->name + len - 5, "_mini") == 0) {
            if (miniOf == NULL && is_car(std::string(it->name, len - 5).c_str()))
                miniOf = it;
        } else if (logoOf == NULL && is_car(it->name)) {
            logoOf = it;
        }
    }
    if (logoOf == NULL && miniOf == NULL)
        return;
    const bool dealerCarPage =
        std::find(g_dealerCarPages.begin(), g_dealerCarPages.end(), std::string(p->name)) != g_dealerCarPages.end();
    std::vector<MenuLayoutItem *> adds;
    for (const AddonCar &c : cars) {
        const car_addons::Addon &a = *c.addon;
        if (dealerCarPage && strcmp(c.dealerCarPage.c_str(), p->name) != 0)
            continue;                       /* (another dealer's page) */
        if (logoOf != NULL && find_item(hidden->items, hidden->itemCount, c.name.c_str()) == NULL) {
            const PcAddonTexture *t = pc_car_addon_texture(a.logo, shown(a, "logo.png").c_str(), LOGO_W, LOGO_H);
            MenuLayoutItem *n = t != NULL ? clone(m, logoOf, c.name, t) : NULL;
            if (n != NULL)
                adds.push_back(n);
        }
        const std::string miniName = c.name + "_mini";
        if (miniOf != NULL && find_item(hidden->items, hidden->itemCount, miniName.c_str()) == NULL) {
            const PcAddonTexture *t = addon_mini(a, c.label);  /* (PC 2026-12-06, ROADMAP 126: else car_mini\'s) */
            MenuLayoutItem *n = t != NULL ? clone(m, miniOf, miniName, t) : NULL;
            if (n != NULL)
                adds.push_back(n);
        }
    }
    add_sorted(m.own, &hidden->items, &hidden->itemCount, adds);
}

/* (replace_picture: pc_addon_menus', PC 2026-12-11 - the wheels' pictures
 * use it too, pc_wheel_addons.cpp) */

/* ---- the cars' small pictures (PC 2026-12-06, ROADMAP 126) ----------------------- */

/* The rectangle of a small picture: the discs' 51 x 27. */
bool mini_rect(const MenuLayoutItem *it)
{
    return it->w > MINI_W - 0.5f && it->w < MINI_W + 0.5f && it->h > MINI_H - 0.5f && it->h < MINI_H + 0.5f;
}

/* The small pictures of the game's cars on page `p' - the dealer's buttons
 * (a page item named by its car's label, 51 x 27, and its highlight, the
 * button's "active" record) and the arcade's car choice ("<car>_mini" in the
 * layer "hidden", the car by its ShortName: every car's is its label) - from
 * the folder car_mini\ where it has the car's model (library_mini); a car it
 * has not keeps the disc's.  Run before the add-on cars' records are put in
 * (theirs: addon_mini). */
void mini_pictures(Merge &m, MenuPage *p)
{
    for (int i = 0; i < p->itemCount; i++) {
        MenuLayoutItem *it = p->items[i];
        if (!(it->flags & ITEM_HAS_TEXTURE) || it->uv == NULL || !mini_rect(it) || !is_car(it->name))
            continue;
        const PcAddonTexture *t = library_mini(nameToCode(it->name));
        if (t == NULL || !replace_picture(m, it, t, &m.miniSets))
            continue;
        m.minis++;
        MenuLayoutItem *a = (it->flags & ITEM_HAS_ACTIVE) ? it->active : NULL;
        if (a != NULL && (a->flags & ITEM_HAS_TEXTURE) && a->uv != NULL)
            replace_picture(m, a, t, &m.miniSets);
    }
    MenuLayer **found = find_layer(p->layers, p->layerCount, "hidden");
    if (found == NULL)
        return;
    MenuLayer *hidden = *found;
    for (int i = 0; i < hidden->itemCount; i++) {
        MenuLayoutItem *it = hidden->items[i];
        const size_t len = strlen(it->name);
        if (!(it->flags & ITEM_HAS_TEXTURE) || it->uv == NULL || len <= 5 || strcmp(it->name + len - 5, "_mini") != 0 ||
            !mini_rect(it))
            continue;
        const std::string car(it->name, len - 5);
        if (!is_car(car.c_str()))
            continue;
        const PcAddonTexture *t = library_mini(nameToCode(car.c_str()));
        if (t != NULL && replace_picture(m, it, t, &m.miniSets))
            m.minis++;
    }
}

/* ---- the dealers' pictures (PC 2026-12-08, ROADMAP 131) -------------------------- */

/* The place of a car's logo beside its picture: car_dealerbg\<model>.txt's
 * line "LogoPlace: x y" or "LogoPlace: x y w h" - the logo's left and top
 * on the 640 x 448 screen (addon.txt's LogoPlace) and the size it is drawn
 * at.  false: no such file, or no such line (said: one that cannot be
 * read); *w / *h 0 when the line gives no size. */
bool dealer_logo_place(const std::wstring &path, const std::string &shown, int *x, int *y, int *w, int *h)
{
    if (!car_addons::file_there(path))
        return false;
    std::string text;
    if (!modscript::read_text(path, &text)) {
        printf("PC: dealer picture %s: could not be read: the logo stays where the disc has it\n", shown.c_str());
        return false;
    }
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t colon = line.find_first_of(":=");
        if (colon == std::string::npos)
            continue;
        std::string key = line.substr(0, colon);
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t'))
            key.pop_back();
        while (!key.empty() && (key[0] == ' ' || key[0] == '\t' || (u8)key[0] == 0xEF || (u8)key[0] == 0xBB ||
                                (u8)key[0] == 0xBF))
            key.erase(0, 1);                /* (and a UTF-8 file's mark) */
        if (_stricmp(key.c_str(), "LogoPlace") != 0)
            continue;
        int v[4] = {0, 0, 0, 0};
        const int n = sscanf(line.c_str() + colon + 1, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3]);
        const bool sized = n == 4 && v[2] > 0 && v[3] > 0 && v[2] <= 2 * DEALER_W && v[3] <= 2 * DEALER_H;
        if ((n != 2 && !sized) || v[0] < -DEALER_W || v[0] > DEALER_W || v[1] < -DEALER_H || v[1] > DEALER_H) {
            printf("PC: dealer picture %s: LogoPlace is two numbers, the logo's left and top on the 640 x 448 "
                   "screen, or four with its width and height (\"LogoPlace: 197 28 256 80\"): the logo stays where "
                   "the disc has it\n",
                   shown.c_str());
            return false;
        }
        *x = v[0];
        *y = v[1];
        *w = sized ? v[2] : 0;
        *h = sized ? v[3] : 0;
        return true;
    }
    return false;
}

/* PC (2026-12-08, ROADMAP 131; user: "another texture replacment to go with
 * the car_mini and car_thumbs: car_dealerbg"): the dealer's page `p''s
 * pictures of its own cars - each button's picture layer (help2: a layer of
 * one picture, 640 x 448) - from the folder car_dealerbg\ where it has the
 * car's model (<model>.png), read side by side first (a page has up to 45
 * cars); the car's logo (the first picture of its help layer, beside its
 * price) moved where its <model>.txt says (dealer_logo_place: the place the
 * picture was made for), else left where the disc has it.  A car the folder
 * does not have keeps the disc's picture.  Run before the add-on cars'
 * records are put in (theirs: their dealer.png). */
void dealer_pictures(Merge &m, MenuPage *p)
{
    const auto found = g_stockButtons.find(p->name);
    if (found == g_stockButtons.end())
        return;
    const std::wstring &dir = car_addons::dealerbg_folder();
    struct One {
        MenuLayer *layer;                   /* the picture's */
        std::string help;                   /* the logo's layer */
        std::string model;
        std::wstring path;
        std::string shown;
    };
    std::vector<One> list;
    std::vector<PcAddonTextureWant> wants;
    for (const StockButton &b : found->second) {
        MenuLayer **l = find_layer(p->layers, p->layerCount, b.help2.c_str());
        const MenuLayoutItem *pict = l != NULL ? lone_picture(*l) : NULL;
        if (pict == NULL || pict->uv == NULL)
            continue;
        const std::string model = model_file_name(nameToCode(b.label.c_str()));
        if (model.empty())
            continue;
        const std::wstring path = dir + std::wstring(model.begin(), model.end()) + L".png";  /* (ASCII) */
        if (!car_addons::file_there(path))
            continue;
        One o = {*l, b.help, model, path, "car_dealerbg\\" + model + ".png"};
        list.push_back(o);
        wants.push_back({path, o.shown});
    }
    if (list.empty())
        return;
    pc_car_addon_textures_ahead(wants, DEALER_W, DEALER_H, "dealer picture");
    std::vector<const MenuLayoutItem *> done;
    for (const One &o : list) {
        const PcAddonTexture *t = pc_car_addon_texture(o.path, o.shown.c_str(), DEALER_W, DEALER_H, "dealer picture");
        if (t == NULL)
            continue;
        MenuLayoutItem *pict = o.layer->items[0];
        if (std::find(done.begin(), done.end(), pict) != done.end()) {
            /* (a record two cars' layers share: this one's a copy of its own) */
            MenuLayoutItem *own = (MenuLayoutItem *)take(m.own, sizeof(MenuLayoutItem));
            MenuLayoutItem **items = (MenuLayoutItem **)take(m.own, sizeof(MenuLayoutItem *));
            if (own == NULL || items == NULL)
                continue;
            *own = *pict;
            items[0] = own;
            o.layer->items = items;
            pict = own;
        }
        if (!replace_picture(m, pict, t, &m.dealerSets))
            continue;
        done.push_back(pict);
        m.dealers++;
        int x = 0, y = 0, w = 0, h = 0;
        const std::wstring txt = dir + std::wstring(o.model.begin(), o.model.end()) + L".txt";
        MenuLayer **l = find_layer(p->layers, p->layerCount, o.help.c_str());
        if (l == NULL || !dealer_logo_place(txt, "car_dealerbg\\" + o.model + ".txt", &x, &y, &w, &h))
            continue;
        for (int i = 0; i < (*l)->itemCount; i++) {
            MenuLayoutItem *it = (*l)->items[i];
            if (!(it->flags & ITEM_HAS_TEXTURE))
                continue;
            if (w > 0) {
                it->w = (f32)w;
                it->h = (f32)h;
            }
            it->x = (f32)x;
            it->y = (f32)SCREEN_H - (f32)y - it->h;   /* (the layouts count from the bottom) */
            m.dealerLogos++;
            break;
        }
    }
}

/* ---- the licence tests' cars (PC 2026-12-05, ROADMAP 121) ------------------------ */

/* An object's name begins with a licence test's ("L0B0001_bronze",
 * "LIA0008_gold": the races' names of T053 race_name_split): the test's
 * name into `test' (8 bytes). */
bool license_test_name(const char *name, char *test)
{
    if (name[0] != 'L' || (name[1] != '0' && name[1] != 'I') || name[2] < 'A' || name[2] > 'Z')
        return false;
    for (int i = 3; i < 7; i++)
        if (name[i] < '0' || name[i] > '9')
            return false;
    if (name[7] != '_')
        return false;
    memcpy(test, name, 7);
    test[7] = '\0';
    return true;
}

/* The picture of the car of licence test `test' from the pictures' folder:
 * <model>.<n>.png - the car's model (the name of its model files) in its
 * colour number n, from 1 - else <model>.png (the model in its first
 * colour); NULL when the folder has neither.  The car is the one
 * run_license_test (T053) sets up: entry car 0 of the test's race record -
 * entry car 1 in the UK when car 0 is not sold there - in the record's
 * colour for it. */
const PcAddonTexture *license_picture(const char *test)
{
    CarEquipments car;
    if (!pc_license_test_car(test, &car))
        return NULL;
    const u64 model = car.getModelCode();
    if (!car_list_has(model))
        return NULL;
    const std::string name = car_list_name(model);
    const std::wstring wide(name.begin(), name.end());      /* (a model file's name: ASCII) */
    const std::wstring &dir = car_addons::thumbs_folder();
    const int number = car.getColorIndex() + 1;
    std::wstring path;
    std::string shown = std::string("car_thumbs\\") + name;
    if (number > 1) {
        path = dir + wide + L"." + std::to_wstring(number) + L".png";
        if (car_addons::file_there(path))
            shown += "." + std::to_string(number);
        else
            path.clear();
    }
    if (path.empty()) {
        path = dir + wide + L".png";
        if (!car_addons::file_there(path))
            return NULL;
    }
    shown += ".png (" + std::string(test) + ")";
    return pc_car_addon_texture(path, shown.c_str(), LICENSE_W, LICENSE_H, "licence test picture");
}

/* The licence centre's pages (menu/<country>/gt_mode401.pmb: lc/lc_b, lc_a,
 * lc_ib, lc_ia, lc_s, lc_d) show a test's car as a picture of 72 x 32 -
 * "license_car_pict<n>" in the test's layer "s_<n>", beside the objects
 * named by the test.  Where the pictures' folder has the car
 * (license_picture), the item's own record gets that picture in place of
 * the file's: the PNG as a set of the disc's size, and its own pixels on the
 * screen (pc_car_addon_image.h, pc_hires_picture.h).  Whatever the
 * databases and the modscripts make the test's car, it is that car's
 * picture; a car the folder does not have keeps the file's. */
void license_pictures(Merge &m, MenuPage *p)
{
    for (int l = 0; l < p->layerCount; l++) {
        MenuLayer *layer = p->layers[l];
        MenuLayoutItem *pict = NULL;
        for (int i = 0; i < layer->itemCount && pict == NULL; i++)
            if (strncmp(layer->items[i]->name, "license_car_pict", 16) == 0 &&
                (layer->items[i]->flags & ITEM_HAS_TEXTURE) && layer->items[i]->uv != NULL)
                pict = layer->items[i];
        if (pict == NULL)
            continue;
        char test[8] = "";
        for (int i = 0; i < layer->objectCount && test[0] == '\0'; i++)
            license_test_name(layer->objects[i]->name, test);
        if (test[0] == '\0')
            continue;
        const PcAddonTexture *t = license_picture(test);
        /* (PC 2026-12-06: replace_picture, shared with the small pictures) */
        if (t != NULL && replace_picture(m, pict, t, &m.licenceSets))
            m.licence++;
    }
}

/* ---- an add-on's place at its dealer (PC 2026-12-06, ROADMAP 124) ---------------- */

/* PC (2026-12-06, ROADMAP 124; user: "For the dealerships, addon cars should
 * be ordered by its price: Placed next to the car with the closest price
 * value. For example, the celica addon here should sit between the Celica
 * SS-II and MR2 G-Limited"): where a car costing `price' (CAR.Price) goes
 * among the dealer's page `p''s own buttons - beside the page's car whose
 * price is nearest: after it when the add-on costs as much or more (the last
 * of several as near that cost no more: three S2000s of one price stay
 * together), else before it (the first of them).  The game's own dealers
 * list their road cars by price, cheapest first, and their race cars after
 * them (30 of the 37 US pages wholly in price order), so the add-on lands
 * where its price falls; on a page that is not in order it is still beside
 * the car nearest in price.  The result: how many of the page's buttons come
 * before it (all of them when no button is a car the database has);
 * *nearest the button beside it (-1: none). */
/* The nearest in price of a list's cars, seen in the list's order (k): the
 * last of the nearest that cost no more than `price', else the first of
 * those that cost more. */
struct Nearest {
    int price;                              /* the add-on's */
    long long best = -1;
    int after = -1, before = -1;
    explicit Nearest(int p) : price(p) {}
    void see(int k, int p)
    {
        const long long d = p >= price ? (long long)p - price : (long long)price - p;
        if (best >= 0 && d > best)
            return;
        if (best < 0 || d < best) {
            best = d;
            after = before = -1;
        }
        if (p <= price)
            after = k;                      /* (the last as near that costs no more) */
        else if (before < 0)
            before = k;                     /* (the first as near that costs more) */
    }
    /* the car beside it (-1: none seen) and its place: after it, else before */
    int car() const { return after >= 0 ? after : before; }
    int slot() const { return after >= 0 ? after + 1 : before; }
};

int price_slot(const LinkPage *p, int price, int *nearest)
{
    Nearest n(price);
    for (int k = 0; k < p->count; k++) {
        const ButtonData *b = p->items[k];
        if (strcmp(b->exec, "set_car_code") != 0)
            continue;
        const CarRecord *rec = (const CarRecord *)g_002EBD88.getRecord(CARDB_CAR, nameToCode(b->name));
        if (rec != NULL)
            n.see(k, rec->price);
    }
    *nearest = n.car();
    return n.car() >= 0 ? n.slot() : p->count;
}

/* ---- an add-on's place in the arcade mode (PC 2026-12-06, ROADMAP 124) ------------ */

/* The price of an arcade list's car (CAR.Price): a car's, or an arcade car's
 * (ARCADE_CAR, table 0x23: a preset of a car - that car's); false when the
 * car database has neither. */
bool arcade_price(const std::string &label, int *price)
{
    const u64 code = nameToCode(label.c_str());
    const CarRecord *rec = (const CarRecord *)g_002EBD88.getRecord(CARDB_CAR, code);
    if (rec == NULL) {
        const PresetCarRecord *p = (const PresetCarRecord *)g_002EBD88.getRecord(CARDB_PRESET_CAR, code);
        if (p != NULL)
            rec = (const CarRecord *)g_002EBD88.getRecord(CARDB_CAR, p->car);
    }
    if (rec == NULL)
        return false;
    *price = rec->price;
    return true;
}

/* Does "+ cars <cls>/<car>" place its row in its class itself?  Its After
 * (the last one given) naming a row of its own class - "After = <car>" or
 * "<cls>/<car>" - or nothing ("After =": the list's first place).  An After
 * naming another class's row says nothing of the row's place in its class:
 * the templates' "After = CLASS_S/arm__787b_91" (the list's last row) only
 * put a car at its class's end. */
bool arcade_pinned(const modscript::Statement &s, const std::string &cls)
{
    int pinned = -1;
    for (const modscript::Cell &c : s.cells) {
        if (_stricmp(c.column.c_str(), "After") != 0)
            continue;
        const size_t slash = c.value.find('/');
        pinned = c.value.empty() || slash == std::string::npos ||
                 (slash == cls.size() && _strnicmp(c.value.c_str(), cls.c_str(), cls.size()) == 0);
    }
    return pinned == 1;
}

} // namespace

bool pc_license_test_car(const char *test, CarEquipments *car)
{
    RaceDataBase db;
    if (test == NULL || db.select(nameToCode(test)) == 0)
        return false;
    int entry = 0;
    if (db.setupEntryCar(0, car) == 0)
        return false;
    if (db.isUK() != 0 && car->F_00236A38() != 0) {
        entry = 1;
        if (db.setupEntryCar(1, car) == 0)
            return false;
    }
    const u64 color = (u32)db.getEntryColor(entry);
    if (color != 0xFFFFFFFF)
        car->setColorCode((int)color);
    return true;
}

void pc_car_addons_links_loaded(const char *file, LinkFile *f)
{
    if (f == NULL)
        return;
    release(f);                             /* (a file freed without unload: its block's address again) */
    /* PC (2026-12-08, ROADMAP 131): the dealers' own buttons, before the
     * add-on cars' join them - a link file with dealers (the others, the
     * arcade's, leave those known) */
    if (!car_addons::dealerbg_folder().empty()) {
        std::map<std::string, std::vector<StockButton>> stock;
        for (int i = 0; i < f->count; i++) {
            const LinkPage *p = f->pages[i];
            for (int k = 0; k < p->count; k++) {
                const ButtonData *b = p->items[k];
                if (strcmp(b->exec, "set_car_code") == 0 && is_car(b->name))
                    stock[p->name].push_back({b->name, b->help, b->help2});
            }
        }
        if (!stock.empty())
            g_stockButtons.swap(stock);
    }
    std::vector<AddonCar> &cars = addon_cars();
    /* PC (2026-12-07, ROADMAP 128): the dealer add-ons' pages-to-be (the
     * dealers' link file: its Gillet pages are their template) */
    const std::vector<PcAddonDealer> addonDealers = pc_dealer_addons_link_dealers(f);
    Blocks own;
    /* PC (2026-12-11, ROADMAP 153): the wheel add-ons' buttons and pages
     * (the wheel shop's link file: at/ws/ws) */
    pc_wheel_addons_link_pages(f, own);
    if (cars.empty()) {
        /* (no car names a dealer add-on: none is shown) */
        pc_dealer_addons_link_pages(f, own, addonDealers, std::vector<std::vector<ButtonData *>>());
        if (!own.list.empty())
            g_owned[f] = own;
        return;
    }
    /* the dealers: the pages with a "set_car_code" button, the first one
     * each page's model for a new button */
    struct Placed {
        size_t car;                         /* cars[car] */
        int slot;                           /* PC (2026-12-06, ROADMAP 124): the page's own buttons before it
                                               (price_slot) */
    };
    struct Dealer {
        LinkPage *page;                     /* PC (2026-12-07, ROADMAP 128): NULL - a dealer add-on's, to be made */
        const ButtonData *first;
        int addon;                          /* PC (2026-12-07): addonDealers' index (-1: the file's page) */
        std::vector<Placed> adds;           /* the add-on cars it gets */
    };
    std::vector<Dealer> dealers;
    for (int i = 0; i < f->count; i++) {
        LinkPage *p = f->pages[i];
        for (int k = 0; k < p->count; k++)
            if (strcmp(p->items[k]->exec, "set_car_code") == 0) {
                Dealer d;
                d.page = p;
                d.first = p->items[k];
                d.addon = -1;
                dealers.push_back(d);
                break;
            }
    }
    if (dealers.empty()) {
        if (!own.list.empty())
            g_owned[f] = own;               /* (PC 2026-12-11: the wheel add-ons' blocks) */
        return;                             /* (a link file without dealers: the arcade's, the options') */
    }
    const size_t stockDealers = dealers.size();
    for (size_t i = 0; i < addonDealers.size(); i++) {
        Dealer d;
        d.page = NULL;
        d.first = addonDealers[i].first;
        d.addon = (int)i;
        dealers.push_back(d);
    }
    g_dealerCarPages.clear();
    for (size_t i = 0; i < stockDealers; i++) {
        const Dealer &d = dealers[i];
        for (int k = 0; k < d.page->count; k++) {
            const ButtonData *b = d.page->items[k];
            if (strcmp(b->exec, "set_car_code") == 0 && b->link[0] != 0 &&
                std::find(g_dealerCarPages.begin(), g_dealerCarPages.end(), std::string(b->link)) ==
                    g_dealerCarPages.end())
                g_dealerCarPages.push_back(b->link);
        }
    }
    for (const PcAddonDealer &d : addonDealers)
        g_dealerCarPages.push_back(d.carPage);  /* (PC 2026-12-07: a dealer add-on's car page shows its cars alone) */

    for (size_t ci = 0; ci < cars.size(); ci++) {
        AddonCar &c = cars[ci];
        const car_addons::Addon &a = *c.addon;
        c.dealerPage.clear();
        c.dealerCarPage.clear();
        c.modelPage.clear();
        Dealer *dealer = NULL;
        if (!a.dealer.empty()) {
            if (_stricmp(a.dealer.c_str(), "none") == 0)
                continue;
            /* PC (2026-12-07, ROADMAP 128; user: "there should be something
             * in addon.txt that keys off a name instead, case-insensitive"):
             * a dealer add-on by its name first */
            const int named = pc_dealer_addons_named(addonDealers, a.dealer);
            if (named >= 0)
                dealer = &dealers[stockDealers + (size_t)named];
            /* a page's name, whole or its end: "cd/cd_jpn_mazda", "cd_jpn_mazda", "mazda" */
            for (size_t i = 0; i < stockDealers && dealer == NULL; i++) {
                const char *name = dealers[i].page->name;
                const size_t n = strlen(name), want = a.dealer.size();
                if (_stricmp(name, a.dealer.c_str()) == 0 ||
                    (n > want && (name[n - want - 1] == '/' || name[n - want - 1] == '_') &&
                     _stricmp(name + n - want, a.dealer.c_str()) == 0))
                    dealer = &dealers[i];
            }
            /* PC (2026-12-07, ROADMAP 128): a disc dealer by its name - its
             * page's name after the region's, letters and digits ("Tommy
             * Kaira": cd/cd_jpn_tommy_kaira), and a few names their pages
             * shorten ("Mercedes-Benz": cd/cd_ger_mercedes) */
            static const char *const kShort[][2] = {
                {"mercedesbenz", "mercedes"}, {"polyphonydigital", "polyphony"}, {"vw", "volkswagen"}, {"mg", "mgmini"}};
            std::string want = dealer_addons::norm(a.dealer);
            for (const auto &s : kShort)
                if (want == s[0])
                    want = s[1];
            for (size_t i = 0; i < stockDealers && dealer == NULL && !want.empty(); i++) {
                const char *name = dealers[i].page->name;     /* "cd/cd_<region>_<maker>" */
                if (strncmp(name, "cd/cd_", 6) != 0 || strchr(name + 6, '_') == NULL)
                    continue;
                if (dealer_addons::norm(strchr(name + 6, '_') + 1) == want)
                    dealer = &dealers[i];
            }
            if (dealer == NULL && !c.said)
                printf("PC: car add-on %s: addon.txt's Dealer \"%s\" is no dealer add-on's name nor a dealer of %s: no "
                       "dealer's button\n",
                       a.name.c_str(), a.dealer.c_str(), file);
        } else {
            if (c.shopFlags & 1) {
                if (!c.said)
                    printf("PC: car add-on %s: CAR %s is not sold by the dealer (ShopFlags bit 0): no dealer's button\n",
                           a.name.c_str(), c.label.c_str());
                c.said = true;
                continue;
            }
            /* the dealer of its brand, else of its maker (the file's pages) */
            for (int pass = 0; pass < 2 && dealer == NULL; pass++)
                for (size_t i = 0; i < stockDealers; i++) {
                    Dealer &d = dealers[i];
                    for (int k = 0; k < d.page->count && dealer == NULL; k++) {
                        const ButtonData *b = d.page->items[k];
                        if (strcmp(b->exec, "set_car_code") != 0)
                            continue;
                        const CarRecord *rec = (const CarRecord *)g_002EBD88.getRecord(CARDB_CAR, nameToCode(b->name));
                        if (rec != NULL && (pass == 0 ? rec->brand == c.brand : rec->maker == c.maker))
                            dealer = &d;
                    }
                    if (dealer != NULL)
                        break;
                }
            if (dealer == NULL && !c.said)
                printf("PC: car add-on %s: no dealer sells cars of CAR %s's brand (%d) or maker (%d): no dealer's "
                       "button (addon.txt's Dealer names one)\n",
                       a.name.c_str(), c.label.c_str(), c.brand, c.maker);
        }
        if (dealer == NULL) {
            c.said = true;
            continue;
        }
        const PcAddonDealer *added = dealer->addon >= 0 ? &addonDealers[(size_t)dealer->addon] : NULL;
        const char *pageName = added != NULL ? added->page.c_str() : dealer->page->name;
        bool there = false;
        for (int k = 0; dealer->page != NULL && k < dealer->page->count; k++)
            there = there || strcmp(dealer->page->items[k]->name, c.label.c_str()) == 0;
        for (const Placed &pl : dealer->adds)
            there = there || cars[pl.car].label == c.label;     /* (PC 2026-12-07: two folders, one car) */
        if (there) {
            if (!c.said)
                printf("PC: car add-on %s: %s lists CAR %s already: its button, text and pictures stay\n",
                       a.name.c_str(), pageName, c.label.c_str());
            c.said = true;
            continue;
        }
        int nearest = -1;
        const int slot = dealer->page != NULL ? price_slot(dealer->page, c.price, &nearest) : 0;
        dealer->adds.push_back({ci, slot});
        c.dealerPage = pageName;
        c.dealerCarPage = added != NULL ? added->carPage : std::string(dealer->first->link);
        c.templateCar = dealer->first->name;
        c.templateHelp = dealer->first->help;
        c.templateHelp2 = dealer->first->help2;
        if (added != NULL)
            c.modelPage = added->model->name;   /* (PC 2026-12-07, ROADMAP 128: the template's records) */
        if (!c.said) {
            /* (PC 2026-12-06, ROADMAP 124: and its place there) */
            char place[200] = ", after the page's buttons (none is a car of the database)";
            if (added != NULL)
                snprintf(place, sizeof(place), " (the dealer add-on %s; its cars by price)", added->addon->folder.c_str());
            else if (nearest >= 0) {
                const ButtonData *b = dealer->page->items[nearest];
                const CarRecord *rec = (const CarRecord *)g_002EBD88.getRecord(CARDB_CAR, nameToCode(b->name));
                snprintf(place, sizeof(place), ", %s %s (price %d; that car's %d, the nearest of the page's)",
                         slot > nearest ? "after" : "before", b->name, c.price, rec != NULL ? rec->price : 0);
            }
            printf("PC: car add-on %s: CAR %s is sold at %s%s\n", a.name.c_str(), c.label.c_str(), pageName, place);
        }
        c.said = true;
    }

    /* the buttons: each a copy of its page's first car's, among the page's
     * own by price (PC 2026-12-06, ROADMAP 124: they went after them all) -
     * several in one place by their prices, then their folders' order.  PC
     * (2026-12-07, ROADMAP 128): a dealer add-on's - copies of its template's
     * first car's, leading to its own car page - go to its page-to-be */
    std::vector<std::vector<ButtonData *>> addonButtons(addonDealers.size());
    for (Dealer &d : dealers) {
        if (d.adds.empty())
            continue;
        LinkPage *p = d.page;
        const int own_count = p != NULL ? p->count : 0;
        ButtonData **list = (ButtonData **)take(own, sizeof(ButtonData *) * ((size_t)own_count + d.adds.size()));
        if (list == NULL)
            continue;
        std::stable_sort(d.adds.begin(), d.adds.end(), [&](const Placed &x, const Placed &y) {
            return x.slot != y.slot ? x.slot < y.slot : cars[x.car].price < cars[y.car].price;
        });
        int n = 0;
        size_t j = 0;
        for (int k = 0; k <= own_count; k++) {
            for (; j < d.adds.size() && d.adds[j].slot == k; j++) {
                const AddonCar &c = cars[d.adds[j].car];
                ButtonData *b = (ButtonData *)take(own, sizeof(ButtonData));
                if (b == NULL)
                    continue;
                *b = *d.first;
                set_name(b->name, c.label);
                set_name(b->help, "sx_" + c.label);
                set_name(b->help2, "mx_" + c.label);
                if (d.addon >= 0)
                    set_name(b->link, addonDealers[(size_t)d.addon].carPage);
                b->subCount = 0;
                b->subItems = NULL;
                list[n++] = b;
            }
            if (k < own_count)
                list[n++] = p->items[k];
        }
        if (p != NULL) {
            p->items = list;
            p->count = n;
        } else {
            addonButtons[(size_t)d.addon].assign(list, list + n);
        }
    }
    /* PC (2026-12-07, ROADMAP 128): the dealer add-ons' pages, their regions' */
    pc_dealer_addons_link_pages(f, own, addonDealers, addonButtons);
    if (!own.list.empty())
        g_owned[f] = own;
}

void pc_car_addons_links_unload(LinkFile *data)
{
    release(data);
}

/* PC (2026-12-06, ROADMAP 124; user: "Use the price for arcade mode then",
 * after "Arcade mode I'm unsure, price may work but I don't know. Investigate
 * an approach"): the arcade's lists are in no order of price (nor of power,
 * maker or name: the discs' own order, the cars a level opens last, by
 * level), and the car choice shows no price - so an add-on goes beside a car
 * of its class like it in price, as at its dealer, among the cars of its
 * unlock level (a car open from the start never among the locked ones).  The
 * rows: each "+ cars <class>/<car>" of an add-on's modscript without an After
 * of its own class (arcade_pinned).  The others stay where they are: the
 * list's cars and pinned rows are the ones an add-on goes beside; several
 * add-ons in one place by price, then folder.  A class without a car of its
 * level: after its last car of a lower level, else first in its class. */
void pc_car_addons_arcade_order(std::vector<gcftables::Car> *cars)
{
    struct Move {
        gcftables::Car row;
        int price;
        const car_addons::Addon *addon;
        size_t order;
        size_t slot;
    };
    std::vector<Move> moves;
    std::vector<bool> moved(cars->size(), false);
    for (const car_addons::Addon &a : car_addons::list()) {
        if (!a.hasScript)
            continue;
        for (const modscript::Statement &s : a.script.statements) {
            if (s.op != modscript::Op::Add || _stricmp(s.table.c_str(), "cars") != 0)
                continue;
            const size_t slash = s.row.find('/');
            if (slash == std::string::npos)
                continue;
            const std::string cls = s.row.substr(0, slash), code = s.row.substr(slash + 1);
            size_t at = cars->size();
            for (size_t i = 0; i < cars->size() && at == cars->size(); i++)
                if (!moved[i] && _stricmp((*cars)[i].category.c_str(), cls.c_str()) == 0 &&
                    _stricmp((*cars)[i].code.c_str(), code.c_str()) == 0)
                    at = i;
            if (at == cars->size())
                continue;                   /* (taken out again by a later script) */
            if (arcade_pinned(s, cls)) {
                printf("PC: car add-on %s: arcade %s/%s stays where its After puts it\n", a.name.c_str(),
                       (*cars)[at].category.c_str(), (*cars)[at].code.c_str());
                continue;
            }
            int price = 0;
            if (!arcade_price((*cars)[at].code, &price)) {
                printf("PC: car add-on %s: arcade %s/%s: the car database has no such car (no price): it stays at its "
                       "class's end\n", a.name.c_str(), (*cars)[at].category.c_str(), (*cars)[at].code.c_str());
                continue;
            }
            moved[at] = true;
            moves.push_back({(*cars)[at], price, &a, moves.size(), 0});
        }
    }
    if (moves.empty())
        return;
    std::vector<gcftables::Car> rest;
    for (size_t i = 0; i < cars->size(); i++)
        if (!moved[i])
            rest.push_back((*cars)[i]);
    for (Move &m : moves) {
        Nearest n(m.price);
        int lower = -1, first = -1;         /* its class's last row of a level no higher, its first row */
        for (size_t k = 0; k < rest.size(); k++) {
            const gcftables::Car &r = rest[k];
            if (r.category != m.row.category)
                continue;
            if (first < 0)
                first = (int)k;
            if (r.level <= m.row.level)
                lower = (int)k;
            int p = 0;
            if (r.level == m.row.level && arcade_price(r.code, &p))
                n.see((int)k, p);
        }
        char place[200];
        if (n.car() >= 0) {
            m.slot = (size_t)n.slot();
            int p = 0;
            arcade_price(rest[(size_t)n.car()].code, &p);
            snprintf(place, sizeof(place), "%s %s (price %d; that car's %d, the nearest of its class's level %d)",
                     n.after >= 0 ? "after" : "before", rest[(size_t)n.car()].code.c_str(), m.price, p, m.row.level);
        } else if (lower >= 0) {
            m.slot = (size_t)lower + 1;
            snprintf(place, sizeof(place), "after %s (its class has no other car of level %d)",
                     rest[(size_t)lower].code.c_str(), m.row.level);
        } else if (first >= 0) {
            m.slot = (size_t)first;
            snprintf(place, sizeof(place), "first in its class (no car of level %d or lower)", m.row.level);
        } else {
            m.slot = rest.size();
            snprintf(place, sizeof(place), "at the end (a class of its own)");
        }
        printf("PC: car add-on %s: arcade %s/%s %s\n", m.addon->name.c_str(), m.row.category.c_str(),
               m.row.code.c_str(), place);
    }
    std::stable_sort(moves.begin(), moves.end(), [](const Move &x, const Move &y) {
        if (x.slot != y.slot)
            return x.slot < y.slot;
        return x.price != y.price ? x.price < y.price : x.order < y.order;
    });
    std::vector<gcftables::Car> out;
    out.reserve(cars->size());
    size_t j = 0;
    for (size_t k = 0; k <= rest.size(); k++) {
        for (; j < moves.size() && moves[j].slot == k; j++)
            out.push_back(moves[j].row);
        if (k < rest.size())
            out.push_back(rest[k]);
    }
    *cars = std::move(out);
}

void pc_car_addons_layout_loaded(const char *file, MenuLayoutData *data)
{
    if (data == NULL)
        return;
    release(data);                          /* (a file freed without unloadFile: its block's address again) */
    pc_dealer_addons_layout_unload(data);   /* PC (2026-12-07, ROADMAP 128): (the same) */
    const std::vector<AddonCar> &cars = addon_cars();
    /* PC (2026-12-05, ROADMAP 121): the licence tests' cars' pictures, where the engine has the folder */
    const bool thumbs = !car_addons::thumbs_folder().empty();
    /* PC (2026-12-06, ROADMAP 126): the cars' small pictures, the same */
    const bool minis = !car_addons::mini_folder().empty();
    /* PC (2026-12-07, ROADMAP 128): the dealer add-ons (a sub-tuner's logo
     * whether a car names it or not) */
    const bool dealerAddons = !dealer_addons::regions().empty() || !dealer_addons::dealers().empty() ||
                              !dealer_addons::tuners().empty();
    /* PC (2026-12-08, ROADMAP 131): the dealers' pictures, where the engine has the folder */
    const bool dealerbg = !car_addons::dealerbg_folder().empty();
    /* PC (2026-12-11, ROADMAP 153): the wheel add-ons */
    const bool wheelAddons = pc_wheel_addons_any();
    /* PC (2026-12-11, ROADMAP 154): the wheels' pictures, where the engine has the folder */
    const bool wheelThumbs = pc_wheel_thumbs_any();
    if (cars.empty() && !thumbs && !minis && !dealerAddons && !dealerbg && !wheelAddons && !wheelThumbs)
        return;
    Merge m;
    m.data = data;
    m.table = NULL;
    m.room = 0;
    m.expect = 3 * (int)cars.size() + LICENSE_PICTURES + (dealerbg ? DEALER_PICTURES : 0) +
               (wheelAddons ? pc_wheel_addons_pictures() : 0) + (wheelThumbs ? pc_wheel_thumbs_pictures() : 0);
    m.items = m.layers = 0;
    m.licence = m.licenceSets = 0;
    m.minis = m.miniSets = 0;
    m.dealers = m.dealerSets = m.dealerLogos = 0;
    /* PC (2026-12-07, ROADMAP 128): the dealer add-ons' pages and records
     * first - a dealer add-on's page gets its cars below */
    if (dealerAddons)
        pc_dealer_addons_layout(m, file);
    /* PC (2026-12-11, ROADMAP 154): the file's own wheels' pictures, before
     * the wheel add-ons' records (theirs: their wheel.png first) */
    if (wheelThumbs)
        for (int i = 0; i < data->pageCount; i++)
            pc_wheel_thumbs_layout(m, data->pages[i]);
    if (wheelAddons)
        pc_wheel_addons_layout(m, file);    /* PC (2026-12-11, ROADMAP 153) */
    for (int i = 0; i < data->pageCount; i++) {
        MenuPage *p = data->pages[i];
        if (minis)
            mini_pictures(m, p);            /* PC (2026-12-06, ROADMAP 126): (the file's own records alone) */
        if (dealerbg)
            dealer_pictures(m, p);          /* PC (2026-12-08, ROADMAP 131): (the same) */
        /* PC (2026-12-07, ROADMAP 128): a dealer add-on's page copies its template's records */
        const char *modelName = pc_dealer_addons_model_page(p->name);
        const MenuPage *model = modelName != NULL ? page_of(data, modelName) : p;
        if (model == NULL)
            continue;
        std::vector<MenuLayoutItem *> pageItems;
        std::vector<MenuLayer *> pageLayers;
        bool first = true;
        for (const AddonCar &c : cars)
            if (!c.dealerPage.empty() && strcmp(c.dealerPage.c_str(), p->name) == 0) {
                if (first && model == p)
                    text_to_car_layer(m, p, c.templateHelp);    /* (a one-car dealer's text: to its car) */
                first = false;
                add_dealer_car(m, p, model, c, &pageItems, &pageLayers);
            }
        add_sorted(m.own, &p->items, &p->itemCount, pageItems);
        add_sorted(m.own, &p->layers, &p->layerCount, pageLayers);
        add_hidden_pictures(m, p, cars, model);
        if (thumbs)
            license_pictures(m, p);         /* PC (2026-12-05, ROADMAP 121) */
    }
    if (m.own.list.empty())
        return;
    if (m.items != 0 || m.layers != 0)
        printf("PC: car add-ons: %s: %d records, %d layers and %d pictures added\n", file, m.items, m.layers,
               (int)m.index.size() - m.licenceSets - m.miniSets - m.dealerSets - m.wheelSets);
    if (m.licence != 0)
        printf("PC: licence tests: %s: %d cars' pictures from the car_thumbs folder\n", file, m.licence);
    if (m.minis != 0)
        printf("PC: small car pictures: %s: %d from the car_mini folder (%d pictures)\n", file, m.minis, m.miniSets);
    if (m.dealers != 0)
        printf("PC: dealer pictures: %s: %d from the car_dealerbg folder, %d logos placed by their .txt\n", file,
               m.dealers, m.dealerLogos);
    if (m.wheels != 0)                      /* PC (2026-12-11, ROADMAP 154) */
        printf("PC: wheel pictures: %s: %d from the wheel_thumbs folder (%d pictures)\n", file, m.wheels,
               m.wheelSets);
    g_owned[data] = m.own;
}

void pc_car_addons_layout_unload(MenuLayoutData *data)
{
    pc_dealer_addons_layout_unload(data);   /* PC (2026-12-07, ROADMAP 128): before the records go */
    release(data);
}
