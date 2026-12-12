/* dealer_presets.h - PC (2026-12-08, ROADMAP 131; user: "another texture
 * replacment to go with the car_mini and car_thumbs: car_dealerbg.  For all
 * of the known cars in original data, those need to match the original
 * dealer picture styles and logo placement, so store those presets tied to
 * those model codes.  For unknown cars not in that list, the picture styles
 * can be random within the original's picture style and logo placement
 * combinations.  Background color should be a matching yet still
 * complementary color of the car's color in the picture, or a shade.  The
 * brightness of the background color should stay close to original dealer
 * pictures so they don't get too bright.  The rule for the background might
 * be the car's color swatch value and darkened somewhat"): what each car's
 * dealer picture of the pack car_dealerbg\ is drawn with.
 *
 *   - the discs' own: the 178 cars with a dealer picture on the US,
 *     Japanese, PAL discs (the same pictures on the three) or GT3 Concept's
 *     (its own cars) - each picture's style, the colours of its cars, the
 *     place and size of the car's logo beside it and its background colour,
 *     read off the discs' pictures and pages (2026-12-08; colours checked by
 *     eye against pictures drawn with them) - under each model name the
 *     four data sets' games give those cars (353: GT3 Concept names its
 *     models otherwise, the regions a few);
 *   - any other model: a style and a logo place the discs' pictures have
 *     together (such pairs, each as often as the discs have it), picked by
 *     the model's name - the same model gets the same each time - its first
 *     colour (a second car: its second), the background by the rule;
 *   - PC (2026-12-08, ROADMAP 137): the front view with a small rear view
 *     (Style::sameColor) - its small car in the front view's colour, the
 *     discs' own of that style too (34 of their 62 rows measured another);
 *   - the rule: the colour's swatch (as the dealer shows it) at half its
 *     brightness - what 119 of the 137 discs' pictures with a plain
 *     background have, exactly; their brightest is 100 of 255, the rule's
 *     brightest (a white of 210) 105;
 *   - a car set by hand: gt3pc_engine.ini [DealerPictures] <model>=<settings>
 *     (the Picture packs tab writes it; no key: automatic).
 *
 * The pack's <model>.txt beside each picture: its LogoPlace (the game moves
 * the car's logo there: game/app/pc_car_addons.cpp dealer_logo_place) and
 * what it was drawn with (a picture whose file says the same is not drawn
 * again). */
#pragma once

#include "modtools/picture_maker.h"         /* kDealerStyles, kWheels* */

#include <windows.h>

#include <string>
#include <vector>

namespace dealer_presets {

/* The dealer pictures' styles (game/app/pc_car_pictures.h: their order);
 * two: the second car's colour is used.  PC (2026-12-07; the user: "add UI
 * controls for the user to set the wheel angle: Just give a left / straight
 * / right setting, left and right uses the current wheel angle we're using
 * now"): wheels - the rows "Wheels" shows, each a car of the picture (view:
 * its place in the style's views, game/app/pc_car_pictures.cpp kStyles), its
 * row's label and its front wheels as the style draws them (the game's
 * defaults: the front views straight, the rear view beside a front view to
 * the car's left, the small rear view to its right, its front view to its
 * left); cars: how many (one: the second row is not used).  (The Add-on cars
 * tab's, addon_cars.cpp, until PC 2026-12-08: the Picture packs tab's dealer
 * pictures use it too.)  PC (2026-12-08, ROADMAP 137; the user: "for the
 * picture style Front view with a small rear view, make the default color
 * for car 2 always the same as car 1. The user can set it to something else
 * with manual if they want"): sameColor - the second car in the first car's
 * colour unless the user picks its own (automatic(); the Add-on cars tab
 * until its second colour is picked). */
struct StyleWheels {
    int view;
    const wchar_t *label;
    int initial;
};
struct Style {
    const wchar_t *name;
    bool two;
    int cars;
    StyleWheels wheels[2];
    bool sameColor;
};
extern const Style kStyles[picture_maker::kDealerStyles];
/* A wheel combo's rows: left, straight, right (the car's own: as its driver
 * steers). */
struct WheelRow {
    const wchar_t *name;
    int wheels;
};
constexpr int kWheelRowCount = 3;
extern const WheelRow kWheelRows[kWheelRowCount];
/* PC (2026-12-06): the logos' usual places on the discs' dealers' pages,
 * named (kLogoUsual: the game's place without a LogoPlace). */
struct NamedPlace {
    const wchar_t *name;
    int x, y;
};
constexpr int kLogoPlaceCount = 7, kLogoUsual = 1;
extern const NamedPlace kLogoPlaces[kLogoPlaceCount];

/* A car's logo on the 640 x 448 screen: its left, top, width and height. */
struct Place {
    int x = 197, y = 28, w = 256, h = 80;
};

struct Settings {
    int style = 0;                  /* game/app/pc_car_pictures.h's dealer styles, 0 .. 7 */
    int color1 = 0, color2 = 0;     /* the model's colours, from 0 (color2: the style's second car) */
    int wheels[2] = {2, 2};         /* picture_maker::kWheels* of the style's cars (2: as the style draws them) */
    Place logo;
    bool byRule = true;             /* the background from color1's swatch (background_of) */
    COLORREF background = 0;        /* else this */
    /* PC (2026-12-09, ROADMAP 146; user: "The Picture pack tool also needs the
     * custom editor too"): the picture style window's figures of the cars
     * (picture_maker::View; `style' the one they started from, `wheels' not
     * used) - empty: the style's own.  In the settings' text "views" then a
     * view's 13 figures, its car (0 the first colour's, 1 the second's) and
     * its wheels' turn, a "/" between two views. */
    std::vector<picture_maker::View> views;
};

/* The rule: a colour's swatch made a background. */
COLORREF background_of(COLORREF swatch);
/* The discs' own settings of `model' ("ho0050", the game's name of it):
 * false when no disc has it.  `label': the car the version's dealers have
 * of that model ("": none known) - a model name two discs give two cars
 * picks that car's. */
bool known(const std::string &model, const std::string &label, Settings *out);
/* What `model' is drawn with when nobody set it: the discs' own, else a
 * pick of the discs' pairs; `colors': how many the model has (its colours
 * kept below it). */
Settings automatic(const std::string &model, const std::string &label, int colors);
/* The settings of a car set by hand in `ini' ([DealerPictures]); false: none
 * (or none that can be read). */
bool manual(const std::wstring &ini, const std::string &model, Settings *out);
/* A car's settings written into `ini' (nullptr: the key removed - automatic). */
bool write_manual(const std::wstring &ini, const std::string &model, const Settings *s);
/* The pack's <model>.txt for a picture drawn with `s' (its LogoPlace and the
 * settings; manual: set by hand). */
std::string txt_of(const std::string &model, const Settings &s, bool manual, int width, int height);

/* The logo places the discs' pictures have (16), the most used first. */
std::vector<Place> places();

/* A logo (`rgba': R, G, B, A bytes, lw x lh) over a picture of w x h pixels
 * (`bgra': B, G, R, A) where the game draws it - at `at' on the 640 x 448
 * screen, scaled to its size - its alpha over the picture (an area mean
 * where the logo is made smaller, bilinear where larger). */
void blend_logo(std::vector<uint8_t> *bgra, int w, int h, const std::vector<uint8_t> &rgba, int lw, int lh,
                const Place &at);

} // namespace dealer_presets
