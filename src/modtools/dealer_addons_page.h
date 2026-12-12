/* dealer_addons_page.h - PC (2026-12-07, ROADMAP 128; user: "This will be
 * another tab in the tools menu", then chose "List and check"): the Tools
 * window's Dealer add-ons page.
 *
 * The engine's dealer add-ons (its dealer_addons folder: platform/
 * dealer_addon_files.h) in a list - each region, dealer (maker) and
 * sub-tuner with its name, its region, how many add-on cars name it and
 * what keeps the game from showing it - ticked when switched on (the
 * settings' [DealerAddons] "<kind>\<folder>=off" when not).  The selected
 * one's details under it: its folder, name, pages or brand number, each
 * picture there or missing with its size against the size the game shows it
 * at, its texts, the add-on cars that name it (addon.txt's Dealer / Tuner,
 * as the game matches them: letters and digits, case and accents aside) or
 * a region's dealers, and its problems.  Open folder: the selected one's (or
 * dealer_addons).  docs/launcher.md "The Mods window", docs/modding.md
 * "Dealer add-ons". */
#pragma once

#include <windows.h>

#include <string>

namespace dealer_addons_page {

/* The page, a child window of `parent' (the Tools window) for the engine of
 * settings file `ini'; nullptr if it cannot be made. */
HWND create(HWND parent, const std::wstring &ini);
/* The folders read again (the page shown, the window come back to). */
void refresh();
/* The window's DPI changed (its fonts and layout). */
void dpi_changed(UINT dpi);

} // namespace dealer_addons_page
