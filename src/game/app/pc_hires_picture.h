/* pc_hires_picture.h - PC (2026-12-05, ROADMAP 121, no original; user:
 * "Higher resolution for those images should also be possible if it isn't
 * already"): a menu picture's finer copy.
 *
 * The menus' pictures are TEX1 sets in the GS memory, as large as the disc's
 * own (a dealer's picture of a car 640 x 448 in 256 colours, the small one
 * 51 x 27, a licence test's car 72 x 32) - and the GS memory is full, so a
 * picture made from a PNG file (game/app/pc_car_addon_image.h) is brought
 * down to that.  A PNG with more pixels keeps them here: a host image
 * (engine/pgl/native/pgl_bridge.h - a picture of any size on the PC's side
 * that stands for a GS texture and takes no GS memory) of the same texels as
 * the set's texture, which Image's draw (T257) uses in place of the set when
 * there is one.  The item, its place, its UVs and its colours stay the
 * set's: only the pixels are more.  PC (2026-12-08): so does a PNG of the
 * set's own size (or smaller) with more than 256 colours - its pixels in
 * true colour, the set's 256 (no dithering) only when they find no room.
 *
 * The copies are true colour (4 bytes a pixel), so their memory is bounded
 * (kBudget in the .cpp; GT3PC_FINE_PICTURES_MB in the environment gives
 * another, 0 none - a debug aid): when a new one does not fit, the ones not
 * drawn for the longest go - only ones last drawn before the new one was
 * itself, so the first pictures keep the room until others are looked at,
 * and the pictures the player looks at take it from the ones not shown for
 * longer - and their sets are drawn again, as before this; a picture that
 * went, or that found no room, is read again when its menu file is next
 * loaded and there is room for it then.  The device removed: the renderer
 * makes a host image's texture again from these pixels
 * (pgl_host_image.cpp).
 *
 * PC (2026-12-09, the user: "Dealer replacement images still getting low res
 * after loading enough of them, dithering is gone but resolution seems to be
 * another issue"): the copies go by their last use - drawn, or their pixels
 * given (a menu file loaded) - the longest unused first, none used within
 * two seconds (before, a picture read for the first time could take no room
 * from any other: once full, every new dealer's page was drawn at the
 * menus' size); and a picture looked at whose copy went (or found no room)
 * has its pixels read again on a thread of their own
 * (pc_hires_picture_source), given to it at a later draw - a few frames in
 * the menus' size, then the finer ones. */
#ifndef GAME_APP_PC_HIRES_PICTURE_H
#define GAME_APP_PC_HIRES_PICTURE_H

#include "game/game.h"

#include <functional>
#include <vector>

struct Tex1Image;                           /* G001 */
struct GsTexRegs;                           /* G001 */

/* The finer copy of texture 0 of `set': w x h pixels, rows of R, G, B, A
 * bytes, the alpha in the GS's units (0x80: opaque).  `rgba' is taken (left
 * empty).  The set is one that lives for the run.  False when it could not
 * be kept (no room: the set's own picture is drawn).  On a game thread. */
bool pc_hires_picture_set(const Tex1Image *set, std::vector<u8> &rgba, int w, int h);

/* What `set' has: 0 no finer copy, and never had; 1 one, in memory; 2 one
 * that went for the room of others or found none, and would find it now (to
 * be read again); 3 the same, but there is no room for it now either. */
int pc_hires_picture_state(const Tex1Image *set);

/* PC (2026-12-09): how the finer pixels of `set' (one given a copy:
 * pc_hires_picture_set) are read again when it is looked at and its copy
 * went - `read' fills rgba (R, G, B, A bytes, the GS's alpha, as
 * pc_hires_picture_set takes them), *w and *h, true when it could; it runs
 * on a thread of its own (plain C++, no game state).  `what' names the
 * picture in the log. */
typedef std::function<bool(std::vector<u8> &rgba, int *w, int *h)> PcHiresReader;
void pc_hires_picture_source(const Tex1Image *set, PcHiresReader read, const char *what);

/* Image::virtual_2 (T257): the registers texture `index' of `set' is drawn
 * with when it has a finer copy in memory, else NULL (the set's own).  The
 * call is the note that the picture is being shown. */
const GsTexRegs *pc_hires_picture_regs(const Tex1Image *set, int index);

/* A picture's pixels made ready to be a finer copy, in place: the PNG's
 * alpha (0 .. 255) to the GS's units, and - a picture with transparent
 * parts - the colours at the edge of what shows carried into the
 * transparent pixels beside it, so that the bilinear samples across the
 * edge do not darken it.  Plain C++ (run outside the game's CPU). */
void pc_hires_picture_prepare(std::vector<u8> &rgba, int w, int h);

/* PC (2026-12-08): the second half of that alone - the colours carried
 * into the transparent pixels at the edge - for pixels whose alpha is in the
 * GS's units already. */
void pc_hires_picture_bleed(std::vector<u8> &rgba, int w, int h);

#endif /* GAME_APP_PC_HIRES_PICTURE_H */
