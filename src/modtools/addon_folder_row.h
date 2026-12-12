/* addon_folder_row.h - PC (2026-12-09, no original; user: "Add-on cars /
 * dealers folder location: User needs a setting to change the folder. Use
 * case is when using an alternative engine, user may simply be able to use
 * the main engine's addon folders. The default is the current engine's
 * directory, give an option to switch to a custom dir"): the Mods window's
 * row for where the engine's add-ons are ([Addons] Folder of its
 * gt3pc_engine.ini: platform/addon_folders.h) - on the Add-on cars tab and
 * the Dealer add-ons tab, one setting for both.
 *
 *     Add-ons folder:  [This engine's folder | Another folder]  <the folder>  [Browse...]
 *
 * Another folder asks for one (Browse... too): the folder that holds
 * car_addons\ and dealer_addons\ - another engine's folder; a car_addons or
 * dealer_addons folder picked is taken as its parent.  This engine's folder
 * removes the key. */
#pragma once

#include <windows.h>

#include <string>

namespace addon_folder_row {

struct Row {
    HWND label = nullptr, mode = nullptr, path = nullptr, browse = nullptr;
    int idMode = 0, idBrowse = 0;
    std::wstring ini;
};

/* Its controls made in `parent' (ids: the mode combo's, Browse's). */
void create(Row &r, HWND parent, const std::wstring &ini, int idMode, int idBrowse);
/* Its height at `dpi'. */
int height(UINT dpi);
/* Placed at x, y, w wide (the label as wide as `labelW', 0: its text's). */
void place(Row &r, int x, int y, int w, int labelW, UINT dpi);
/* The setting shown again (another tab may have changed it). */
void show(Row &r);
/* A WM_COMMAND of the page: true when it was the row's and the folder
 * changed (the page reads its add-ons again); *message: what the status line
 * says ("" none). */
bool command(Row &r, int id, int code, std::wstring *message);
/* The folder holding car_addons\ and dealer_addons\ now, with '\'. */
std::wstring base(const Row &r);

} // namespace addon_folder_row
