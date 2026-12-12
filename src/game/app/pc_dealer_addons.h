/* pc_dealer_addons.h - PC (2026-12-07, ROADMAP 128, no original; user:
 * "Next the external dealership addon system ... 1. addon regions in the
 * initial screen of the dealerhip menu ... 2. Add a dealer to a region ...
 * 3. Add addon cars to the addon dealers"): the dealer add-ons
 * (platform/dealer_addons.h: dealer_addons\region, maker, subtuner) put into
 * the menus as their files are loaded, beside the add-on cars
 * (pc_car_addons.h, which calls this).  docs/modding.md "Dealer add-ons".
 *
 * The dealers' menus (menu/gt_mode.mbl; the layouts menu/<country>/
 * gt_mode<n>.pmb; docs/menu_layouts.md):
 *
 *   cd/cd               the regions: a button each (its picture the region's
 *                       name; a flag beside it in the page's default layer),
 *                       a layer each with the line of its makers' names that
 *                       scrolls beside it while it is focused;
 *   cd/cd_<region>      a region's dealers (gt_mode301): a button each (the
 *                       dealer's emblem), its two layers - the backdrop; the
 *                       logo, the name and the scrolling text;
 *   cd/cd_<region>_<maker>, ..._car   a dealer's cars and its car page (the
 *                       dealer's own layout file, gt_mode3xx).
 *
 * A dealer add-on (a maker) gets its own two pages, "cd/cd_dealer_<id>" and
 * "cd/cd_dealer_<id>_car", made from the Gillet dealer's (cd/cd_bel_gillet,
 * a dealer of one car on all three discs: its layout file, its records) when
 * an add-on car names it (addon.txt's Dealer; pc_car_addons.cpp sells the
 * car there, by price) - a dealer no car names is not shown.  Its button,
 * backdrop, logo, name and text go into its region's page: a region of the
 * game's (cd/cd_itl: the page's own first dealer's records the model), or
 * an add-on region's own page "cd/cd_region_<id>" (made from Belgium's,
 * cd/cd_bel: its flag the region's).  Its name goes at the end of its
 * region's line of makers (in capitals where that line is).
 *
 * An add-on region with a dealer to show gets a button on cd/cd after the
 * game's regions.  The first screen has room for the game's eight, so with
 * add-on regions it becomes a list that scrolls (its eight rows' room, an
 * object "menu" - T211 createButtonList: a ButtonList that places its
 * buttons and clips them - with no room between the rows,
 * pc_menu_list_spacing), and as the flags of the default layer would stay
 * where they are, each row's flag and name become one picture: the discs'
 * own two pictures decoded and put side by side (or the add-on's flag.png
 * and name.png), the name tinted as the record's colours tint it - two
 * pictures a row, the row's and its focused copy's, the record's colours
 * then left out.  The line of makers follows its row (pc_menu_help_item).
 * GT3 Concept's hidden ninth region (a button far off the screen) keeps its
 * place in the list and takes no room in it.
 *
 * A sub-tuner: its brand number (platform/dealer_addons.h; the cars that
 * name it get it, platform/car_addons.cpp) has its name (getBrandName, T482:
 * pc_dealer_addons_brand_name), and the tune shop's page - the one with the
 * object "tuner_logo", which shows the item of the ridden car's brand name
 * from the layer "hidden" (T036 make_tuner_logo) - gets its logo there. */
#ifndef GAME_APP_PC_DEALER_ADDONS_H
#define GAME_APP_PC_DEALER_ADDONS_H

#include "game/game.h"

#include <cstdint>
#include <vector>

namespace gt2k_menu {
struct MenuLayoutItem;                      /* T229 */
struct MenuLayoutData;                      /* T229 */
struct MenuLayer;                           /* T229 */
class ButtonList;                           /* T244 */
class Item;                                 /* T213 */
}

/* PC (2026-12-08, ROADMAP 131): the picture a record of the layout file
 * `data' shows - its part of its texture, decoded as Item::setTexture reads
 * it (the dealer add-ons' own decode_record) - as w x h pixels, 0xAABBGGRR
 * with the GS's alpha (0 .. 0x80), rows top down; false: none.  (The car
 * pictures' helper: a dealer's car logo for the launcher.) */
bool pc_layout_record_pixels(const gt2k_menu::MenuLayoutData *data, const gt2k_menu::MenuLayoutItem *it,
                             std::vector<uint32_t> *px, int *w, int *h);

/* PageManager::createButtonList (T211): the room between the buttons of the
 * list placed in `rect' (the page's object "menu"): `spacing' (4), or none
 * for the regions' list made to scroll. */
f32 pc_menu_list_spacing(const gt2k_menu::MenuLayoutItem *rect, f32 spacing);

/* ButtonList::showHelpLayer (T244): an item of the help layer `layer' just
 * made for the focused button - in the regions' list made to scroll, the
 * line of makers moved to where its row is shown. */
void pc_menu_help_item(gt2k_menu::ButtonList *list, gt2k_menu::MenuLayer *layer, gt2k_menu::Item *item);

/* CarEquipments::getBrandName (T482): the name of brand `brand' past the
 * game's names - a sub-tuner add-on's ("subtuner_<id>"); NULL: none. */
const char *pc_dealer_addons_brand_name(int brand);

#ifdef GAME_APP_PC_ADDON_MENUS_H
/* ---- for pc_car_addons.cpp ------------------------------------------------------------- */

namespace dealer_addons {
struct Dealer;
}

/* A dealer add-on as a dealer of the link file: its pages-to-be. */
struct PcAddonDealer {
    const dealer_addons::Dealer *addon;
    std::string page, carPage;              /* "cd/cd_dealer_<id>", "..._car" */
    const gt2k_menu::LinkPage *model;       /* the template's dealer page (its first car: the cars' model) */
    const gt2k_menu::ButtonData *first;     /* that car's button */
};

/* The dealer add-ons that can be shown in the link file `f' (its template
 * pages there, their regions' pages there or theirs to be).  Said in the
 * log once. */
std::vector<PcAddonDealer> pc_dealer_addons_link_dealers(gt2k_menu::LinkFile *f);

/* The dealer add-on a car's Dealer names (its Name or folder's, letters
 * and digits, case aside): its index in `dealers'; -1 none. */
int pc_dealer_addons_named(const std::vector<PcAddonDealer> &dealers, const std::string &name);

/* The pages of the dealer add-ons that sell cars - buttons[i] the car
 * buttons of dealers[i], in their order (none: not shown) - and of their
 * regions, their buttons on their regions' pages and cd/cd, into `f'. */
void pc_dealer_addons_link_pages(gt2k_menu::LinkFile *f, pc_addon_menus::Blocks &own,
                                 const std::vector<PcAddonDealer> &dealers,
                                 const std::vector<std::vector<gt2k_menu::ButtonData *>> &buttons);

/* The layout file just loaded: the dealer add-ons' pages and records in it
 * (before the add-on cars' go into its pages). */
void pc_dealer_addons_layout(pc_addon_menus::Merge &m, const char *file);
/* A page pc_dealer_addons_layout made: the page whose records its add-on
 * cars copy (NULL: none such, the page's own). */
const char *pc_dealer_addons_model_page(const char *page);
/* The layout file is unloaded (its records' registrations dropped). */
void pc_dealer_addons_layout_unload(const gt2k_menu::MenuLayoutData *data);
#endif

#endif /* GAME_APP_PC_DEALER_ADDONS_H */
