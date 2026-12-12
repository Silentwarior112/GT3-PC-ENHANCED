/* pc_race_list.h - PC (ROADMAP 35, no original): the pre-race menu's list
 * of every car of a race of more than 6.
 *
 * The short menu's pre-race pages (qm_gt_event: "RACE MENU", and
 * qm_gt_event_champ: "CHAMPIONSHIP MENU"; the pages that show the laps,
 * hook "qm_laps") list 6 rows: position number boxes, the car names
 * (qm_list_car_name1..6) and the times (qm_list_time1..6) or points
 * (qm_pt1..6) of ShortMenuArgs::list.  While ShortMenuArgs::allCount > 6
 * (a race of up to PC_RACE_CARS_MAX cars) those 6 rows show 6 lines of
 * ShortMenuArgs::all from an offset, which Up / Down (not used by these
 * pages) move: each row's own items (number box, name, time / points) take
 * that car's texts, so the page looks as it does with 6 cars.  (PC
 * 2026-12-03, ROADMAP 116: before, an opaque box of our own covered the
 * rows and showed the lines over them.)  The race results
 * (result_list_by_rank, allCount 0) and the licence menus (one car) never
 * scroll. */
#ifndef GAME_MENU_RACE_MENU_PC_RACE_LIST_H
#define GAME_MENU_RACE_MENU_PC_RACE_LIST_H

#include "game/game.h"
#include <stddef.h>

namespace gt2k_menu {
class PageLayout;                           /* T229 (pointers only) */
class Object;                               /* T220 */
class Item;                                 /* T213 */
class MenuControl;                          /* T214 */
struct MenuLayoutItem;                      /* T229 */
}

/* The column of a hooked row item. */
enum {
    PC_RACE_LIST_NAME   = 0,                /* qm_list_car_name: the car's name */
    PC_RACE_LIST_TIME   = 1,                /* qm_list_time: its time */
    PC_RACE_LIST_POINTS = 2                 /* qm_pt: its points */
};

/* From the row hooks (T113), after their text is made: item is the hooked
 * layout item of row `row' (0..5, the hook's p8), made the Item the hook
 * made of it (not attached yet: it gets the texts of the car shown in the
 * row at once), parent the object the page is built under.  The first row
 * of a pre-race page whose race has more than 6 cars makes the list (an
 * object attached to parent that draws nothing); every row gives it its
 * items. */
void pc_race_list_row(gt2k_menu::PageLayout *layout, gt2k_menu::Object *parent,
                      gt2k_menu::MenuLayoutItem *item, gt2k_menu::Item *made, int column, int row);
/* Once a frame of the short menu (ShortmenuControl::mainLoop, after the
 * page's input): Up / Down (the pad's auto-repeated directions) scroll the
 * rows by one car while the list is shown on the base page (popupLevel 0). */
void pc_race_list_input(const gt2k_menu::MenuControl *pad, int popupLevel);
/* PC (2026-12-01, ROADMAP 113 phase 4): the list's state (its object) -
 * each co-op player's own (game/app/pc_coop_menus.cpp swaps it with their
 * menus' state: both players' pre-race menus run at once). */
void *pc_race_list_state(size_t *size);
/* Debug / tests (PC 2026-12-03): the offset and each row's texts as the
 * page's Items show them ("row r: [number]xN name | time", "(hl)" for the
 * highlight colour), or "no list".  Reads the Items from the caller's
 * thread: call it while no scroll is pending (the render thread sets the
 * texts one frame after a scroll). */
void pc_race_list_debug_text(char *out, size_t size);

#endif /* GAME_MENU_RACE_MENU_PC_RACE_LIST_H */
