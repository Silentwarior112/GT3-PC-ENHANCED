/* style_editor.h - PC (2026-12-09, ROADMAP 145; user: "Add a button in the
 * addon cars menu to freely customize the picture style: This will pop open a
 * large dedicated window that shows the preview render and the controls";
 * ROADMAP 146, user: "The Picture pack tool also needs the custom editor
 * too"): the picture style window - a dealer picture as large as the window
 * lets it be, drawn by the game (picture_maker.h) with the figures of its
 * style's cars, each figure a slider and a number; the logo and the cars
 * dragged in the picture, the mouse wheel sizing the car.
 *
 * What it edits is its host's: the Add-on cars tab's selected add-on
 * (addon_cars.cpp: its choices while the Mods window is open), the Picture
 * packs tab's selected car (dealer_cars.cpp: [DealerPictures] of
 * gt3pc_engine.ini).  The window asks the host for what is chosen (State)
 * and tells it each change (Host); the host's picture maker draws its
 * picture, the host's window gets the answers and hands them over (answer).
 * One window: opened for another host, it is that host's.
 * docs/modding.md "The picture style window". */
#pragma once

#include "modtools/picture_maker.h"

#include <windows.h>

#include <string>
#include <vector>

namespace style_editor {

/* What the window shows of the thing it edits. */
struct State {
    std::wstring name;                      /* its title's ("": nothing selected) */
    bool can = false;                       /* a picture of it can be drawn */
    std::wstring why;                       /* else why, in the picture's place */
    int base = 0;                           /* the style its figures are of (0 .. kDealerStyles - 1) */
    bool custom = false;                    /* drawn with `views' (else the style's own figures) */
    std::vector<picture_maker::View> views;
    int wheels[2] = {picture_maker::kWheelsStyle, picture_maker::kWheelsStyle};  /* the style's own figures:
                                               each view's front wheels (picture_maker::kWheels*) */
    std::vector<std::wstring> colors;       /* the car's colours' names (empty: not known yet) */
    int color[2] = {0, 0};                  /* those its cars are drawn in */
    POINT logo = {197, 28};                 /* the logo's left and top on the 640 x 448 screen */
    bool haveBackground = false;            /* the background known (by a rule: its colour known) */
    COLORREF background = 0;
    std::wstring make;                      /* the Make button's text ("": no button) */
    bool makeOn = false;
    std::wstring keep;                      /* the hint's last sentence: where a change is kept */
};

/* The thing's logo as the picture shows it: its place and size on the 640 x
 * 448 screen, its picture (none: a dotted frame). */
struct Logo {
    POINT at = {197, 28};
    SIZE size = {256, 80};
    const std::vector<uint8_t> *rgba = nullptr;     /* R, G, B, A (the host's: valid while painting) */
    int w = 0, h = 0;
};

class Host {
public:
    virtual ~Host() = default;
    virtual HWND owner() = 0;               /* the window it opens over (its root) */
    virtual void state(State *out) = 0;
    virtual bool logo(Logo *out) = 0;       /* false: nothing selected */
    /* A request to the host's maker made ready - its serial, the thing's car
     * - for the window to fill in; false: none can be made. */
    virtual bool prepare(picture_maker::Request *q) = 0;
    /* The picture with what is chosen (the window sets its slot, size, file);
     * false: none can be drawn now (the colours not known ...). */
    virtual bool picture(picture_maker::Request *q) = 0;
    virtual void ask(const picture_maker::Request &q) = 0;
    /* The changes: the style chosen to start from (its own figures; the
     * thing's own kept for its Custom), the thing's own figures (its style
     * Custom from then on), the style's own figures again, a colour, the
     * logo moved (shown) and its place kept, the background, Make. */
    virtual void set_base(int style) = 0;
    virtual void set_views(int base, const std::vector<picture_maker::View> &views) = 0;
    virtual void reset() = 0;
    virtual void set_color(int k, int color) = 0;
    virtual void move_logo(int x, int y) = 0;
    virtual void place_logo() = 0;
    virtual void set_background(COLORREF c) = 0;
    virtual void make(HWND owner) = 0;
    /* The window shown for the host (opened, or taken from another host):
     * what it needs asked for (the colours, the pictures). */
    virtual void opened() = 0;
};

/* The window opened for `host' (brought to the front when it is open). */
void open(Host *host);
bool is_open(const Host *host);
/* Closed (when it is `host''s). */
void close(const Host *host);
/* The host's choices or selection changed: shown anew (nothing when the
 * window is not the host's). */
void refill(const Host *host);
/* The logo moved: its numbers and the picture only (a drag). */
void logo_moved(const Host *host);
/* The host's pictures are drawn anew: the window's too. */
void want_picture(const Host *host);
/* A text in the picture's place (the host's colours could not be read ...). */
void say(const Host *host, const std::wstring &text);
/* The host's status line's text: the window's too. */
void status(const Host *host, const std::wstring &text);
/* An answer of the host's maker: true when it is the window's (taken). */
bool answer(const Host *host, const picture_maker::Answer &a);
/* The styles' figures asked of the game again (it may have been built anew). */
void forget_figures();
/* A message of the window taken as a dialog's keys (Tab, Esc); false: not
 * its window's, or not taken. */
bool filter(MSG &m);

} // namespace style_editor
