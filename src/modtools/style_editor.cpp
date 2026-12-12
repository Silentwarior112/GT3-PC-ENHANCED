/* style_editor.cpp - the picture style window (style_editor.h).  No original:
 * new PC code (2026-12-09, ROADMAP 145: addon_cars.cpp's; ROADMAP 146: its
 * own, for the Picture packs tab too). */
#include "modtools/style_editor.h"

#include "modtools/dealer_presets.h"
#include "platform/png_image.h"
#include "platform/ui_text.h"

#include <commctrl.h>
#include <commdlg.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <map>

namespace style_editor {
namespace {

using picture_maker::View;

constexpr const wchar_t *kClass = L"GT3LauncherPictureStyle";
constexpr int kScreenW = 640, kScreenH = 448;
/* The picture maker's slot of the window's picture (the hosts' own: 0, 1). */
constexpr int kSlot = 2;
constexpr const wchar_t *kFile = L"preview_style.png";
constexpr UINT_PTR kTimerLogo = 1, kTimerPicture = 2;
constexpr UINT kLogoTypedMs = 800;          /* a place typed: kept after this pause (or as its box is left) */
constexpr UINT kPictureDelayMs = 250;       /* (the window being sized) */
/* Layout, in 96-DPI units: the window at first, its smallest, the controls' column */
constexpr int kEdW = 1280, kEdH = 800, kEdMinW = 900, kEdMinH = 640;
constexpr int kPanelW = 450, kLabelW = 120, kRowH = 22, kRowGap = 4, kNumW = 66, kHintH = 34;
constexpr int kLogoNumW = 50, kBgNumW = 44, kBtnH = 28;

enum : int {
    IDE_BASE = 4501, IDE_RESET, IDE_CARS, IDE_TWO, IDE_COLOR1, IDE_COLOR2, IDE_LOGO_X, IDE_LOGO_Y,
    IDE_BG_R, IDE_BG_G, IDE_BG_B, IDE_BG_SWATCH, IDE_BG_CHOOSE, IDE_MAKE, IDE_STATUS, IDE_HINT,
    IDE_FIG = 4540,                         /* + a figure: its number; + kFigures more: its slider */
};

/* A figure's row: its name, its slider's ends and step, the decimals of its
 * number (picture_maker::View's figures, in their order; the ends hold every
 * style's own). */
struct FigureRow {
    const wchar_t *label;
    double lo, hi, step;
    int decimals;
};
const FigureRow kFigureRows[picture_maker::kFigures] = {
    {N_(L"Angle around:"), 0.0, 360.0, 0.5, 1},     {N_(L"Camera height:"), -20.0, 90.0, 0.5, 1},
    {N_(L"Distance:"), 0.3, 12.0, 0.05, 2},         {N_(L"Sideways:"), -3.0, 3.0, 0.01, 2},
    {N_(L"Tilt:"), -45.0, 45.0, 0.25, 2},           {N_(L"Front wheels:"), -45.0, 45.0, 0.5, 1},
    {N_(L"Size per metre:"), 0.0, 0.6, 0.0005, 4},  {N_(L"Width at most:"), 0.0, 2.0, 0.0005, 4},
    {N_(L"Height at most:"), 0.0, 2.0, 0.0005, 4},  {N_(L"Anchor X:"), 0.0, 1.0, 0.0005, 4},
    {N_(L"Anchor Y:"), 0.0, 1.0, 0.0005, 4},        {N_(L"Position X:"), -0.5, 1.5, 0.0005, 4},
    {N_(L"Position Y:"), -0.5, 1.5, 0.0005, 4},
};
enum { kFigRound, kFigAbove, kFigAway, kFigSide, kFigRoll, kFigSteer, kFigPerMetre, kFigMaxW, kFigMaxH, kFigBoxX,
       kFigBoxY, kFigAtX, kFigAtY };
constexpr int kCameraFigures = 6;           /* the first six the camera's, the rest the size and the place */

struct Picture {
    RECT rect = {};                         /* its box */
    std::vector<uint8_t> bgra;              /* the picture shown (none: empty) */
    int w = 0, h = 0;
    std::wstring text;                      /* in place of a picture */
    uint32_t serial = 0;                    /* the request waited for (0: none) */
};

struct Window {
    Host *host = nullptr;
    HWND wnd = nullptr, hint = nullptr, status = nullptr;
    HWND baseLabel = nullptr, base = nullptr, reset = nullptr, cars = nullptr, two = nullptr;
    HWND colorLabel[2] = {}, color[2] = {};
    HWND head[2] = {}, line[2] = {};
    HWND figLabel[picture_maker::kFigures] = {}, fig[picture_maker::kFigures] = {}, figEdit[picture_maker::kFigures] = {};
    HWND logoLabel = nullptr, logoX = nullptr, logoY = nullptr;
    HWND bgLabel = nullptr, bg[3] = {}, swatch = nullptr, choose = nullptr, make = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    int car = 0;                            /* the car whose figures are shown: 0 the first colour's, 1 the second's */
    Picture pic;
    bool filling = false;
    /* a drag in the picture: the logo, or the car shown - where it started */
    enum { kDragNone, kDragLogo, kDragCar };
    int drag = kDragNone;
    RECT dragBox = {};
    POINT dragFrom = {}, logoStart = {};
    double atStart[2] = {};
    bool logoMoved = false;                 /* a place typed or dragged, not yet kept */
    COLORREF custom[16] = {};               /* the colour dialog's own */
};
Window ed;

/* The styles' figures as the game gave them (asked once a style: they are
 * the game's own), and why it gave none. */
struct Figures {
    std::map<int, std::vector<View>> views;
    std::map<int, std::wstring> failed;
    uint32_t serial = 0;                    /* asked, not yet answered (0: none) */
    int style = -1;
    const Host *host = nullptr;             /* whose maker was asked */
};
Figures fig;

int px(int v) { return MulDiv(v, (int)ed.dpi, 96); }

State state_now()
{
    State s;
    if (ed.host != nullptr)
        ed.host->state(&s);
    return s;
}

/* A style's figures as the game gave them, its cars' steering as `s' has
 * it (its style's) - empty: not given yet. */
std::vector<View> style_views(const State &s, int style)
{
    const auto it = fig.views.find(style);
    if (it == fig.views.end())
        return std::vector<View>();
    std::vector<View> v = it->second;
    for (size_t i = 0; i < v.size() && i < 2 && style == s.base; i++) {
        const int w = s.wheels[i];
        if (w != picture_maker::kWheelsLeft && w != picture_maker::kWheelsStraight && w != picture_maker::kWheelsRight)
            continue;
        const double steer = v[i].figure[kFigSteer];
        const double turn = v[i].turn > 0.0 ? v[i].turn : std::fabs(steer) > 0.0 ? std::fabs(steer) : 25.0;
        v[i].figure[kFigSteer] = w * turn;
    }
    return v;
}

/* The figures shown and drawn: the thing's own (Custom), else its style's. */
std::vector<View> shown_views(const State &s)
{
    if (s.custom && !s.views.empty())
        return s.views;
    return style_views(s, s.base);
}

/* The view of the car painted in colour `car' (0, 1); -1: none. */
int view_of_car(const std::vector<View> &v, int car)
{
    for (size_t i = 0; i < v.size(); i++)
        if ((v[i].second ? 1 : 0) == car)
            return (int)i;
    return car < (int)v.size() ? car : -1;
}

/* A style's figures asked of the game, when it has not given them. */
void need_views(int style)
{
    if (ed.host == nullptr || style < 0 || style >= picture_maker::kDealerStyles || fig.views.count(style) ||
        fig.failed.count(style) || fig.serial != 0)
        return;
    picture_maker::Request q;
    if (!ed.host->prepare(&q))
        return;
    q.kind = picture_maker::kViews;
    q.style = style;
    fig.serial = q.serial;
    fig.style = style;
    fig.host = ed.host;
    ed.host->ask(q);
}

void invalidate_picture()
{
    if (ed.wnd == nullptr)
        return;
    RECT r = ed.pic.rect;
    InflateRect(&r, 2, 2);
    InvalidateRect(ed.wnd, &r, FALSE);
}

void picture_text(const std::wstring &text)
{
    ed.pic.bgra.clear();
    ed.pic.w = ed.pic.h = 0;
    ed.pic.text = text;
    ed.pic.serial = 0;
    invalidate_picture();
}

/* The window's picture asked for (the size of its box). */
void want_now()
{
    if (ed.wnd == nullptr || ed.host == nullptr)
        return;
    picture_maker::Request q;
    if (!ed.host->picture(&q))
        return;
    q.slot = kSlot;
    q.width = std::max<int>(picture_maker::kSideMin, ed.pic.rect.right - ed.pic.rect.left);
    q.height = std::max<int>(picture_maker::kSideMin, ed.pic.rect.bottom - ed.pic.rect.top);
    q.name = kFile;
    if (ed.pic.bgra.empty())
        picture_text(tr(L"Drawing..."));
    ed.pic.serial = q.serial;
    ed.host->ask(q);
}

bool read_picture(const std::wstring &file)
{
    HANDLE f = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size = {};
    std::string bytes;
    DWORD got = 0;
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (1LL << 30)) {
        bytes.resize((size_t)size.QuadPart);
        if (!ReadFile(f, &bytes[0], (DWORD)bytes.size(), &got, nullptr) || got != bytes.size())
            bytes.clear();
    }
    CloseHandle(f);
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    if (bytes.empty() || !png_image::decode(bytes.data(), bytes.size(), &rgba, &w, &h))
        return false;
    ed.pic.bgra.resize(rgba.size());
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        ed.pic.bgra[i] = rgba[i + 2];
        ed.pic.bgra[i + 1] = rgba[i + 1];
        ed.pic.bgra[i + 2] = rgba[i];
        ed.pic.bgra[i + 3] = 255;
    }
    ed.pic.w = w;
    ed.pic.h = h;
    ed.pic.text.clear();
    return true;
}

std::wstring figure_text(int f, double v)
{
    wchar_t t[32];
    swprintf(t, 32, L"%.*f", kFigureRows[f].decimals, v + 0.0);     /* (+ 0.0: a mirrored 0 not "-0.0") */
    if (wcsspn(t, L"-0.") == wcslen(t) && t[0] == L'-')
        memmove(t, t + 1, wcslen(t) * sizeof(wchar_t));     /* (nor a small one rounded to "-0.00") */
    return t;
}

int slider_pos(int f, double v)
{
    const FigureRow &row = kFigureRows[f];
    return (int)std::lround((std::min(row.hi, std::max(row.lo, v)) - row.lo) / row.step);
}

void set_number(HWND edit, int v) { SetWindowTextW(edit, std::to_wstring(v).c_str()); }

/* A control's text set when it is another (no flicker when it is the same). */
void set_text(HWND h, const std::wstring &text)
{
    wchar_t t[1024] = L"";
    GetWindowTextW(h, t, 1024);
    if (text != t)
        SetWindowTextW(h, text.c_str());
}

int edit_number(HWND edit)
{
    wchar_t t[16] = L"";
    GetWindowTextW(edit, t, 16);
    return _wtoi(t);
}

/* The logo's numbers (the box being typed in keeps its text). */
void show_logo(const State &s)
{
    const bool was = ed.filling;
    ed.filling = true;
    if (GetFocus() != ed.logoX)
        SetWindowTextW(ed.logoX, s.name.empty() ? L"" : std::to_wstring(s.logo.x).c_str());
    if (GetFocus() != ed.logoY)
        SetWindowTextW(ed.logoY, s.name.empty() ? L"" : std::to_wstring(s.logo.y).c_str());
    ed.filling = was;
}

/* The controls show what the host has chosen. */
void fill()
{
    if (ed.wnd == nullptr)
        return;
    const State s = state_now();
    const bool was = ed.filling;
    ed.filling = true;
    set_text(ed.wnd, !s.name.empty() ? trf(L"Picture style - %s", s.name.c_str()) : std::wstring(tr(L"Picture style")));
    set_text(ed.hint, std::wstring(tr(L"Every figure of the dealer picture's cars, as the game draws them. Drag the logo "
                                      L"or a car in the picture to move it; the mouse wheel over it sizes the car.")) +
                          (s.keep.empty() ? std::wstring() : L" " + s.keep));
    const bool can = s.can;
    const bool colors = can && !s.colors.empty();
    SendMessageW(ed.base, CB_SETCURSEL, s.name.empty() ? (WPARAM)-1 : (WPARAM)s.base, 0);
    const std::vector<View> v = s.name.empty() ? std::vector<View>() : shown_views(s);
    if (!s.name.empty() && v.empty())
        need_views(s.base);
    /* the cars' tabs: one a car */
    const int cars = std::max<int>(1, (int)v.size());
    while (TabCtrl_GetItemCount(ed.cars) > cars)
        TabCtrl_DeleteItem(ed.cars, TabCtrl_GetItemCount(ed.cars) - 1);
    while (TabCtrl_GetItemCount(ed.cars) < cars) {
        const int k = TabCtrl_GetItemCount(ed.cars);
        const std::wstring t = trf(L"Car %d", k + 1);
        TCITEMW it = {};
        it.mask = TCIF_TEXT;
        it.pszText = const_cast<wchar_t *>(t.c_str());
        TabCtrl_InsertItem(ed.cars, k, &it);
    }
    if (ed.car >= cars)
        ed.car = 0;
    TabCtrl_SetCurSel(ed.cars, ed.car);
    SendMessageW(ed.two, BM_SETCHECK, v.size() > 1 ? BST_CHECKED : BST_UNCHECKED, 0);
    /* the colours */
    for (int k = 0; k < 2; k++) {
        SendMessageW(ed.color[k], CB_RESETCONTENT, 0, 0);
        if (!colors)
            continue;
        for (size_t i = 0; i < s.colors.size(); i++) {
            const std::wstring t = std::to_wstring(i + 1) + L": " + s.colors[i];
            SendMessageW(ed.color[k], CB_ADDSTRING, 0, (LPARAM)t.c_str());
        }
        SendMessageW(ed.color[k], CB_SETCURSEL, (WPARAM)s.color[k], 0);
    }
    /* the car's figures */
    const int vi = view_of_car(v, ed.car);
    for (int f = 0; f < picture_maker::kFigures; f++) {
        const double value = vi >= 0 ? v[(size_t)vi].figure[f] : 0.0;
        if (GetFocus() != ed.figEdit[f])
            SetWindowTextW(ed.figEdit[f], vi >= 0 ? figure_text(f, value).c_str() : L"");
        SendMessageW(ed.fig[f], TBM_SETPOS, TRUE, (LPARAM)slider_pos(f, value));
        EnableWindow(ed.fig[f], can && vi >= 0);
        EnableWindow(ed.figEdit[f], can && vi >= 0);
        EnableWindow(ed.figLabel[f], can && vi >= 0);
    }
    show_logo(s);
    for (int i = 0; i < 3; i++)
        if (GetFocus() != ed.bg[i]) {
            if (s.haveBackground)
                set_number(ed.bg[i], i == 0 ? GetRValue(s.background) : i == 1 ? GetGValue(s.background) : GetBValue(s.background));
            else
                SetWindowTextW(ed.bg[i], L"");
        }
    InvalidateRect(ed.swatch, nullptr, TRUE);
    set_text(ed.make, s.make);
    ShowWindow(ed.make, s.make.empty() ? SW_HIDE : SW_SHOWNA);
    EnableWindow(ed.base, can);
    EnableWindow(ed.reset, can && s.custom);
    EnableWindow(ed.cars, can && !v.empty());
    EnableWindow(ed.two, can && !v.empty());
    EnableWindow(ed.color[0], colors);
    EnableWindow(ed.color[1], colors && v.size() > 1);
    EnableWindow(ed.colorLabel[1], can && v.size() > 1);
    EnableWindow(ed.logoX, !s.name.empty());
    EnableWindow(ed.logoY, !s.name.empty());
    for (HWND h : {ed.bg[0], ed.bg[1], ed.bg[2], ed.choose})
        EnableWindow(h, can);
    EnableWindow(ed.make, s.makeOn);
    /* nothing to draw: why; no figures (an older game, which still draws the style): why, under the picture */
    if (!can)
        picture_text(s.why);
    else if (v.empty() && fig.failed.count(s.base))
        SetWindowTextW(ed.status, fig.failed[s.base].c_str());
    ed.filling = was;
}

/* The thing's own figures - those shown at the first change (its style
 * Custom from then on) - into `out'; false: none to change (nothing
 * selected, the figures not given yet). */
bool own_views(State *s, std::vector<View> *out)
{
    *s = state_now();
    if (!s->can)
        return false;
    *out = shown_views(*s);
    return !out->empty();
}

/* A figure of the car shown set (a slider moved, a number typed). */
void set_figure(int f, double value, bool fromSlider)
{
    State s;
    std::vector<View> v;
    if (!own_views(&s, &v))
        return;
    const int vi = view_of_car(v, ed.car);
    if (vi < 0)
        return;
    const FigureRow &row = kFigureRows[f];
    if (f == kFigRound) {
        value = std::fmod(value, 360.0);
        if (value < 0.0)
            value += 360.0;
    }
    value = std::min(row.hi, std::max(row.lo, value));
    v[(size_t)vi].figure[f] = value;
    ed.host->set_views(s.base, v);
    ed.filling = true;
    if (fromSlider)
        SetWindowTextW(ed.figEdit[f], figure_text(f, value).c_str());
    else
        SendMessageW(ed.fig[f], TBM_SETPOS, TRUE, (LPARAM)slider_pos(f, value));
    ed.filling = false;
    EnableWindow(ed.reset, TRUE);
}

/* The car shown dragged to Position X, Y. */
void move_car(double x, double y)
{
    State s;
    std::vector<View> v;
    if (!own_views(&s, &v))
        return;
    const int vi = view_of_car(v, ed.car);
    if (vi < 0)
        return;
    ed.filling = true;
    for (int f : {kFigAtX, kFigAtY}) {
        const double value = std::min(kFigureRows[f].hi, std::max(kFigureRows[f].lo, f == kFigAtX ? x : y));
        v[(size_t)vi].figure[f] = value;
        SetWindowTextW(ed.figEdit[f], figure_text(f, value).c_str());
        SendMessageW(ed.fig[f], TBM_SETPOS, TRUE, (LPARAM)slider_pos(f, value));
    }
    ed.filling = false;
    ed.host->set_views(s.base, v);
    EnableWindow(ed.reset, TRUE);
}

/* The mouse wheel over the picture: the car shown larger or smaller (its
 * size's figures that are on, by 5 % a notch). */
void wheel_size(int delta)
{
    State s;
    std::vector<View> v;
    if (!own_views(&s, &v))
        return;
    const int vi = view_of_car(v, ed.car);
    if (vi < 0)
        return;
    const double k = std::pow(1.05, (double)delta / WHEEL_DELTA);
    ed.filling = true;
    for (int f : {kFigPerMetre, kFigMaxW, kFigMaxH}) {
        double &value = v[(size_t)vi].figure[f];
        if (value <= 0.0)
            continue;
        value = std::min(kFigureRows[f].hi, std::max(kFigureRows[f].step, value * k));
        SetWindowTextW(ed.figEdit[f], figure_text(f, value).c_str());
        SendMessageW(ed.fig[f], TBM_SETPOS, TRUE, (LPARAM)slider_pos(f, value));
    }
    ed.filling = false;
    ed.host->set_views(s.base, v);
    EnableWindow(ed.reset, TRUE);
}

/* Two cars or one: a second car the style's own second (the style it started
 * from has one), else the first's mirror (from the other side, at the
 * picture's other half), in the second colour; one: the second colour's car
 * gone. */
void set_two(bool two)
{
    State s;
    std::vector<View> v;
    if (!own_views(&s, &v))
        return;
    if (two && v.size() == 1) {
        const std::vector<View> style = style_views(s, s.base);
        const int own = style.size() > 1 ? view_of_car(style, v[0].second ? 0 : 1) : -1;
        View n = own >= 0 ? style[(size_t)own] : v[0];
        if (own < 0) {
            n.figure[kFigRound] = std::fmod(n.figure[kFigRound] + 180.0, 360.0);
            n.figure[kFigSide] = -n.figure[kFigSide];
            n.figure[kFigSteer] = -n.figure[kFigSteer];
            n.figure[kFigBoxX] = 1.0 - n.figure[kFigBoxX];
            n.figure[kFigAtX] = 1.0 - n.figure[kFigAtX];
        }
        n.second = !v[0].second;
        v.push_back(n);
        ed.car = n.second ? 1 : 0;
    } else if (!two && v.size() > 1) {
        const int gone = view_of_car(v, 1);
        v.erase(v.begin() + (gone >= 0 ? gone : (int)v.size() - 1));
        v[0].second = false;
        ed.car = 0;
    } else {
        return;
    }
    ed.host->set_views(s.base, v);
    fill();
}

/* The logo's place typed (shown at once, kept after a pause or as its box is
 * left), dragged (kept when let go). */
void logo_typed()
{
    const State s = state_now();
    if (s.name.empty())
        return;
    auto number = [](HWND h, LONG keep) {
        wchar_t t[16] = L"";
        GetWindowTextW(h, t, 16);
        return t[0] != 0 ? _wtoi(t) : (int)keep;
    };
    const int x = std::min(kScreenW - 1, std::max(0, number(ed.logoX, s.logo.x)));
    const int y = std::min(kScreenH - 1, std::max(0, number(ed.logoY, s.logo.y)));
    ed.logoMoved = true;
    ed.host->move_logo(x, y);
    SetTimer(ed.wnd, kTimerLogo, kLogoTypedMs, nullptr);
}

void logo_keep()
{
    if (ed.wnd != nullptr)
        KillTimer(ed.wnd, kTimerLogo);
    if (!ed.logoMoved || ed.host == nullptr)
        return;
    ed.logoMoved = false;
    ed.host->place_logo();
}

/* ---- the picture and the mouse ------------------------------------------------------------- */

bool logo_rect(RECT *out)
{
    Logo l;
    if (ed.host == nullptr || ed.pic.bgra.empty() || !ed.host->logo(&l))
        return false;
    const RECT &b = ed.pic.rect;
    const int bw = b.right - b.left, bh = b.bottom - b.top;
    *out = RECT{b.left + MulDiv(l.at.x, bw, kScreenW), b.top + MulDiv(l.at.y, bh, kScreenH),
                b.left + MulDiv(l.at.x + l.size.cx, bw, kScreenW), b.top + MulDiv(l.at.y + l.size.cy, bh, kScreenH)};
    return true;
}

bool over_logo(POINT pt)
{
    RECT r;
    return logo_rect(&r) && PtInRect(&r, pt);
}

bool over_picture(POINT pt) { return !ed.pic.bgra.empty() && PtInRect(&ed.pic.rect, pt); }

/* The button pressed at `pt': the logo dragged from there, else the car
 * whose figures are shown. */
void drag_start(POINT pt)
{
    if (!over_picture(pt))
        return;
    const State s = state_now();
    ed.dragBox = ed.pic.rect;
    ed.dragFrom = pt;
    if (over_logo(pt)) {
        ed.drag = Window::kDragLogo;
        ed.logoStart = s.logo;
    } else {
        const std::vector<View> v = s.can ? shown_views(s) : std::vector<View>();
        const int vi = view_of_car(v, ed.car);
        if (vi < 0)
            return;
        ed.atStart[0] = v[(size_t)vi].figure[kFigAtX];
        ed.atStart[1] = v[(size_t)vi].figure[kFigAtY];
        ed.drag = Window::kDragCar;
    }
    SetCapture(ed.wnd);
}

void drag_move(POINT pt)
{
    const int bw = std::max<int>(1, ed.dragBox.right - ed.dragBox.left), bh = std::max<int>(1, ed.dragBox.bottom - ed.dragBox.top);
    if (ed.drag == Window::kDragLogo) {
        ed.logoMoved = true;
        ed.host->move_logo(std::min(kScreenW - 1, std::max(0, (int)ed.logoStart.x + MulDiv(pt.x - ed.dragFrom.x, kScreenW, bw))),
                           std::min(kScreenH - 1, std::max(0, (int)ed.logoStart.y + MulDiv(pt.y - ed.dragFrom.y, kScreenH, bh))));
    } else if (ed.drag == Window::kDragCar) {
        move_car(ed.atStart[0] + (double)(pt.x - ed.dragFrom.x) / bw, ed.atStart[1] + (double)(pt.y - ed.dragFrom.y) / bh);
    }
}

void drag_end()
{
    const int was = ed.drag;
    ed.drag = Window::kDragNone;
    if (GetCapture() == ed.wnd)
        ReleaseCapture();
    if (was == Window::kDragLogo)
        logo_keep();
}

/* The picture stretched over its box with the logo where it goes (no logo
 * picture: a dotted frame there), else its text. */
void paint(HDC dc)
{
    const Picture &v = ed.pic;
    if (v.rect.right <= v.rect.left)
        return;
    RECT frame = v.rect;
    InflateRect(&frame, 1, 1);
    FrameRect(dc, &frame, GetSysColorBrush(COLOR_3DSHADOW));
    if (!v.bgra.empty()) {
        Logo l;
        const bool logo = ed.host != nullptr && ed.host->logo(&l);
        const std::vector<uint8_t> *pixels = &v.bgra;
        std::vector<uint8_t> withLogo;
        if (logo && l.rgba != nullptr && !l.rgba->empty()) {
            withLogo = v.bgra;
            dealer_presets::Place at;
            at.x = l.at.x;
            at.y = l.at.y;
            at.w = l.size.cx;
            at.h = l.size.cy;
            dealer_presets::blend_logo(&withLogo, v.w, v.h, *l.rgba, l.w, l.h, at);
            pixels = &withLogo;
        }
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = v.w;
        bi.bmiHeader.biHeight = -v.h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        const int old = SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchDIBits(dc, v.rect.left, v.rect.top, v.rect.right - v.rect.left, v.rect.bottom - v.rect.top, 0, 0, v.w, v.h,
                      pixels->data(), &bi, DIB_RGB_COLORS, SRCCOPY);
        SetStretchBltMode(dc, old);
        RECT lr;
        if (logo && (l.rgba == nullptr || l.rgba->empty()) && logo_rect(&lr)) {
            HPEN pen = CreatePen(PS_DOT, 1, RGB(255, 255, 255));
            HGDIOBJ oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            const int oldMode = SetBkMode(dc, OPAQUE);
            const COLORREF oldBk = SetBkColor(dc, RGB(0, 0, 0));
            Rectangle(dc, lr.left, lr.top, lr.right, lr.bottom);
            SetBkColor(dc, oldBk);
            SetBkMode(dc, oldMode);
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }
        return;
    }
    FillRect(dc, &v.rect, GetSysColorBrush(COLOR_3DFACE));
    if (v.text.empty())
        return;
    HGDIOBJ old = SelectObject(dc, ed.font != nullptr ? ed.font : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    RECT box = v.rect;
    InflateRect(&box, -px(8), -px(8));
    RECT need = box;
    DrawTextW(dc, v.text.c_str(), -1, &need, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    box.top += std::max<LONG>(0, ((box.bottom - box.top) - (need.bottom - need.top)) / 2);
    DrawTextW(dc, v.text.c_str(), -1, &box, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
}

/* ---- the window ---------------------------------------------------------------------------- */

void make_font()
{
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    HFONT f = nullptr;
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, ed.dpi))
        f = CreateFontIndirectW(&ncm.lfMessageFont);
    for (HWND c = GetWindow(ed.wnd, GW_CHILD); c != nullptr; c = GetWindow(c, GW_HWNDNEXT))
        SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
    if (ed.font != nullptr)
        DeleteObject(ed.font);
    ed.font = f;
}

int text_w(HWND c)
{
    wchar_t t[200];
    GetWindowTextW(c, t, 200);
    SIZE s = {};
    HDC dc = GetDC(c);
    HGDIOBJ old = SelectObject(dc, ed.font != nullptr ? ed.font : GetStockObject(DEFAULT_GUI_FONT));
    GetTextExtentPoint32W(dc, t, (int)wcslen(t), &s);
    SelectObject(dc, old);
    ReleaseDC(c, dc);
    return (int)s.cx;
}

/* The column of controls on the right, the picture as large as the rest
 * allows (4:3, as the game shows its 640 x 448), the hint over it, the
 * status line under it. */
void layout()
{
    RECT rc;
    GetClientRect(ed.wnd, &rc);
    const int W = rc.right, H = rc.bottom, m = px(10), gap = px(8), rowH = px(kRowH), step = px(kRowH + kRowGap);
    auto put = [](HWND c, int x, int y, int w, int h) {
        SetWindowPos(c, nullptr, x, y, std::max(0, w), std::max(0, h), SWP_NOZORDER | SWP_NOACTIVATE);
    };
    const int panelW = std::min(px(kPanelW), W / 2), x0 = W - m - panelW;
    int label = px(kLabelW);
    for (HWND c : ed.figLabel)
        label = std::max(label, text_w(c) + px(8));
    for (HWND c : {ed.baseLabel, ed.colorLabel[0], ed.colorLabel[1], ed.logoLabel, ed.bgLabel})
        label = std::max(label, text_w(c) + px(8));
    label = std::min(label, panelW / 2);
    const int fieldX = x0 + label, fieldW = panelW - label, numW = px(kNumW);
    int y = m;
    const int resetW = std::min(fieldW / 3, text_w(ed.reset) + px(24));
    put(ed.baseLabel, x0, y + px(4), label, rowH);
    put(ed.base, fieldX, y, fieldW - resetW - px(6), px(300));
    put(ed.reset, fieldX + fieldW - resetW, y - px(1), resetW, rowH + px(2));
    y += step;
    const int twoW = std::min(panelW / 2, text_w(ed.two) + px(28));
    put(ed.cars, x0, y, panelW - twoW - px(6), px(24));
    put(ed.two, x0 + panelW - twoW, y + px(2), twoW, rowH);
    y += px(24) + px(6);
    for (int k = 0; k < 2; k++) {
        put(ed.colorLabel[k], x0, y + px(4), label, rowH);
        put(ed.color[k], fieldX, y, fieldW, px(300));
        y += step;
    }
    for (int f = 0; f < picture_maker::kFigures; f++) {
        if (f == 0 || f == kCameraFigures) {
            const int k = f == 0 ? 0 : 1, head = text_w(ed.head[k]);
            put(ed.head[k], x0, y + px(2), std::min(head + px(4), panelW), px(18));
            put(ed.line[k], x0 + head + px(8), y + px(10), std::max(0, panelW - head - px(8)), px(2));
            y += px(22);
        }
        put(ed.figLabel[f], x0, y + px(4), label, rowH);
        put(ed.fig[f], fieldX, y, fieldW - numW - px(4), rowH);
        put(ed.figEdit[f], fieldX + fieldW - numW, y, numW, rowH);
        y += step;
    }
    y += px(4);
    put(ed.logoLabel, x0, y + px(4), label, rowH);
    put(ed.logoX, fieldX, y, px(kLogoNumW), rowH);
    put(ed.logoY, fieldX + px(kLogoNumW + 4), y, px(kLogoNumW), rowH);
    y += step;
    put(ed.bgLabel, x0, y + px(4), label, rowH);
    int x = fieldX;
    for (int i = 0; i < 3; i++) {
        put(ed.bg[i], x, y, px(kBgNumW), rowH);
        x += px(kBgNumW + 4);
    }
    put(ed.swatch, x + px(2), y, rowH, rowH);
    x += px(2) + rowH + px(6);
    put(ed.choose, x, y - px(1), std::max(px(60), x0 + panelW - x), rowH + px(2));
    y += step + px(4);
    put(ed.make, x0, std::max(y, H - m - px(kBtnH)), panelW, px(kBtnH));
    /* the left: the hint, the picture, the status */
    const int lw = std::max(0, x0 - gap - m), top = m + px(kHintH) + gap, statusY = H - m - px(20);
    put(ed.hint, m, m, lw, px(kHintH));
    put(ed.status, m, statusY, lw, px(20));
    int bw = lw, bh = bw * 3 / 4;
    if (bh > statusY - gap - top) {
        bh = std::max(0, statusY - gap - top);
        bw = bh * 4 / 3;
    }
    ed.pic.rect = RECT{m, top, m + bw, top + bh};
    InvalidateRect(ed.wnd, nullptr, TRUE);
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD ex = 0)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, ed.wnd, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(ed.wnd, GWLP_HINSTANCE), nullptr);
}

void create_controls()
{
    ed.hint = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, IDE_HINT);
    ed.baseLabel = make(WC_STATICW, tr(L"Start from:"), SS_LEFT | SS_NOPREFIX, -1);
    ed.base = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDE_BASE);
    for (const auto &s : dealer_presets::kStyles)
        SendMessageW(ed.base, CB_ADDSTRING, 0, (LPARAM)tr(s.name));
    ed.reset = make(WC_BUTTONW, tr(L"&Reset"), WS_TABSTOP | BS_PUSHBUTTON, IDE_RESET);
    ed.cars = make(WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS, IDE_CARS);
    ed.two = make(WC_BUTTONW, tr(L"&Two cars"), WS_TABSTOP | BS_AUTOCHECKBOX, IDE_TWO);
    const wchar_t *colorLabels[2] = {tr(L"Car 1 color:"), tr(L"Car 2 color:")};
    for (int k = 0; k < 2; k++) {
        ed.colorLabel[k] = make(WC_STATICW, colorLabels[k], SS_LEFT | SS_NOPREFIX, -1);
        ed.color[k] = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDE_COLOR1 + k);
    }
    const wchar_t *heads[2] = {tr(L"Camera"), tr(L"Size and place")};
    for (int k = 0; k < 2; k++) {
        ed.head[k] = make(WC_STATICW, heads[k], SS_LEFT | SS_NOPREFIX, -1);
        ed.line[k] = make(WC_STATICW, L"", SS_ETCHEDHORZ, -1);
    }
    for (int f = 0; f < picture_maker::kFigures; f++) {
        const FigureRow &row = kFigureRows[f];
        ed.figLabel[f] = make(WC_STATICW, tr(row.label), SS_LEFT | SS_NOPREFIX, -1);
        ed.fig[f] = make(TRACKBAR_CLASSW, L"", WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, IDE_FIG + picture_maker::kFigures + f);
        SendMessageW(ed.fig[f], TBM_SETRANGEMIN, FALSE, 0);
        SendMessageW(ed.fig[f], TBM_SETRANGEMAX, TRUE, (LPARAM)slider_pos(f, row.hi));
        SendMessageW(ed.fig[f], TBM_SETLINESIZE, 0, 1);
        SendMessageW(ed.fig[f], TBM_SETPAGESIZE, 0, (LPARAM)std::max(1, slider_pos(f, row.hi) / 20));
        ed.figEdit[f] = make(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, IDE_FIG + f, WS_EX_CLIENTEDGE);
        SendMessageW(ed.figEdit[f], EM_SETLIMITTEXT, 12, 0);
    }
    ed.logoLabel = make(WC_STATICW, tr(L"Logo position:"), SS_LEFT | SS_NOPREFIX, -1);
    ed.logoX = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDE_LOGO_X, WS_EX_CLIENTEDGE);
    ed.logoY = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDE_LOGO_Y, WS_EX_CLIENTEDGE);
    SendMessageW(ed.logoX, EM_SETLIMITTEXT, 3, 0);
    SendMessageW(ed.logoY, EM_SETLIMITTEXT, 3, 0);
    ed.bgLabel = make(WC_STATICW, tr(L"Background (R, G, B):"), SS_LEFT | SS_NOPREFIX, -1);
    for (int i = 0; i < 3; i++) {
        ed.bg[i] = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDE_BG_R + i, WS_EX_CLIENTEDGE);
        SendMessageW(ed.bg[i], EM_SETLIMITTEXT, 3, 0);
    }
    ed.swatch = make(WC_STATICW, L"", SS_OWNERDRAW, IDE_BG_SWATCH);
    ed.choose = make(WC_BUTTONW, tr(L"Choose..."), WS_TABSTOP | BS_PUSHBUTTON, IDE_BG_CHOOSE);
    ed.make = make(WC_BUTTONW, L"", WS_TABSTOP | BS_PUSHBUTTON, IDE_MAKE);
    ed.status = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDE_STATUS);
}

/* A number typed in a figure's box (a comma taken as the point). */
void figure_typed(int f)
{
    wchar_t t[32] = L"";
    GetWindowTextW(ed.figEdit[f], t, 32);
    for (wchar_t *p = t; *p != 0; p++)
        if (*p == L',')
            *p = L'.';
    wchar_t *end = nullptr;
    const double v = wcstod(t, &end);
    if (end == t)
        return;                             /* (nothing a number yet: "-", "") */
    set_figure(f, v, false);
}

void command(int id, int code)
{
    if (id == IDCANCEL) {
        DestroyWindow(ed.wnd);
        return;
    }
    if (ed.filling || ed.host == nullptr)
        return;
    if (id >= IDE_FIG && id < IDE_FIG + picture_maker::kFigures) {
        if (code == EN_CHANGE && GetFocus() == ed.figEdit[id - IDE_FIG])
            figure_typed(id - IDE_FIG);
        else if (code == EN_KILLFOCUS)
            fill();                         /* (the number as it was taken) */
        return;
    }
    if (id == IDE_LOGO_X || id == IDE_LOGO_Y) {
        if (code == EN_CHANGE && GetFocus() == GetDlgItem(ed.wnd, id))
            logo_typed();
        else if (code == EN_KILLFOCUS)
            logo_keep();
        return;
    }
    const State s = state_now();
    if (!s.can)
        return;
    if (id == IDE_BASE && code == CBN_SELCHANGE) {
        const int b = (int)SendMessageW(ed.base, CB_GETCURSEL, 0, 0);
        if (b >= 0 && b < picture_maker::kDealerStyles) {
            ed.host->set_base(b);
            fill();
        }
    } else if (id == IDE_RESET && code == BN_CLICKED) {
        ed.host->reset();
        fill();
    } else if (id == IDE_TWO && code == BN_CLICKED) {
        set_two(SendMessageW(ed.two, BM_GETCHECK, 0, 0) == BST_CHECKED);
    } else if ((id == IDE_COLOR1 || id == IDE_COLOR2) && code == CBN_SELCHANGE) {
        const int k = id - IDE_COLOR1;
        ed.host->set_color(k, std::max(0, (int)SendMessageW(ed.color[k], CB_GETCURSEL, 0, 0)));
        fill();
    } else if (id >= IDE_BG_R && id <= IDE_BG_B && code == EN_CHANGE && GetFocus() == GetDlgItem(ed.wnd, id)) {
        int v[3];
        for (int i = 0; i < 3; i++)
            v[i] = std::min(255, std::max(0, edit_number(ed.bg[i])));
        ed.host->set_background(RGB(v[0], v[1], v[2]));
        InvalidateRect(ed.swatch, nullptr, TRUE);
    } else if (id == IDE_BG_CHOOSE && code == BN_CLICKED) {
        CHOOSECOLORW cc = {};
        cc.lStructSize = sizeof(cc);
        cc.hwndOwner = ed.wnd;
        cc.rgbResult = s.background;
        cc.lpCustColors = ed.custom;
        cc.Flags = CC_RGBINIT | CC_FULLOPEN;
        if (!ChooseColorW(&cc) || ed.host == nullptr)
            return;
        ed.host->set_background(cc.rgbResult);
        fill();
    } else if (id == IDE_MAKE && code == BN_CLICKED) {
        ed.host->make(ed.wnd);
        fill();                             /* (its button off while it is made) */
    }
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        if (ed.wnd != nullptr) {
            layout();
            SetTimer(h, kTimerPicture, kPictureDelayMs, nullptr);   /* (the picture's size) */
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = reinterpret_cast<MINMAXINFO *>(lp);
        const UINT dpi = ed.wnd != nullptr ? ed.dpi : GetDpiForWindow(h);
        mm->ptMinTrackSize.x = MulDiv(kEdMinW, (int)dpi, 96);
        mm->ptMinTrackSize.y = MulDiv(kEdMinH, (int)dpi, 96);
        return 0;
    }
    case WM_DPICHANGED: {
        ed.dpi = HIWORD(wp);
        make_font();
        const RECT *r = reinterpret_cast<const RECT *>(lp);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout();
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        paint(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == kTimerLogo) {
            logo_keep();
        } else if (wp == kTimerPicture) {
            KillTimer(h, kTimerPicture);
            want_now();
        }
        return 0;
    case WM_HSCROLL: {
        const HWND bar = reinterpret_cast<HWND>(lp);
        for (int f = 0; f < picture_maker::kFigures; f++)
            if (bar != nullptr && bar == ed.fig[f] && !ed.filling) {
                const int pos = (int)SendMessageW(bar, TBM_GETPOS, 0, 0);
                set_figure(f, kFigureRows[f].lo + pos * kFigureRows[f].step, true);
            }
        return 0;
    }
    case WM_NOTIFY: {
        const NMHDR *n = reinterpret_cast<const NMHDR *>(lp);
        if (n->hwndFrom == ed.cars && n->code == TCN_SELCHANGE) {
            ed.car = std::max(0, TabCtrl_GetCurSel(ed.cars));
            fill();
        }
        return 0;
    }
    case WM_COMMAND:
        command(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && reinterpret_cast<HWND>(wp) == h) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            const bool logo = ed.drag == Window::kDragLogo || (ed.drag == Window::kDragNone && over_logo(pt));
            if (ed.drag != Window::kDragNone || over_picture(pt)) {
                SetCursor(LoadCursorW(nullptr, logo ? IDC_SIZEALL : IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONDOWN:
        SetFocus(h);                        /* (a box being typed in: its number kept as it is left) */
        drag_start(POINT{(short)LOWORD(lp), (short)HIWORD(lp)});
        return 0;
    case WM_MOUSEMOVE:
        if (ed.drag != Window::kDragNone)
            drag_move(POINT{(short)LOWORD(lp), (short)HIWORD(lp)});
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (ed.drag != Window::kDragNone)
            drag_end();
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        ScreenToClient(h, &pt);
        if (over_picture(pt))
            wheel_size(GET_WHEEL_DELTA_WPARAM(wp));
        return 0;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = reinterpret_cast<const DRAWITEMSTRUCT *>(lp);
        if (d->hwndItem == ed.swatch) {
            const State s = state_now();
            HBRUSH b = CreateSolidBrush(s.haveBackground ? s.background : GetSysColor(COLOR_3DFACE));
            FillRect(d->hDC, &d->rcItem, b);
            DeleteObject(b);
            FrameRect(d->hDC, &d->rcItem, GetSysColorBrush(COLOR_3DSHADOW));
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: {
        ed.drag = Window::kDragNone;
        logo_keep();                        /* (a place typed or dragged: kept) */
        if (ed.font != nullptr)
            DeleteObject(ed.font);
        COLORREF custom[16];
        memcpy(custom, ed.custom, sizeof(custom));
        ed = Window();
        memcpy(ed.custom, custom, sizeof(custom));
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

void open(Host *host)
{
    if (host == nullptr)
        return;
    if (ed.wnd != nullptr) {
        if (ed.host != host) {
            logo_keep();                    /* (the other host's place moved: kept) */
            ed.host = host;
            ed.car = 0;
            ed.pic = Picture{ed.pic.rect};
            SetWindowTextW(ed.status, L"");  /* PC (2026-12-09): not the other host's last line */
            fill();
            host->opened();
        }
        if (IsIconic(ed.wnd))
            ShowWindow(ed.wnd, SW_RESTORE);
        SetForegroundWindow(ed.wnd);
        return;
    }
    HWND owner = GetAncestor(host->owner(), GA_ROOT);
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(owner, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClass;
        wc.hIcon = (HICON)GetClassLongPtrW(owner, GCLP_HICON);
        wc.hIconSm = (HICON)GetClassLongPtrW(owner, GCLP_HICONSM);
        registered = RegisterClassExW(&wc) != 0;
    }
    /* its size: kEdW x kEdH at the owner's DPI, within the work area of the owner's screen, centred there */
    const UINT dpi = GetDpiForWindow(owner);
    RECT work = {0, 0, 1920, 1080};
    MONITORINFO mi = {sizeof(mi)};
    if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi))
        work = mi.rcWork;
    const int ww = std::min(MulDiv(kEdW, (int)dpi, 96), (int)(work.right - work.left)),
              wh = std::min(MulDiv(kEdH, (int)dpi, 96), (int)(work.bottom - work.top));
    const int wx = work.left + (work.right - work.left - ww) / 2, wy = work.top + (work.bottom - work.top - wh) / 2;
    const COLORREF *custom = ed.custom;
    Window fresh;
    memcpy(fresh.custom, custom, sizeof(fresh.custom));
    ed = fresh;
    ed.host = host;
    HWND w = CreateWindowExW(WS_EX_CONTROLPARENT, kClass, tr(L"Picture style"), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, wx,
                             wy, ww, wh, owner, nullptr, inst, nullptr);
    if (w == nullptr) {
        ed.host = nullptr;
        return;
    }
    ed.wnd = w;
    ed.dpi = GetDpiForWindow(w);
    create_controls();
    make_font();
    layout();
    fill();
    ShowWindow(w, SW_SHOW);
    host->opened();
}

bool is_open(const Host *host) { return ed.wnd != nullptr && ed.host == host; }

void close(const Host *host)
{
    if (is_open(host))
        DestroyWindow(ed.wnd);
}

void refill(const Host *host)
{
    if (is_open(host))
        fill();
}

void logo_moved(const Host *host)
{
    if (!is_open(host))
        return;
    show_logo(state_now());
    invalidate_picture();
}

void want_picture(const Host *host)
{
    if (is_open(host))
        want_now();
}

void say(const Host *host, const std::wstring &text)
{
    if (is_open(host))
        picture_text(text);
}

void status(const Host *host, const std::wstring &text)
{
    if (is_open(host))
        SetWindowTextW(ed.status, text.c_str());
}

bool answer(const Host *host, const picture_maker::Answer &a)
{
    if (a.kind == picture_maker::kViews) {
        if (host != fig.host || a.serial != fig.serial || fig.serial == 0)
            return false;
        fig.serial = 0;
        if (a.ok)
            fig.views[fig.style] = a.views;
        else if (!a.why.empty())
            fig.failed[fig.style] = a.why;
        if (ed.wnd != nullptr) {            /* (the game's figures: whichever host the window is now) */
            fill();
            want_now();                     /* (the picture follows what the window shows) */
        }
        return true;
    }
    if (a.kind != picture_maker::kPicture || a.slot != kSlot)
        return false;
    if (!is_open(host) || a.serial != ed.pic.serial)
        return true;                        /* (an older one's: taken, nothing done) */
    ed.pic.serial = 0;
    if (a.ok) {
        if (!read_picture(a.file))
            picture_text(tr(L"The picture the game wrote could not be read."));
    } else if (!a.why.empty()) {
        picture_text(a.why);
    }
    invalidate_picture();
    return true;
}

void forget_figures()
{
    fig.failed.clear();
    if (fig.serial == 0)
        fig.host = nullptr;
}

bool filter(MSG &m)
{
    return ed.wnd != nullptr && (m.hwnd == ed.wnd || IsChild(ed.wnd, m.hwnd)) && IsDialogMessageW(ed.wnd, &m);
}

} // namespace style_editor
