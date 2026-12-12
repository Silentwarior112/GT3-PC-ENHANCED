/* modscript_tool.h - PC (2026-12-02, ROADMAP 114; user: "Need a way for
 * modders to diff their databases against the original ... this will be a
 * mod tool externally in the launcher"): the Tools window's Compare
 * databases page (the modscripts made are switched on on its Modscripts
 * page, modscript_list.h).
 *
 * Two sources (db_source.h: an installed version, a disc image, a mod
 * folder, any folder) - the original and the modded data - and a region:
 * Compare reads their databases (the region's car database, the colours and
 * race modes, the product config, the texts) and lists every difference
 * (db_compare.h): a row added, a row removed, a row's values changed.  Show:
 * only the rows whose table or name has the text typed (a car's label:
 * its rows, by the names GT3 gives them), with "With the rows they use" also
 * the rows those name (a car's parts, colours ...).  Save as modscript...
 * writes the rows shown as a modscript (platform/modscript.h), by default
 * into the engine's modscripts\ - the whole difference, or an add-on of a
 * few cars - and checks it: the original with it must have those rows as the
 * modded data has them, and every row it names must be in one of the two.
 * The selected row is shown under the list as the modscript writes it.
 *
 * The comparison runs on a thread of its own; the page stays usable. */
#pragma once

#include <windows.h>

#include <string>

namespace modscript_tool {

/* The page, a child window of `parent' (the Tools window) for the engine of
 * settings file `ini'; nullptr if it cannot be made. */
HWND create(HWND parent, const std::wstring &ini);
/* The window's DPI changed (its fonts and layout). */
void dpi_changed(UINT dpi);

} // namespace modscript_tool
