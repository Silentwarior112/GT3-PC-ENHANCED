/* wheel_addons_page.h - PC (2026-12-11, ROADMAP 153; user: "another addon
 * system, this is for wheel models.  Addon tab is Wheel add-ons, which
 * contains 2 sub-tabs: Wheels and Dealers.  Overall, a nearly identical
 * framework to the Car Dealer addon system"): the Mods window's Wheel
 * add-ons page.
 *
 * The engine's wheel add-ons (its wheel_addons folder: platform/
 * wheel_addon_files.h) under two sub-tabs, Wheels and Dealers, each a list -
 * a wheel with its dealer (the shop's maker or a dealer add-on that sells
 * it), its id and what keeps the game from showing it; a dealer with its
 * name and how many wheel add-ons name it - ticked when switched on (the
 * settings' [WheelAddons] "<kind>\<folder>=off" when not).  The selected
 * one's preview beside it (dealer_addon_preview.h: its maker's page, the
 * shop's first screen), its details under that: its folder, id or name,
 * page, model files, each picture there or missing with its size against
 * the size the game shows it at, the wheels that name a dealer, its
 * problems.  Open folder: the selected one's (or wheel_addons).
 * PC (2026-12-11, ROADMAP 154; user: "Addon wheels don't need any in-depth
 * customization of the thumbnail, just the single preset and resolution
 * options"): on the Wheels sub-tab a size (52 x 52 times 1 .. 8, or any) and
 * Make wheel.png - the engine's game draws the selected wheel's picture
 * from its wheel_menu model (picture_maker.h, the wheel_thumbs pack's style)
 * into the add-on's folder, asking before it replaces one.
 * docs/launcher.md "The Mods window", docs/modding.md "Wheel add-ons", "The
 * wheels' pictures". */
#pragma once

#include <windows.h>

#include <string>

namespace wheel_addons_page {

/* The page, a child window of `parent' (the Mods window) for the engine of
 * settings file `ini'; nullptr if it cannot be made. */
HWND create(HWND parent, const std::wstring &ini);
/* The folders read again (the page shown, the window come back to). */
void refresh();
/* The window's DPI changed (its fonts and layout). */
void dpi_changed(UINT dpi);

} // namespace wheel_addons_page
