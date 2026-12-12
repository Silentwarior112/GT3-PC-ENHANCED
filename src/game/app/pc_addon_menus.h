/* pc_addon_menus.h - PC (2026-12-07, ROADMAP 128, no original): the records
 * the add-ons put into a loaded menu file - new records beside the file's,
 * the lists that hold them new lists, all freed with the file - shared by
 * the add-on cars (pc_car_addons.cpp, where they are defined) and the dealer
 * add-ons (pc_dealer_addons.cpp).  pc_car_addons.h has the why. */
#ifndef GAME_APP_PC_ADDON_MENUS_H
#define GAME_APP_PC_ADDON_MENUS_H

#include "game/app/pc_car_addon_image.h"
#include "game/menu/framework/T229_page_layout.h"      /* the layout's records, the searches */
#include "game/menu/framework/T213_menu_texture.h"     /* MenuTexture, MenuUV */
#include "game/menu/framework/T241_link_manager.h"     /* LinkPage */
#include "game/menu/framework/T244_button_data.h"      /* ButtonData */
#include "game/menu/framework/menu_links_internal.h"   /* LinkFile */
#include "platform/car_addons.h"                /* car_addons::Text */

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace pc_addon_menus {

using namespace gt2k_menu;

/* The blocks made for one loaded file (freed with it). */
struct Blocks {
    std::vector<void *> list;
};

/* `bytes' zeroed, owned by `own'; NULL (said) without memory. */
void *take(Blocks &own, size_t bytes);

/* The names' order of the files' lists: the binary searches' (T229
 * find_item, T241 bsearch_page: signed characters). */
int name_cmp(const char *a, const char *b);

/* A record's name (0x40 bytes). */
void set_name(char *dst, const std::string &name);

/* `adds' into the name-sorted list *list of *count records: a new list (the
 * file's own stays where it is, unused).  false, nothing changed, without
 * memory. */
template <class T> bool add_sorted(Blocks &own, T ***list, int *count, std::vector<T *> &adds)
{
    if (adds.empty())
        return true;
    std::sort(adds.begin(), adds.end(), [](const T *a, const T *b) { return name_cmp(a->name, b->name) < 0; });
    T **out = (T **)take(own, sizeof(T *) * ((size_t)*count + adds.size()));
    if (out == NULL)
        return false;
    int i = 0, n = 0;
    size_t j = 0;
    while (i < *count || j < adds.size()) {
        if (j >= adds.size() || (i < *count && name_cmp((*list)[i]->name, adds[j]->name) <= 0))
            out[n++] = (*list)[i++];
        else
            out[n++] = adds[j++];
    }
    *list = out;
    *count = n;
    return true;
}

/* A layout file being added to. */
struct Merge {
    MenuLayoutData *data;
    Blocks own;
    MenuTexture *table;                     /* the file's texture table with room for the add-ons' (NULL: not yet) */
    int room;
    int expect;                             /* the entries the add-ons may add (the table's first room) */
    std::map<const Tex1Image *, int> index; /* a set's entry in the table */
    int items, layers;                      /* what was added (the log) */
    int licence, licenceSets;               /* PC (2026-12-05): the licence tests' pictures replaced, their sets */
    int minis, miniSets;                    /* PC (2026-12-06, ROADMAP 126): the small pictures replaced, their sets */
    int dealers, dealerSets, dealerLogos;   /* PC (2026-12-08, ROADMAP 131): the dealers' pictures replaced, their
                                               sets, the logos moved */
    int wheels = 0, wheelSets = 0;          /* PC (2026-12-11, ROADMAP 154): the wheels' pictures replaced, their sets */
};

/* The entry of the add-on picture `t' in the file's texture table (added at
 * its end; -1 without memory). */
int texture_index(Merge &m, const PcAddonTexture *t);

/* A record of the file `it' shows the picture `t' in place of its own: a
 * new texture record for it, the whole set (Item::setUVExtents), not packed;
 * *sets counts the sets added to the table.  false (the record as it was)
 * without memory.  (PC 2026-12-11, ROADMAP 154: shared - pc_car_addons.cpp's
 * before - for the wheels' pictures, pc_wheel_addons.cpp.) */
bool replace_picture(Merge &m, MenuLayoutItem *it, const PcAddonTexture *t, int *sets);

/* A copy of the record `from' named `name'.  A textured one: with the add-on
 * picture `t' (whole, not packed), or without a picture (t NULL) - unless
 * `keep', which leaves the record's own picture.  The copy has no "active"
 * record. */
MenuLayoutItem *clone(Merge &m, const MenuLayoutItem *from, const std::string &name, const PcAddonTexture *t,
                      bool keep = false);

/* A copy of the text record `from' named `name' with the text `bytes' (a
 * layout's text: car_addons::game_text); NULL without memory. */
MenuLayoutItem *clone_text(Merge &m, const MenuLayoutItem *from, const std::string &name, const std::string &bytes);

/* The hook of an object record ("": none). */
const char *hook_of(const MenuLayoutItem *it);

/* The menus' language is Japanese (their texts EUC-JP). */
bool menus_japanese();

/* A text of `texts' in the menus' language (else the one without a
 * language), as a layout holds a text, with the originals' gap at its end
 * ("": none). */
std::string menu_text(const std::vector<car_addons::Text> &texts);

/* A page of the file by name (NULL: none). */
MenuPage *page_of(MenuLayoutData *data, const char *name);

} // namespace pc_addon_menus

#endif /* GAME_APP_PC_ADDON_MENUS_H */
