/* pc_wheel_addons.h - PC (2026-12-11, ROADMAP 153, no original; user:
 * "another addon system, this is for wheel models.  Addon tab is Wheel
 * add-ons, which contains 2 sub-tabs: Wheels and Dealers.  Overall, a nearly
 * identical framework to the Car Dealer addon system"): the wheel add-ons
 * (platform/wheel_addons.h: wheel_addons\wheel, dealer) put into the menus as
 * their files are loaded, beside the add-on cars and the dealer add-ons
 * (pc_car_addons.cpp calls this).  docs/modding.md "Wheel add-ons".
 *
 * The wheel shop's menus (menu/gt_mode.mbl; the layout menu/<country>/
 * gt_mode610.pmb, the same on every disc):
 *
 *   at/ws/ws            the makers: a button each (its picture the maker's
 *                       name, 100 x 26) in a strip that scrolls, two layers
 *                       each while it is focused - "m_<n>" its logo (480 x
 *                       144), "s_<n>" its name under the strip;
 *   at/ws/ws_<maker>    a maker's wheels: a button each ("<wheel>_link",
 *                       exec set_focus_wheel_code, link 00cmn/ws_buy_sure;
 *                       its record a 52 x 52 frame) in a strip that scrolls
 *                       (T208 WheelShopButtonList), each drawn with the
 *                       picture "<wheel>" of the page's layer "hidden"; the
 *                       default layer the maker's name ("maker_name"), the
 *                       price, the car (its wheels the focused one's).
 *
 * A wheel add-on sold by one of the shop's makers gets a button after that
 * maker's own (a copy of its first wheel's) and its picture (wheel.png) in
 * the page's hidden layer.  A dealer add-on gets a button after the nine on
 * at/ws/ws (a copy of the last one's: its button.png, its logo.png, its
 * name) and its own page "at/ws/ws_addon_<id>" made from Falken's
 * (at/ws/ws_falken: two wheels, the smallest page) - its name in place of
 * Falken's, its wheels' buttons and pictures in place of Falken's.  The
 * garage's wheels (hm/hm_wheel, gt_mode2: T224, the same hidden pictures by
 * the wheels' names) get every wheel add-on's picture. */
#ifndef GAME_APP_PC_WHEEL_ADDONS_H
#define GAME_APP_PC_WHEEL_ADDONS_H

/* (after pc_addon_menus.h: pc_addon_menus::Blocks, Merge) */
#ifdef GAME_APP_PC_ADDON_MENUS_H
/* The wheel shop's link file (the one with at/ws/ws; the others leave the
 * state as it is): the add-on wheels' buttons, the dealer add-ons' pages and
 * buttons - blocks owned by `own'. */
void pc_wheel_addons_link_pages(gt2k_menu::LinkFile *f, pc_addon_menus::Blocks &own);
/* A layout file: the records of what the link file got (the shop's file)
 * and the garage's pictures. */
void pc_wheel_addons_layout(pc_addon_menus::Merge &m, const char *file);
/* PC (2026-12-11, ROADMAP 154): a page of a layout file - its records of
 * the wheels' pictures (52 x 52, named by a WHEEL row: the shop's makers'
 * pages' and the garage's, in their "hidden" layers) shown from
 * wheel_thumbs\<wheel>.png where it has the wheel (m.wheels, m.wheelSets
 * count them).  Before pc_wheel_addons_layout: the file's own records. */
void pc_wheel_thumbs_layout(pc_addon_menus::Merge &m, gt2k_menu::MenuPage *p);
#endif

/* There are wheel add-ons for the menus; the pictures they may add to a
 * layout file's texture table. */
bool pc_wheel_addons_any(void);
int pc_wheel_addons_pictures(void);

/* PC (2026-12-11, ROADMAP 154; user: "the same thumbnail replacement
 * framework for the wheels just like car_mini"): the wheels' pictures - the
 * wheel shop's and the garage's, 52 x 52 on the discs - from the folder
 * wheel_thumbs\ beside the engine's settings (platform/car_addons.h
 * wheel_thumbs_folder: <wheel>.png, a wheel by its WHEEL row's Filename; the
 * launcher's Mods window makes them, Picture packs).  A wheel add-on without
 * its own wheel.png shows wheel_thumbs\'s picture of it.  There is the
 * folder; the pictures it may add to a layout file's texture table. */
bool pc_wheel_thumbs_any(void);
int pc_wheel_thumbs_pictures(void);

#endif /* GAME_APP_PC_WHEEL_ADDONS_H */
