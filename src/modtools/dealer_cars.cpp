/* dealer_cars.cpp - the Picture packs page's list of the dealer pictures'
 * cars (dealer_cars.h).  No original: new PC code (2026-12-08, ROADMAP 131);
 * its controls and its picture as the Add-on cars tab's (addon_cars.cpp). */
#include "modtools/dealer_cars.h"

#include "launcher/util.h"
#include "modtools/dealer_presets.h"
#include "modtools/picture_maker.h"
#include "modtools/style_editor.h"          /* PC (2026-12-09, ROADMAP 146): the picture style window */
#include "platform/car_addon_files.h"
#include "platform/modscript.h"
#include "platform/png_image.h"
#include "platform/ui_text.h"

#include <commctrl.h>
#include <commdlg.h>

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <map>
#include <vector>

namespace dealer_cars {
namespace {

using dealer_presets::kStyles;
using dealer_presets::Settings;

constexpr const wchar_t *kClass = L"GT3LauncherDealerCars";
constexpr UINT kMsgAnswer = WM_APP + 41;    /* picture_maker's answers; + 1: its state */
constexpr UINT_PTR kTimerPreview = 1;
constexpr UINT kPreviewDelayMs = 250;       /* (a number being typed, the window being sized) */
/* PC (2026-12-09, ROADMAP 146): the picture style window's figures (a slider dragged, the car or the logo dragged)
 * written into the ini after this pause - or at once when another car is selected, the pack is made ... (flush) */
constexpr UINT_PTR kTimerWrite = 2;
constexpr UINT kWriteDelayMs = 400;
/* the style list's last row: the picture style window's figures (Settings::views) */
constexpr int kCustomStyle = picture_maker::kDealerStyles;
/* its game's log (the Add-on cars tab's and the page's run have theirs: the three may run at once) */
constexpr const char *kRunLog = "gt3pc_dealerpics.log";
constexpr const wchar_t *kPreviewFile = L"preview_dealerbg.png";
constexpr int kScreenW = 640, kScreenH = 448;

/* Layout, in 96-DPI units. */
constexpr int kGap = 8, kHeadH = 20, kRowH = 24, kRowGap = 6, kLeftW = 330, kLabelW = 110, kNumW = 40;
constexpr int kListMinH = 80, kPreviewMinW = 220, kCaptionH = 18;

enum : int {
    IDC_HEAD = 4501, IDC_LIST, IDC_MODE, IDC_COLOR1, IDC_COLOR2, IDC_STYLE, IDC_WHEELS1, IDC_WHEELS2, IDC_LOGO,
    IDC_RULE, IDC_BG_R, IDC_BG_G, IDC_BG_B, IDC_BG_SWATCH, IDC_BG_CHOOSE, IDC_NOTE,
    IDC_CUSTOMIZE                           /* PC (2026-12-09, ROADMAP 146) */
};

/* A model of the list. */
struct Row {
    std::string model;                      /* its model files' name ("ho0050") */
    std::string car;                        /* its first car's "#<code>" (picture_maker::Listed) */
    std::wstring name;
    int colors = 0;                         /* how many the model has */
    bool known = false;                     /* a disc has its picture (dealer_presets::known) */
};

/* The selected car's logo, read from the dealers' logos (none: empty). */
struct Logo {
    std::wstring path;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
};

struct Page {
    HWND wnd = nullptr, head = nullptr, list = nullptr;
    HWND modeLabel = nullptr, mode = nullptr, colorLabel[2] = {}, color[2] = {}, styleLabel = nullptr, style = nullptr;
    HWND wheelLabel[2] = {}, wheel[2] = {}, logoLabel = nullptr, logo = nullptr, rule = nullptr;
    HWND bgLabel = nullptr, bg[3] = {}, swatch = nullptr, choose = nullptr, caption = nullptr, note = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::wstring ini;
    std::wstring data;                      /* the version's data folder ("": none) */
    picture_maker::Maker *maker = nullptr;  /* its own, for `makerData' */
    std::wstring makerData;
    std::wstring problem;                   /* why no picture can be drawn ("": they can) */
    bool shown = false, filling = false;
    uint64_t stamp = 0;                     /* what the game reads at its start, summed */
    /* the list: what it was read of, what it is being read of */
    bool haveList = false;
    std::wstring listData, askData;
    uint64_t listStamp = 0, askStamp = 0;
    uint32_t listSerial = 0, logosSerial = 0, previewSerial = 0, serial = 0;
    std::vector<Row> rows;
    std::map<uint32_t, std::string> colorsAsked;                        /* by the request's serial: its car */
    std::map<std::string, std::vector<picture_maker::Color>> colors;    /* by the car */
    std::map<std::string, std::wstring> logoFiles;                       /* by the model: its logo's PNG */
    std::map<std::string, std::string> labels;  /* by the model: its car on the version's dealers' pages */
    Logo logoImage;
    /* the selected car's */
    Settings cur;
    bool byHand = false;
    /* its picture */
    RECT preview = {};
    std::vector<uint8_t> bgra;
    int pw = 0, ph = 0;
    std::wstring previewText;
    std::vector<dealer_presets::Place> places;  /* the logo list's rows */
    COLORREF custom[16] = {};               /* the colour dialog's own */
    /* PC (2026-12-09, ROADMAP 146; user: "The Picture pack tool also needs
     * the custom editor too"): the picture style window's button; a car's
     * Custom figures while another style is chosen (by the model: Custom
     * chosen again brings them back - the session's, the ini keeps the
     * settings chosen); the selected car's settings waiting to be written
     * (kTimerWrite: that model's) */
    HWND customize = nullptr;
    std::map<std::string, std::vector<picture_maker::View>> lastViews;
    bool writeDue = false;
    std::string writeModel;
};

Page g;

/* PC (2026-12-09, ROADMAP 146): the picture style window (style_editor.h) on
 * the selected car - its settings the page's (g.cur): a change makes the car
 * Manual and is kept in gt3pc_engine.ini [DealerPictures], what Make
 * pictures draws the pack with. */
class DealerHost final : public style_editor::Host {
public:
    HWND owner() override { return g.wnd; }
    void state(style_editor::State *out) override;
    bool logo(style_editor::Logo *out) override;
    bool prepare(picture_maker::Request *q) override;
    bool picture(picture_maker::Request *q) override;
    void ask(const picture_maker::Request &q) override { picture_maker::ask(g.maker, q); }
    void set_base(int style) override;
    void set_views(int base, const std::vector<picture_maker::View> &views) override;
    void reset() override;
    void set_color(int k, int color) override;
    void move_logo(int x, int y) override;
    void place_logo() override;
    void set_background(COLORREF c) override;
    void make(HWND) override {}             /* (no button: the page's Make pictures makes the pack) */
    void opened() override;
};
DealerHost host;

int px(int v) { return MulDiv(v, (int)g.dpi, 96); }

int edit_number(HWND edit)
{
    wchar_t t[16] = L"";
    GetWindowTextW(edit, t, 16);
    return _wtoi(t);
}

void set_number(HWND edit, int v) { SetWindowTextW(edit, std::to_wstring(v).c_str()); }

/* A sum going on (FNV-1a). */
void sum(uint64_t *h, const void *data, size_t n)
{
    const uint8_t *p = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < n; i++)
        *h = (*h ^ p[i]) * 0x100000001B3ull;
}

void sum_file(uint64_t *h, const std::wstring &path)
{
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a))
        a = WIN32_FILE_ATTRIBUTE_DATA();
    sum(h, path.data(), path.size() * sizeof(wchar_t));
    sum(h, &a.nFileSizeLow, sizeof(a.nFileSizeLow));
    sum(h, &a.ftLastWriteTime, sizeof(a.ftLastWriteTime));
}

/* What the game reads at its start: the engine's settings but the page's own
 * [DealerPictures] (written as the user sets a car: no game started anew for
 * it), the modscripts, the add-on cars' folders; the data folder. */
uint64_t compute_stamp()
{
    uint64_t h = 0xCBF29CE484222325ull;
    std::string text;
    if (modscript::read_text(g.ini, &text)) {
        bool skip = false;
        size_t at = 0;
        while (at < text.size()) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos)
                end = text.size();
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            const size_t a = line.find_first_not_of(" \t");
            if (a != std::string::npos && line[a] == '[')
                skip = _strnicmp(line.c_str() + a, "[DealerPictures]", 16) == 0;
            if (!skip)
                sum(&h, line.data(), line.size());
        }
    }
    const std::wstring dir = modscript::folder(g.ini);
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((dir + L"*.txt").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            sum(&h, fd.cFileName, wcslen(fd.cFileName) * sizeof(wchar_t));
            sum(&h, &fd.nFileSizeLow, sizeof(fd.nFileSizeLow));
            sum(&h, &fd.ftLastWriteTime, sizeof(fd.ftLastWriteTime));
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    for (const car_addon_files::Folder &a : car_addon_files::folders(g.ini)) {
        sum(&h, a.name.data(), a.name.size() * sizeof(wchar_t));
        sum(&h, &a.on, sizeof(a.on));
        sum_file(&h, a.path + L"\\modscript.txt");
        sum_file(&h, a.path + L"\\addon.txt");
    }
    sum(&h, g.data.data(), g.data.size() * sizeof(wchar_t));
    return h;
}

int selected() { return ListView_GetNextItem(g.list, -1, LVNI_SELECTED); }

const Row *selected_row()
{
    const int i = selected();
    return i >= 0 && i < (int)g.rows.size() ? &g.rows[(size_t)i] : nullptr;
}

const std::vector<picture_maker::Color> *colors_of(const std::string &car)
{
    const auto it = g.colors.find(car);
    return it != g.colors.end() && !it->second.empty() ? &it->second : nullptr;
}

/* The car the version's dealers have of a model ("": none, or not known yet). */
std::string label_of(const std::string &model)
{
    const auto it = g.labels.find(model);
    return it != g.labels.end() ? it->second : std::string();
}

/* A car's settings: the user's ([DealerPictures]), else automatic. */
Settings settings_of(const Row &r, bool *byHand)
{
    Settings s;
    *byHand = dealer_presets::manual(g.ini, r.model, &s);
    if (!*byHand)
        return dealer_presets::automatic(r.model, label_of(r.model), r.colors);
    if (r.colors > 0 && s.color1 >= r.colors)
        s.color1 = 0;
    if (r.colors > 0 && s.color2 >= r.colors)
        s.color2 = 0;
    return s;
}

/* The background a car's picture has with `s' (false: by the rule, its
 * colours not known yet). */
bool background_for(const Row &r, const Settings &s, COLORREF *out)
{
    if (!s.byRule) {
        *out = s.background;
        return true;
    }
    const std::vector<picture_maker::Color> *c = colors_of(r.car);
    if (c == nullptr || s.color1 < 0 || s.color1 >= (int)c->size())
        return false;
    *out = dealer_presets::background_of((*c)[(size_t)s.color1].rgb);
    return true;
}

void preview_text(const std::wstring &t);
void want_preview();
void invalidate_preview();

void request(picture_maker::Request &q)
{
    q.serial = ++g.serial;
    q.stamp = g.stamp;
    picture_maker::ask(g.maker, q);
}

/* ---- the maker and the list -------------------------------------------------------------- */

/* A maker for the version chosen (the one before ended: its game, its work
 * folder with the logos). */
void ensure_maker()
{
    if (g.maker != nullptr && g.makerData == g.data)
        return;
    picture_maker::close(g.maker);
    g.maker = nullptr;
    g.colors.clear();
    g.colorsAsked.clear();
    g.logoFiles.clear();
    g.labels.clear();
    g.logoImage = Logo();
    g.listSerial = g.logosSerial = g.previewSerial = 0;
    picture_maker::Options o;
    o.data = g.data;
    o.log = kRunLog;
    g.maker = picture_maker::open(g.wnd, kMsgAnswer, g.ini, o);
    g.makerData = g.data;
    g.problem.clear();
    picture_maker::usable(g.maker, &g.problem);
}

const wchar_t *setting_text(bool byHand) { return byHand ? tr(L"Manual") : tr(L"Automatic"); }

void columns()
{
    RECT rc;
    GetClientRect(g.list, &rc);
    const int model = px(64), setting = px(78), car = std::max(px(90), (int)rc.right - model - setting);
    const struct {
        const wchar_t *text;
        int width;
    } cols[] = {{N_(L"Model"), model}, {N_(L"Car"), car}, {N_(L"Setting"), setting}};
    for (int i = 0; i < 3; i++) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        col.fmt = LVCFMT_LEFT;
        col.pszText = const_cast<wchar_t *>(tr(cols[i].text));
        col.cx = cols[i].width;
        if (SendMessageW(g.list, LVM_SETCOLUMNWIDTH, (WPARAM)i, (LPARAM)col.cx) == FALSE)
            SendMessageW(g.list, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&col);
    }
}

void on_selection();

void fill(const std::string &keep)
{
    g.filling = true;
    SendMessageW(g.list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g.list);
    int sel = -1;
    for (size_t i = 0; i < g.rows.size(); i++) {
        const Row &r = g.rows[i];
        const std::wstring model = util::widen(r.model);
        LVITEMW it = {};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.pszText = const_cast<wchar_t *>(model.c_str());
        ListView_InsertItem(g.list, &it);
        ListView_SetItemText(g.list, (int)i, 1, const_cast<wchar_t *>(r.name.c_str()));
        Settings s;
        ListView_SetItemText(g.list, (int)i, 2, const_cast<wchar_t *>(setting_text(dealer_presets::manual(g.ini, r.model, &s))));
        if (r.model == keep)
            sel = (int)i;
    }
    if (sel < 0 && !g.rows.empty())
        sel = 0;
    if (sel >= 0) {
        ListView_SetItemState(g.list, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(g.list, sel, FALSE);
    }
    SendMessageW(g.list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.list, nullptr, TRUE);
    g.filling = false;
    on_selection();
}

/* The game's list asked for when it is not the one of the version and what
 * the game reads now (the page shown). */
void want_list()
{
    if (!g.shown || g.wnd == nullptr)
        return;
    if (g.data.empty()) {
        g.rows.clear();
        g.haveList = false;
        fill(std::string());
        preview_text(tr(L"No game version to read the cars of."));
        return;
    }
    ensure_maker();
    if (!g.problem.empty()) {
        preview_text(g.problem);
        return;
    }
    if (g.haveList && g.listData == g.data && g.listStamp == g.stamp)
        return;
    if (g.listSerial != 0 && g.askData == g.data && g.askStamp == g.stamp)
        return;                             /* (asked already) */
    picture_maker::Request q;
    q.kind = picture_maker::kCars;
    request(q);
    g.listSerial = q.serial;
    g.askData = g.data;
    g.askStamp = g.stamp;
    if (g.rows.empty())
        preview_text(tr(L"Reading the game's cars (the game starts for it: a few seconds)..."));
}

/* ---- the selected car's controls ----------------------------------------------------------- */

/* A logo place's name: a named one's ("Top center (197, 28)"), else its
 * numbers. */
std::wstring place_name(const dealer_presets::Place &p)
{
    if (p.w == 256 && p.h == 80)
        for (const dealer_presets::NamedPlace &n : dealer_presets::kLogoPlaces)
            if (n.x == p.x && n.y == p.y)
                return std::wstring(tr(n.name)) + L" (" + std::to_wstring(p.x) + L", " + std::to_wstring(p.y) + L")";
    return std::to_wstring(p.x) + L", " + std::to_wstring(p.y) + L" (" + std::to_wstring(p.w) + L" x " +
           std::to_wstring(p.h) + L")";
}

bool same_place(const dealer_presets::Place &a, const dealer_presets::Place &b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

/* PC (2026-12-09, ROADMAP 146): the picture style window's figures the same
 * as the ini keeps them (6 digits: a slider's 0.5045000000000001 is the
 * ini's 0.5045) */
bool same_figure(double a, double b)
{
    char x[32], y[32];
    snprintf(x, sizeof(x), "%.6g", a + 0.0);
    snprintf(y, sizeof(y), "%.6g", b + 0.0);
    return strcmp(x, y) == 0;
}

bool same_views(const std::vector<picture_maker::View> &a, const std::vector<picture_maker::View> &b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++) {
        if (a[i].second != b[i].second || !same_figure(a[i].turn, b[i].turn))
            return false;
        for (int k = 0; k < picture_maker::kFigures; k++)
            if (!same_figure(a[i].figure[k], b[i].figure[k]))
                return false;
    }
    return true;
}

bool same_settings(const Settings &a, const Settings &b)
{
    return a.style == b.style && a.color1 == b.color1 && a.color2 == b.color2 && a.wheels[0] == b.wheels[0] &&
           a.wheels[1] == b.wheels[1] && same_place(a.logo, b.logo) && a.byRule == b.byRule &&
           (a.byRule || a.background == b.background) && same_views(a.views, b.views);
}

/* PC (2026-12-09, ROADMAP 146): the selected car drawn with the picture style window's figures */
bool custom() { return !g.cur.views.empty(); }

void fill_logo(bool have)
{
    SendMessageW(g.logo, CB_RESETCONTENT, 0, 0);
    int row = -1;
    for (size_t i = 0; i < g.places.size(); i++) {
        SendMessageW(g.logo, CB_ADDSTRING, 0, (LPARAM)place_name(g.places[i]).c_str());
        if (have && same_place(g.places[i], g.cur.logo))
            row = (int)i;
    }
    if (have && row < 0) {                  /* (one of the ini's own) */
        SendMessageW(g.logo, CB_ADDSTRING, 0, (LPARAM)place_name(g.cur.logo).c_str());
        row = (int)g.places.size();
    }
    SendMessageW(g.logo, CB_SETCURSEL, (WPARAM)row, 0);
}

/* The wheel rows for the style: a row a car of it, named by what the car is.
 * (PC 2026-12-09, ROADMAP 146: Custom - none, the figures' steering is theirs.) */
void fill_wheels(bool have)
{
    const int style = have && !custom() ? g.cur.style : -1;
    const bool known = style >= 0 && style < picture_maker::kDealerStyles;
    for (int k = 0; k < 2; k++) {
        const dealer_presets::StyleWheels *w = known && k < kStyles[style].cars ? &kStyles[style].wheels[k] : nullptr;
        SetWindowTextW(g.wheelLabel[k], w != nullptr ? tr(w->label) : k == 0 ? tr(L"Wheels:") : tr(L"Second car's wheels:"));
        int row = -1;
        if (w != nullptr) {
            int v = g.cur.wheels[w->view];
            if (v == picture_maker::kWheelsStyle)
                v = w->initial;
            for (int i = 0; i < dealer_presets::kWheelRowCount; i++)
                if (dealer_presets::kWheelRows[i].wheels == v)
                    row = i;
        }
        SendMessageW(g.wheel[k], CB_SETCURSEL, (WPARAM)row, 0);
    }
}

void fill_background()
{
    const Row *r = selected_row();
    COLORREF bg = 0;
    const bool have = r != nullptr && background_for(*r, g.cur, &bg);
    for (int i = 0; i < 3; i++) {
        if (have)
            set_number(g.bg[i], i == 0 ? GetRValue(bg) : i == 1 ? GetGValue(bg) : GetBValue(bg));
        else
            SetWindowTextW(g.bg[i], L"");
    }
    InvalidateRect(g.swatch, nullptr, TRUE);
}

void enable_controls()
{
    const Row *r = selected_row();
    const bool can = r != nullptr && g.problem.empty();
    const bool edit = can && g.byHand;
    const bool colors = r != nullptr && colors_of(r->car) != nullptr;
    const int style = g.cur.style;
    const bool known = style >= 0 && style < picture_maker::kDealerStyles;
    /* (PC 2026-12-09, ROADMAP 146: Custom - the figures' cars; no wheel rows, the figures steer) */
    const bool two = custom() ? g.cur.views.size() > 1 : known && kStyles[style].two;
    const int cars = custom() ? 0 : known ? kStyles[style].cars : 1;
    EnableWindow(g.mode, can);
    EnableWindow(g.color[0], edit && colors);
    EnableWindow(g.color[1], edit && colors && two);
    EnableWindow(g.colorLabel[1], !can || two);
    EnableWindow(g.style, edit);
    EnableWindow(g.customize, can);         /* (Automatic too: a change there makes the car Manual) */
    EnableWindow(g.wheel[0], edit && cars > 0);
    EnableWindow(g.wheelLabel[0], !can || cars > 0);
    EnableWindow(g.wheel[1], edit && cars > 1);
    EnableWindow(g.wheelLabel[1], !can || cars > 1);
    EnableWindow(g.logo, edit);
    EnableWindow(g.rule, edit);
    for (HWND h : {g.bg[0], g.bg[1], g.bg[2], g.choose})
        EnableWindow(h, edit && !g.cur.byRule);
}

/* What the selected car's setting is, under its picture. */
void show_note()
{
    const Row *r = selected_row();
    std::wstring t;
    if (r == nullptr)
        t = g.rows.empty() ? std::wstring() : std::wstring(tr(L"Select a car."));
    else if (g.byHand)
        t = tr(L"Manual: these settings are kept in gt3pc_engine.ini ([DealerPictures]) and Make pictures draws the car "
               L"with them. Automatic again forgets them.");
    else if (r->known)
        t = tr(L"Automatic: the disc's own picture of this car - its style, its colors, its logo's place and its "
               L"background.");
    else
        t = tr(L"Automatic: no disc has a picture of this car - a style and a logo place the discs' pictures have, "
               L"picked by its model's name, its first color and a background from that color.");
    /* PC (2026-12-08, ROADMAP 137): the small rear view in the front view's colour */
    if (r != nullptr && !g.byHand && g.cur.style >= 0 && g.cur.style < picture_maker::kDealerStyles &&
        kStyles[g.cur.style].sameColor)
        t += std::wstring(L" ") + tr(L"The small rear view has the front view's color: Manual can give it another.");
    /* PC (2026-12-09, ROADMAP 146) */
    if (r != nullptr && custom())
        t += std::wstring(L" ") + tr(L"Its style is Custom: the cars as the picture style window placed them "
                                     L"(Customize...).");
    SetWindowTextW(g.note, t.c_str());
}

/* The selected car's settings into the controls. */
void show_settings()
{
    const Row *r = selected_row();
    const std::vector<picture_maker::Color> *c = r != nullptr ? colors_of(r->car) : nullptr;
    g.filling = true;
    SendMessageW(g.mode, CB_SETCURSEL, r != nullptr ? (WPARAM)(g.byHand ? 1 : 0) : (WPARAM)-1, 0);
    for (int k = 0; k < 2; k++) {
        SendMessageW(g.color[k], CB_RESETCONTENT, 0, 0);
        if (c == nullptr)
            continue;
        for (size_t i = 0; i < c->size(); i++) {
            const std::wstring t = std::to_wstring(i + 1) + L": " + (*c)[i].name;
            SendMessageW(g.color[k], CB_ADDSTRING, 0, (LPARAM)t.c_str());
        }
        const int v = k == 0 ? g.cur.color1 : g.cur.color2;
        SendMessageW(g.color[k], CB_SETCURSEL, (WPARAM)(v < (int)c->size() ? v : 0), 0);
    }
    /* (PC 2026-12-09, ROADMAP 146: the picture style window's figures - the list's last row) */
    SendMessageW(g.style, CB_SETCURSEL, r != nullptr ? (WPARAM)(custom() ? kCustomStyle : g.cur.style) : (WPARAM)-1, 0);
    fill_wheels(r != nullptr);
    fill_logo(r != nullptr);
    SendMessageW(g.rule, BM_SETCHECK, r != nullptr && g.cur.byRule ? BST_CHECKED : BST_UNCHECKED, 0);
    fill_background();
    g.filling = false;
    show_note();
    enable_controls();
    style_editor::refill(&host);            /* PC (2026-12-09, ROADMAP 146): the picture style window follows */
}

/* The selected car's logo (the dealers' logo of its model), read again when
 * it is another file (none: empty). */
void load_logo()
{
    const Row *r = selected_row();
    std::wstring path;
    if (r != nullptr) {
        const auto it = g.logoFiles.find(r->model);
        if (it != g.logoFiles.end())
            path = it->second;
    }
    if (path == g.logoImage.path)
        return;
    g.logoImage = Logo();
    g.logoImage.path = path;
    std::string bytes;
    if (!path.empty() && modscript::read_text(path, &bytes) && !bytes.empty() &&
        !png_image::decode(bytes.data(), bytes.size(), &g.logoImage.rgba, &g.logoImage.w, &g.logoImage.h))
        g.logoImage.rgba.clear();
    if (g.logoImage.rgba.empty())
        g.logoImage.w = g.logoImage.h = 0;
}

/* PC (2026-12-09, ROADMAP 146): the picture style window's change written
 * after a pause (a slider dragged: not the ini at each step) ... */
void write_soon()
{
    const Row *r = selected_row();
    if (r == nullptr || !g.byHand)
        return;
    g.writeDue = true;
    g.writeModel = r->model;
    SetTimer(g.wnd, kTimerWrite, kWriteDelayMs, nullptr);
}

/* ... or now (g.cur still that car's: another car selected, the pack made,
 * the page closed). */
void write_now()
{
    if (g.wnd != nullptr)
        KillTimer(g.wnd, kTimerWrite);
    if (!g.writeDue)
        return;
    g.writeDue = false;
    if (g.byHand && !g.writeModel.empty() && !dealer_presets::write_manual(g.ini, g.writeModel, &g.cur))
        SetWindowTextW(g.note, trf(L"gt3pc_engine.ini could not be written: %s.",
                                   util::system_error_text(GetLastError()).c_str())
                                   .c_str());
}

void on_selection()
{
    write_now();                            /* PC (2026-12-09, ROADMAP 146): the car before's change kept */
    const Row *r = selected_row();
    g.cur = r != nullptr ? settings_of(*r, &g.byHand) : Settings();
    if (r == nullptr)
        g.byHand = false;
    load_logo();
    show_settings();
    g.bgra.clear();
    g.pw = g.ph = 0;
    if (r == nullptr) {
        preview_text(g.rows.empty() ? g.previewText : std::wstring());
        return;
    }
    want_preview();
}

/* The selected car's settings changed: kept (set by hand), its row, its
 * picture. */
void changed(bool picture)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    g.writeDue = false;                     /* (PC 2026-12-09, ROADMAP 146: a change waiting - written with this) */
    KillTimer(g.wnd, kTimerWrite);
    if (g.byHand && !dealer_presets::write_manual(g.ini, r->model, &g.cur))
        SetWindowTextW(g.note, trf(L"gt3pc_engine.ini could not be written: %s.",
                                   util::system_error_text(GetLastError()).c_str())
                                   .c_str());
    if (picture)
        want_preview();
    else
        invalidate_preview();
}

void mode_chosen()
{
    const Row *r = selected_row();
    const int row = (int)SendMessageW(g.mode, CB_GETCURSEL, 0, 0);
    if (r == nullptr || row < 0 || (row == 1) == g.byHand)
        return;
    const int i = selected();
    if (row == 1) {
        /* manual: from what automatic has (a disc's background stays its own) */
        g.byHand = true;
        if (!dealer_presets::write_manual(g.ini, r->model, &g.cur)) {
            g.byHand = false;
            show_settings();
            SetWindowTextW(g.note, trf(L"gt3pc_engine.ini could not be written: %s.",
                                       util::system_error_text(GetLastError()).c_str())
                                       .c_str());
            return;
        }
    } else {
        g.writeDue = false;                 /* (PC 2026-12-09, ROADMAP 146: a change waiting - dropped) */
        KillTimer(g.wnd, kTimerWrite);
        if (custom())
            g.lastViews[r->model] = g.cur.views;    /* (Manual, then Custom: they come back) */
        dealer_presets::write_manual(g.ini, r->model, nullptr);
        g.byHand = false;
        g.cur = dealer_presets::automatic(r->model, label_of(r->model), r->colors);
    }
    ListView_SetItemText(g.list, i, 2, const_cast<wchar_t *>(setting_text(g.byHand)));
    show_settings();
    want_preview();
}

void background_typed()
{
    int v[3];
    for (int i = 0; i < 3; i++)
        v[i] = std::min(255, std::max(0, edit_number(g.bg[i])));
    g.cur.background = RGB(v[0], v[1], v[2]);
    InvalidateRect(g.swatch, nullptr, TRUE);
    changed(false);
    SetTimer(g.wnd, kTimerPreview, kPreviewDelayMs, nullptr);
}

void choose_background()
{
    CHOOSECOLORW cc = {};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = GetAncestor(g.wnd, GA_ROOT);
    cc.rgbResult = g.cur.background;
    cc.lpCustColors = g.custom;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&cc))
        return;
    g.cur.background = cc.rgbResult;
    g.filling = true;
    fill_background();
    g.filling = false;
    changed(true);
}

void command(int id, int code)
{
    if (g.filling || selected_row() == nullptr)
        return;
    if (id == IDC_MODE && code == CBN_SELCHANGE) {
        mode_chosen();
        return;
    }
    if (id == IDC_CUSTOMIZE && code == BN_CLICKED) {
        style_editor::open(&host);          /* PC (2026-12-09, ROADMAP 146) */
        return;
    }
    if (!g.byHand)
        return;
    if ((id == IDC_COLOR1 || id == IDC_COLOR2) && code == CBN_SELCHANGE) {
        const int v = std::max(0, (int)SendMessageW(g.color[id - IDC_COLOR1], CB_GETCURSEL, 0, 0));
        (id == IDC_COLOR1 ? g.cur.color1 : g.cur.color2) = v;
        g.filling = true;
        fill_background();                  /* (by the rule: the colour's) */
        g.filling = false;
        changed(true);
    } else if (id == IDC_STYLE && code == CBN_SELCHANGE) {
        const int row = std::max(0, (int)SendMessageW(g.style, CB_GETCURSEL, 0, 0));
        const std::string &m = selected_row()->model;
        if (row == kCustomStyle) {
            /* PC (2026-12-09, ROADMAP 146): Custom - the car's figures of the
             * picture style window again (this session's), none yet: the
             * window opens on the style chosen (Custom at its first change) */
            const auto it = g.lastViews.find(m);
            if (custom()) {
                return;
            } else if (it == g.lastViews.end()) {
                g.filling = true;
                SendMessageW(g.style, CB_SETCURSEL, (WPARAM)g.cur.style, 0);
                g.filling = false;
                style_editor::open(&host);
                return;
            }
            g.cur.views = it->second;
            g.lastViews.erase(it);
        } else {
            if (custom())
                g.lastViews[m] = g.cur.views;   /* (PC 2026-12-09, ROADMAP 146: Custom chosen again brings them back) */
            g.cur.views.clear();
            g.cur.style = row;
            g.cur.wheels[0] = g.cur.wheels[1] = picture_maker::kWheelsStyle;  /* (the style's own) */
        }
        g.filling = true;
        fill_wheels(true);
        g.filling = false;
        show_note();
        enable_controls();
        style_editor::refill(&host);
        changed(true);
    } else if ((id == IDC_WHEELS1 || id == IDC_WHEELS2) && code == CBN_SELCHANGE) {
        const int k = id - IDC_WHEELS1, row = (int)SendMessageW(g.wheel[k], CB_GETCURSEL, 0, 0);
        const int style = g.cur.style;
        if (style >= 0 && style < picture_maker::kDealerStyles && k < kStyles[style].cars && row >= 0 &&
            row < dealer_presets::kWheelRowCount) {
            g.cur.wheels[kStyles[style].wheels[k].view] = dealer_presets::kWheelRows[row].wheels;
            changed(true);
        }
    } else if (id == IDC_LOGO && code == CBN_SELCHANGE) {
        const int row = (int)SendMessageW(g.logo, CB_GETCURSEL, 0, 0);
        if (row >= 0 && row < (int)g.places.size()) {
            g.cur.logo = g.places[(size_t)row];
            changed(false);                 /* (drawn over the picture: no new one) */
        }
    } else if (id == IDC_RULE && code == BN_CLICKED) {
        const Row *r = selected_row();
        COLORREF bg = g.cur.background;
        if (g.cur.byRule && r != nullptr)
            background_for(*r, g.cur, &bg);     /* (unticked: the colour it had, to change) */
        g.cur.byRule = SendMessageW(g.rule, BM_GETCHECK, 0, 0) == BST_CHECKED;
        g.cur.background = bg;
        g.filling = true;
        fill_background();
        g.filling = false;
        enable_controls();
        changed(true);
    } else if (id >= IDC_BG_R && id <= IDC_BG_B && code == EN_CHANGE) {
        if (!g.cur.byRule)
            background_typed();
    } else if (id == IDC_BG_CHOOSE && code == BN_CLICKED) {
        if (!g.cur.byRule)
            choose_background();
    }
}

/* ---- the picture ------------------------------------------------------------------------- */

void invalidate_preview()
{
    RECT r = g.preview;
    InflateRect(&r, 2, 2);
    InvalidateRect(g.wnd, &r, FALSE);
}

void preview_text(const std::wstring &t)
{
    g.bgra.clear();
    g.pw = g.ph = 0;
    g.previewText = t;
    invalidate_preview();
}

/* The selected car's picture with its settings (its colours known; the
 * caller sets its slot, size, file).  PC (2026-12-09, ROADMAP 146): the
 * page's and the picture style window's. */
bool picture_request(picture_maker::Request *out)
{
    const Row *r = selected_row();
    if (r == nullptr || g.maker == nullptr || !g.problem.empty() || colors_of(r->car) == nullptr)
        return false;
    COLORREF bg = 0;
    background_for(*r, g.cur, &bg);
    picture_maker::Request q;
    q.kind = picture_maker::kPicture;
    q.car = r->car;
    q.style = g.cur.style;
    q.color1 = g.cur.color1;
    q.color2 = g.cur.color2;
    q.wheels[0] = g.cur.wheels[0];
    q.wheels[1] = g.cur.wheels[1];
    q.background = bg;
    q.views = g.cur.views;                  /* (Custom: the cars' figures, on the style's shape) */
    *out = q;
    return true;
}

/* The selected car's picture asked for (its colours first).  (PC 2026-12-09,
 * ROADMAP 146: the picture style window's too - the page hidden or not.) */
void want_preview()
{
    KillTimer(g.wnd, kTimerPreview);
    const Row *r = selected_row();
    const bool page = g.shown && g.preview.right > g.preview.left;
    if ((!page && !style_editor::is_open(&host)) || r == nullptr || g.maker == nullptr || !g.problem.empty())
        return;
    if (colors_of(r->car) == nullptr) {
        for (const auto &a : g.colorsAsked)
            if (a.second == r->car)
                return;                     /* (asked: the picture when they are there) */
        picture_maker::Request q;
        q.kind = picture_maker::kColors;
        q.car = r->car;
        request(q);
        /* (a request for colours waiting is replaced by the new one: never answered) */
        g.colorsAsked.clear();
        g.colorsAsked[q.serial] = r->car;
        if (g.bgra.empty())
            preview_text(tr(L"Drawing..."));
        return;
    }
    style_editor::want_picture(&host);
    picture_maker::Request q;
    if (!page || !picture_request(&q))
        return;
    q.slot = 0;
    q.width = std::max<int>(picture_maker::kSideMin, g.preview.right - g.preview.left);
    q.height = std::max<int>(picture_maker::kSideMin, g.preview.bottom - g.preview.top);
    q.name = kPreviewFile;
    if (g.bgra.empty())
        preview_text(tr(L"Drawing..."));
    request(q);
    g.previewSerial = q.serial;
}

void load_preview(const std::wstring &file)
{
    std::string bytes;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    if (!modscript::read_text(file, &bytes) || bytes.empty() || !png_image::decode(bytes.data(), bytes.size(), &rgba, &w, &h)) {
        preview_text(tr(L"The picture the game wrote could not be read."));
        return;
    }
    g.bgra.resize(rgba.size());
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        g.bgra[i] = rgba[i + 2];
        g.bgra[i + 1] = rgba[i + 1];
        g.bgra[i + 2] = rgba[i];
        g.bgra[i + 3] = 255;
    }
    g.pw = w;
    g.ph = h;
    g.previewText.clear();
    invalidate_preview();
}

/* The picture stretched over its box with the car's logo where the settings
 * put it (no logo of the dealers': a dotted frame there), else its text. */
void paint_preview(HDC dc)
{
    const RECT &b = g.preview;
    if (b.right <= b.left)
        return;
    RECT frame = b;
    InflateRect(&frame, 1, 1);
    FrameRect(dc, &frame, GetSysColorBrush(COLOR_3DSHADOW));
    if (!g.bgra.empty()) {
        std::vector<uint8_t> pixels = g.bgra;
        if (!g.logoImage.rgba.empty())
            dealer_presets::blend_logo(&pixels, g.pw, g.ph, g.logoImage.rgba, g.logoImage.w, g.logoImage.h, g.cur.logo);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = g.pw;
        bi.bmiHeader.biHeight = -g.ph;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        const int old = SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchDIBits(dc, b.left, b.top, b.right - b.left, b.bottom - b.top, 0, 0, g.pw, g.ph, pixels.data(), &bi,
                      DIB_RGB_COLORS, SRCCOPY);
        SetStretchBltMode(dc, old);
        if (g.logoImage.rgba.empty()) {
            const dealer_presets::Place &at = g.cur.logo;
            const int bw = b.right - b.left, bh = b.bottom - b.top;
            HPEN pen = CreatePen(PS_DOT, 1, RGB(255, 255, 255));
            HGDIOBJ oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            const int oldMode = SetBkMode(dc, OPAQUE);
            const COLORREF oldBk = SetBkColor(dc, RGB(0, 0, 0));
            Rectangle(dc, b.left + MulDiv(at.x, bw, kScreenW), b.top + MulDiv(at.y, bh, kScreenH),
                      b.left + MulDiv(at.x + at.w, bw, kScreenW), b.top + MulDiv(at.y + at.h, bh, kScreenH));
            SetBkColor(dc, oldBk);
            SetBkMode(dc, oldMode);
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }
        return;
    }
    FillRect(dc, &b, GetSysColorBrush(COLOR_3DFACE));
    if (g.previewText.empty())
        return;
    HGDIOBJ old = SelectObject(dc, g.font != nullptr ? g.font : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    RECT box = b;
    InflateRect(&box, -px(8), -px(8));
    RECT need = box;
    DrawTextW(dc, g.previewText.c_str(), -1, &need, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    box.top += std::max<LONG>(0, ((box.bottom - box.top) - (need.bottom - need.top)) / 2);
    DrawTextW(dc, g.previewText.c_str(), -1, &box, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
}

/* ---- the answers ------------------------------------------------------------------------- */

void on_cars(const picture_maker::Answer &a)
{
    g.listSerial = 0;
    if (!a.ok) {
        if (!a.why.empty())
            preview_text(a.why);
        return;
    }
    const Row *was = selected_row();
    const std::string keep = was != nullptr ? was->model : std::string();
    std::vector<Row> rows;
    for (const picture_maker::Listed &c : a.listed) {
        if (c.addon || c.model.empty())
            continue;
        if (std::any_of(rows.begin(), rows.end(), [&](const Row &r) { return _stricmp(r.model.c_str(), c.model.c_str()) == 0; }))
            continue;                       /* (a model once: its first car) */
        Row r;
        r.model = c.model;
        r.car = c.car;
        r.name = c.name;
        while (!r.name.empty() && iswspace(r.name.back()))
            r.name.pop_back();              /* (the game's names end in spaces) */
        r.colors = c.number;
        dealer_presets::Settings s;
        r.known = dealer_presets::known(c.model, std::string(), &s);
        rows.push_back(std::move(r));
    }
    /* (by the model's code - the maker's letters first: the game's own order
     * is its car table's, no order to find a car by) */
    std::stable_sort(rows.begin(), rows.end(),
                     [](const Row &x, const Row &y) { return _stricmp(x.model.c_str(), y.model.c_str()) < 0; });
    g.rows = std::move(rows);
    g.haveList = true;
    g.listData = g.askData;
    g.listStamp = g.askStamp;
    g.previewText.clear();
    if (g.rows.empty())
        preview_text(tr(L"The game lists no car of its own."));
    fill(keep);
    /* the dealers' logos (once a maker: its work folder keeps them) */
    if (g.logoFiles.empty() && g.logosSerial == 0) {
        picture_maker::Request q;
        q.kind = picture_maker::kLogos;
        request(q);
        g.logosSerial = q.serial;
    }
}

void on_answer(picture_maker::Answer *a)
{
    /* PC (2026-12-09, ROADMAP 146): the picture style window's (a style's figures, its picture) */
    if (style_editor::answer(&host, *a)) {
        delete a;
        return;
    }
    if (a->kind == picture_maker::kCars) {
        if (a->serial == g.listSerial)
            on_cars(*a);
    } else if (a->kind == picture_maker::kLogos) {
        if (a->serial == g.logosSerial) {
            g.logosSerial = 0;
            for (const picture_maker::Listed &l : a->listed)
                if (!l.model.empty() && g.logoFiles.find(l.model) == g.logoFiles.end()) {
                    g.logoFiles[l.model] = a->file + util::widen(l.car) + L".png";
                    g.labels[l.model] = l.car;
                }
            /* (the car of the dealers' pages: a model name two discs give two cars is that car's) */
            const Row *r = selected_row();
            bool byHand = false;
            if (r != nullptr && !g.byHand && !same_settings(settings_of(*r, &byHand), g.cur)) {
                on_selection();
            } else {
                load_logo();
                invalidate_preview();
            }
        }
    } else if (a->kind == picture_maker::kColors) {
        const auto it = g.colorsAsked.find(a->serial);
        if (it != g.colorsAsked.end()) {
            const std::string car = it->second;
            g.colorsAsked.erase(it);
            const Row *r = selected_row();
            if (a->ok && !a->colors.empty()) {
                g.colors[car] = a->colors;
                if (r != nullptr && r->car == car) {
                    show_settings();
                    want_preview();
                }
            } else if (r != nullptr && r->car == car && !a->why.empty()) {
                preview_text(a->why);
                style_editor::say(&host, a->why);   /* PC (2026-12-09, ROADMAP 146) */
            }
        }
    } else if (a->kind == picture_maker::kPicture && a->serial == g.previewSerial) {
        g.previewSerial = 0;
        if (a->ok)
            load_preview(a->file);
        else if (!a->why.empty())
            preview_text(a->why);
    }
    delete a;
}

/* ---- the window -------------------------------------------------------------------------- */

void make_font()
{
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    HFONT f = nullptr;
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, g.dpi))
        f = CreateFontIndirectW(&ncm.lfMessageFont);
    for (HWND c = GetWindow(g.wnd, GW_CHILD); c != nullptr; c = GetWindow(c, GW_HWNDNEXT))
        SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
    if (g.font != nullptr)
        DeleteObject(g.font);
    g.font = f;
}

int string_w(HWND c, const wchar_t *t)
{
    SIZE s = {};
    HDC dc = GetDC(c);
    HGDIOBJ old = SelectObject(dc, g.font != nullptr ? g.font : GetStockObject(DEFAULT_GUI_FONT));
    GetTextExtentPoint32W(dc, t, (int)wcslen(t), &s);
    SelectObject(dc, old);
    ReleaseDC(c, dc);
    return (int)s.cx;
}

int text_w(HWND c)
{
    wchar_t t[200];
    GetWindowTextW(c, t, 200);
    return string_w(c, t);
}

/* The controls under the list: the setting, the colours, the style, the
 * wheels, the logo, the background's rule and its numbers.  (PC 2026-12-09,
 * ROADMAP 146: the picture style window's button under the style - 9 rows
 * before.) */
constexpr int kControlRows = 10;

int label_width()
{
    int label = px(kLabelW);
    for (HWND c : {g.modeLabel, g.colorLabel[0], g.colorLabel[1], g.styleLabel, g.logoLabel, g.bgLabel})
        label = std::max(label, text_w(c) + px(8));
    for (const auto &s : kStyles)
        for (int k = 0; k < s.cars; k++)
            label = std::max(label, string_w(g.wheelLabel[k], tr(s.wheels[k].label)) + px(8));
    return std::max(label, string_w(g.wheelLabel[1], tr(L"Second car's wheels:")) + px(8));
}

void layout()
{
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int W = rc.right, H = rc.bottom, gap = px(kGap), rowH = px(kRowH), step = px(kRowH + kRowGap);
    auto put = [](HWND c, int x, int y, int w, int h) {
        SetWindowPos(c, nullptr, x, y, std::max(0, w), std::max(0, h), SWP_NOZORDER | SWP_NOACTIVATE);
    };
    put(g.head, 0, 0, W, px(kHeadH));
    const int top = px(kHeadH) + px(4);
    const int label = label_width();
    const int leftW = std::max(px(160), std::min(px(kLeftW) + label - px(kLabelW), W - px(kPreviewMinW) - px(12)));
    const int fieldX = label, fieldW = leftW - label;
    const int controlsH = kControlRows * step - px(kRowGap);
    const int listH = std::max(px(kListMinH), H - top - gap - controlsH);
    put(g.list, 0, top, leftW, listH);
    int y = top + listH + gap;
    auto row = [&](HWND l, HWND c) {
        put(l, 0, y + px(4), label, rowH);
        put(c, fieldX, y, fieldW, px(300));
        y += step;
    };
    row(g.modeLabel, g.mode);
    row(g.colorLabel[0], g.color[0]);
    row(g.colorLabel[1], g.color[1]);
    row(g.styleLabel, g.style);
    put(g.customize, fieldX, y - px(1), std::min(fieldW, text_w(g.customize) + px(24)), rowH + px(2));
    y += step;
    row(g.wheelLabel[0], g.wheel[0]);
    row(g.wheelLabel[1], g.wheel[1]);
    row(g.logoLabel, g.logo);
    put(g.rule, fieldX, y, fieldW, rowH);
    y += step;
    put(g.bgLabel, 0, y + px(4), label, rowH);
    int x = fieldX;
    for (int i = 0; i < 3; i++) {
        put(g.bg[i], x, y, px(kNumW), rowH);
        x += px(kNumW + 4);
    }
    put(g.swatch, x + px(2), y, rowH, rowH);
    x += px(2) + rowH + px(6);
    put(g.choose, x, y - px(1), std::max(px(60), leftW - x), rowH + px(2));

    /* the right column: the picture as large as it fits (4:3, as the game
     * shows its 640 x 448), what the setting is under it */
    const int rx = leftW + px(12), rw = std::max(0, W - rx), cap = px(kCaptionH);
    int boxW = rw, boxH = boxW * 3 / 4;
    const int room = H - top - cap - gap - px(60);
    if (boxH > room) {
        boxH = std::max(0, room);
        boxW = boxH * 4 / 3;
    }
    put(g.caption, rx, top, rw, cap);
    g.preview = RECT{rx, top + cap, rx + boxW, top + cap + boxH};
    put(g.note, rx, top + cap + boxH + gap, rw, std::max(0, H - (top + cap + boxH + gap)));
    columns();
    InvalidateRect(g.wnd, nullptr, TRUE);
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD ex = 0)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g.wnd, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(g.wnd, GWLP_HINSTANCE), nullptr);
}

void create_controls()
{
    g.head = make(WC_STATICW, tr(L"Each car's dealer picture (car_dealerbg) - add-on cars have their own dealer.png:"),
                  SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_HEAD);
    g.list = make(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                  IDC_LIST, WS_EX_CLIENTEDGE);
    SendMessageW(g.list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    g.modeLabel = make(WC_STATICW, tr(L"Setting:"), SS_LEFT | SS_NOPREFIX, -1);
    g.mode = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_MODE);
    SendMessageW(g.mode, CB_ADDSTRING, 0, (LPARAM)tr(L"Automatic"));
    SendMessageW(g.mode, CB_ADDSTRING, 0, (LPARAM)tr(L"Manual"));
    const wchar_t *colorLabels[2] = {tr(L"Car 1 color:"), tr(L"Car 2 color:")};
    for (int k = 0; k < 2; k++) {
        g.colorLabel[k] = make(WC_STATICW, colorLabels[k], SS_LEFT | SS_NOPREFIX, -1);
        g.color[k] = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_COLOR1 + k);
    }
    g.styleLabel = make(WC_STATICW, tr(L"Dealer picture's style:"), SS_LEFT | SS_NOPREFIX, -1);
    g.style = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_STYLE);
    for (const auto &s : kStyles)
        SendMessageW(g.style, CB_ADDSTRING, 0, (LPARAM)tr(s.name));
    /* PC (2026-12-09, ROADMAP 146): the picture style window's figures (kCustomStyle), its button */
    SendMessageW(g.style, CB_ADDSTRING, 0, (LPARAM)tr(L"Custom (picture style window)"));
    g.customize = make(WC_BUTTONW, tr(L"Customize..."), WS_TABSTOP | BS_PUSHBUTTON, IDC_CUSTOMIZE);
    for (int k = 0; k < 2; k++) {
        g.wheelLabel[k] = make(WC_STATICW, k == 0 ? tr(L"Wheels:") : tr(L"Second car's wheels:"), SS_LEFT | SS_NOPREFIX, -1);
        g.wheel[k] = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_WHEELS1 + k);
        for (const auto &w : dealer_presets::kWheelRows)
            SendMessageW(g.wheel[k], CB_ADDSTRING, 0, (LPARAM)tr(w.name));
    }
    g.logoLabel = make(WC_STATICW, tr(L"Logo position:"), SS_LEFT | SS_NOPREFIX, -1);
    g.logo = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_LOGO);
    g.rule = make(WC_BUTTONW, tr(L"Background from the car's color"), WS_TABSTOP | BS_AUTOCHECKBOX, IDC_RULE);
    g.bgLabel = make(WC_STATICW, tr(L"Background (R, G, B):"), SS_LEFT | SS_NOPREFIX, -1);
    for (int i = 0; i < 3; i++) {
        g.bg[i] = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_BG_R + i, WS_EX_CLIENTEDGE);
        SendMessageW(g.bg[i], EM_SETLIMITTEXT, 3, 0);
    }
    g.swatch = make(WC_STATICW, L"", SS_OWNERDRAW, IDC_BG_SWATCH);
    g.choose = make(WC_BUTTONW, tr(L"Choose..."), WS_TABSTOP | BS_PUSHBUTTON, IDC_BG_CHOOSE);
    g.caption = make(WC_STATICW, tr(L"The dealer picture, as the game shows it:"), SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS,
                     -1);
    g.note = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, IDC_NOTE);
}

/* ---- the picture style window's host (PC 2026-12-09, ROADMAP 146) ------------------------------ */

/* A change of the window's: the selected car Manual from now on (from what
 * it has - Automatic's own), its row says so.  false: none selected. */
bool make_manual()
{
    const int i = selected();
    if (i < 0 || i >= (int)g.rows.size())
        return false;
    if (!g.byHand) {
        g.byHand = true;
        ListView_SetItemText(g.list, i, 2, const_cast<wchar_t *>(setting_text(true)));
        g.filling = true;
        SendMessageW(g.mode, CB_SETCURSEL, 1, 0);
        g.filling = false;
        show_note();
        enable_controls();
    }
    return true;
}

/* The style list's row and what hangs on it (Custom: no wheel rows). */
void show_style()
{
    g.filling = true;
    SendMessageW(g.style, CB_SETCURSEL, (WPARAM)(custom() ? kCustomStyle : g.cur.style), 0);
    fill_wheels(true);
    g.filling = false;
    show_note();
    enable_controls();
}

void DealerHost::state(style_editor::State *s)
{
    const Row *r = selected_row();
    if (r == nullptr) {
        s->why = g.rows.empty() ? g.previewText : std::wstring(tr(L"Select a car."));
        return;
    }
    s->name = r->name + L" (" + util::widen(r->model) + L")";
    s->can = g.maker != nullptr && g.problem.empty();
    s->why = g.problem;
    s->base = g.cur.style;
    s->custom = custom();
    s->views = g.cur.views;
    s->wheels[0] = g.cur.wheels[0];
    s->wheels[1] = g.cur.wheels[1];
    if (const std::vector<picture_maker::Color> *c = colors_of(r->car)) {
        for (const auto &k : *c)
            s->colors.push_back(k.name);
        s->color[0] = std::min(g.cur.color1, (int)c->size() - 1);
        s->color[1] = std::min(g.cur.color2, (int)c->size() - 1);
    }
    s->logo = POINT{g.cur.logo.x, g.cur.logo.y};
    s->haveBackground = background_for(*r, g.cur, &s->background);
    s->keep = tr(L"A change makes the car Manual and its style Custom, kept in gt3pc_engine.ini ([DealerPictures]); "
                 L"Make pictures draws the pack with it.");
}

bool DealerHost::logo(style_editor::Logo *out)
{
    if (selected_row() == nullptr)
        return false;
    out->at = POINT{g.cur.logo.x, g.cur.logo.y};
    out->size = SIZE{g.cur.logo.w, g.cur.logo.h};
    out->rgba = &g.logoImage.rgba;
    out->w = g.logoImage.w;
    out->h = g.logoImage.h;
    return true;
}

bool DealerHost::prepare(picture_maker::Request *q)
{
    const Row *r = selected_row();
    if (r == nullptr || g.maker == nullptr || !g.problem.empty())
        return false;
    q->car = r->car;
    q->serial = ++g.serial;
    q->stamp = g.stamp;
    return true;
}

bool DealerHost::picture(picture_maker::Request *q)
{
    if (!picture_request(q))
        return false;                       /* (the colours first: want_preview) */
    q->serial = ++g.serial;
    q->stamp = g.stamp;
    return true;
}

/* A style to start from: the car's figures kept for Custom (this session's). */
void DealerHost::set_base(int style)
{
    const Row *r = selected_row();
    if (r == nullptr || !make_manual())
        return;
    if (custom())
        g.lastViews[r->model] = g.cur.views;
    g.cur.views.clear();
    g.cur.style = style;
    g.cur.wheels[0] = g.cur.wheels[1] = picture_maker::kWheelsStyle;
    show_style();
    changed(true);
}

/* The car's own figures: Custom (on the shape of `base') - kept after a
 * pause (a slider dragged), both pictures drawn again. */
void DealerHost::set_views(int base, const std::vector<picture_maker::View> &views)
{
    if (!make_manual())
        return;
    const bool was = custom();
    g.cur.style = base;
    g.cur.views = views;
    if (!was)
        show_style();
    else
        enable_controls();                  /* (one car or two: the second colour) */
    write_soon();
    SetTimer(g.wnd, kTimerPreview, kPreviewDelayMs, nullptr);
}

/* The style's own figures again: the car's own dropped. */
void DealerHost::reset()
{
    const Row *r = selected_row();
    if (r == nullptr || !make_manual())
        return;
    g.cur.views.clear();
    g.lastViews.erase(r->model);
    show_style();
    changed(true);
}

void DealerHost::set_color(int k, int color)
{
    if (!make_manual())
        return;
    (k == 0 ? g.cur.color1 : g.cur.color2) = color;
    show_settings();                        /* (the page's lists; by the rule: the background) */
    changed(true);
}

/* The logo's place typed or dragged in the window (its size as it is):
 * shown, kept after a pause or when let go (place_logo). */
void DealerHost::move_logo(int x, int y)
{
    if (!make_manual())
        return;
    g.cur.logo.x = x;
    g.cur.logo.y = y;
    g.filling = true;
    fill_logo(true);
    g.filling = false;
    invalidate_preview();
    style_editor::logo_moved(&host);
    write_soon();
}

void DealerHost::place_logo() { write_now(); }

/* A background typed or chosen in the window: its own (not the rule's). */
void DealerHost::set_background(COLORREF c)
{
    if (!make_manual())
        return;
    g.cur.byRule = false;
    g.cur.background = c;
    g.filling = true;
    SendMessageW(g.rule, BM_SETCHECK, BST_UNCHECKED, 0);
    fill_background();
    g.filling = false;
    enable_controls();
    changed(false);
    SetTimer(g.wnd, kTimerPreview, kPreviewDelayMs, nullptr);
}

/* The window shown: the colours first, else the pictures. */
void DealerHost::opened() { want_preview(); }

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        layout();
        if (!g.bgra.empty() || g.previewSerial != 0)
            SetTimer(h, kTimerPreview, kPreviewDelayMs, nullptr);   /* (the box's size) */
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        paint_preview(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == kTimerPreview)
            want_preview();
        else if (wp == kTimerWrite)
            write_now();                    /* PC (2026-12-09, ROADMAP 146) */
        return 0;
    case WM_NOTIFY: {
        const NMHDR *n = reinterpret_cast<const NMHDR *>(lp);
        if (n->hwndFrom == g.list && n->code == LVN_ITEMCHANGED) {
            const NMLISTVIEW *l = reinterpret_cast<const NMLISTVIEW *>(lp);
            if ((l->uChanged & LVIF_STATE) && !g.filling && ((l->uNewState ^ l->uOldState) & LVIS_SELECTED) &&
                (l->uNewState & LVIS_SELECTED))
                on_selection();
        }
        return 0;
    }
    case WM_COMMAND:
        command(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = reinterpret_cast<const DRAWITEMSTRUCT *>(lp);
        if (d->hwndItem == g.swatch) {
            const Row *r = selected_row();
            COLORREF bg = 0;
            const bool have = r != nullptr && background_for(*r, g.cur, &bg);
            HBRUSH b = CreateSolidBrush(have ? bg : GetSysColor(COLOR_3DFACE));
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
    case kMsgAnswer:
        on_answer(reinterpret_cast<picture_maker::Answer *>(lp));
        return 0;
    case kMsgAnswer + 1:
        if ((picture_maker::State)wp == picture_maker::kStarting && g.rows.empty())
            preview_text(tr(L"Reading the game's cars (the game starts for it: a few seconds)..."));
        return 0;
    case WM_DESTROY:
        KillTimer(h, kTimerPreview);
        style_editor::close(&host);         /* PC (2026-12-09, ROADMAP 146): when it is this page's (its logo kept) */
        write_now();                        /* (a change waiting: kept) */
        picture_maker::close(g.maker);
        if (g.font != nullptr)
            DeleteObject(g.font);
        g = Page();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

HWND create(HWND parent, const std::wstring &ini)
{
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    g = Page();
    g.ini = ini;
    g.dpi = GetDpiForWindow(parent);
    g.places = dealer_presets::places();
    g.wnd = CreateWindowExW(WS_EX_CONTROLPARENT, kClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, parent,
                            nullptr, inst, nullptr);
    if (g.wnd == nullptr)
        return nullptr;
    create_controls();
    make_font();
    columns();
    show_settings();
    return g.wnd;
}

void set_version(const std::wstring &data)
{
    if (g.wnd == nullptr || data == g.data)
        return;
    g.data = data;
    g.stamp = compute_stamp();
    want_list();
}

void refresh()
{
    if (g.wnd == nullptr)
        return;
    write_now();                            /* PC (2026-12-09, ROADMAP 146): (the ini then as the page has it) */
    style_editor::forget_figures();         /* (the game may have been built anew) */
    const uint64_t stamp = compute_stamp();
    if (stamp != g.stamp) {
        g.stamp = stamp;
        g.colors.clear();                   /* (a modscript may change a car's colours) */
        g.colorsAsked.clear();
    }
    if (g.maker != nullptr) {
        g.problem.clear();
        picture_maker::usable(g.maker, &g.problem);
    }
    /* (a car set by hand in the ini meanwhile: its row and its controls) */
    const int i = selected();
    for (size_t k = 0; k < g.rows.size(); k++) {
        Settings s;
        ListView_SetItemText(g.list, (int)k, 2,
                             const_cast<wchar_t *>(setting_text(dealer_presets::manual(g.ini, g.rows[k].model, &s))));
    }
    if (i >= 0 && i < (int)g.rows.size() && g.shown) {
        bool byHand = false;
        const Settings s = settings_of(g.rows[(size_t)i], &byHand);
        if (byHand != g.byHand || !same_settings(s, g.cur))
            on_selection();
    }
    want_list();
}

void show(bool shown)
{
    if (g.wnd == nullptr || shown == g.shown)
        return;
    g.shown = shown;
    if (shown) {
        want_list();
        if (selected_row() != nullptr && g.bgra.empty())
            want_preview();
    }
}

void dpi_changed(UINT dpi)
{
    if (g.wnd == nullptr)
        return;
    g.dpi = dpi;
    make_font();
    layout();
    SetTimer(g.wnd, kTimerPreview, kPreviewDelayMs, nullptr);
}

int min_width()
{
    /* (the left column as layout() makes it: its labels as wide as their
     * widest text) */
    return g.wnd == nullptr ? 0 : px(kLeftW) + label_width() - px(kLabelW) + px(12) + px(kPreviewMinW);
}

void flush()
{
    write_now();                            /* PC (2026-12-09, ROADMAP 146) */
}

} // namespace dealer_cars
