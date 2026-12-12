/* wear_osd.h - PC (2026-11-28, no original): the tyre wear's readout
 * (game/app/pc_tyre_wear.h; [Debug] TireWearValues): a few lines of values
 * over the top left corner of a race's picture, in the panels' 5 x 7 font
 * (platform/overlay.h).  The game's thread sets the lines each frame of the
 * race display; they go when it stops setting them.  A debug aid: its text
 * is not translated.  No Windows headers: game code can include it. */
#pragma once

struct ID3D11RenderTargetView;

namespace wear_osd {

constexpr int kLines = 5;
constexpr int kLineSize = 96;

/* The game's thread: the panel's lines (n 0: none), shown until half a
 * second after the last call. */
void set(const char *const lines[], int n);

/* The panel over the picture (the present, as the other overlays). */
void present(ID3D11RenderTargetView *backbuffer);

} // namespace wear_osd
