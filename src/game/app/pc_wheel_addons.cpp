/* pc_wheel_addons.cpp - PC (2026-12-11, ROADMAP 153, no original): the wheel
 * add-ons put into the menus as their files are loaded (pc_wheel_addons.h
 * has the why and the pages; docs/modding.md "Wheel add-ons"). */
#include "libc.h"
#include "game/app/pc_addon_menus.h"            /* the records (before pc_wheel_addons.h: its first part) */
#include "game/app/pc_wheel_addons.h"
#include "game/app/pc_car_addon_image.h"
#include "game/data/T481_car_data_base.h"       /* PC (2026-12-11, ROADMAP 154): g_002EBD88, nameToCode */
#include "game/data/T482_car_equipments.h"      /* PC (2026-12-11, ROADMAP 154): CARDB_WHEEL, WheelRecord */
#include "platform/car_addons.h"                /* game_text; wheel_thumbs_folder (ROADMAP 154) */
#include "platform/wheel_addons.h"

#include <set>
#include <string>
#include <vector>

using namespace gt2k_menu;
using namespace pc_addon_menus;

namespace {

namespace wa = wheel_addons;

/* The pages (every disc has them, the same). */
const char *const kShop = "at/ws/ws";
const char *const kShopPage = "at/ws/ws_";          /* a maker's: at/ws/ws_<code> */
const char *const kModel = "at/ws/ws_falken";       /* the dealer add-ons' pages' model */
const char *const kAddonPage = "at/ws/ws_addon_";
const char *const kGarage = "hm/hm_wheel";          /* the garage's wheels (gt_mode2) */
const char *const kFocusExec = "set_focus_wheel_code";
const char *const kLinkEnd = "_link";               /* a wheel's button: "<wheel>_link" */

/* The add-ons' pictures: the most pixels each keeps (the discs' own
 * pictures': platform/wheel_addon_files.h's tables, the launcher's). */
enum {
    WHEEL_W = 52, WHEEL_H = 52,
    BUTTON_W = 100, BUTTON_H = 26,
    LOGO_W = 480, LOGO_H = 144,
};

/* A page of wheels getting add-on wheels: a maker's of the shop or a dealer
 * add-on's. */
struct WheelPage {
    std::string page;
    std::string model;                      /* the page whose records it copies: its own, or Falken's */
    std::string first;                      /* that page's first wheel button ("faw001_w_link") */
    std::vector<int> wheels;                /* wa::wheels()'s indices, in their order */
    int dealer = -1;                        /* a dealer add-on's page: wa::dealers()'s index */
};

/* What the shop's link file made (pc_wheel_addons_link_pages) - the layout's
 * records follow it.  (The game's threads take turns, as for the add-on
 * cars' state: pc_car_addons.cpp.) */
struct LinkState {
    bool set = false;
    std::vector<WheelPage> pages;           /* the shop's makers' pages first, then the dealer add-ons' */
    std::set<std::string> modelWheels;      /* Falken's wheels (its hidden pictures: not the dealer add-ons') */
    std::string shopButton, shopHelp, shopHelp2;    /* the at/ws/ws button the dealers' copy (its last maker's) */
    std::vector<int> dealers;               /* the dealer add-ons with a button: wa::dealers()'s indices */
};
LinkState g_link;

LinkPage *link_page(LinkFile *f, const char *name)
{
    LinkPage **p = bsearch_page(f->pages, f->count, name);
    return p != NULL ? *p : NULL;
}

/* A page's first wheel button (NULL: none). */
const ButtonData *first_wheel(const LinkPage *p)
{
    for (int k = 0; k < p->count; k++)
        if (strcmp(p->items[k]->exec, kFocusExec) == 0)
            return p->items[k];
    return NULL;
}

/* A wheel button's wheel: its name cut at its last '_' (T494
 * str_cut_last_underscore, the shop's own). */
std::string wheel_of(const char *button)
{
    const char *u = strrchr(button, '_');
    return u != NULL ? std::string(button, (size_t)(u - button)) : std::string(button);
}

bool starts(const char *s, const char *prefix)
{
    return strncmp(s, prefix, strlen(prefix)) == 0;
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

/* new buttons after a page's own (a new list) */
bool append(Blocks &own, LinkPage *p, const std::vector<ButtonData *> &adds)
{
    ButtonData **list = (ButtonData **)take(own, sizeof(ButtonData *) * ((size_t)p->count + adds.size()));
    if (list == NULL)
        return false;
    int n = 0;
    for (int k = 0; k < p->count; k++)
        list[n++] = p->items[k];
    for (ButtonData *b : adds)
        list[n++] = b;
    p->items = list;
    p->count = n;
    return true;
}

/* The wheel buttons of `wheels' (wa::wheels()'s indices): copies of `first'. */
std::vector<ButtonData *> wheel_buttons(Blocks &own, const ButtonData *first, const std::vector<int> &wheels)
{
    std::vector<ButtonData *> out;
    for (int w : wheels) {
        ButtonData *b = (ButtonData *)take(own, sizeof(ButtonData));
        if (b == NULL)
            continue;
        *b = *first;
        set_name(b->name, wa::wheels()[(size_t)w].id + kLinkEnd);
        b->subCount = 0;
        b->subItems = NULL;
        out.push_back(b);
    }
    return out;
}

/* ---- the layout's records -------------------------------------------------------------- */

/* An add-on's file as the log names it. */
std::string shown_file(const char *kind, const std::string &folder, const char *file)
{
    return std::string("wheel_addons\\") + kind + "\\" + folder + "\\" + file;
}

const PcAddonTexture *picture(const std::wstring &path, const char *kind, const std::string &folder, const char *file,
                              int maxW, int maxH)
{
    if (path.empty())
        return NULL;
    return pc_car_addon_texture(path, shown_file(kind, folder, file).c_str(), maxW, maxH, "wheel add-on picture");
}

/* PC (2026-12-11, ROADMAP 154): the picture of the wheel `name' (its WHEEL
 * row's Filename) from the folder wheel_thumbs\ - <name>.png - NULL when the
 * engine has no such folder, it no such picture, or the name could not be a
 * file's (a wheel's name: letters, digits, '_', '-', '.'). */
const PcAddonTexture *library_wheel(const std::string &name)
{
    const std::wstring &dir = car_addons::wheel_thumbs_folder();
    if (dir.empty() || name.empty() || name[0] == '.')
        return NULL;
    for (char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
              c == '.'))
            return NULL;
    const std::wstring path = dir + std::wstring(name.begin(), name.end()) + L".png";
    if (!car_addons::file_there(path))
        return NULL;
    return pc_car_addon_texture(path, ("wheel_thumbs\\" + name + ".png").c_str(), WHEEL_W, WHEEL_H, "wheel picture");
}

/* An add-on wheel's picture: its wheel.png, else (PC 2026-12-11, ROADMAP
 * 154) wheel_thumbs\'s picture of it; NULL: neither. */
const PcAddonTexture *wheel_picture(const wa::Wheel &w)
{
    const PcAddonTexture *t = picture(w.picture, "wheel", w.folder, "wheel.png", WHEEL_W, WHEEL_H);
    return t != NULL ? t : library_wheel(w.id);
}

/* PC (2026-12-11, ROADMAP 154): the record of a wheel's picture - the
 * discs' 52 x 52, named by a WHEEL row - and its wheel's name (the row's
 * Filename, else the record's name); NULL: not one. */
const char *wheel_record_name(const MenuLayoutItem *it, std::string *name)
{
    if (!(it->flags & ITEM_HAS_TEXTURE) || it->uv == NULL || it->w < WHEEL_W - 0.5f || it->w > WHEEL_W + 0.5f ||
        it->h < WHEEL_H - 0.5f || it->h > WHEEL_H + 0.5f)
        return NULL;
    const WheelRecord *r = (const WheelRecord *)g_002EBD88.getRecord(CARDB_WHEEL, nameToCode(it->name));
    if (r == NULL)
        return NULL;
    const char *s = g_002EBD88.getString(r->nameText);
    *name = s != NULL && *s != '\0' ? s : it->name;
    return name->c_str();
}

bool is_text(const MenuLayoutItem *it)
{
    return !(it->flags & ITEM_HAS_TEXTURE) && (it->flags & ITEM_HAS_TEXT) && it->text != NULL &&
           it->text->text != NULL;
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

/* The wheels' pictures into the layer `hidden' (copies of `model', the
 * page's own wheel picture; a wheel without its wheel.png - and, PC
 * 2026-12-11, ROADMAP 154, without one in wheel_thumbs\ - none: its button
 * shows its frame alone).  The count added. */
int add_pictures(Merge &m, MenuLayer *hidden, const MenuLayoutItem *model, const std::vector<int> &wheels)
{
    std::vector<MenuLayoutItem *> adds;
    for (int w : wheels) {
        const wa::Wheel &wh = wa::wheels()[(size_t)w];
        if (find_item(hidden->items, hidden->itemCount, wh.id.c_str()) != NULL)
            continue;
        const PcAddonTexture *t = wheel_picture(wh);
        if (t == NULL)
            continue;
        if (MenuLayoutItem *n = clone(m, model, wh.id, t))
            adds.push_back(n);
    }
    add_sorted(m.own, &hidden->items, &hidden->itemCount, adds);
    return (int)adds.size();
}

/* The wheels' button records into the page `p' (copies of `model', the
 * page's own first wheel's: a frame without a picture, placed by the
 * list). */
void add_buttons(Merge &m, MenuPage *p, const MenuLayoutItem *model, const std::vector<int> &wheels)
{
    std::vector<MenuLayoutItem *> adds;
    for (int w : wheels) {
        const std::string name = wa::wheels()[(size_t)w].id + kLinkEnd;
        if (find_item(p->items, p->itemCount, name.c_str()) != NULL)
            continue;
        if (MenuLayoutItem *n = clone(m, model, name, NULL, true))
            adds.push_back(n);
    }
    add_sorted(m.own, &p->items, &p->itemCount, adds);
}

/* A dealer add-on's page "at/ws/ws_addon_<id>": Falken's - its name in the
 * default layer's "maker_name" (in capitals where Falken's is), its hidden
 * layer Falken's without Falken's wheels - with its wheels. */
MenuPage *dealer_page(Merge &m, const MenuPage *model, const WheelPage &wp)
{
    const wa::Dealer &d = wa::dealers()[(size_t)wp.dealer];
    MenuLayoutItem **firstItem = find_item(model->items, model->itemCount, wp.first.c_str());
    MenuLayer **modelHidden = find_layer(model->layers, model->layerCount, "hidden");
    MenuLayoutItem **firstPicture =
        modelHidden != NULL ? find_item((*modelHidden)->items, (*modelHidden)->itemCount, wheel_of(wp.first.c_str()).c_str())
                            : NULL;
    if (firstItem == NULL || firstPicture == NULL) {
        printf("PC: wheel add-ons: %s has no record %s or no picture of its wheel: the dealer %s's page is not made\n",
               model->name, wp.first.c_str(), d.folder.c_str());
        return NULL;
    }
    MenuPage *p = (MenuPage *)take(m.own, sizeof(MenuPage));
    if (p == NULL)
        return NULL;
    set_name(p->name, wp.page);
    std::vector<MenuLayer *> layers;
    int pictures = 0;
    for (int i = 0; i < model->layerCount; i++) {
        const MenuLayer *l = model->layers[i];
        if (strcmp(l->name, "defaultLayer") == 0) {
            const MenuLayoutItem *nameRec = NULL;
            if (MenuLayoutItem **f = find_item(l->items, l->itemCount, "maker_name"))
                nameRec = is_text(*f) ? *f : NULL;
            if (nameRec == NULL)
                nameRec = first_text(l);
            std::vector<MenuLayoutItem *> its, objs(l->objects, l->objects + l->objectCount);
            for (int k = 0; k < l->itemCount; k++) {
                const MenuLayoutItem *it = l->items[k];
                if (it != nameRec) {
                    its.push_back(l->items[k]);
                    continue;
                }
                const std::string name = has_lower(it->text->text) ? d.name : upper(d.name);
                if (MenuLayoutItem *n = clone_text(m, it, it->name, car_addons::game_text(name, menus_japanese())))
                    its.push_back(n);
            }
            if (MenuLayer *n = new_layer(m, l->name, its, objs))
                layers.push_back(n);
        } else if (strcmp(l->name, "hidden") == 0) {
            std::vector<MenuLayoutItem *> its, objs(l->objects, l->objects + l->objectCount);
            for (int k = 0; k < l->itemCount; k++)
                if (g_link.modelWheels.count(l->items[k]->name) == 0)
                    its.push_back(l->items[k]);
            MenuLayer *n = new_layer(m, l->name, its, objs);
            if (n == NULL)
                continue;
            pictures = add_pictures(m, n, *firstPicture, wp.wheels);
            layers.push_back(n);
        } else {
            layers.push_back(model->layers[i]);
        }
    }
    add_sorted(m.own, &p->layers, &p->layerCount, layers);
    add_buttons(m, p, *firstItem, wp.wheels);
    printf("PC: wheel add-ons: %s: the dealer %s's page (%s's), %u wheels, %d pictures\n", p->name, d.folder.c_str(),
           model->name, (unsigned)wp.wheels.size(), pictures);
    return p;
}

/* at/ws/ws: the dealer add-ons' buttons (their button.png; copies of the
 * last maker's button and its active copy) and layers ("m_dealer_<id>" the
 * logo.png, "s_dealer_<id>" the name: copies of that maker's). */
void shop_records(Merge &m, MenuPage *shop)
{
    MenuLayoutItem **mb = find_item(shop->items, shop->itemCount, g_link.shopButton.c_str());
    if (mb == NULL) {
        printf("PC: wheel add-ons: %s has no record %s (its last maker's button): the dealer add-ons have no "
               "button\n",
               shop->name, g_link.shopButton.c_str());
        return;
    }
    MenuLayer **h2 = find_layer(shop->layers, shop->layerCount, g_link.shopHelp2.c_str());
    MenuLayer **h = find_layer(shop->layers, shop->layerCount, g_link.shopHelp.c_str());
    const MenuLayoutItem *logoRec = h2 != NULL ? first_picture(*h2) : NULL;
    const MenuLayoutItem *nameRec = h != NULL ? first_text(*h) : NULL;
    std::vector<MenuLayoutItem *> items;
    std::vector<MenuLayer *> layers;
    for (int di : g_link.dealers) {
        const wa::Dealer &d = wa::dealers()[(size_t)di];
        const PcAddonTexture *button = picture(d.button, "dealer", d.folder, "button.png", BUTTON_W, BUTTON_H);
        MenuLayoutItem *b = clone(m, *mb, "dealer_" + d.id, button);
        if (b == NULL)
            continue;
        if (((*mb)->flags & ITEM_HAS_ACTIVE) && (*mb)->active != NULL) {
            if (MenuLayoutItem *a = clone(m, (*mb)->active, "dealer_" + d.id + "_a", button)) {
                b->active = a;
                b->flags |= ITEM_HAS_ACTIVE;
            }
        }
        items.push_back(b);
        const PcAddonTexture *logo =
            logoRec != NULL ? picture(d.logo, "dealer", d.folder, "logo.png", LOGO_W, LOGO_H) : NULL;
        if (logo != NULL)
            if (MenuLayoutItem *n = clone(m, logoRec, logoRec->name, logo))
                if (MenuLayer *l = new_layer(m, "m_dealer_" + d.id, {n}, {}))
                    layers.push_back(l);
        if (nameRec != NULL) {
            const std::string name = has_lower(nameRec->text->text) ? d.name : upper(d.name);
            if (MenuLayoutItem *n = clone_text(m, nameRec, nameRec->name, car_addons::game_text(name, menus_japanese())))
                if (MenuLayer *l = new_layer(m, "s_dealer_" + d.id, {n}, {}))
                    layers.push_back(l);
        }
        printf("PC: wheel add-ons: %s: the dealer %s's button (%s), logo (%s), name\n", shop->name, d.folder.c_str(),
               button != NULL ? "button.png" : "none: no button.png",
               logo != NULL ? "logo.png" : "none");
    }
    add_sorted(m.own, &shop->items, &shop->itemCount, items);
    add_sorted(m.own, &shop->layers, &shop->layerCount, layers);
}

/* The shop's makers' pages: their add-on wheels' records and pictures. */
void maker_records(Merge &m)
{
    for (const WheelPage &wp : g_link.pages) {
        if (wp.dealer >= 0)
            continue;
        MenuPage *p = page_of(m.data, wp.page.c_str());
        if (p == NULL)
            continue;
        MenuLayoutItem **firstItem = find_item(p->items, p->itemCount, wp.first.c_str());
        MenuLayer **hidden = find_layer(p->layers, p->layerCount, "hidden");
        MenuLayoutItem **firstPicture =
            hidden != NULL ? find_item((*hidden)->items, (*hidden)->itemCount, wheel_of(wp.first.c_str()).c_str())
                           : NULL;
        if (firstItem == NULL || firstPicture == NULL) {
            printf("PC: wheel add-ons: %s has no record %s or no picture of its wheel: its add-on wheels are not "
                   "shown\n",
                   p->name, wp.first.c_str());
            continue;
        }
        const int pictures = add_pictures(m, *hidden, *firstPicture, wp.wheels);
        add_buttons(m, p, *firstItem, wp.wheels);
        printf("PC: wheel add-ons: %s: %u add-on wheels after its own, %d pictures\n", p->name,
               (unsigned)wp.wheels.size(), pictures);
    }
}

/* The garage's wheels (hm/hm_wheel: the wheels a garage has, each the
 * picture of its name from the layer "hidden"): every wheel add-on's
 * picture, a copy of the layer's first. */
void garage_pictures(Merge &m)
{
    MenuPage *p = page_of(m.data, kGarage);
    MenuLayer **hidden = p != NULL ? find_layer(p->layers, p->layerCount, "hidden") : NULL;
    const MenuLayoutItem *model = hidden != NULL ? first_picture(*hidden) : NULL;
    if (model == NULL)
        return;
    std::vector<int> all;
    for (size_t i = 0; i < wa::wheels().size(); i++)
        all.push_back((int)i);
    const int pictures = add_pictures(m, *hidden, model, all);
    if (pictures != 0)
        printf("PC: wheel add-ons: %s: %d wheels' pictures\n", p->name, pictures);
}

} // namespace

/* ---- the link file ------------------------------------------------------------------- */

void pc_wheel_addons_link_pages(LinkFile *f, Blocks &own)
{
    LinkPage *shop = f != NULL ? link_page(f, kShop) : NULL;
    if (shop == NULL)
        return;                             /* (not the shop's link file: the state stays) */
    g_link = LinkState();
    g_link.set = true;
    const std::vector<wa::Wheel> &wheels = wa::wheels();
    const std::vector<wa::Dealer> &dealers = wa::dealers();
    if (wheels.empty())
        return;
    static bool said;
    /* the shop's makers' pages: their add-on wheels after their own */
    for (int g = 0; g < wa::game_dealer_count(); g++) {
        std::vector<int> mine;
        for (size_t i = 0; i < wheels.size(); i++)
            if (wheels[i].gameDealer == g)
                mine.push_back((int)i);
        if (mine.empty())
            continue;
        const std::string page = std::string(kShopPage) + wa::game_dealer_code(g);
        LinkPage *p = link_page(f, page.c_str());
        const ButtonData *first = p != NULL ? first_wheel(p) : NULL;
        if (first == NULL) {
            if (!said)
                printf("PC: wheel add-ons: the menus have no page %s of wheels: its %u add-on wheels are not sold\n",
                       page.c_str(), (unsigned)mine.size());
            continue;
        }
        WheelPage wp;
        wp.page = page;
        wp.model = page;
        wp.first = first->name;
        wp.wheels = mine;
        const int own_count = p->count;
        if (!append(own, p, wheel_buttons(own, first, mine)))
            continue;
        g_link.pages.push_back(wp);
        printf("PC: wheel add-ons: %s: %u add-on wheels after its %d\n", page.c_str(), (unsigned)mine.size(),
               own_count);
    }
    /* the dealer add-ons: their pages (Falken's), their buttons on at/ws/ws
     * after the last maker's (a copy of it) */
    LinkPage *model = link_page(f, kModel);
    const ButtonData *modelFirst = model != NULL ? first_wheel(model) : NULL;
    const ButtonData *shopModel = NULL;
    for (int k = 0; k < shop->count; k++)
        if (starts(shop->items[k]->link, kShopPage))
            shopModel = shop->items[k];
    if (!dealers.empty() && (modelFirst == NULL || shopModel == NULL)) {
        if (!said)
            printf("PC: wheel add-ons: the menus have no %s with wheels or no maker's button on %s (the dealer "
                   "add-ons' model): no dealer add-on is shown\n",
                   kModel, kShop);
    } else if (!dealers.empty()) {
        for (int k = 0; k < model->count; k++)
            if (strcmp(model->items[k]->exec, kFocusExec) == 0)
                g_link.modelWheels.insert(wheel_of(model->items[k]->name));
        g_link.shopButton = shopModel->name;
        g_link.shopHelp = shopModel->help;
        g_link.shopHelp2 = shopModel->help2;
        std::vector<LinkPage *> adds;
        std::vector<ButtonData *> shopAdds;
        for (size_t di = 0; di < dealers.size(); di++) {
            const wa::Dealer &d = dealers[di];
            std::vector<int> mine;
            for (size_t i = 0; i < wheels.size(); i++)
                if (wheels[i].dealer == (int)di)
                    mine.push_back((int)i);
            const std::string page = kAddonPage + d.id;
            LinkPage *dp = (LinkPage *)take(own, sizeof(LinkPage));
            ButtonData *b = (ButtonData *)take(own, sizeof(ButtonData));
            std::vector<ButtonData *> buttons = wheel_buttons(own, modelFirst, mine);
            ButtonData **list = (ButtonData **)take(own, sizeof(ButtonData *) * (buttons.size() + 1));
            if (mine.empty() || dp == NULL || b == NULL || list == NULL || buttons.empty())
                continue;
            /* its page: Falken's, its wheels' buttons */
            *dp = *model;
            set_name(dp->name, page);
            set_name(dp->back, kShop);
            std::copy(buttons.begin(), buttons.end(), list);
            dp->items = list;
            dp->count = (int)buttons.size();
            adds.push_back(dp);
            /* its button on at/ws/ws */
            *b = *shopModel;
            set_name(b->name, "dealer_" + d.id);
            set_name(b->help, "s_dealer_" + d.id);
            set_name(b->help2, "m_dealer_" + d.id);
            set_name(b->link, page);
            b->unk140 = (u16)model->pmb;    /* (the layout file of the page it leads to) */
            b->subCount = 0;
            b->subItems = NULL;
            shopAdds.push_back(b);
            WheelPage wp;
            wp.page = page;
            wp.model = kModel;
            wp.first = modelFirst->name;
            wp.wheels = mine;
            wp.dealer = (int)di;
            g_link.pages.push_back(wp);
            g_link.dealers.push_back((int)di);
            printf("PC: wheel add-ons: dealer\\%s: page %s, %u wheels; its button on %s\n", d.folder.c_str(),
                   page.c_str(), (unsigned)mine.size(), kShop);
        }
        if (!shopAdds.empty() && append(own, shop, shopAdds))
            add_sorted(own, &f->pages, &f->count, adds);
        else
            g_link.dealers.clear();         /* (no memory: their pages stay unmade) */
    }
    said = true;
}

/* ---- the layout files ---------------------------------------------------------------- */

void pc_wheel_addons_layout(Merge &m, const char *file)
{
    (void)file;
    garage_pictures(m);
    if (!g_link.set)
        return;
    /* the dealer add-ons' pages first: Falken's records as the file has them */
    if (const MenuPage *model = page_of(m.data, kModel)) {
        std::vector<MenuPage *> adds;
        for (const WheelPage &wp : g_link.pages)
            if (wp.dealer >= 0 && page_of(m.data, wp.page.c_str()) == NULL)
                if (MenuPage *p = dealer_page(m, model, wp))
                    adds.push_back(p);
        add_sorted(m.own, &m.data->pages, &m.data->pageCount, adds);
    }
    if (MenuPage *shop = page_of(m.data, kShop))
        if (!g_link.dealers.empty())
            shop_records(m, shop);
    maker_records(m);
}

/* PC (2026-12-11, ROADMAP 154): every wheel picture of the page - a
 * record of any layer (the shop's makers' pages' and the garage's are in
 * their "hidden" layers) - shown from wheel_thumbs\ where it has the wheel;
 * a wheel it has not keeps the disc's.  Run before the wheel add-ons'
 * records are put in (theirs: wheel_picture). */
void pc_wheel_thumbs_layout(Merge &m, MenuPage *p)
{
    std::string name;
    for (int l = 0; l < p->layerCount; l++) {
        MenuLayer *layer = p->layers[l];
        for (int i = 0; i < layer->itemCount; i++) {
            MenuLayoutItem *it = layer->items[i];
            /* (PC 2026-12-12, ROADMAP 158: the WHEEL rows' records alone.  The
               garage's hidden layer also has a 52 x 52 picture of 205 of the
               US cars' own wheels - am0006 ... - but its list shows the wheels
               bought, all WHEEL rows', and "Normal" is a picture of its own: those
               are never shown, so their wheel_thumbs pictures are not loaded) */
            if (wheel_record_name(it, &name) == NULL)
                continue;
            const PcAddonTexture *t = library_wheel(name);
            if (t != NULL && replace_picture(m, it, t, &m.wheelSets))
                m.wheels++;
        }
    }
}

bool pc_wheel_thumbs_any(void)
{
    return !car_addons::wheel_thumbs_folder().empty();
}

int pc_wheel_thumbs_pictures(void)
{
    return g_002EBD88.getNumOfElements(CARDB_WHEEL);
}

bool pc_wheel_addons_any(void)
{
    return !wa::wheels().empty();
}

int pc_wheel_addons_pictures(void)
{
    return 2 * (int)wa::wheels().size() + 2 * (int)wa::dealers().size();
}
