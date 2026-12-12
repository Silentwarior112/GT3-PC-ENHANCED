/* addon_cars.h - PC (2026-12-05, ROADMAP 121; user: "Launcher: Addon cars get
 * a tab inside the Tools... menu.  Need a system to automatically generate
 * mini.png and dealer.png.  In the Addon cars tab, should have a button to
 * generate mini.png, and a separate button for dealer.png.  GT3 follows a few
 * template styles for all cars in the dealer, the tool should let the user
 * pick one of those template styles.  Then the user can pick an rgb value
 * for the background.  This dealer image maker will require rendering the
 * models in the tool's window. ... the user should be able to specify the
 * resolution they want the image saved at"): the Tools window's Add-on cars
 * page.
 *
 * The list: the engine's add-on cars (platform/car_addons.h: the folders of
 * car_addons\ beside its gt3pc_engine.ini), a row each with a check box as
 * the Modscripts page's - ticked, switched on ([CarAddons] <folder>=on / off,
 * the key the game reads at its start) - the car it adds, the pictures it
 * has and what is missing.
 *
 * The pictures of the selected one: its dealer picture (dealer.png) in one
 * of the eight styles the discs' own dealer pictures follow, and the small
 * picture of the dealers' car lists (mini.png), each over a background colour
 * (red, green, blue) and at a size of the user's choice (the discs' own,
 * multiples of it, or any width and height), the car in one of its own
 * colours (the styles with two cars: a second one).  The page shows them as
 * they will be - drawn by the engine's game itself, started unseen for that
 * (picture_maker.h) - again whenever a choice changes; Make dealer.png and
 * Make mini.png write the files into the add-on's folder, asking before one
 * that is there is replaced.  docs/launcher.md "The Mods window". */
#pragma once

#include <windows.h>

#include <string>

namespace addon_cars {

/* The page, a child window of `parent' (the Tools window) for the engine of
 * settings file `ini'; nullptr if it cannot be made. */
HWND create(HWND parent, const std::wstring &ini);
/* The folders and the switches read again (the page shown, the window come
 * back to). */
void refresh();
/* The page is the one shown (its pictures are drawn), or no more. */
void show(bool shown);
/* The window's DPI changed (its fonts and layout). */
void dpi_changed(UINT dpi);
/* PC (2026-12-07, ROADMAP 130): the page's height its controls need (the
 * list at its smallest), in pixels at the page's DPI - the Tools window's
 * smallest height. */
int min_height();

} // namespace addon_cars
