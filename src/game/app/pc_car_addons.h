/* pc_car_addons.h - PC (2026-12-04, ROADMAP 120, no original; user: "an
 * external car addon system, so the game would just have to load addon car
 * data separately while still using the pmb / mbl files in game data at the
 * same time"): the add-on cars (platform/car_addons.h: a folder a car, its
 * modscript, model files, pictures and text) put into the menus as their
 * files are loaded.  docs/modding.md "Car add-on folders".
 *
 * What the menus have of a car, by name (docs/menu_layouts.md; a scan of
 * every layout of the US and JP discs and of the GT3 Concept data found no
 * other picture of a car the game asks for: the rest is the 3D model, the
 * car icon drawn from it and the database's texts.  The 52 x 52 pictures
 * named by model codes in hm/hm_wheel's "hidden" layer are never shown - a
 * garage car's own wheel has no name there and gets "default_wheel"):
 *
 *   the link file (menu/gt_mode.mbl, T241): a dealer's page lists its cars,
 *       a button each - its name the car's label, its two layers shown
 *       while it is focused, "set_car_code", the dealer's car page;
 *   the dealer's page (menu/<country>/gt_mode<n>.pmb, T229): a page item of
 *       the car's label, the button's picture (51 x 27, its "active" copy
 *       the highlight); a layer with the scrolling text, the name logo
 *       (drawn 256 x 80) and the price object "<label>_price"; a layer with
 *       the dealer's full-screen picture of the car (640 x 448);
 *   the car pages - the dealer's "..._car" page, the garage's hm/hm_car and
 *       hm/hm_car_trade: the name logo (320 x 100), an item of the layer
 *       "hidden" named by the car (CAR.ShortName), which "car_logo" places
 *       (a dealer's car page gets the logos of the add-on cars it sells,
 *       the garage's pages every add-on car's);
 *   the arcade mode's car choice (ar/select_car, ar/select_car_2p): in
 *       "hidden", the logo by the car's name and "<name>_mini" (51 x 27).
 *
 * The loaded files are relocated in place and searched by name (sorted
 * pointer lists, binary searches), so an add-on car's records are new
 * records beside the file's, each a copy of a record of a stock car on the
 * same page (its place, flags, colours, font) with the add-on's name, text
 * and picture; the lists that hold them are new lists.  Nothing of the file
 * moves and nothing on the disk changes; the records live as long as the
 * loaded file (freed with it).  The pictures are texture sets built from
 * the PNG files (pc_car_addon_image.h), entries added at the end of the
 * file's texture table.
 *
 * The dealer: addon.txt's Dealer (a page of the link file - "cd/cd_jpn_mazda",
 * "cd_jpn_mazda" or "mazda" - or "none"), else the page whose cars have the
 * add-on car's brand (CAR.Brand), else its maker (CAR.Maker: a tuner's car
 * at its maker's dealer); none for a car whose ShopFlags bit 0 says "not
 * sold by the dealer".  A car without a dealer page gets no button (it can
 * still be a prize, an arcade car, a garage car of a save).
 *
 * A text takes the style of the dealer's page (the first car's text record:
 * the US disc scrolls a description, the GT3 Concept data shows a short
 * centred name).  A few one-car dealers keep their car's text in the page's
 * default layer, on the screen whatever is focused (Fiat, Lister ...): with
 * an add-on car on such a page the text moves to its car's layer
 * (text_to_car_layer), or it would show under the add-on car's.
 *
 * The licence tests' cars (PC 2026-12-05, ROADMAP 121; user: "a full library
 * of car thumbnails at higher resolution to replace the ones found in the
 * license center: (Side profile of the car, front facing left)"): the
 * licence centre's pages (menu/<country>/gt_mode401.pmb, lc/lc_b ...) show
 * each test's car as a picture of 72 x 32, "license_car_pict<n>" in the
 * test's layer.  With a folder car_thumbs\ beside the engine's settings
 * file (platform/car_addons.h thumbs_folder), a test's picture is the
 * folder's PNG of its car - <model>.<n>.png, the model in its colour number
 * n, else <model>.png - drawn from the PNG's own pixels
 * (pc_hires_picture.h); a car the folder does not have keeps the disc's
 * picture.  The pictures are made by the game itself (pc_car_pictures.h;
 * PC 2026-12-06: the launcher's Tools window, Picture packs tab, in place of
 * tools/carthumbs); docs/modding.md "The licence tests' car pictures".
 *
 * The cars' small pictures (PC 2026-12-06, ROADMAP 126; user: "I want
 * another texture replacement pack just like car_thumbs, but these are the
 * car_mini ones that the car addon tool makes"): the dealer's buttons (a
 * page item named by the car's label, 51 x 27, and its highlight) and the
 * arcade's car choice ("<car>_mini" in "hidden") - the only places the
 * three data sets show them.  With a folder car_mini\ beside the engine's
 * settings file (platform/car_addons.h mini_folder), a car's is the
 * folder's <model>.png, its model in its first colour on the dealers' grey
 * (the small picture's style, PC_CARPIC_MINI), else the disc's; an add-on
 * car's is its own mini.png, else the folder's.  docs/modding.md "The
 * cars' small pictures".
 *
 * Tested: docs/modding.md "Car add-on folders" has the recipe (a scratch
 * engine folder, an add-on copied from a stock car, the dealer, the garage
 * and the arcade's car choice drawn off screen, races in the three lights). */
#ifndef GAME_APP_PC_CAR_ADDONS_H
#define GAME_APP_PC_CAR_ADDONS_H

#include "game/game.h"

#include <vector>

namespace gt2k_menu {
struct LinkFile;                            /* T241 / T242 */
struct MenuLayoutData;                      /* T229 */
}

/* LinkManager::load / unload (T241): the add-on cars' buttons into the
 * dealers' pages of the link file just relocated; and their records freed,
 * before the file is. */
void pc_car_addons_links_loaded(const char *file, gt2k_menu::LinkFile *data);
void pc_car_addons_links_unload(gt2k_menu::LinkFile *data);

/* PageLayout::readFile / unloadFile (T229): the add-on cars' items, layers
 * and textures into the layout file just relocated; and their records
 * freed, before the file is. */
void pc_car_addons_layout_loaded(const char *file, gt2k_menu::MenuLayoutData *data);
void pc_car_addons_layout_unload(gt2k_menu::MenuLayoutData *data);

/* PC (2026-12-05, ROADMAP 121): the car of licence test `test' ("L0B0001")
 * as the game sets it up (run_license_test, T053): entry car 0 of the test's
 * race record - entry car 1 in the UK when car 0 is not sold there - in the
 * record's colour for it.  False when the databases have no such test or
 * car.  (The licence centre's picture of the test, above, and the picture
 * maker's lists, pc_car_pictures.h.) */
class CarEquipments;                        /* T482 */
bool pc_license_test_car(const char *test, CarEquipments *car);

/* PC (2026-12-06, ROADMAP 124; user: "Use the price for arcade mode then"):
 * the arcade mode's car lists (the product config's `cars', built from its
 * database: pc_product_config.cpp, the car database loaded by then) - each
 * row an add-on's modscript adds ("+ cars CLASS_C/<car>") moved beside its
 * class's car of the same unlock level whose price is nearest, as at the
 * dealer (after it when the add-on costs as much or more); a row whose After
 * names a row of its own class stays where After put it.  docs/modding.md
 * "Its place in the arcade mode". */
namespace gcftables {
struct Car;
}
void pc_car_addons_arcade_order(std::vector<gcftables::Car> *cars);

/* (One more place knows of the add-ons: Car::setWheel, T212.  A garage car
 * on its own wheels is shown with "menu/wheel/<model>" over its model
 * file's wheel part; an add-on may bring no such file - its model has the
 * wheel - and the car view would wait for the file for ever: without the
 * file the model's own wheel stays.  PC 2026-12-06: an add-on's
 * wheel_menu\<model> and wheel_race\<model> are that file, as a disc car's:
 * platform/car_addon_files.h kModelFolders.) */

#endif /* GAME_APP_PC_CAR_ADDONS_H */
