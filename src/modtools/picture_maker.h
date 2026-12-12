/* picture_maker.h - PC (2026-12-05, ROADMAP 121; user: "This dealer image
 * maker will require rendering the models in the tool's window"): the game
 * itself as the Tools window's car picture maker.
 *
 * The launcher has no renderer of the game's models; the engine's own game
 * has - so the pictures are drawn by it: gt3pc.exe --car-pictures, a run
 * that shows no window, plays no sound and writes nothing of the user's
 * (src/main/car_picture_run.h), which answers requests over two pipes
 * (platform/car_picture_link.h) with PNG files.  This is the launcher's end:
 *
 *   - a worker thread owns the game's process: started at the first request,
 *     ended when nothing was asked for a while (it holds a few hundred MB),
 *     when the window that asked closes, and with the launcher whatever
 *     happens to it (a job object);
 *   - the game reads the engine as it is at its start (gt3pc_engine.ini: the
 *     version or disc, the mods, the modscripts, the add-on cars).  A request
 *     carries a stamp of what it should have read (the caller's: a sum of the
 *     files' sizes and times); another stamp than the running game's starts
 *     it anew.  An add-on that is switched off is asked for by name, and the
 *     game takes that one as on (platform/car_addon_files.h kForcedOnEnv);
 *   - the game's settings and memory cards are a work folder's
 *     (%TEMP%\gt3pc_carpics_<process>_<n>\, removed at the end), where the
 *     pictures are written too: the caller moves a picture it keeps;
 *   - the requests of a slot replace each other while they wait (a preview
 *     asked for again before it was drawn), a request without a slot is
 *     always served (a file to keep), in the order asked.
 *
 * PC (2026-12-06, ROADMAP 126): a maker each caller - the Add-on cars tab's
 * and the Picture packs tab's (picture_packs.h) may draw at the same time,
 * each with a game, a work folder and a log of its own - which may name the
 * data folder its game reads (another version than the engine's, a disc
 * image's folder: --data), asks for the game's lists of cars and licence
 * tests, for pictures without a background, and can be stopped at once.
 *
 * The answers and the game's state arrive as messages of the caller's
 * window. */
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace picture_maker {

struct Color {
    std::wstring name;              /* as the dealer shows it */
    COLORREF rgb = 0;
};

/* PC (2026-12-06, ROADMAP 126): kCars, kTests - the game's lists.  PC
 * (2026-12-08, ROADMAP 131): kLogos - the dealers' cars' name logos as the
 * disc's pages have them, written into the work folder (Answer::file: the
 * folder, "<label>.png" each; Answer::listed: the cars, their labels and
 * models).  PC (2026-12-11, ROADMAP 154): kWheels - the game's wheels
 * (Answer::listed: model their name, number 1 when the game has their menu
 * model, addon a wheel add-on's) */
enum Kind { kColors, kPicture, kCars, kTests, kLogos, kViews, kWheels };

/* PC (2026-12-09, ROADMAP 145): a car of a dealer picture style as the game
 * draws it (game/app/pc_car_pictures.cpp ViewSpec): the camera round the car
 * (degrees from straight before it), above the ground (degrees), its distance
 * (car lengths), sideways (car lengths), its tilt (degrees), the front
 * wheels' steering (degrees, + to the car's left); the size - the outline's
 * box this part of the picture's width a metre of the car's width (0: off),
 * at most this part of its width / height (0: free); the box's point (0 .. 1)
 * that goes to this point of the picture (0 .. 1); second: painted in the
 * second colour.  kViews asks the game for a style's (Answer::views); a
 * picture's Request::views draws with them in place of its style's. */
constexpr int kFigures = 13;
struct View {
    double figure[kFigures] = {};
    bool second = false;
    double turn = 0;                /* (kViews) the steering of a request's "left" / "right" (0: the game's own) */
};

struct Request {
    Kind kind = kPicture;
    int slot = -1;                  /* a picture: 0 .. kSlots - 1, the newest of a slot is drawn; -1: always drawn */
    uint32_t serial = 0;            /* the caller's own: it comes back with the answer */
    std::wstring addon;             /* the add-on's folder name */
    bool addonOff = false;          /* switched off in [CarAddons]: the game takes it as on */
    uint64_t stamp = 0;             /* what the game is to have read (the caller's sum) */
    std::string car;                /* the car's label; "#<code>" / "@<test>": a car of the game's lists */
    int style = 0;                  /* game/app/pc_car_pictures.h PcCarPictureStyle */
    int color1 = 0, color2 = 0;
    COLORREF background = 0;
    bool alpha = false;             /* PC (2026-12-06): no background - the PNG has alpha */
    int width = 0, height = 0;
    std::wstring name;              /* the picture's file name in the work folder ("dealer_preview.png") */
    int wheels[2] = {2, 2};         /* PC (2026-12-07): the front wheels of the style's first and second car (its
                                       views' order): kWheels* below */
    std::vector<View> views;        /* PC (2026-12-09, ROADMAP 145): kPicture - its cars drawn so, in place of the
                                       style's (empty: the style's; the wheels are their steering then) */
    /* PC (2026-12-11, ROADMAP 154): kStyleWheel's wheel (car unused) - its
     * name (its WHEEL row's Filename) and, for a wheel add-on, its menu model
     * file (wheel_menu\: the game has none of a switched-off one) */
    std::string wheel;
    std::wstring wheelFile;
};
constexpr int kSlots = 4;

/* PC (2026-12-07): a car's front wheels (game/app/pc_car_pictures.h
 * PcCarPictureWheels: turned to the car's own left / straight / to its right
 * at the style's angle; kWheelsStyle as the style draws them). */
constexpr int kWheelsRight = -1, kWheelsStraight = 0, kWheelsLeft = 1, kWheelsStyle = 2;

/* PC (2026-12-06, ROADMAP 126): a car of the game's lists - every car of its
 * database whose model it has (kCars), the licence tests' cars as it sets
 * them up (kTests).  The game's own words: car_picture_link.h. */
struct Listed {
    std::string car;                /* "#<code>" / "@<test>": a picture request's car */
    std::string model;              /* its model files' name ("ho0064") */
    int number = 0;                 /* kCars: the model's colours; kTests: the test's colour's number, from 1 */
    std::wstring name;              /* its name (kTests: the car's short name) */
    bool addon = false;             /* PC (2026-12-08, ROADMAP 131): kCars - an add-on car's (car_addons\) */
};

struct Answer {
    Kind kind = kPicture;
    int slot = -1;
    uint32_t serial = 0;
    bool ok = false;
    std::wstring why;               /* not ok: for the user ("": stopped - cancel, close) */
    std::vector<Color> colors;      /* kColors */
    std::vector<Listed> listed;     /* kCars, kTests, kLogos (car: the label, model) */
    std::wstring file;              /* kPicture: the PNG written; kLogos: the folder, with '\' */
    int width = 0, height = 0;
    std::vector<View> views;        /* PC (2026-12-09, ROADMAP 145): kViews - the style's (Request::style) */
};

/* The game's state, as the caller is told (the message `msg + 1', wParam). */
enum State { kStopped, kStarting, kReady };

/* PC (2026-12-06, ROADMAP 126): what a maker's game is started with. */
struct Options {
    std::wstring data;              /* the data folder it reads (--data; "": the engine's own choice) */
    std::string log;                /* its log's name beside gt3pc.exe ("": car_picture_link.h kLogName) */
};

class Maker;

/* A maker for the window `wnd' and the engine of settings file `ini': an
 * answer is the message `msg' with lParam an Answer * (the window's to
 * delete), a change of state the message `msg + 1'. */
Maker *open(HWND wnd, UINT msg, const std::wstring &ini, const Options &options = Options());
/* The engine's game is there and can do it; else why not (for the user). */
bool usable(Maker *m, std::wstring *why);
void ask(Maker *m, const Request &r);
/* PC (2026-12-06, ROADMAP 126): the requests that wait dropped and the game
 * ended now; the one being served is answered not ok with no why. */
void cancel(Maker *m);
/* The game ended (asked to, then made to), the work folder removed, the
 * answers not yet fetched dropped, the maker gone.  The window's last call
 * for it. */
void close(Maker *m);

/* The picture styles (pc_car_pictures.h): the dealers' eight, the dealers'
 * small picture, the licence centre's (PC 2026-12-06), a wheel's (the wheel
 * shop's and the garage's: PC 2026-12-11, ROADMAP 154). */
constexpr int kDealerStyles = 8, kStyleMini = 16, kStyleThumb = 17, kStyleWheel = 18;
/* The size the discs' own pictures of a style have. */
constexpr int kDealerW = 640, kDealerH = 448, kMiniW = 51, kMiniH = 27, kThumbW = 72, kThumbH = 32;
constexpr int kWheelW = 52, kWheelH = 52;
/* A picture's side: 8 .. this (the game's own limits). */
constexpr int kSideMin = 8, kSideMax = 8192;

} // namespace picture_maker
