/* dealer_addon_preview.h - PC (2026-12-08, ROADMAP 134; user: "the Dealer
 * addons UI. Add a preview for each addon: Dealer: Composite preview of all
 * images placed how they are on screen / Region: Single preview of the two
 * art assets / Sub-tuner: Single preview of the logo"): the Tools window's
 * Dealer add-ons page's (dealer_addons_page.h) pictures of an add-on as the
 * game shows it, drawn by the launcher (WIC, GDI) from the add-on's PNG
 * files with the places and colours of the discs' layouts:
 *
 *   - a dealer: its region's page (menu/US/gt_mode301.pmb, cd/cd_bel and the
 *     other regions' pages, all of one layout; an add-on region's page is
 *     Belgium's) while its button is focused - the page's colours, the
 *     backdrop over the whole screen, the bar, the scrolling text (its start)
 *     and the name, the buttons centred in the page's "menu" strip 4 apart
 *     (T211 PageManager::createButtonList, T044 DealerButtonList), each with
 *     its shadow (T256 Rectangle::drawShadow), the logo, the flag.  The
 *     game's own pictures (its dealers' emblems, a game region's flag) are
 *     grey boxes; its frame (the GT banner) and the "CAR DEALER" title are
 *     left out;
 *   - a region: its row of the dealers' first screen (cd/cd): the flag and
 *     the name tinted as the game's names (pc_dealer_addons.cpp
 *     row_picture);
 *   - a sub-tuner: its logo on the tune shop's colours (gt_mode201.pmb, the
 *     object "tuner_logo").
 *
 * A record's colour multiplies its picture by colour / 255 (menu_layouts.md:
 * #FFFFFFFF the picture as it is).  The pictures are 640 x 448 screens' (the
 * menus' lines), shown 4:3 (kLineAspect).  docs/launcher.md "The Tools
 * window". */
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace dealer_addon_preview {

/* A picture: top-down 32-bit pixels, 0xAARRGGBB (BGRA bytes), opaque. */
struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
};

/* A menu screen's line is this much taller than its pixel is wide: its 448
 * lines are shown 4:3. */
constexpr double kLineAspect = 480.0 / 448.0;

/* A button of a region's page, left to right. */
struct Button {
    std::wstring emblem;                    /* emblem.png ("": none - the game's button without a picture: its
                                               record's colour, #4D4D4D, white focused) */
    bool game = false;                      /* one of the game's own dealers: a grey box */
    bool focused = false;
};

/* A region's page while one dealer's button is focused. */
struct DealerScreen {
    std::wstring backdrop, logo, flag;      /* the focused dealer's backdrop.png, logo.png; the region's flag.png ("": none) */
    bool gameFlag = false;                  /* the region is the game's: its flag a grey box */
    std::vector<Button> buttons;
    std::wstring name;                      /* the focused dealer's Name */
    std::wstring text;                      /* its description.txt (one line) */
};

/* The game's own dealers on its regions' pages (the US disc's: Germany 6
 * with Opel, the UK 5 without Vauxhall; a British country's the other way
 * round - T044 DealerButtonList::createButtons), kStockRegions' order. */
constexpr int kGameDealers[8] = {9, 7, 6, 3, 4, 5, 1, 1};

Image dealer_screen(const DealerScreen &d); /* 640 x 448 */
Image region_row(const std::wstring &flag, const std::wstring &name);
Image tuner_logo(const std::wstring &logo);

/* PC (2026-12-11, ROADMAP 153): the wheel shop's pages (menu/US/
 * gt_mode610.pmb) for the Wheel add-ons page (wheel_addons_page.h):
 *
 *   - a dealer add-on: the shop's first screen (at/ws/ws) while its button
 *     is focused - the makers' buttons (100 x 26, 4 apart, from the strip's
 *     left; the strip moved on to show the focused one, as the list
 *     scrolls), the black bar with its name, its logo above;
 *   - a wheel add-on: its maker's page (at/ws/ws_<maker>, a dealer add-on's
 *     made from Falken's) while it is focused - the wheels' buttons (52 x
 *     52, 4 apart), the bar with the maker's name and the price.
 *
 * The focused button lighter (the game's focus over it).  The game's own
 * pictures (its makers' buttons and logos, its wheels) are grey boxes; the
 * shop's picture behind is its colours alone, its banner and the car on a
 * maker's page are left out. */
struct ShopButton {
    std::wstring picture;                   /* button.png / wheel.png ("": none - the record's frame alone) */
    bool game = false;                      /* one of the game's: a grey box */
    bool focused = false;
};

/* at/ws/ws while one maker's button is focused. */
struct WheelMakers {
    std::vector<ShopButton> buttons;        /* the nine makers', then the dealer add-ons' */
    std::wstring logo;                      /* the focused one's logo.png ("": none) */
    std::wstring name;                      /* its name, under the strip */
};

/* A maker's page while one wheel is focused. */
struct WheelPage {
    std::vector<ShopButton> buttons;        /* the page's wheels */
    std::wstring name;                      /* the maker's name as the page has it (the game's makers': capitals) */
    int price = 500;                        /* the wheels' price (the product config's "wheel" service: 500) */
};

Image wheel_makers(const WheelMakers &s);   /* 640 x 448 */
Image wheel_page(const WheelPage &s);       /* 640 x 448 */

/* `img' drawn into `r' of `dc' as large as it fits (its lines kLineAspect
 * tall, smoothed), centred; the rest of `r' filled with `bg'. */
void paint(HDC dc, const RECT &r, const Image &img, HBRUSH bg);

} // namespace dealer_addon_preview
