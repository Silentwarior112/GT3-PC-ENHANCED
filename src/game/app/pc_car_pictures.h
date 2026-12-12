/* pc_car_pictures.h - PC (2026-12-05, ROADMAP 121, no original; user: "Need
 * a system to automatically generate mini.png and dealer.png ... GT3 follows
 * a few template styles for all cars in the dealer, the tool should let the
 * user pick one of those template styles. Then the user can pick an rgb
 * value for the background. This dealer image maker will require rendering
 * the models ... the user should be able to specify the resolution they want
 * the image saved at"): pictures of a car made by the game itself.
 *
 * The car is the menus' own: its menu model, wheels and tyres loaded and
 * drawn by gt2k_menu::Car's parts (T212: the model file, the tyres built from
 * the car's sizes; T245 CarRender::drawModel: the showroom's lights, the
 * body, the tyres in place, the shadow), with a camera of the picture's
 * style in place of the showroom's.  A scene object on the render thread
 * (T002) draws it over a plain background; the picture is taken as a
 * screenshot is (platform/screenshot.h request_to: the frame at the
 * renderer's own resolution, several times the picture's), cut to the
 * picture's shape and scaled down to its size - each pixel the mean of the
 * frame's pixels it covers - and written as a PNG.
 *
 * The styles are the ones the discs' dealer pictures follow (188 pictures
 * looked at; docs/modding.md "The pictures made by the game"):
 *   two sides        two side views cut by the picture's left and right
 *                    edges: a car's front half, another's rear half (the
 *                    second colour)
 *   close-up, front  one car large, seen from above its front corner
 *   close-up, rear   the same from its rear corner
 *   front and small rear   a front view, a small rear view in the top left
 *                    corner
 *   front and rear   two cars side by side: one's front, the other's rear
 *                    (the second colour)
 *   side             one side view, its front to the left, in the upper half
 *   front            one front view from above, in the upper half
 *   front, small rear beside   a front view, and a small rear view to its
 *                    right (the second colour)
 * and two more: the dealers' buttons' small picture (mini.png: the front
 * corner nearly head-on from a low camera, filling the picture) and the
 * licence centre's thumbnail (the side, front to the left, no background).
 * Each view's camera
 * (its turn round the car, height, distance, tilt, and the front wheels'
 * steering) and place: the table in pc_car_pictures.cpp, fitted to the discs'
 * own pictures of the same cars.
 *
 * Where a car goes is said by its outline: a measuring picture first (the car
 * alone in the middle, on black and on white: what differs is not the car),
 * then the camera's picture scaled and moved so that the outline's box sits
 * where the style wants it - any model, whatever its size.
 *
 * Without a background (the licence thumbnails; a mini or dealer picture on
 * request) the picture is taken on black and on white: a pixel's alpha is
 * what the two have in common, the shadow and the glass included.
 *
 * The callers: the launcher's Add-on cars tab (src/modtools/addon_cars.h)
 * through a game started for it (gt3pc.exe --car-pictures: src/main/main.cpp,
 * pc_car_pictures_serve), and the Tools window's Picture packs tab
 * (src/modtools/picture_packs.h, PC 2026-12-06, ROADMAP 126: the licence
 * centre's thumbnail library car_thumbs\ and the small pictures car_mini\;
 * tools/carthumbs before it).  PC (2026-12-11, ROADMAP 154): also wheels -
 * style PC_CARPIC_WHEEL, a wheel's menu model in the game's tyre (below):
 * the Picture packs tab's wheel_thumbs\ and the Wheel add-ons tab's Make
 * wheel.png (src/modtools/wheel_addons_page.h). */
#ifndef GAME_APP_PC_CAR_PICTURES_H
#define GAME_APP_PC_CAR_PICTURES_H

#include "game/game.h"

#include <string>
#include <vector>

enum PcCarPictureStyle {
    PC_CARPIC_TWO_SIDES = 0,
    PC_CARPIC_CLOSE_FRONT,
    PC_CARPIC_CLOSE_REAR,
    PC_CARPIC_FRONT_SMALL_REAR,
    PC_CARPIC_FRONT_AND_REAR,
    PC_CARPIC_SIDE,
    PC_CARPIC_FRONT,
    PC_CARPIC_FRONT_REAR_BESIDE,
    PC_CARPIC_DEALER_STYLES,                /* (how many) */
    PC_CARPIC_MINI = 16,
    PC_CARPIC_THUMB = 17,
    /* PC (2026-12-11, ROADMAP 154; user: "the same thumbnail replacement
     * framework for the wheels just like car_mini.  The wheel thumbnails will
     * use the showroom models and be framed at the same head-on camera angle.
     * The thumbnails have the wheel model itself and a tire model around it.
     * You can use one tire model for all wheel thumbnails ... note the
     * 38,38,38 grey background in the corner with a black circle to fill the
     * back of the wheel model ... I suggest rendering the wheel with
     * reflections off"): the wheel shop's and the garage's picture of a wheel
     * - no car: the wheel's menu model ("menu/wheel/<name>") in one menu tyre
     * of the game's, seen head on, its centre low and right of the picture's
     * and its tyre cut by the top and left edges, as the discs' 52 x 52
     * pictures have it (pc_car_pictures.cpp "The wheels' pictures") */
    PC_CARPIC_WHEEL = 18
};

/* PC (2026-12-07; the user: "add UI controls for the user to set the wheel
 * angle: Just give a left / straight / right setting, left and right uses the
 * current wheel angle we're using now"): a car's front wheels - turned to the
 * car's own left (as its driver steers), straight, to its right - at the
 * style's angle (pc_car_pictures.cpp kStyles: 20 or 25 degrees); STYLE: as
 * the style draws them (each style's own choice, the discs'). */
enum PcCarPictureWheels {
    PC_CARPIC_WHEELS_RIGHT = -1,
    PC_CARPIC_WHEELS_STRAIGHT = 0,
    PC_CARPIC_WHEELS_LEFT = 1,
    PC_CARPIC_WHEELS_STYLE = 2
};

struct PcCarPicture {
    std::string car;                        /* the car: its label in the car database ("demio_glx_00"), "#<hex>"
                                               its code there, or "@<test>" a licence test's car ("@L0B0001") */
    int  style = PC_CARPIC_SIDE;            /* PC_CARPIC_* */
    int  color[2] = {0, 0};                 /* the colours (the car's own list's) of the first and second car */
    u32  background = 0x303030;             /* 0xRRGGBB */
    bool transparent = false;               /* no background: the PNG has alpha */
    int  width = 640, height = 448;         /* the PNG's pixels: the whole picture at that fineness (the game shows
                                               it over its item's rectangle whatever its size) */
    int  lights = -1;                       /* the showroom's light set: a menu car camera's type (T215: 4 the
                                               dealers', 5 the garage's ...); -1 (PC 2026-12-11, ROADMAP 154): the
                                               style's - a car's 4, a wheel's 9 */
    std::string view;                       /* PC (2026-12-05), a test: the style's figures replaced
                                               (pc_car_pictures.cpp parse_views; the launcher sends none) */
    int  wheels[2] = {PC_CARPIC_WHEELS_STYLE, PC_CARPIC_WHEELS_STYLE};  /* PC (2026-12-07): the front wheels of the
                                               style's first and second car (its views' order) */
    /* PC (2026-12-11, ROADMAP 154): PC_CARPIC_WHEEL's wheel (car unused) */
    std::string  wheel;                     /* its name: its WHEEL row's Filename, its model "menu/wheel/<wheel>" */
    std::wstring wheelFile;                 /* its menu model as a Windows path (a wheel add-on's wheel_menu\ file:
                                               switched off, the game has none); "": the game's file of it */
};

struct PcCarPictureColor {
    std::string name;                       /* as the dealer shows it */
    u32 rgb;                                /* 0xRRGGBB (the colour box's) */
};

/* The car's colours; false (why) when the game has no such car, or no menu
 * model of it. */
bool pc_car_picture_colors(const char *car, std::vector<PcCarPictureColor> *out, std::string *why);
/* The picture written to `file' (a PNG; written whole or not at all); false
 * (why) when it could not be.  On the main game thread, after game_boot,
 * with no menu running: the render thread draws the scene meanwhile. */
bool pc_car_picture_make(const PcCarPicture &pic, const std::wstring &file, std::string *why);
/* The scene gone: the render thread draws nothing, the car's memory freed. */
void pc_car_pictures_end(void);

/* The picture's shape, as the size the discs' own pictures of that kind
 * have: 640 x 448 (a dealer picture), 51 x 27 (mini), 72 x 32 (thumbnail),
 * 52 x 52 (a wheel's: PC 2026-12-11, ROADMAP 154). */
void pc_car_picture_base_size(int style, int *w, int *h);

/* 1 while the measuring picture is drawn: CarRender::drawModel (T245) leaves
 * the shadow out. */
int pc_car_pictures_no_shadow(void);
/* PC (2026-12-05): the steering the picture maker's car is drawn with, in
 * radians (the wheel accessors' steer: each front wheel's own angle and
 * camber follow from it, as in a race); 0 for every other car.  Read by
 * CarRender::drawModel (T245). */
f32 pc_car_pictures_steer(void);

/* gt3pc.exe --car-pictures (src/main/main.cpp), on the main game thread after
 * game_boot: the launcher's requests answered (platform/car_picture_link.h)
 * until it says quit or goes away. */
void pc_car_pictures_serve(void);

#endif /* GAME_APP_PC_CAR_PICTURES_H */
