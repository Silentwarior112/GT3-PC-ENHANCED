/* modscript_list.h - PC (2026-12-02, ROADMAP 114; user: "switching
 * modscripts on and off from the Tools window"): the Tools window's
 * Modscripts page - the engine's modscripts (platform/modscript.h:
 * modscripts\<name>.txt beside its gt3pc_engine.ini), a row each with a
 * check box, as the Mods window's list: ticked, switched on
 * (gt3pc_engine.ini [ModScripts] <name>=on, the key the game and its live
 * editor read); untick, off.  The game builds the modscripts on into its
 * databases at its next start, in their names' order - the list's.
 *
 * Each row: what the modscript does (rows added, rows removed, values) and
 * the lines it has that are not understood; under the list the selected
 * one's head (its comment lines: what the Compare databases page made it
 * of), its tables and those lines.  Double click opens it in the text
 * editor, Open folder the folder in Explorer.  The list is read again each
 * time the page is shown and the window is come back to (a file is parsed
 * again only when it changed). */
#pragma once

#include <windows.h>

#include <string>

namespace modscript_list {

/* The page, a child window of `parent' (the Tools window) for the engine of
 * settings file `ini'; nullptr if it cannot be made. */
HWND create(HWND parent, const std::wstring &ini);
/* The folder and the switches read again (the page shown, the window come
 * back to). */
void refresh();
/* The window's DPI changed (its fonts and layout). */
void dpi_changed(UINT dpi);

} // namespace modscript_list
