/* dealer_cars.h - PC (2026-12-08, ROADMAP 131; user: "UI for this goes in
 * the picture packs tab, the UI essentially copies from the Add-on cars
 * tab, with additional UI that lists evey car it finds (addon cars not
 * included), being able to manually set the picture style otherwise that
 * car's entry stays on `automatic`.  User can switch that entry to manual to
 * get the controls."): the Picture packs page's list of the cars whose dealer
 * pictures the pack car_dealerbg\ has (picture_packs.h).
 *
 * The list: every car of the game version the page draws from whose model
 * the game has (the game's own list: picture_maker kCars), a row a model -
 * its first car's name - the add-on cars left out (theirs: their dealer.png,
 * the Add-on cars tab).  A row is Automatic (dealer_presets.h: the disc's
 * own picture of the model, else a style of the discs' picked by its name)
 * or By hand: its settings then the user's - the colours, the style, the
 * cars' wheels, the logo's place, the background (from the car's colour, or
 * any) - kept in gt3pc_engine.ini [DealerPictures] (dealer_presets.h), which
 * the page's Make pictures reads.  The selected car's picture is shown as
 * the game shows it, drawn by the game itself (picture_maker.h), with its
 * logo where the picture puts it (the dealers' pages' own logos: kLogos; a
 * car no dealer has: a dotted frame).  docs/launcher.md "The Mods window". */
#pragma once

#include <windows.h>

#include <string>

namespace dealer_cars {

/* The list, a child window of the Picture packs page `parent' for the
 * engine of settings file `ini'; nullptr if it cannot be made. */
HWND create(HWND parent, const std::wstring &ini);
/* The game version the list and the pictures are read from: its data folder
 * ("": none). */
void set_version(const std::wstring &data);
/* What the game reads checked again (the page shown, the window come back
 * to): a change asks the game for its list anew. */
void refresh();
/* The page shown or hidden: the game is asked for nothing while hidden. */
void show(bool shown);
void dpi_changed(UINT dpi);
/* The width its columns need at the least (the window's DPI's pixels). */
int min_width();
/* PC (2026-12-09, ROADMAP 146; user: "The Picture pack tool also needs the
 * custom editor too"): a change of the picture style window's (Customize...:
 * the selected car's figures, kept in [DealerPictures] after a pause - a
 * slider dragged) written now - before Make pictures reads the ini. */
void flush();

} // namespace dealer_cars
