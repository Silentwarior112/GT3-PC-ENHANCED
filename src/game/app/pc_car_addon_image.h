/* pc_car_addon_image.h - PC (2026-12-04, ROADMAP 120, no original): an
 * add-on car's picture (platform/car_addons.h: logo.png, mini.png,
 * dealer.png) as a texture of the menus.
 *
 * The menus' pictures are TEX1 sets inside the layout files, 4- or 8-bit
 * with a 32-bit palette (docs/menu_layouts.md), drawn over their item's
 * rectangle whatever their size.  An add-on's PNG becomes such a set
 * (engine/pgl/native/gs_imgs.h tex1_build, as the image packs' PNG folders
 * do), relocated and kept for the run: every layout that shows the picture
 * points at the one set (game/app/pc_car_addons.cpp).  So that it takes the
 * room in the GS memory the original pictures take, and no more:
 *   - a picture larger than the size the game shows it at (maxW x maxH: the
 *     original pictures' size) is scaled down to it (each pixel the mean of
 *     the pixels it covers);
 *   - a picture of more than 256 colours is brought to 256 (median cut).
 *     A PNG saved with 256 colours or fewer is taken as it is, pixel for
 *     pixel.
 * PC (2026-12-08, the user: "I'm seeing noise / dithering on them which we
 * should not be doing"): no dithering (an opaque picture was dithered,
 * Floyd-Steinberg), and a picture of more than 256 colours is drawn from its
 * own pixels in true colour at any size (pc_hires_picture.h; before, only a
 * larger one) - the set's 256 colours only when there is no room for those. */
#ifndef GAME_APP_PC_CAR_ADDON_IMAGE_H
#define GAME_APP_PC_CAR_ADDON_IMAGE_H

#include "game/game.h"

#include <string>
#include <vector>

struct Tex1Image;                           /* G001 */

struct PcAddonTexture {
    Tex1Image *set;                         /* the set, relocated (NULL: no picture) */
    u32        size;                        /* its bytes */
    int        w, h;                        /* its pixels */
};

/* The PNG file `path' (a Windows path; `shown': its name for the log) as a
 * texture set; NULL when it is not there or is no PNG the game can read
 * (said once in the log).  The first call for a file reads and builds it
 * (the other game threads run meanwhile), the later ones return the same
 * set.  On a game thread.  `what' names the picture in the log's lines
 * (PC 2026-12-05: the licence tests' car pictures are read by this too). */
const PcAddonTexture *pc_car_addon_texture(const std::wstring &path, const char *shown, int maxW, int maxH,
                                           const char *what = "car add-on picture");

/* PC (2026-12-08, ROADMAP 131): the pictures of a page, many of them large
 * (a dealer's page: one of 640 x 448 a car, up to 45), read side by side
 * before pc_car_addon_texture asks for them one by one - those not read yet
 * built on the PC's cores at once (as pc_car_addon_texture builds one: the
 * log has its line for each), and the large ones whose pixels for the
 * screen went (pc_hires_picture.h) given them again.  On a game thread (the
 * others run meanwhile).  The pictures' sizes: maxW x maxH, as for
 * pc_car_addon_texture. */
struct PcAddonTextureWant {
    std::wstring path;
    std::string shown;
};
void pc_car_addon_textures_ahead(const std::vector<PcAddonTextureWant> &wants, int maxW, int maxH, const char *what);

/* PC (2026-12-07, ROADMAP 128): a picture made in memory - w x h pixels,
 * rows top down, 0xAABBGGRR with the GS's alpha (0 .. 0x80) - as a texture
 * set the same way (its colours brought to 256; PC 2026-12-08: with more,
 * drawn from these pixels in true colour); `key' names it for the
 * cache (one key, one set: made at the first call), `shown' for the log.
 * NULL (said) when it cannot be made. */
const PcAddonTexture *pc_car_addon_texture_pixels(const std::string &key, const std::vector<uint32_t> &rgba, int w,
                                                  int h, const char *shown, const char *what);
/* The PNG file `path' as such pixels; false when it is not there or is no
 * PNG the game can read. */
bool pc_car_addon_png_pixels(const std::wstring &path, std::vector<uint32_t> *rgba, int *w, int *h);

#endif /* GAME_APP_PC_CAR_ADDON_IMAGE_H */
