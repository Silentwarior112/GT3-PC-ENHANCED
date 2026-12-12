/* tools_window.h - PC (2026-12-02, ROADMAP 114; user: "In the mods window,
 * add a new Tools... button to open a new window that will hold this
 * modscript tool and potentially more things in the future. For the
 * codebase, keep tools that go here in a new unique folder"): the Tools
 * window - a standard Windows window of its own, owned by the launcher's, a
 * tab a tool: Modscripts (modscript_list.h: the engine's modscripts switched
 * on and off - user: "switching modscripts on and off from the Tools
 * window"), Compare databases (modscript_tool.h: a modscript made of two
 * databases' differences), Add-on cars (PC 2026-12-05, ROADMAP 121,
 * addon_cars.h: the engine's add-on cars switched on and off, their dealer
 * pictures drawn by the game), Picture packs (PC 2026-12-06, ROADMAP 126,
 * picture_packs.h), Dealer add-ons (PC 2026-12-07, ROADMAP 128,
 * dealer_addons_page.h).  The tools are src/modtools/'s, each a page of its
 * own.
 *
 * PC (2026-12-08, ROADMAP 135; user: "Integrate the mod folders window as
 * its own tab in one unified window instead of it being the root window. The
 * Tools window becomes the Mods window (its window title)"): the Mods window,
 * which the Play tab's Mods... opens; its first tab Mod folders, the mod
 * manager (src/launcher/mod_manager.h: a window of its own before, whose
 * Tools... opened this one).  docs/launcher.md "The Mods window". */
#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace tools_window {

/* Opens the window (or brings it forward), over the engine of settings file
 * `ini' (gt3pc_engine.ini: its installed versions, disc images and mod
 * folders; its modscripts\).  PC (2026-12-08, ROADMAP 135): data and
 * changed are the Mod folders page's (mod_manager::create): the installed
 * versions' data folders, and the call after each change to the mod folders'
 * list. */
void open(HWND owner, const std::wstring &ini, const std::vector<std::wstring> &data, void (*changed)());
bool is_open();
/* The window's keyboard navigation (Tab, Enter, Esc) from the launcher's
 * message loop: true when the message was its. */
bool filter(MSG &m);

} // namespace tools_window
