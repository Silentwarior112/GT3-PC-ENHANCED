/* picture_packs.h - PC (2026-12-06, ROADMAP 126; user: "I want another
 * texture replacement pack just like car_thumbs, but these are the car_mini
 * ones that the car addon tool makes.  I want the launcher's tools.. menu to
 * have a tab to cache the car_thumbs and car_mini image replacements, the
 * python tool is then replaced by this implementation"): the Tools window's
 * Picture packs page.
 *
 * Two packs of the game's car pictures, drawn again by the engine's game
 * itself (picture_maker.h) from the cars' models at a size of the user's
 * choice - the folders the game shows in place of the discs' pictures when
 * they are beside its gt3pc_engine.ini (game/app/pc_car_addons.h):
 *
 *   car_thumbs\  the licence centre's cars: <model>.png, the side, front to
 *                the left, no background (the style PC_CARPIC_THUMB), and
 *                <model>.<n>.png for a licence test's car in its colour n;
 *   car_mini\    the dealers' buttons and the arcade mode's car choice:
 *                <model>.png, the small picture's style (PC_CARPIC_MINI,
 *                the add-on tab's mini.png) on the dealers' grey.
 *
 * The page: the game version the pictures are drawn from (the engine's
 * installed versions and its disc images' folders: --data), each pack ticked
 * or not with its size (the discs' own times 1 .. 8, or any width and
 * height), the folder they go into (the engine's own first), Make pictures /
 * Stop, how far it is and what the game said.  A run starts the game,
 * asks it for its cars and its licence tests' cars - with the engine's
 * modscripts and add-on cars, as it has them - and draws every model of
 * the list once (its first colour) and every test's car in the test's
 * colour; a picture that is there at the size asked for is left alone (or
 * drawn again, ticked so), one of another size is drawn again.  This was
 * tools/carthumbs/carthumbs.py's (2026-12-05), which it replaces.
 * docs/launcher.md "The Mods window", docs/modding.md "The licence tests'
 * car pictures", "The cars' small pictures".
 *
 * PC (2026-12-08, ROADMAP 131): a third pack, car_dealerbg\ - the dealers'
 * car pages' pictures (640 x 448 on the discs): <model>.png in the style,
 * colours and background the car's settings say (dealer_presets.h: the
 * disc's own picture of the model, a style of the discs' for any other, or
 * the user's), <model>.txt beside it with the place of the car's logo and
 * those settings (a picture whose .txt says the same is left alone).  Its
 * cars, a row each, beside the packs' controls (dealer_cars.h): Automatic,
 * or Manual with the Add-on cars tab's controls; the picture of the one
 * selected as the game shows it.  The version list also has the engine's
 * data-only folders (install::extractions: data_gt3c ...).  docs/modding.md
 * "The dealers' car pictures", "The dealer pictures' settings".
 *
 * PC (2026-12-11, ROADMAP 154; user: "the same thumbnail replacement
 * framework for the wheels just like car_mini ... the main bulk of wheel
 * thumbnails will live in the Picture packs tab where it gets resolution
 * options, that's it"): a fourth pack, wheel_thumbs\ - the wheel shop's and
 * the garage's pictures of the wheels (52 x 52 on the discs): <wheel>.png
 * for every wheel the game has a menu model of (its WHEEL row's Filename;
 * the wheel add-ons' too), the style PC_CARPIC_WHEEL - nothing to choose but
 * the size.  The game's wheels are asked for (picture_maker::kWheels) when
 * the pack is ticked; its cars only when a car pack is.  docs/modding.md
 * "The wheels' pictures". */
#pragma once

#include <windows.h>

#include <string>

namespace picture_packs {

/* The page, a child window of `parent' (the Tools window) for the engine of
 * settings file `ini'; nullptr if it cannot be made. */
HWND create(HWND parent, const std::wstring &ini);
/* The versions and the folders' counts read again (the page shown, the
 * window come back to), unless a run is on. */
void refresh();
/* The window's DPI changed (its fonts and layout). */
void dpi_changed(UINT dpi);
/* PC (2026-12-08, ROADMAP 131): the page shown or hidden (the dealer
 * pictures' cars are read from the game while it is shown). */
void show(bool shown);
/* PC (2026-12-08, ROADMAP 131): the width its columns need at the least
 * (pixels of the window's DPI; 0: no page). */
int min_width();

} // namespace picture_packs
