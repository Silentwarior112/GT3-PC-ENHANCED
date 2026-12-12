/* addon_cars.cpp - the Tools window's Add-on cars page (addon_cars.h).  No
 * original: new PC code (2026-12-05, ROADMAP 121). */
#include "modtools/addon_cars.h"

#include "launcher/util.h"
#include "modtools/addon_folder_row.h"      /* PC (2026-12-09): the add-ons folder */
#include "modtools/dealer_presets.h"        /* PC (2026-12-08, ROADMAP 131): the styles' table */
#include "modtools/picture_maker.h"
#include "modtools/style_editor.h"          /* PC (2026-12-09, ROADMAP 146): the picture style window, shared */
#include "platform/addon_folders.h"
#include "platform/car_addon_files.h"
#include "platform/modscript.h"
#include "platform/png_image.h"
#include "platform/ui_text.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

namespace addon_cars {
namespace {

constexpr const wchar_t *kClass = L"GT3LauncherAddonCars";
constexpr UINT kMsgAnswer = WM_APP + 21;    /* picture_maker's answers; + 1: its state */
constexpr UINT_PTR kTimerPreview = 1;
constexpr UINT kPreviewDelayMs = 250;       /* (a number being typed, the window being sized) */
/* PC (2026-12-09, ROADMAP 144): the selected add-on's files looked at (addon.txt edited elsewhere: its logo's
 * place shown at once), a logo place typed written after a pause */
constexpr UINT_PTR kTimerWatch = 2, kTimerLogo = 3;
constexpr UINT kWatchMs = 1000, kLogoTypedMs = 800;

/* Layout, in 96-DPI units. */
constexpr int kM = 10, kGap = 8, kHintH = 40, kBtnW = 150, kBtnH = 28, kRowH = 24, kRowGap = 6;
/* (kListMinH 80 before PC 2026-12-07, ROADMAP 130: the wheel rows - the page
 * whole in a 1080-line screen at 150 %, the window as high as it can be) */
constexpr int kLeftW = 440, kLabelW = 132, kListMinH = 56, kNumW = 44, kSizeW = 56, kComboSizeW = 150;
constexpr int kMiniBoxH = 96;

enum : int {
    IDC_HINT = 4301, IDC_LIST, IDC_STATUS, IDC_FOLDER,
    IDC_COLOR1, IDC_COLOR2, IDC_STYLE, IDC_LOGO, IDC_WHEELS1, IDC_WHEELS2,
    /* the two pictures' controls: + kPerPicture for the small one */
    IDC_BG_R = 4320, IDC_BG_G, IDC_BG_B, IDC_BG_SWATCH, IDC_BG_CHOOSE, IDC_PICSIZE, IDC_W, IDC_H, IDC_MAKE,
    kPerPicture = 20,
    /* PC (2026-12-09): the dealer picture's view (the file / the preview), the add-ons folder's row */
    IDC_DEALER_VIEW = 4370, IDC_ADDONS_MODE, IDC_ADDONS_BROWSE,
    /* PC (2026-12-09, ROADMAP 144 / 145): the logo's place typed, the picture style window's button */
    IDC_LOGO_X, IDC_LOGO_Y, IDC_STYLE_WINDOW
};
/* PC (2026-12-09): the dealer picture's views */
enum { kViewFile, kViewPreview };

enum { kDealer, kMini, kPictures };

const wchar_t *const kFileNames[kPictures] = {L"dealer.png", L"mini.png"};
constexpr int kBaseW[kPictures] = {picture_maker::kDealerW, picture_maker::kMiniW};
constexpr int kBaseH[kPictures] = {picture_maker::kDealerH, picture_maker::kMiniH};
/* The sizes offered: so many times the discs' own (then "Custom"). */
constexpr int kTimes[kPictures][4] = {{1, 2, 3, 4}, {1, 2, 4, 8}};
/* What a new add-on starts with: the dealers' grey, the small pictures' grey. */
constexpr COLORREF kDefaultBg[kPictures] = {RGB(0x32, 0x32, 0x38), RGB(0x7F, 0x7F, 0x7F)};
constexpr int kDefaultTimes[kPictures] = {2, 4};

/* The dealer pictures' styles, a wheel combo's rows, the logos' places
 * (PC 2026-12-06, 2026-12-07): dealer_presets.h - PC (2026-12-08, ROADMAP
 * 131): there since the Picture packs tab's dealer pictures use them too. */
using dealer_presets::kLogoPlaceCount;
using dealer_presets::kLogoPlaces;
using dealer_presets::kLogoUsual;
using dealer_presets::kStyles;
using dealer_presets::kWheelRowCount;
using dealer_presets::kWheelRows;
using dealer_presets::StyleWheels;
constexpr int kScreenW = 640, kScreenH = 448, kLogoW = 256, kLogoH = 80;
/* PC (2026-12-09, ROADMAP 145): the style combo's last row - the picture style
 * window's own figures (Choice::views).  (ROADMAP 146: that window's picture
 * in slot 2 of the maker - style_editor.cpp's.) */
constexpr int kCustomStyle = picture_maker::kDealerStyles;

/* An add-on as the list shows it. */
struct Row {
    std::wstring name, path;
    bool on = true;
    std::string car;                        /* the car's label ("": none) */
    std::wstring note;                      /* what is missing */
    bool drawable = false;                  /* the game has its car when it is on */
    SIZE size[kPictures] = {};              /* the pictures it has (0: none) */
    int logoX = -1, logoY = -1;             /* addon.txt's LogoPlace (-1: none, or one the game does not take) */
    bool sameCar = false;                   /* PC (2026-12-06, ROADMAP 122): left out, a folder before it adds its car
                                               (car_addon_files.h Folder::sameAs) */
};

/* A file read before (its car asked of the modscript only when it changed). */
struct Seen {
    ULONGLONG size = 0, size2 = 0;
    FILETIME time = {}, time2 = {};
    std::string id;                         /* PC (2026-12-06, ROADMAP 122): the folder's id it was read with */
    std::string car;
    std::wstring note;
    int logoX = -1, logoY = -1;
    uint64_t settings = 0;                  /* addon.txt summed but for its LogoPlace (what the pictures hang on) */
};

/* The logo of the add-on selected, read from its logo.png (none: empty). */
struct Logo {
    std::wstring path;
    ULONGLONG size = 0;
    FILETIME time = {};
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
};

/* What the user chose for an add-on (kept while the window is open). */
struct Choice {
    int style = 0, color[2] = {0, 0};
    /* PC (2026-12-08, ROADMAP 137): the second car's colour picked by the user
     * (else a style's sameColor draws it in the first's: second_color) */
    bool color2Picked = false;
    /* PC (2026-12-07): each style's cars' front wheels, by their view (choice_of: the style's own) */
    int wheels[picture_maker::kDealerStyles][2] = {};
    COLORREF bg[kPictures] = {kDefaultBg[0], kDefaultBg[1]};
    int w[kPictures] = {kBaseW[0] * kDefaultTimes[0], kBaseW[1] * kDefaultTimes[1]};
    int h[kPictures] = {kBaseH[0] * kDefaultTimes[0], kBaseH[1] * kDefaultTimes[1]};
    /* PC (2026-12-09, ROADMAP 145; user: "Add a button in the addon cars menu
     * to freely customize the picture style"): the picture style window's -
     * the style its figures started from (the picture's shape: the game's),
     * its cars' figures (style kCustomStyle: drawn with them; else the
     * style's own as the window shows them) */
    int customBase = 0;
    std::vector<picture_maker::View> views;
};

struct Preview {
    RECT rect = {};                         /* its box on the page */
    std::vector<uint8_t> bgra;              /* the picture shown (none: empty) */
    int w = 0, h = 0;
    std::wstring text;                      /* in place of a picture */
    uint32_t serial = 0;                    /* the request waited for (0: none) */
};

/* A picture being made for its file. */
struct Making {
    uint32_t serial = 0;                    /* 0: none */
    std::wstring addon, target;
};

struct Page {
    HWND wnd = nullptr, hint = nullptr, list = nullptr, status = nullptr, folder = nullptr;
    HWND colorLabel[2] = {}, color[2] = {}, styleLabel = nullptr, style = nullptr;
    HWND wheelLabel[2] = {}, wheel[2] = {};         /* PC (2026-12-07): the style's cars' front wheels (fill_wheels) */
    HWND logoLabel = nullptr, logo = nullptr;
    struct Picture {
        HWND head = nullptr, line = nullptr, bgLabel = nullptr, bg[3] = {}, swatch = nullptr, choose = nullptr;
        HWND sizeLabel = nullptr, size = nullptr, w = nullptr, by = nullptr, h = nullptr, make = nullptr;
        HWND caption = nullptr;
    } pic[kPictures];
    HFONT font = nullptr;
    UINT dpi = 96;
    std::wstring ini;
    std::vector<Row> rows;
    std::map<std::wstring, Seen> seen;      /* by the folder's name in lower case */
    std::map<std::wstring, Choice> choices;
    bool filling = false;                   /* the controls being filled: their changes not taken */
    bool shown = false;
    uint64_t stamp = 0;                     /* what the game reads at its start, summed */
    uint32_t serial = 0;                    /* the requests' counter */
    /* the selected car's colours, as the game listed them */
    std::string colorsCar;
    uint64_t colorsStamp = 0;
    uint32_t colorsSerial = 0;              /* asked for, not yet answered (0: none) */
    std::vector<picture_maker::Color> colors;
    Preview preview[kPictures];
    Making making[kPictures];
    picture_maker::State state = picture_maker::kStopped;
    picture_maker::Maker *maker = nullptr;  /* PC (2026-12-06, ROADMAP 126): its own (the Picture packs tab has one) */
    std::wstring problem;                   /* why no picture can be made at all ("": they can) */
    COLORREF custom[16] = {};               /* the colour dialog's own */
    Logo logoImage;                         /* the selected add-on's logo.png */
    /* PC (2026-12-09; user: "Add-on cars tab need to have a preview of the
     * current dealer.png: A sub-tab to switch between the current image and
     * the preview render"): the tabs over the dealer picture, the view shown,
     * the selected add-on's dealer.png as it is (its file, size and time: read
     * again when another) */
    HWND dealerTabs = nullptr;
    int dealerView = kViewFile;             /* (the file first; a choice changed: the preview) */
    Preview file;
    std::wstring filePath;
    ULONGLONG fileSize = 0;
    FILETIME fileTime = {};
    /* PC (2026-12-09): where the add-ons are ([Addons] Folder) */
    addon_folder_row::Row folderRow;
    /* PC (2026-12-09, ROADMAP 144; user: "Addon cars Logo position: Preview
     * needs to fetch it from the addon.txt to display the current preview
     * correctly. This also requires adding a custom setting to allow the user
     * to freely place it"): the place typed or dragged, shown until written
     * into addon.txt (the add-on's name: another one selected drops it) */
    HWND logoX = nullptr, logoY = nullptr;
    struct LogoPending {
        bool on = false;
        std::wstring addon;
        int x = 0, y = 0;
    } logoPending;
    /* a drag of the logo in the dealer picture's box - where it started, the
     * box (PC 2026-12-09, ROADMAP 146: the picture style window's drags its own) */
    enum { kDragNone, kDragLogo };
    int drag = kDragNone;
    RECT dragBox = {};
    POINT dragFrom = {}, dragStart = {};    /* the pointer's; the logo's place */
    /* PC (2026-12-09, ROADMAP 145): the picture style window's button */
    HWND styleWindow = nullptr;
};

Page g;

/* PC (2026-12-09, ROADMAP 145; user: "Add a button in the addon cars menu to
 * freely customize the picture style: This will pop open a large dedicated
 * window that shows the preview render and the controls"): the picture style
 * window (style_editor.h; ROADMAP 146: shared with the Picture packs tab) on
 * the selected add-on - its choices the tab's (Choice): what it changes the
 * tab draws and makes too. */
class AddonHost final : public style_editor::Host {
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
    void make(HWND owner) override;
    void opened() override;
};
AddonHost host;

int px(int v) { return MulDiv(v, (int)g.dpi, 96); }

std::wstring lower(std::wstring s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return (wchar_t)towlower(c); });
    return s;
}

bool same(const std::string &a, const char *b) { return _stricmp(a.c_str(), b) == 0; }

std::string trim(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return std::string();
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

void set_status(const std::wstring &t)
{
    SetWindowTextW(g.status, t.c_str());
    style_editor::status(&host, t);         /* PC (2026-12-09, ROADMAP 145): the picture style window's too */
}

std::wstring summary()
{
    if (g.rows.empty())
        return tr(L"No add-on cars yet: a car's folder in the car_addons folder is one.");
    const int on = (int)std::count_if(g.rows.begin(), g.rows.end(), [](const Row &r) { return r.on; });
    return trf(L"%d add-on cars, %d enabled.", (int)g.rows.size(), on);
}

/* gt3pc_engine.ini (the ANSI code page's) can keep the name as its key. */
bool ini_can_keep(const std::wstring &s)
{
    BOOL lossy = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, s.c_str(), (int)s.size(), nullptr, 0, nullptr, &lossy);
    return !lossy;
}

/* ---- the folders read ----------------------------------------------------------------- */

bool file_stamp(const std::wstring &path, ULONGLONG *size, FILETIME *time)
{
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    *size = 0;
    *time = FILETIME();
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return false;
    *size = ((ULONGLONG)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    *time = a.ftLastWriteTime;
    return true;
}

/* A sum going on (FNV-1a): what the game reads at its start. */
void sum(uint64_t *h, const void *data, size_t n)
{
    const uint8_t *p = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < n; i++)
        *h = (*h ^ p[i]) * 0x100000001B3ull;
}

void sum_file(uint64_t *h, const std::wstring &path)
{
    ULONGLONG size;
    FILETIME time;
    file_stamp(path, &size, &time);
    sum(h, path.data(), path.size() * sizeof(wchar_t));
    sum(h, &size, sizeof(size));
    sum(h, &time, sizeof(time));
}

/* A PNG file's size, from its head (0 x 0: none, or no PNG). */
SIZE png_size(const std::wstring &path)
{
    SIZE s = {0, 0};
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return s;
    uint8_t b[24];
    DWORD got = 0;
    static const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (ReadFile(f, b, sizeof(b), &got, nullptr) && got == sizeof(b) && memcmp(b, kSig, 8) == 0 &&
        memcmp(b + 12, "IHDR", 4) == 0) {
        s.cx = (LONG)(((uint32_t)b[16] << 24) | ((uint32_t)b[17] << 16) | ((uint32_t)b[18] << 8) | b[19]);
        s.cy = (LONG)(((uint32_t)b[20] << 24) | ((uint32_t)b[21] << 16) | ((uint32_t)b[22] << 8) | b[23]);
    }
    CloseHandle(f);
    return s;
}

/* An addon.txt line's key ("": a comment, a blank line, no key). */
std::string setting_key(const std::string &raw, std::string *value)
{
    const std::string line = trim(raw);
    if (line.empty() || line[0] == '#' || line[0] == ';')
        return std::string();
    const size_t sep = line.find_first_of(":=");
    if (sep == std::string::npos)
        return std::string();
    if (value != nullptr)
        *value = trim(line.substr(sep + 1));
    return trim(line.substr(0, sep));
}

/* The car an add-on adds, by the game's own rule (platform/car_addons.cpp
 * read_addon, which the launcher does not link: it logs and reads the
 * game's paths): addon.txt's Car, else the first "+ CAR" row of its
 * modscript.  note: what is missing.  PC (2026-12-06): also addon.txt's
 * LogoPlace, as the game takes it (read_settings: two numbers in the
 * screen, the last line's), and *settings: the file summed but for its
 * LogoPlace lines - a logo's place is nothing the pictures hang on (the
 * picture maker's game is not started anew for it).  PC (2026-12-06,
 * ROADMAP 122): both files' "{id}" read as the folder's id `id'. */
std::string addon_car(const std::wstring &folder, const std::string &id, std::wstring *note, int *logoX, int *logoY,
                      uint64_t *settings)
{
    std::string car, text;
    *logoX = *logoY = -1;
    *settings = 0xCBF29CE484222325ull;
    if (modscript::read_text(folder + L"\\addon.txt", &text)) {
        if (text.size() >= 3 && memcmp(text.data(), "\xEF\xBB\xBF", 3) == 0)
            text.erase(0, 3);
        text = car_addon_files::fill_id(text, id);
        size_t at = 0;
        while (at < text.size()) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos)
                end = text.size();
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            std::string value;
            const std::string key = setting_key(line, &value);
            if (same(key, "LogoPlace")) {
                int x = 0, y = 0;
                if (sscanf(value.c_str(), "%d %d", &x, &y) == 2 && x >= 0 && x < kScreenW && y >= 0 && y < kScreenH) {
                    *logoX = x;
                    *logoY = y;
                }
                continue;
            }
            sum(settings, line.data(), line.size());
            sum(settings, "\n", 1);
            if (same(key, "Car"))
                car = value;
        }
    }
    if (!modscript::read_text(folder + L"\\modscript.txt", &text)) {
        *note = tr(L"no modscript.txt: nothing adds its car");
        return car;
    }
    const modscript::Script s = modscript::parse(car_addon_files::fill_id(text, id), "car add-on");
    const modscript::Statement *row = nullptr;
    for (const modscript::Statement &st : s.statements)
        if (st.op == modscript::Op::Add && same(st.table, "CAR") && (car.empty() ? row == nullptr : same(st.row, car.c_str())))
            row = &st;
    if (row != nullptr)
        car = row->row;
    else if (car.empty())
        *note = tr(L"its modscript adds no car");
    return car;
}

/* The add-on folders as rows, and the sum of what the game reads of the
 * engine at its start. */
void read_rows()
{
    std::vector<Row> rows;
    uint64_t stamp = 0xCBF29CE484222325ull;
    sum_file(&stamp, g.ini);
    /* (the modscripts: a file each, whatever its switch - the ini's time says that) */
    {
        const std::wstring dir = modscript::folder(g.ini);
        WIN32_FIND_DATAW fd;
        HANDLE f = FindFirstFileW((dir + L"*.txt").c_str(), &fd);
        if (f != INVALID_HANDLE_VALUE) {
            do {
                sum(&stamp, fd.cFileName, wcslen(fd.cFileName) * sizeof(wchar_t));
                sum(&stamp, &fd.nFileSizeLow, sizeof(fd.nFileSizeLow));
                sum(&stamp, &fd.ftLastWriteTime, sizeof(fd.ftLastWriteTime));
            } while (FindNextFileW(f, &fd));
            FindClose(f);
        }
    }
    for (const car_addon_files::Folder &f : car_addon_files::folders(g.ini)) {
        Row r;
        r.name = f.name;
        r.path = f.path;
        r.on = f.on;
        Seen now;
        file_stamp(f.path + L"\\modscript.txt", &now.size, &now.time);
        file_stamp(f.path + L"\\addon.txt", &now.size2, &now.time2);
        const auto it = g.seen.find(lower(f.name));
        if (it != g.seen.end() && it->second.size == now.size && it->second.size2 == now.size2 &&
            CompareFileTime(&it->second.time, &now.time) == 0 && CompareFileTime(&it->second.time2, &now.time2) == 0 &&
            it->second.id == f.id) {
            now = it->second;
        } else {
            now.id = f.id;
            now.car = addon_car(f.path, f.id, &now.note, &now.logoX, &now.logoY, &now.settings);
            g.seen[lower(f.name)] = now;
        }
        r.car = now.car;
        r.note = now.note;
        r.logoX = now.logoX;
        r.logoY = now.logoY;
        /* its model files: a model without its day or its menu file leaves the whole add-on out */
        std::vector<car_addon_files::Model> models = car_addon_files::models(f.path, f.id);
        for (const car_addon_files::Model &m : models) {
            sum(&stamp, m.full.data(), m.full.size() * sizeof(wchar_t));
            sum(&stamp, &m.size, sizeof(m.size));
        }
        std::string missing;
        const bool complete = car_addon_files::complete(&models, &missing);
        if (!complete)
            r.note = trf(L"left out by the game: no %s", util::widen(missing).c_str());
        /* PC (2026-12-06, ROADMAP 122): a folder before it adds its car (a
         * copy whose labels are written out, not with {id}) */
        r.sameCar = !f.sameAs.empty();
        if (r.sameCar)
            r.note = trf(L"left out by the game: %s adds the same car", f.sameAs.c_str());
        r.drawable = complete && !r.car.empty() && !r.sameCar;
        for (int p = 0; p < kPictures; p++)
            r.size[p] = png_size(f.path + L"\\" + kFileNames[p]);
        sum(&stamp, f.name.data(), f.name.size() * sizeof(wchar_t));
        sum(&stamp, &now.size, sizeof(now.size));
        sum(&stamp, &now.time, sizeof(now.time));
        /* (addon.txt by what it says but its LogoPlace: PC 2026-12-06) */
        sum(&stamp, &now.settings, sizeof(now.settings));
        rows.push_back(std::move(r));
    }
    g.rows = std::move(rows);
    g.stamp = stamp;
}

int selected()
{
    return ListView_GetNextItem(g.list, -1, LVNI_SELECTED);
}

const Row *selected_row()
{
    const int i = selected();
    return i >= 0 && i < (int)g.rows.size() ? &g.rows[(size_t)i] : nullptr;
}

/* A picture's size as its column shows it ("-": the add-on has none). */
std::wstring size_text(const SIZE &s)
{
    if (s.cx <= 0)
        return L"-";
    return std::to_wstring(s.cx) + L" x " + std::to_wstring(s.cy);
}

/* ---- the choices and their controls ------------------------------------------------------ */

/* A file's bytes (modscript's reader takes them as they are, up to 64 MB). */
bool read_bytes(const std::wstring &path, std::string *out)
{
    return modscript::read_text(path, out) && !out->empty();
}

/* The colour of a picture's corner (what its background is): of the file an
 * add-on has; false when it has none. */
bool corner_color(const std::wstring &path, COLORREF *out)
{
    std::string bytes;
    if (!read_bytes(path, &bytes))
        return false;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    if (!png_image::decode(bytes.data(), bytes.size(), &rgba, &w, &h) || w < 4 || h < 4)
        return false;
    const uint8_t *p = &rgba[(size_t)(w + 1) * 4];
    if (p[3] < 255)
        return false;                       /* (no background of its own) */
    *out = RGB(p[0], p[1], p[2]);
    return true;
}

/* An add-on's choices; made at its first use: the backgrounds its pictures
 * have now. */
Choice &choice_of(const Row &r)
{
    const std::wstring key = lower(r.name);
    const auto it = g.choices.find(key);
    if (it != g.choices.end())
        return it->second;
    Choice c;
    c.color[1] = 1;
    for (int s = 0; s < picture_maker::kDealerStyles; s++) {    /* PC (2026-12-07): the styles' own wheels */
        c.wheels[s][0] = c.wheels[s][1] = picture_maker::kWheelsStyle;
        for (int k = 0; k < kStyles[s].cars; k++)
            c.wheels[s][kStyles[s].wheels[k].view] = kStyles[s].wheels[k].initial;
    }
    for (int p = 0; p < kPictures; p++)
        if (r.size[p].cx > 0)
            corner_color(r.path + L"\\" + kFileNames[p], &c.bg[p]);
    return g.choices[key] = c;
}

/* PC (2026-12-08, ROADMAP 137): the colour the style's second car is drawn
 * in - the first car's in a style of sameColor (the front view with a small
 * rear view) until the user picks its own. */
int second_color(const Choice &c)
{
    /* (PC 2026-12-09, ROADMAP 145: the picture style window's figures - their style's rule) */
    const int s = c.style == kCustomStyle ? c.customBase : c.style;
    if (!c.color2Picked && s >= 0 && s < picture_maker::kDealerStyles && kStyles[s].sameColor)
        return c.color[0];
    return c.color[1];
}

/* PC (2026-12-09, ROADMAP 145): how many cars the dealer picture has (the
 * picture style window's figures: theirs) */
int cars_of(const Choice &c)
{
    if (c.style == kCustomStyle && !c.views.empty())
        return (int)c.views.size();
    const int s = c.style == kCustomStyle ? c.customBase : c.style;
    return s >= 0 && s < picture_maker::kDealerStyles ? kStyles[s].cars : 1;
}

int edit_number(HWND edit)
{
    wchar_t t[16] = L"";
    GetWindowTextW(edit, t, 16);
    return _wtoi(t);
}

void set_number(HWND edit, int v)
{
    SetWindowTextW(edit, std::to_wstring(v).c_str());
}

/* The size combo's row for a size: its multiple's, else Custom's (the last). */
int size_row(int p, int w, int h)
{
    for (int i = 0; i < 4; i++)
        if (w == kBaseW[p] * kTimes[p][i] && h == kBaseH[p] * kTimes[p][i])
            return i;
    return 4;
}

void fill_colors()
{
    const Row *r = selected_row();
    const bool have = r != nullptr && !g.colors.empty() && g.colorsCar == r->car;
    for (int k = 0; k < 2; k++) {
        SendMessageW(g.color[k], CB_RESETCONTENT, 0, 0);
        if (!have)
            continue;
        for (size_t i = 0; i < g.colors.size(); i++) {
            const std::wstring t = std::to_wstring(i + 1) + L": " + g.colors[i].name;
            SendMessageW(g.color[k], CB_ADDSTRING, 0, (LPARAM)t.c_str());
        }
        Choice &c = choice_of(*r);
        if (c.color[k] >= (int)g.colors.size())
            c.color[k] = 0;
        SendMessageW(g.color[k], CB_SETCURSEL, (WPARAM)(k == 0 ? c.color[0] : second_color(c)), 0);
    }
}

/* PC (2026-12-08, ROADMAP 137): the second colour's combo after the style or
 * the first colour changed (second_color). */
void show_second_color()
{
    const Row *r = selected_row();
    if (r == nullptr || g.colors.empty() || g.colorsCar != r->car)
        return;
    const bool was = g.filling;
    g.filling = true;
    SendMessageW(g.color[1], CB_SETCURSEL, (WPARAM)second_color(choice_of(*r)), 0);
    g.filling = was;
}

/* ---- the logo's place (PC 2026-12-06) ------------------------------------------------------- */

void invalidate_preview(int p);
void refresh_keep_status();
void load_file();                           /* PC (2026-12-09) */

/* Where the game draws an add-on's logo (its left and top on the screen):
 * addon.txt's LogoPlace, the usual place without one.  (PC 2026-12-09,
 * ROADMAP 144: a place being typed or dragged, until it is written.) */
POINT logo_point(const Row &r)
{
    if (g.logoPending.on && _wcsicmp(g.logoPending.addon.c_str(), r.name.c_str()) == 0)
        return POINT{g.logoPending.x, g.logoPending.y};
    if (r.logoX < 0)
        return POINT{kLogoPlaces[kLogoUsual].x, kLogoPlaces[kLogoUsual].y};
    return POINT{r.logoX, r.logoY};
}

/* An add-on's logo place as the list has it: its row in kLogoPlaces
 * (kLogoUsual without a LogoPlace), kLogoPlaceCount - the list's last row,
 * Custom (PC 2026-12-09, ROADMAP 144) - for any other. */
int logo_row(const Row &r)
{
    const POINT at = logo_point(r);
    for (int i = 0; i < kLogoPlaceCount; i++)
        if (kLogoPlaces[i].x == at.x && kLogoPlaces[i].y == at.y)
            return i;
    return kLogoPlaceCount;
}

/* PC (2026-12-09, ROADMAP 144): the place's numbers in the tab's boxes (as
 * they are now: typed, dragged or the file's; ROADMAP 146: the picture style
 * window shows its own - style_editor::logo_moved) */
void show_logo_numbers()
{
    const Row *r = selected_row();
    const POINT at = r != nullptr ? logo_point(*r) : POINT{0, 0};
    for (HWND h : {g.logoX, g.logoY}) {
        if (h == nullptr || GetFocus() == h)
            continue;                       /* (the one being typed in keeps its text) */
        const bool was = g.filling;
        g.filling = true;
        SetWindowTextW(h, r != nullptr ? std::to_wstring(h == g.logoX ? at.x : at.y).c_str() : L"");
        g.filling = was;
    }
}

/* The places into their list: each by its name and its numbers (addon.txt's),
 * and the selected add-on's own place last when the list has it not. */
void fill_logo()
{
    const Row *r = selected_row();
    SendMessageW(g.logo, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < kLogoPlaceCount; i++) {
        const std::wstring t = std::wstring(tr(kLogoPlaces[i].name)) + L" (" + std::to_wstring(kLogoPlaces[i].x) + L", " +
                               std::to_wstring(kLogoPlaces[i].y) + L")";
        SendMessageW(g.logo, CB_ADDSTRING, 0, (LPARAM)t.c_str());
    }
    /* PC (2026-12-09, ROADMAP 144): the last row Custom - any place, its
     * numbers in the boxes beside (or the logo dragged in the picture) */
    SendMessageW(g.logo, CB_ADDSTRING, 0, (LPARAM)tr(L"Custom (X, Y)"));
    show_logo_numbers();
    if (r == nullptr)
        return;
    SendMessageW(g.logo, CB_SETCURSEL, (WPARAM)logo_row(*r), 0);
}

/* addon.txt's LogoPlace made x y: its line replaced (the first; the game
 * takes the last, so any other goes), else one added at the end; the rest
 * as it was (its BOM, its line ends, its other lines).  Written beside it,
 * then moved over it. */
bool write_logo_place(const std::wstring &folder, int x, int y, std::wstring *why)
{
    const std::wstring path = folder + L"\\addon.txt", part = path + L".part";
    std::string text;
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && !modscript::read_text(path, &text)) {
        *why = trf(L"addon.txt could not be read: %s.", util::system_error_text(GetLastError()).c_str());
        return false;
    }
    /* (a new line's end: the file's own, CR LF in a new file) */
    const std::string nl = text.find('\n') == std::string::npos || text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const std::string line = "LogoPlace: " + std::to_string(x) + " " + std::to_string(y);
    std::string out;
    bool put = false, first = true;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        const bool last = end == std::string::npos;
        if (last)
            end = text.size();
        const std::string raw = text.substr(at, end - at);
        at = end + 1;
        const bool bom = first && raw.size() >= 3 && memcmp(raw.data(), "\xEF\xBB\xBF", 3) == 0;
        first = false;
        if (!same(setting_key(bom ? raw.substr(3) : raw, nullptr), "LogoPlace")) {
            out += raw + (last ? "" : "\n");
            continue;
        }
        if (put)
            continue;                       /* (another LogoPlace: gone, its line end too) */
        const bool cr = !raw.empty() && raw.back() == '\r';
        out += (bom ? std::string("\xEF\xBB\xBF") : std::string()) + line + (cr ? "\r" : "") + (last ? "" : "\n");
        put = true;
    }
    if (!put) {
        if (!out.empty() && out.back() != '\n')
            out += nl;
        out += line + nl;
    }
    HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD put2 = 0, e = 0;
    if (f == INVALID_HANDLE_VALUE) {
        e = GetLastError();
    } else {
        if (!WriteFile(f, out.data(), (DWORD)out.size(), &put2, nullptr) || put2 != out.size())
            e = GetLastError() != 0 ? GetLastError() : ERROR_WRITE_FAULT;
        CloseHandle(f);
        if (e == 0 && !MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            e = GetLastError();
    }
    if (e != 0) {
        DeleteFileW(part.c_str());
        *why = trf(L"addon.txt could not be written: %s.", util::system_error_text(e).c_str());
        return false;
    }
    return true;
}

/* The logo's place shown anew: the boxes that show it (the tab's dealer
 * picture, the picture style window's), the numbers, the list's row. */
void logo_moved()
{
    invalidate_preview(kDealer);
    style_editor::logo_moved(&host);        /* PC (2026-12-09, ROADMAP 145 / 146) */
    show_logo_numbers();
    const Row *r = selected_row();
    if (r != nullptr && g.logo != nullptr) {
        const bool was = g.filling;
        g.filling = true;
        SendMessageW(g.logo, CB_SETCURSEL, (WPARAM)logo_row(*r), 0);
        g.filling = was;
    }
}

/* The selected add-on's logo placed at x, y of the 640 x 448 screen: written
 * into addon.txt (the game takes it at its next start), the boxes show it.
 * (PC 2026-12-09, ROADMAP 144: a row of the list, a place typed, the logo
 * dragged - each comes here.) */
void place_logo(int x, int y)
{
    KillTimer(g.wnd, kTimerLogo);
    const Row *r = selected_row();
    if (r == nullptr) {
        g.logoPending = Page::LogoPending();
        return;
    }
    /* (as the game takes it: two numbers in the screen) */
    x = std::min(kScreenW - 1, std::max(0, x));
    y = std::min(kScreenH - 1, std::max(0, y));
    g.logoPending = Page::LogoPending();
    if (r->logoX == x && r->logoY == y) {
        logo_moved();                       /* (addon.txt has it already) */
        return;
    }
    const std::wstring name = r->name, path = r->path;
    std::wstring why;
    if (!write_logo_place(path, x, y, &why)) {
        set_status(why);
        logo_moved();                       /* (the place the file still has) */
        return;
    }
    refresh_keep_status();                  /* (the row's place: the file read again) */
    set_status(trf(L"%s: the logo's place is %d, %d now (addon.txt's LogoPlace) - the game shows it there at its "
                   L"next start.",
                   name.c_str(), x, y));
    logo_moved();
}

/* A place chosen in the list (PC 2026-12-09: Custom - its numbers typed in the
 * boxes beside, or the logo dragged). */
void logo_chosen()
{
    const Row *r = selected_row();
    const int row = (int)SendMessageW(g.logo, CB_GETCURSEL, 0, 0);
    if (r == nullptr || row < 0)
        return;
    if (row >= kLogoPlaceCount) {
        SetFocus(g.logoX);
        SendMessageW(g.logoX, EM_SETSEL, 0, -1);
        set_status(tr(L"Type the logo's left and top (0 - 639, 0 - 447 of the game's 640 x 448 screen), or drag the "
                      L"logo in the dealer picture."));
        return;
    }
    if (row != logo_row(*r))
        place_logo(kLogoPlaces[row].x, kLogoPlaces[row].y);
}

/* PC (2026-12-09, ROADMAP 144): a number typed in a logo box: shown at once,
 * written after a pause (or as the box is left).  (ROADMAP 146: the picture
 * style window's boxes - AddonHost::move_logo, place_logo.) */
void logo_typed(HWND xBox, HWND yBox)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    const POINT at = logo_point(*r);
    auto number = [](HWND h, LONG keep) {
        wchar_t t[16] = L"";
        GetWindowTextW(h, t, 16);
        return t[0] != 0 ? _wtoi(t) : (int)keep;
    };
    g.logoPending.on = true;
    g.logoPending.addon = r->name;
    g.logoPending.x = std::min(kScreenW - 1, std::max(0, number(xBox, at.x)));
    g.logoPending.y = std::min(kScreenH - 1, std::max(0, number(yBox, at.y)));
    logo_moved();
    SetTimer(g.wnd, kTimerLogo, kLogoTypedMs, nullptr);
}

/* The place typed or dragged written (the pause after typing, a box left). */
void commit_logo()
{
    KillTimer(g.wnd, kTimerLogo);
    const Row *r = selected_row();
    if (!g.logoPending.on)
        return;
    if (r == nullptr || _wcsicmp(g.logoPending.addon.c_str(), r->name.c_str()) != 0) {
        g.logoPending = Page::LogoPending();     /* (another add-on selected meanwhile: dropped) */
        return;
    }
    place_logo(g.logoPending.x, g.logoPending.y);
}

/* The selected add-on's logo.png, read again when it changed (none: empty). */
void load_logo(const Row *r)
{
    Logo &l = g.logoImage;
    const std::wstring path = r != nullptr ? r->path + L"\\logo.png" : std::wstring();
    ULONGLONG size = 0;
    FILETIME time = {};
    const bool there = !path.empty() && file_stamp(path, &size, &time);
    if (path == l.path && size == l.size && CompareFileTime(&time, &l.time) == 0)
        return;
    l = Logo();
    l.path = path;
    l.size = size;
    l.time = time;
    std::string bytes;
    if (there && read_bytes(path, &bytes) && !png_image::decode(bytes.data(), bytes.size(), &l.rgba, &l.w, &l.h))
        l.rgba.clear();
    if (l.rgba.empty())
        l.w = l.h = 0;
    invalidate_preview(kDealer);
}

/* The controls a selection can use, and those of its choices. */
void enable_controls()
{
    const Row *r = selected_row();
    const bool can = r != nullptr && r->drawable && g.problem.empty();
    const bool colors = can && !g.colors.empty() && g.colorsCar == r->car;
    const int style = (int)SendMessageW(g.style, CB_GETCURSEL, 0, 0);
    /* (PC 2026-12-09, ROADMAP 145: the picture style window's figures - their cars; the wheels their steering) */
    const bool custom = r != nullptr && style == kCustomStyle;
    const int cars = r != nullptr ? cars_of(choice_of(*r)) : 1;
    const bool two = custom ? cars > 1 : style >= 0 && style < picture_maker::kDealerStyles && kStyles[style].two;
    EnableWindow(g.color[0], colors);
    EnableWindow(g.color[1], colors && two);
    EnableWindow(g.colorLabel[1], can && two);
    EnableWindow(g.style, can);
    EnableWindow(g.styleWindow, can);
    /* PC (2026-12-07): a wheel row a car of the style */
    EnableWindow(g.wheel[0], can && !custom);
    EnableWindow(g.wheelLabel[0], !custom);
    EnableWindow(g.wheel[1], can && !custom && cars > 1);
    EnableWindow(g.wheelLabel[1], can && !custom && cars > 1);
    EnableWindow(g.logo, r != nullptr);     /* (addon.txt's: whether the game can draw the car or not) */
    EnableWindow(g.logoX, r != nullptr);    /* (PC 2026-12-09, ROADMAP 144) */
    EnableWindow(g.logoY, r != nullptr);
    for (int p = 0; p < kPictures; p++) {
        const Page::Picture &c = g.pic[p];
        for (HWND h : {c.bg[0], c.bg[1], c.bg[2], c.choose, c.size, c.w, c.h})
            EnableWindow(h, can);
        EnableWindow(c.make, colors && g.making[p].serial == 0);
    }
    EnableWindow(g.folder, TRUE);
}

/* PC (2026-12-07): the wheel rows for the style chosen - a row a car of it,
 * named by what the car is, its wheels as chosen (none selected: no add-on
 * selected; a style of one car: the second row empty). */
void fill_wheels()
{
    const Row *r = selected_row();
    const int style = r != nullptr ? choice_of(*r).style : (int)SendMessageW(g.style, CB_GETCURSEL, 0, 0);
    /* (PC 2026-12-09, ROADMAP 145: the picture style window's figures - no rows: their steering is theirs) */
    const bool known = style >= 0 && style < picture_maker::kDealerStyles;
    for (int k = 0; k < 2; k++) {
        const StyleWheels *w = known && k < kStyles[style].cars ? &kStyles[style].wheels[k] : nullptr;
        SetWindowTextW(g.wheelLabel[k], w != nullptr ? tr(w->label) : k == 0 ? tr(L"Wheels:") : tr(L"Second car's wheels:"));
        int row = -1;
        if (w != nullptr && r != nullptr)
            for (int i = 0; i < kWheelRowCount; i++)
                if (kWheelRows[i].wheels == choice_of(*r).wheels[style][w->view])
                    row = i;
        SendMessageW(g.wheel[k], CB_SETCURSEL, (WPARAM)row, 0);
    }
}

/* The selected add-on's choices into the controls. */
void show_choices()
{
    const Row *r = selected_row();
    g.filling = true;
    if (r != nullptr) {
        const Choice &c = choice_of(*r);
        SendMessageW(g.style, CB_SETCURSEL, (WPARAM)c.style, 0);
        for (int p = 0; p < kPictures; p++) {
            set_number(g.pic[p].bg[0], GetRValue(c.bg[p]));
            set_number(g.pic[p].bg[1], GetGValue(c.bg[p]));
            set_number(g.pic[p].bg[2], GetBValue(c.bg[p]));
            set_number(g.pic[p].w, c.w[p]);
            set_number(g.pic[p].h, c.h[p]);
            SendMessageW(g.pic[p].size, CB_SETCURSEL, (WPARAM)size_row(p, c.w[p], c.h[p]), 0);
            InvalidateRect(g.pic[p].swatch, nullptr, TRUE);
        }
    }
    fill_colors();
    fill_wheels();                          /* PC (2026-12-07) */
    /* PC (2026-12-09, ROADMAP 144): a place typed or dragged of another add-on dropped */
    if (g.logoPending.on && (r == nullptr || _wcsicmp(g.logoPending.addon.c_str(), r->name.c_str()) != 0))
        g.logoPending = Page::LogoPending();
    fill_logo();
    g.filling = false;
    load_logo(r);
    load_file();                            /* PC (2026-12-09): its dealer.png as it is */
    invalidate_preview(kDealer);            /* (the logo's place) */
    enable_controls();
    style_editor::refill(&host);            /* PC (2026-12-09, ROADMAP 145): the picture style window follows */
}

/* ---- the pictures ------------------------------------------------------------------------ */

void invalidate_preview(int p)
{
    RECT r = g.preview[p].rect;
    InflateRect(&r, 2, 2);
    InvalidateRect(g.wnd, &r, FALSE);
}

void preview_text(int p, const std::wstring &text)
{
    g.preview[p].bgra.clear();
    g.preview[p].w = g.preview[p].h = 0;
    g.preview[p].text = text;
    g.preview[p].serial = 0;
    invalidate_preview(p);
}

picture_maker::Request request_for(const Row &r)
{
    picture_maker::Request q;
    q.serial = ++g.serial;
    q.addon = r.name;
    q.addonOff = !r.on;
    q.stamp = g.stamp;
    q.car = r.car;
    return q;
}

/* A picture of the selected add-on, with its choices: slot >= 0 a preview
 * of the box's size, else the file's own. */
bool picture_request(int p, bool preview, picture_maker::Request *out)
{
    const Row *r = selected_row();
    if (r == nullptr || !r->drawable || !g.problem.empty())
        return false;
    const Choice &c = choice_of(*r);
    picture_maker::Request q = request_for(*r);
    q.kind = picture_maker::kPicture;
    q.style = p == kDealer ? c.style : picture_maker::kStyleMini;
    q.color1 = c.color[0];
    q.color2 = second_color(c);             /* PC (2026-12-08, ROADMAP 137) */
    /* PC (2026-12-09, ROADMAP 145): the picture style window's figures, on the
     * shape of the style they started from (their steering: the wheels); none
     * changed yet: that style as the window shows it */
    const int style = c.style == kCustomStyle ? c.customBase : c.style;
    if (p == kDealer && c.style == kCustomStyle && !c.views.empty()) {
        q.style = c.customBase;
        q.views = c.views;
    } else if (p == kDealer && style >= 0 && style < picture_maker::kDealerStyles) {
        q.style = style;
        q.wheels[0] = c.wheels[style][0];       /* PC (2026-12-07): the cars' front wheels (the mini: its own) */
        q.wheels[1] = c.wheels[style][1];
    }
    q.background = c.bg[p];
    if (preview) {
        q.slot = p;
        q.width = std::max<int>(picture_maker::kSideMin, g.preview[p].rect.right - g.preview[p].rect.left);
        q.height = std::max<int>(picture_maker::kSideMin, g.preview[p].rect.bottom - g.preview[p].rect.top);
        q.name = p == kDealer ? L"preview_dealer.png" : L"preview_mini.png";
    } else {
        q.slot = -1;
        q.width = c.w[p];
        q.height = c.h[p];
        q.name = p == kDealer ? L"make_dealer.png" : L"make_mini.png";
    }
    *out = q;
    return true;
}

/* The previews drawn again for what is chosen now (the colours known).  (PC
 * 2026-12-09, ROADMAP 145: the picture style window's too.) */
void want_previews()
{
    KillTimer(g.wnd, kTimerPreview);
    const Row *r = selected_row();
    style_editor::want_picture(&host);
    if (!g.shown || r == nullptr || g.colorsCar != r->car || g.colors.empty())
        return;
    for (int p = 0; p < kPictures; p++) {
        picture_maker::Request q;
        if (!picture_request(p, true, &q))
            continue;
        if (g.preview[p].bgra.empty())
            preview_text(p, tr(L"Drawing..."));
        g.preview[p].serial = q.serial;     /* (the picture shown stays until the new one is there) */
        picture_maker::ask(g.maker, q);
    }
}

void want_previews_soon()
{
    SetTimer(g.wnd, kTimerPreview, kPreviewDelayMs, nullptr);
}

/* The selection's pictures from the start: what cannot be drawn says why,
 * else its colours are asked of the game (which starts for it), then the
 * previews. */
/* Why no picture of the selection can be drawn ("": one can).  (PC
 * 2026-12-09, ROADMAP 146: want_selection's, the picture style window's too.) */
std::wstring why_not(const Row *r)
{
    std::wstring why;
    if (r == nullptr)
        why = g.rows.empty() ? std::wstring() : std::wstring(tr(L"Select an add-on car."));
    else if (!g.problem.empty())
        why = g.problem;
    else if (r->car.empty())
        why = tr(L"This add-on adds no car: there is nothing to draw.");
    else if (r->sameCar)        /* PC (2026-12-06, ROADMAP 122) */
        why = tr(L"The game leaves this add-on out: a folder before it adds the same car. A copied folder is a car "
                 L"of its own when its modscript writes the car's labels and model with {id}.");
    else if (!r->drawable)
        why = tr(L"The game leaves this add-on out (a model file is missing): there is nothing to draw.");
    if (r != nullptr && !why.empty() && g.problem.empty() && !r->note.empty())
        why += L"\n\n(" + r->note + L")";    /* (which: no modscript, no car's row, the model file that is missing) */
    return why;
}

void want_selection()
{
    KillTimer(g.wnd, kTimerPreview);
    const Row *r = selected_row();
    const std::wstring why = why_not(r);
    if (r == nullptr || !why.empty() || !r->drawable) {
        g.colorsSerial = 0;
        for (int p = 0; p < kPictures; p++)
            preview_text(p, p == kDealer ? why : std::wstring());
        style_editor::say(&host, why);      /* PC (2026-12-09, ROADMAP 145): the picture style window says it too */
        return;
    }
    if (!g.shown && !style_editor::is_open(&host))  /* (PC 2026-12-09, ROADMAP 145: or the picture style window open) */
        return;
    if (g.colorsCar == r->car && g.colorsStamp == g.stamp && !g.colors.empty()) {
        want_previews();
        return;
    }
    /* another car, or the engine changed under it: nothing of the last one stays */
    g.colors.clear();
    g.colorsCar.clear();
    fill_colors();
    enable_controls();
    for (int p = 0; p < kPictures; p++)
        preview_text(p, p == kDealer ? std::wstring(tr(L"Drawing...")) : std::wstring());
    picture_maker::Request q = request_for(*r);
    q.kind = picture_maker::kColors;
    g.colorsSerial = q.serial;
    picture_maker::ask(g.maker, q);
}

/* A preview's PNG into `v' (PC 2026-12-09, ROADMAP 145: the picture style
 * window's too); false: it could not be read (`v' as it was). */
bool read_preview(const std::wstring &file, Preview *out)
{
    std::string bytes;
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
    if (!read_bytes(file, &bytes) || !png_image::decode(bytes.data(), bytes.size(), &rgba, &w, &h))
        return false;
    Preview &v = *out;
    v.bgra.resize(rgba.size());
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        v.bgra[i] = rgba[i + 2];
        v.bgra[i + 1] = rgba[i + 1];
        v.bgra[i + 2] = rgba[i];
        v.bgra[i + 3] = 255;
    }
    v.w = w;
    v.h = h;
    v.text.clear();
    return true;
}

/* A preview's PNG into its box. */
void load_preview(int p, const std::wstring &file)
{
    if (!read_preview(file, &g.preview[p])) {
        preview_text(p, tr(L"The picture the game wrote could not be read."));
        return;
    }
    invalidate_preview(p);
}

/* PC (2026-12-09): the selected add-on's dealer.png as it is, read again
 * when it is another file (or changed); a line in its place without one. */
void load_file()
{
    const Row *r = selected_row();
    const std::wstring path = r != nullptr ? r->path + L"\\" + kFileNames[kDealer] : std::wstring();
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    const bool there = !path.empty() && GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) &&
                       !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    const ULONGLONG size = there ? ((ULONGLONG)a.nFileSizeHigh << 32) | a.nFileSizeLow : 0;
    if (path == g.filePath && size == g.fileSize && CompareFileTime(&a.ftLastWriteTime, &g.fileTime) == 0 &&
        (there || !g.file.text.empty() || r == nullptr))
        return;
    g.filePath = path;
    g.fileSize = size;
    g.fileTime = there ? a.ftLastWriteTime : FILETIME{};
    Preview &v = g.file;
    v.bgra.clear();
    v.w = v.h = 0;
    v.text.clear();
    if (r == nullptr) {
        /* (nothing selected: the box empty) */
    } else if (!there) {
        v.text = trf(L"%s has no dealer.png yet: Make dealer.png writes one (the Preview tab shows what it draws).",
                     r->name.c_str());
    } else {
        std::string bytes;
        std::vector<uint8_t> rgba;
        int w = 0, h = 0;
        if (!read_bytes(path, &bytes) || !png_image::decode(bytes.data(), bytes.size(), &rgba, &w, &h) || w <= 0 ||
            h <= 0) {
            v.text = tr(L"Its dealer.png could not be read as a PNG picture.");
        } else {
            v.bgra.resize(rgba.size());
            for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
                v.bgra[i] = rgba[i + 2];
                v.bgra[i + 1] = rgba[i + 1];
                v.bgra[i + 2] = rgba[i];
                v.bgra[i + 3] = 255;
            }
            v.w = w;
            v.h = h;
        }
    }
    if (g.dealerView == kViewFile)
        invalidate_preview(kDealer);
}

/* PC (2026-12-09): the dealer picture's view shown (its tab selected too). */
void set_view(int view)
{
    if (g.dealerTabs == nullptr)
        return;
    if (TabCtrl_GetCurSel(g.dealerTabs) != view)
        TabCtrl_SetCurSel(g.dealerTabs, view);
    if (view == g.dealerView)
        return;
    g.dealerView = view;
    if (view == kViewFile)
        load_file();
    invalidate_preview(kDealer);
}

void refresh_keep_status();

/* Make dealer.png / Make mini.png.  (PC 2026-12-09, ROADMAP 145: `owner' the
 * window the question goes over - the picture style window's button.) */
void make_picture(int p, HWND owner = nullptr)
{
    const Row *r = selected_row();
    if (r == nullptr || g.making[p].serial != 0)
        return;
    Choice &c = choice_of(*r);
    if (c.w[p] < picture_maker::kSideMin || c.h[p] < picture_maker::kSideMin || c.w[p] > picture_maker::kSideMax ||
        c.h[p] > picture_maker::kSideMax) {
        set_status(trf(L"A picture's width and height are %d to %d pixels.", picture_maker::kSideMin,
                       picture_maker::kSideMax));
        return;
    }
    picture_maker::Request q;
    if (!picture_request(p, false, &q))
        return;
    /* (the row's own copies: the question below gives the window back its
     * activation, which reads the rows again - `r' is gone then) */
    const std::wstring name = r->name, target = r->path + L"\\" + kFileNames[p];
    if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) {
        const SIZE has = png_size(target);
        const std::wstring ask = has.cx > 0 ? trf(L"%s has a %s already (%d x %d).\n\nReplace it?", name.c_str(),
                                                  kFileNames[p], (int)has.cx, (int)has.cy)
                                            : trf(L"%s has a %s already.\n\nReplace it?", name.c_str(), kFileNames[p]);
        if (MessageBoxW(owner != nullptr ? owner : GetAncestor(g.wnd, GA_ROOT), ask.c_str(), tr(L"Tools"),
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
        /* the same add-on is still the one selected, and nothing is being made of it meanwhile */
        r = selected_row();
        if (r == nullptr || _wcsicmp(r->name.c_str(), name.c_str()) != 0 || g.making[p].serial != 0)
            return;
    }
    g.making[p].serial = q.serial;
    g.making[p].addon = name;
    g.making[p].target = target;
    set_status(trf(L"Drawing %s (%d x %d)...", kFileNames[p], q.width, q.height));
    enable_controls();
    picture_maker::ask(g.maker, q);
}

/* A made picture into its add-on's folder. */
void made(int p, const picture_maker::Answer &a)
{
    const Making m = g.making[p];
    g.making[p] = Making();
    if (!a.ok) {
        set_status(a.why);
    } else if (!MoveFileExW(a.file.c_str(), m.target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
        const DWORD e = GetLastError();
        DeleteFileW(a.file.c_str());
        set_status(trf(L"%s could not be written: %s.", m.target.c_str(), util::system_error_text(e).c_str()));
    } else {
        refresh_keep_status();              /* (the row's pictures; the sum is the same: nothing the game reads) */
        set_status(trf(L"%s written: %s, %d x %d.", m.addon.c_str(), kFileNames[p], a.width, a.height));
        if (p == kDealer)
            set_view(kViewFile);            /* PC (2026-12-09): the file written, as it is */
    }
    enable_controls();
    style_editor::refill(&host);            /* PC (2026-12-09, ROADMAP 145): its Make button on again */
}

void on_answer(picture_maker::Answer *a)
{
    /* PC (2026-12-09, ROADMAP 145 / 146): the picture style window's (a style's figures, its picture) */
    if (style_editor::answer(&host, *a)) {
        delete a;
        return;
    }
    if (a->kind == picture_maker::kColors) {
        if (a->serial == g.colorsSerial) {
            g.colorsSerial = 0;
            const Row *r = selected_row();
            if (!a->ok || r == nullptr) {
                if (!a->why.empty()) {
                    preview_text(kDealer, a->why);
                    style_editor::say(&host, a->why);   /* PC (2026-12-09, ROADMAP 145) */
                }
            } else {
                g.colors = a->colors;
                g.colorsCar = r->car;
                g.colorsStamp = g.stamp;
                g.filling = true;
                fill_colors();
                g.filling = false;
                enable_controls();
                want_previews();
                style_editor::refill(&host);    /* PC (2026-12-09, ROADMAP 145): its colours, its picture */
            }
        }
    } else if (a->slot >= 0 && a->slot < kPictures) {
        if (a->serial == g.preview[a->slot].serial) {
            g.preview[a->slot].serial = 0;
            if (a->ok)
                load_preview(a->slot, a->file);
            else if (!a->why.empty())
                preview_text(a->slot, a->why);
        }
    } else {
        for (int p = 0; p < kPictures; p++)
            if (g.making[p].serial != 0 && g.making[p].serial == a->serial)
                made(p, *a);
    }
    delete a;
}

/* ---- the list ---------------------------------------------------------------------------- */

void columns();

void fill(const std::wstring &keep)
{
    g.filling = true;
    SendMessageW(g.list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g.list);
    int sel = -1;
    for (size_t i = 0; i < g.rows.size(); i++) {
        const Row &r = g.rows[i];
        LVITEMW it = {};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.pszText = const_cast<wchar_t *>(r.name.c_str());
        ListView_InsertItem(g.list, &it);
        ListView_SetCheckState(g.list, (int)i, r.on);
        const std::wstring cols[] = {util::widen(r.car), size_text(r.size[kMini]), size_text(r.size[kDealer]), r.note};
        for (int c = 0; c < 4; c++)
            ListView_SetItemText(g.list, (int)i, c + 1, const_cast<wchar_t *>(cols[c].c_str()));
        if (_wcsicmp(r.name.c_str(), keep.c_str()) == 0)
            sel = (int)i;
    }
    /* (nothing selected before: the first one there is something to draw of, else the first) */
    for (size_t i = 0; sel < 0 && i < g.rows.size(); i++)
        if (g.rows[i].drawable)
            sel = (int)i;
    if (sel < 0 && !g.rows.empty())
        sel = 0;
    if (sel >= 0) {
        ListView_SetItemState(g.list, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(g.list, sel, FALSE);
    }
    SendMessageW(g.list, WM_SETREDRAW, TRUE, 0);
    columns();                              /* (the Note column's width: by whether a row has one) */
    InvalidateRect(g.list, nullptr, TRUE);
    g.filling = false;
}

/* Ticked or not: the switch written (the row's state put back when the
 * folder's name cannot be a key of the ini). */
void switched(int i, bool on)
{
    Row &r = g.rows[(size_t)i];
    if (on == r.on)
        return;
    if (!ini_can_keep(r.name)) {
        g.filling = true;
        ListView_SetCheckState(g.list, i, r.on);
        g.filling = false;
        set_status(tr(L"Its name has characters gt3pc_engine.ini cannot keep: rename the folder to switch it."));
        return;
    }
    WritePrivateProfileStringW(car_addon_files::kIniSection, r.name.c_str(), on ? L"on" : L"off", g.ini.c_str());
    const std::wstring name = r.name;
    refresh_keep_status();                  /* (the ini changed: what the game reads is another sum) */
    set_status((on ? trf(L"%s switched on: the game adds its car at its next start.", name.c_str())
                   : trf(L"%s switched off: the game leaves its car out at its next start.", name.c_str())) +
               L" " + summary());
}

void open_folder()
{
    const Row *r = selected_row();
    std::wstring dir;
    if (r != nullptr) {
        dir = r->path;
    } else {
        /* (PC 2026-12-09: where [Addons] Folder says) */
        dir = addon_folders::base(g.ini) + car_addon_files::kFolder;
        util::make_folders(dir);
    }
    ShellExecuteW(GetAncestor(g.wnd, GA_ROOT), L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

/* ---- the controls' changes ------------------------------------------------------------- */

/* A background's three numbers or its dialog: the choice, the swatch, the
 * preview. */
void background_changed(int p, bool fromDialog)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    Choice &c = choice_of(*r);
    if (!fromDialog) {
        int v[3];
        for (int i = 0; i < 3; i++)
            v[i] = std::min(255, std::max(0, edit_number(g.pic[p].bg[i])));
        c.bg[p] = RGB(v[0], v[1], v[2]);
    } else {
        g.filling = true;
        set_number(g.pic[p].bg[0], GetRValue(c.bg[p]));
        set_number(g.pic[p].bg[1], GetGValue(c.bg[p]));
        set_number(g.pic[p].bg[2], GetBValue(c.bg[p]));
        g.filling = false;
    }
    InvalidateRect(g.pic[p].swatch, nullptr, TRUE);
    if (p == kDealer)
        style_editor::refill(&host);        /* PC (2026-12-09, ROADMAP 145): the window's numbers and swatch */
    want_previews_soon();
}

void choose_background(int p)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    Choice &c = choice_of(*r);
    CHOOSECOLORW cc = {};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = GetAncestor(g.wnd, GA_ROOT);
    cc.rgbResult = c.bg[p];
    cc.lpCustColors = g.custom;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&cc))
        return;
    c.bg[p] = cc.rgbResult;
    background_changed(p, true);
}

/* The size combo, or a number typed. */
void size_changed(int p, bool fromCombo)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    Choice &c = choice_of(*r);
    g.filling = true;
    if (fromCombo) {
        const int row = (int)SendMessageW(g.pic[p].size, CB_GETCURSEL, 0, 0);
        if (row >= 0 && row < 4) {
            c.w[p] = kBaseW[p] * kTimes[p][row];
            c.h[p] = kBaseH[p] * kTimes[p][row];
            set_number(g.pic[p].w, c.w[p]);
            set_number(g.pic[p].h, c.h[p]);
        }
    } else {
        c.w[p] = edit_number(g.pic[p].w);
        c.h[p] = edit_number(g.pic[p].h);
        SendMessageW(g.pic[p].size, CB_SETCURSEL, (WPARAM)size_row(p, c.w[p], c.h[p]), 0);
    }
    g.filling = false;
    if (p == kDealer)
        style_editor::refill(&host);        /* PC (2026-12-09, ROADMAP 145): the window's Make button says the size */
}

void refresh_rows(bool status);

void command(int id, int code)
{
    if (id == IDC_FOLDER) {
        open_folder();
        return;
    }
    {
        /* PC (2026-12-09): the add-ons folder chosen - its add-ons read */
        std::wstring said;
        if (addon_folder_row::command(g.folderRow, id, code, &said)) {
            refresh_rows(true);
            if (!said.empty())
                set_status(said + L" " + summary());
            return;
        }
        if (id == IDC_ADDONS_MODE || id == IDC_ADDONS_BROWSE)
            return;
    }
    const Row *r = selected_row();
    if (r == nullptr || g.filling)
        return;
    Choice &c = choice_of(*r);
    /* PC (2026-12-09, ROADMAP 144): the logo's place typed - shown, written
     * after a pause or as the box is left */
    if (id == IDC_LOGO_X || id == IDC_LOGO_Y) {
        if (code == EN_CHANGE && GetFocus() == GetDlgItem(g.wnd, id))
            logo_typed(g.logoX, g.logoY);
        else if (code == EN_KILLFOCUS)
            commit_logo();
        return;
    }
    /* PC (2026-12-09, ROADMAP 145): the picture style window */
    if (id == IDC_STYLE_WINDOW && code == BN_CLICKED) {
        style_editor::open(&host);
        return;
    }
    /* PC (2026-12-09): a choice the dealer picture is drawn with changed - its
     * preview shown (the file is as it was until Make dealer.png) */
    if ((((id == IDC_STYLE || id == IDC_COLOR1 || id == IDC_COLOR2 || id == IDC_WHEELS1 || id == IDC_WHEELS2) &&
          code == CBN_SELCHANGE) ||
         (id >= IDC_BG_R && id <= IDC_BG_B && code == EN_CHANGE && GetFocus() == GetDlgItem(g.wnd, id)) ||
         (id == IDC_BG_CHOOSE && code == BN_CLICKED)) &&
        g.dealerView != kViewPreview)
        set_view(kViewPreview);
    if (id == IDC_STYLE && code == CBN_SELCHANGE) {
        const int was = c.style;
        c.style = std::max(0, (int)SendMessageW(g.style, CB_GETCURSEL, 0, 0));
        /* PC (2026-12-09, ROADMAP 145): Custom - the picture style window's
         * figures (kept while another style is chosen); none yet: the window
         * opens on the style chosen before */
        const bool open = c.style == kCustomStyle && c.views.empty();
        if (open)
            c.customBase = was >= 0 && was < picture_maker::kDealerStyles ? was : 0;
        g.filling = true;
        fill_wheels();                      /* PC (2026-12-07): its cars' rows */
        g.filling = false;
        show_second_color();                /* PC (2026-12-08, ROADMAP 137) */
        enable_controls();
        want_previews();
        if (open)
            style_editor::open(&host);
        else
            style_editor::refill(&host);
        return;
    }
    if ((id == IDC_WHEELS1 || id == IDC_WHEELS2) && code == CBN_SELCHANGE) {
        /* PC (2026-12-07): a car's front wheels */
        const int k = id - IDC_WHEELS1, row = (int)SendMessageW(g.wheel[k], CB_GETCURSEL, 0, 0);
        if (c.style >= 0 && c.style < picture_maker::kDealerStyles && k < kStyles[c.style].cars && row >= 0 &&
            row < kWheelRowCount) {
            c.wheels[c.style][kStyles[c.style].wheels[k].view] = kWheelRows[row].wheels;
            style_editor::refill(&host);    /* PC (2026-12-09, ROADMAP 145): the window's figures' steering */
            want_previews();
        }
        return;
    }
    if (id == IDC_LOGO && code == CBN_SELCHANGE) {
        logo_chosen();
        return;
    }
    if ((id == IDC_COLOR1 || id == IDC_COLOR2) && code == CBN_SELCHANGE) {
        const int k = id - IDC_COLOR1;
        c.color[k] = std::max(0, (int)SendMessageW(g.color[k], CB_GETCURSEL, 0, 0));
        if (k == 1)
            c.color2Picked = true;          /* PC (2026-12-08, ROADMAP 137): its own from now on */
        else
            show_second_color();            /* (following it: second_color) */
        style_editor::refill(&host);        /* PC (2026-12-09, ROADMAP 145) */
        want_previews();
        return;
    }
    for (int p = 0; p < kPictures; p++) {
        const int base = id - p * kPerPicture;
        if (base >= IDC_BG_R && base <= IDC_BG_B && code == EN_CHANGE)
            background_changed(p, false);
        else if (base == IDC_BG_CHOOSE && code == BN_CLICKED)
            choose_background(p);
        else if (base == IDC_PICSIZE && code == CBN_SELCHANGE)
            size_changed(p, true);
        else if ((base == IDC_W || base == IDC_H) && code == EN_CHANGE)
            size_changed(p, false);
        else if (base == IDC_MAKE && code == BN_CLICKED)
            make_picture(p);
        else
            continue;
        return;
    }
}

/* ---- the window ---------------------------------------------------------------------- */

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

/* The list's columns: the add-on, its car, its two pictures' sizes (their
 * file names the heads: no words of a language), what is missing - wide when
 * a row has something there. */
void columns()
{
    RECT rc;
    GetClientRect(g.list, &rc);
    const int car = px(112), mini = px(64), dealer = px(76), rest = (int)rc.right - car - mini - dealer;
    const bool notes = std::any_of(g.rows.begin(), g.rows.end(), [](const Row &r) { return !r.note.empty(); });
    const int note = notes ? std::max(px(70), rest * 2 / 5) : px(48);
    const int name = std::max(px(90), rest - note);
    const struct {
        const wchar_t *text;
        int width;
    } cols[] = {{N_(L"Add-on"), name}, {N_(L"Car"), car}, {kFileNames[kMini], mini}, {kFileNames[kDealer], dealer},
                {N_(L"Note"), note}};
    for (int i = 0; i < 5; i++) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        col.fmt = LVCFMT_LEFT;
        col.pszText = const_cast<wchar_t *>(tr(cols[i].text));
        col.cx = cols[i].width;
        if (SendMessageW(g.list, LVM_SETCOLUMNWIDTH, (WPARAM)i, (LPARAM)col.cx) == FALSE)
            SendMessageW(g.list, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&col);
    }
}

/* The left column's controls under the list: the colours, the style, the
 * wheels (PC 2026-12-07, ROADMAP 130: two rows), the logo, the two pictures'
 * (a head, two rows, the button each). */
int controls_height()
{
    const int gap = px(kGap), step = px(kRowH + kRowGap);
    const int pictureH = px(22) + 2 * step + px(kBtnH);
    return 6 * step + 2 * (pictureH + gap) - gap;
}

void layout()
{
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int W = rc.right, H = rc.bottom, m = px(kM), gap = px(kGap), rowH = px(kRowH), step = px(kRowH + kRowGap);
    auto put = [](HWND c, int x, int y, int w, int h) { SetWindowPos(c, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE); };
    put(g.hint, m, m, W - 2 * m, px(kHintH));
    /* PC (2026-12-09): the add-ons folder's row under the hint */
    const int folderY = m + px(kHintH) + gap;
    addon_folder_row::place(g.folderRow, m, folderY, W - 2 * m, 0, g.dpi);
    const int top = folderY + addon_folder_row::height(g.dpi) + gap, bottom = H - m - px(kBtnH);
    put(g.status, m, bottom + px(6), W - 3 * m - px(kBtnW), px(20));
    put(g.folder, W - m - px(kBtnW), bottom, px(kBtnW), px(kBtnH));

    /* the left column, from the bottom up: the two pictures' controls, the
     * colours, the list with what is left */
    /* (the labels' column as wide as its widest text - a translation's is
     * longer than the English - and the left column wider by as much) */
    auto string_w = [](HWND c, const wchar_t *t) {
        SIZE s = {};
        HDC dc = GetDC(c);
        HGDIOBJ old = SelectObject(dc, g.font != nullptr ? g.font : GetStockObject(DEFAULT_GUI_FONT));
        GetTextExtentPoint32W(dc, t, (int)wcslen(t), &s);
        SelectObject(dc, old);
        ReleaseDC(c, dc);
        return (int)s.cx;
    };
    auto text_w = [&](HWND c) {
        wchar_t t[200];
        GetWindowTextW(c, t, 200);
        return string_w(c, t);
    };
    int label = px(kLabelW);
    for (HWND c : {g.colorLabel[0], g.colorLabel[1], g.styleLabel, g.logoLabel, g.pic[kDealer].bgLabel,
                   g.pic[kDealer].sizeLabel})
        label = std::max(label, text_w(c) + px(8));
    /* PC (2026-12-07): every style's wheel rows' names (the column does not
     * move as the style changes) */
    for (const auto &s : kStyles)
        for (int k = 0; k < s.cars; k++)
            label = std::max(label, string_w(g.wheelLabel[k], tr(s.wheels[k].label)) + px(8));
    label = std::max(label, string_w(g.wheelLabel[1], tr(L"Second car's wheels:")) + px(8));
    const int leftW = std::min(px(kLeftW) + label - px(kLabelW), W - 2 * m), fieldX = m + label, fieldW = leftW - label;
    const int controlsH = controls_height();
    const int listH = std::max(px(kListMinH), bottom - gap - controlsH - gap - top);
    put(g.list, m, top, leftW, listH);
    int y = top + listH + gap;
    for (int k = 0; k < 2; k++) {
        put(g.colorLabel[k], m, y + px(4), label, rowH);
        put(g.color[k], fieldX, y, fieldW, px(300));
        y += step;
    }
    put(g.styleLabel, m, y + px(4), label, rowH);
    /* PC (2026-12-09, ROADMAP 145): the picture style window's button beside
     * the style (as wide as its text) */
    const int styleBtnW = std::min(fieldW / 2, text_w(g.styleWindow) + px(24));
    put(g.style, fieldX, y, fieldW - styleBtnW - px(6), px(300));
    put(g.styleWindow, fieldX + fieldW - styleBtnW, y - px(1), styleBtnW, rowH + px(2));
    y += step;
    for (int k = 0; k < 2; k++) {           /* PC (2026-12-07) */
        put(g.wheelLabel[k], m, y + px(4), label, rowH);
        put(g.wheel[k], fieldX, y, fieldW, px(300));
        y += step;
    }
    put(g.logoLabel, m, y + px(4), label, rowH);
    /* PC (2026-12-09, ROADMAP 144): the place's numbers beside the list */
    const int logoNums = 2 * px(kNumW) + px(4);
    put(g.logo, fieldX, y, fieldW - logoNums - px(6), px(300));
    put(g.logoX, fieldX + fieldW - logoNums, y, px(kNumW), rowH);
    put(g.logoY, fieldX + fieldW - px(kNumW), y, px(kNumW), rowH);
    SendMessageW(g.logo, CB_SETDROPPEDWIDTH, (WPARAM)std::max(fieldW - logoNums - px(6), px(240)), 0);
    y += step;
    for (int p = 0; p < kPictures; p++) {
        const Page::Picture &c = g.pic[p];
        const int head = text_w(c.head);
        put(c.head, m, y + px(2), std::min(head + px(4), leftW), px(18));
        put(c.line, m + head + px(8), y + px(10), std::max(0, leftW - head - px(8)), px(2));
        y += px(22);
        put(c.bgLabel, m, y + px(4), label, rowH);
        int x = fieldX;
        for (int i = 0; i < 3; i++) {
            put(c.bg[i], x, y, px(kNumW), rowH);
            x += px(kNumW + 4);
        }
        put(c.swatch, x + px(2), y, rowH, rowH);
        x += px(2) + rowH + px(6);
        put(c.choose, x, y - px(1), std::max(px(60), m + leftW - x), rowH + px(2));
        y += step;
        put(c.sizeLabel, m, y + px(4), label, rowH);
        const int numbers = 2 * px(kSizeW) + px(18);
        const int comboW = std::max(px(90), std::min(px(kComboSizeW), fieldW - numbers - px(6)));
        put(c.size, fieldX, y, comboW, px(300));
        x = fieldX + comboW + px(6);
        put(c.w, x, y, px(kSizeW), rowH);
        put(c.by, x + px(kSizeW), y + px(4), px(18), rowH);
        put(c.h, x + px(kSizeW + 18), y, px(kSizeW), rowH);
        y += step;
        put(c.make, fieldX, y, std::min(px(190), fieldW), px(kBtnH));
        y += px(kBtnH) + gap;
    }

    /* the right column: the dealer picture as large as it fits, shown as the
     * game shows it (4:3: its 640 x 448 are not square pixels), the small
     * one under it (51 x 27 of the same pixels) */
    const int rx = m + leftW + px(12), rw = W - m - rx, cap = px(18);
    const int miniH = px(kMiniBoxH), miniW = miniH * 51 * 448 * 4 / (27 * 640 * 3);
    /* PC (2026-12-09): the dealer picture's two views' tabs over its box */
    const int tabsH = px(24);
    int boxW = std::max(0, rw), boxH = boxW * 3 / 4;
    const int room = bottom - gap - top - cap - tabsH - gap - cap - miniH;
    if (boxH > room) {
        boxH = std::max(0, room);
        boxW = boxH * 4 / 3;
    }
    const bool fits = rw >= px(120) && boxH >= px(90);
    for (int p = 0; p < kPictures; p++)
        ShowWindow(g.pic[p].caption, fits ? SW_SHOW : SW_HIDE);
    ShowWindow(g.dealerTabs, fits ? SW_SHOW : SW_HIDE);
    y = top;
    put(g.pic[kDealer].caption, rx, y, rw, cap);
    y += cap;
    put(g.dealerTabs, rx, y, std::max(0, boxW), tabsH);
    y += tabsH;
    g.preview[kDealer].rect = fits ? RECT{rx, y, rx + boxW, y + boxH} : RECT{};
    g.file.rect = g.preview[kDealer].rect;
    y += boxH + gap;
    put(g.pic[kMini].caption, rx, y, rw, cap);
    y += cap;
    g.preview[kMini].rect = fits ? RECT{rx, y, rx + std::min(miniW, rw), y + miniH} : RECT{};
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
    g.hint = make(WC_STATICW,
                  tr(L"This engine's add-on cars (its car_addons folder). The game appends cars to the game externally and can be enabled or disabled freely. "
                     L"Here you can generate art assets for them. This tool renders the cars with the same camera angles as the original game to provide an official appearance."),
                  SS_LEFT | SS_NOPREFIX, IDC_HINT);
    g.list = make(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                  IDC_LIST, WS_EX_CLIENTEDGE);
    SendMessageW(g.list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                 LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES | LVS_EX_LABELTIP);
    const wchar_t *colorLabels[2] = {tr(L"Car 1 color:"), tr(L"Car 2 color:")};
    for (int k = 0; k < 2; k++) {
        g.colorLabel[k] = make(WC_STATICW, colorLabels[k], SS_LEFT | SS_NOPREFIX, -1);
        g.color[k] = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_COLOR1 + k);
    }
    g.styleLabel = make(WC_STATICW, tr(L"Dealer picture style:"), SS_LEFT | SS_NOPREFIX, -1);
    g.style = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_STYLE);
    for (const auto &s : kStyles)
        SendMessageW(g.style, CB_ADDSTRING, 0, (LPARAM)tr(s.name));
    /* PC (2026-12-09, ROADMAP 145): the picture style window's figures (kCustomStyle), its button */
    SendMessageW(g.style, CB_ADDSTRING, 0, (LPARAM)tr(L"Custom (picture style window)"));
    g.styleWindow = make(WC_BUTTONW, tr(L"Customize..."), WS_TABSTOP | BS_PUSHBUTTON, IDC_STYLE_WINDOW);
    /* PC (2026-12-07): the cars' front wheels (fill_wheels names the rows) */
    for (int k = 0; k < 2; k++) {
        g.wheelLabel[k] = make(WC_STATICW, k == 0 ? tr(L"Wheels:") : tr(L"Second car's wheels:"), SS_LEFT | SS_NOPREFIX, -1);
        g.wheel[k] = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_WHEELS1 + k);
        for (const auto &w : kWheelRows)
            SendMessageW(g.wheel[k], CB_ADDSTRING, 0, (LPARAM)tr(w.name));
    }
    /* PC (2026-12-06): the logo's place on the dealer's list (addon.txt's LogoPlace; fill_logo) */
    g.logoLabel = make(WC_STATICW, tr(L"Logo position:"), SS_LEFT | SS_NOPREFIX, -1);
    g.logo = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_LOGO);
    /* PC (2026-12-09, ROADMAP 144): its left and top, typed */
    g.logoX = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_LOGO_X, WS_EX_CLIENTEDGE);
    g.logoY = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_LOGO_Y, WS_EX_CLIENTEDGE);
    SendMessageW(g.logoX, EM_SETLIMITTEXT, 3, 0);
    SendMessageW(g.logoY, EM_SETLIMITTEXT, 3, 0);
    const wchar_t *heads[kPictures] = {tr(L"Dealer picture (dealer.png)"), tr(L"Small picture (mini.png)")};
    const wchar_t *makes[kPictures] = {tr(L"Make &dealer.png"), tr(L"Make &mini.png")};
    const wchar_t *captions[kPictures] = {tr(L"Dealer picture"),
                                         tr(L"Selection thumbnail (car_mini)")};
    for (int p = 0; p < kPictures; p++) {
        Page::Picture &c = g.pic[p];
        const int id = p * kPerPicture;
        c.head = make(WC_STATICW, heads[p], SS_LEFT | SS_NOPREFIX, -1);
        c.line = make(WC_STATICW, L"", SS_ETCHEDHORZ, -1);
        c.bgLabel = make(WC_STATICW, tr(L"Background (R, G, B):"), SS_LEFT | SS_NOPREFIX, -1);
        for (int i = 0; i < 3; i++) {
            c.bg[i] = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_BG_R + i + id, WS_EX_CLIENTEDGE);
            SendMessageW(c.bg[i], EM_SETLIMITTEXT, 3, 0);
        }
        c.swatch = make(WC_STATICW, L"", SS_OWNERDRAW, IDC_BG_SWATCH + id);
        c.choose = make(WC_BUTTONW, tr(L"Choose..."), WS_TABSTOP | BS_PUSHBUTTON, IDC_BG_CHOOSE + id);
        c.sizeLabel = make(WC_STATICW, tr(L"Size (width x height):"), SS_LEFT | SS_NOPREFIX, -1);
        c.size = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_PICSIZE + id);
        for (int i = 0; i < 4; i++) {
            const int w = kBaseW[p] * kTimes[p][i], h = kBaseH[p] * kTimes[p][i];
            const std::wstring t = i == 0 ? trf(L"%d x %d (default)", w, h) : trf(L"%d x %d (%dx)", w, h, kTimes[p][i]);
            SendMessageW(c.size, CB_ADDSTRING, 0, (LPARAM)t.c_str());
        }
        SendMessageW(c.size, CB_ADDSTRING, 0, (LPARAM)tr(L"Custom"));
        c.w = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_W + id, WS_EX_CLIENTEDGE);
        c.by = make(WC_STATICW, L"x", SS_CENTER | SS_NOPREFIX, -1);
        c.h = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_H + id, WS_EX_CLIENTEDGE);
        SendMessageW(c.w, EM_SETLIMITTEXT, 4, 0);
        SendMessageW(c.h, EM_SETLIMITTEXT, 4, 0);
        c.make = make(WC_BUTTONW, makes[p], WS_TABSTOP | BS_PUSHBUTTON, IDC_MAKE + id);
        c.caption = make(WC_STATICW, captions[p], SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, -1);
    }
    g.status = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_STATUS);
    g.folder = make(WC_BUTTONW, tr(L"&Open folder"), WS_TABSTOP | BS_PUSHBUTTON, IDC_FOLDER);
    /* PC (2026-12-09): the dealer picture's views - the add-on's dealer.png as
     * it is, the picture its choices draw */
    g.dealerTabs = make(WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS, IDC_DEALER_VIEW);
    const wchar_t *views[2] = {tr(L"Current dealer.png"), tr(L"Preview")};
    for (int i = 0; i < 2; i++) {
        TCITEMW it = {};
        it.mask = TCIF_TEXT;
        it.pszText = const_cast<wchar_t *>(views[i]);
        TabCtrl_InsertItem(g.dealerTabs, i, &it);
    }
    TabCtrl_SetCurSel(g.dealerTabs, g.dealerView);
    /* PC (2026-12-09): where the add-ons are */
    addon_folder_row::create(g.folderRow, g.wnd, g.ini, IDC_ADDONS_MODE, IDC_ADDONS_BROWSE);
}

/* The selected add-on's logo over a dealer picture of w x h pixels (BGRA),
 * where the game draws it: 256 x 80 of the 640 x 448 screen at `at', its
 * logo.png scaled to that, its alpha over the picture.  (PC 2026-12-08,
 * ROADMAP 131: the drawing dealer_presets::blend_logo's, the Picture packs
 * tab's too.) */
void blend_logo(std::vector<uint8_t> *bgra, int w, int h, POINT at)
{
    const Logo &l = g.logoImage;
    dealer_presets::Place place;
    place.x = at.x;
    place.y = at.y;
    place.w = kLogoW;
    place.h = kLogoH;
    dealer_presets::blend_logo(bgra, w, h, l.rgba, l.w, l.h, place);
}

/* A preview's box: its picture stretched over it, else its text.  PC
 * (2026-12-06): the dealer picture with the add-on's logo at its place (no
 * logo.png: a dotted frame where it goes). */
void paint_preview(HDC dc, const Preview &v)
{
    if (v.rect.right <= v.rect.left)
        return;
    RECT frame = v.rect;
    InflateRect(&frame, 1, 1);
    FrameRect(dc, &frame, GetSysColorBrush(COLOR_3DSHADOW));
    if (!v.bgra.empty()) {
        /* (PC 2026-12-09: the add-on's dealer.png as it is too - the logo the game draws over it) */
        const Row *r = &v == &g.preview[kDealer] || &v == &g.file ? selected_row() : nullptr;
        const std::vector<uint8_t> *pixels = &v.bgra;
        std::vector<uint8_t> withLogo;
        if (r != nullptr && !g.logoImage.rgba.empty()) {
            withLogo = v.bgra;
            blend_logo(&withLogo, v.w, v.h, logo_point(*r));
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
        if (r != nullptr && g.logoImage.rgba.empty()) {
            const POINT at = logo_point(*r);
            const int bw = v.rect.right - v.rect.left, bh = v.rect.bottom - v.rect.top;
            HPEN pen = CreatePen(PS_DOT, 1, RGB(255, 255, 255));
            HGDIOBJ oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            const int oldMode = SetBkMode(dc, OPAQUE);
            const COLORREF oldBk = SetBkColor(dc, RGB(0, 0, 0));
            Rectangle(dc, v.rect.left + MulDiv(at.x, bw, kScreenW), v.rect.top + MulDiv(at.y, bh, kScreenH),
                      v.rect.left + MulDiv(at.x + kLogoW, bw, kScreenW), v.rect.top + MulDiv(at.y + kLogoH, bh, kScreenH));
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
    HGDIOBJ old = SelectObject(dc, g.font != nullptr ? g.font : GetStockObject(DEFAULT_GUI_FONT));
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

/* ---- the logo dragged (PC 2026-12-09, ROADMAP 144; ROADMAP 146: the picture style window drags its own) ---- */

/* The logo's rectangle in a dealer picture's box (the window's pixels). */
RECT logo_box(const RECT &box, POINT at)
{
    const int bw = box.right - box.left, bh = box.bottom - box.top;
    return RECT{box.left + MulDiv(at.x, bw, kScreenW), box.top + MulDiv(at.y, bh, kScreenH),
                box.left + MulDiv(at.x + kLogoW, bw, kScreenW), box.top + MulDiv(at.y + kLogoH, bh, kScreenH)};
}

/* The dealer picture the tab shows with the logo over it (the view shown);
 * nullptr: none (a text in its place, or `w' not the tab). */
const Preview *logo_view(HWND w)
{
    const Preview *v = w != nullptr && w == g.wnd ? (g.dealerView == kViewFile ? &g.file : &g.preview[kDealer]) : nullptr;
    return v != nullptr && !v->bgra.empty() && v->rect.right > v->rect.left ? v : nullptr;
}

bool over_logo(HWND w, POINT pt)
{
    const Row *r = selected_row();
    const Preview *v = logo_view(w);
    if (r == nullptr || v == nullptr)
        return false;
    const RECT lr = logo_box(v->rect, logo_point(*r));
    return PtInRect(&lr, pt) != FALSE;
}

/* The button pressed at `pt' of the tab: the logo dragged from there.
 * false: not taken. */
bool drag_start(HWND w, POINT pt)
{
    const Row *r = selected_row();
    const Preview *v = logo_view(w);
    if (r == nullptr || v == nullptr || !over_logo(w, pt))
        return false;
    g.dragBox = v->rect;
    g.dragFrom = pt;
    g.drag = Page::kDragLogo;
    g.dragStart = logo_point(*r);
    SetCapture(w);
    return true;
}

void drag_move(POINT pt)
{
    const Row *r = selected_row();
    if (g.drag == Page::kDragNone || r == nullptr)
        return;
    const int bw = std::max<int>(1, g.dragBox.right - g.dragBox.left), bh = std::max<int>(1, g.dragBox.bottom - g.dragBox.top);
    g.logoPending.on = true;
    g.logoPending.addon = r->name;
    g.logoPending.x = std::min(kScreenW - 1, std::max(0, (int)g.dragStart.x + MulDiv(pt.x - g.dragFrom.x, kScreenW, bw)));
    g.logoPending.y = std::min(kScreenH - 1, std::max(0, (int)g.dragStart.y + MulDiv(pt.y - g.dragFrom.y, kScreenH, bh)));
    logo_moved();
}

/* The button let go (or the capture lost): a logo dragged is written. */
void drag_end()
{
    const int was = g.drag;
    g.drag = Page::kDragNone;
    if (GetCapture() == g.wnd)
        ReleaseCapture();
    if (was == Page::kDragLogo)
        commit_logo();
}

/* The cursor over the tab's logo: it can be moved.  false: not over it. */
bool drag_cursor(HWND w)
{
    POINT pt;
    GetCursorPos(&pt);
    ScreenToClient(w, &pt);
    if (g.drag == Page::kDragNone && !over_logo(w, pt))
        return false;
    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
    return true;
}

/* PC (2026-12-09, ROADMAP 144; the user: the preview "needs to fetch [the
 * logo's place] from the addon.txt"): the selected add-on's files looked at
 * while the page or the picture style window is shown - addon.txt or its
 * modscript changed elsewhere (an editor's save): read again, its logo's
 * place shown; its logo.png, its dealer.png read again when they changed. */
void watch()
{
    if ((!g.shown && !style_editor::is_open(&host)) || g.drag != Page::kDragNone)
        return;
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    ULONGLONG s1 = 0, s2 = 0;
    FILETIME t1 = {}, t2 = {};
    file_stamp(r->path + L"\\modscript.txt", &s1, &t1);
    file_stamp(r->path + L"\\addon.txt", &s2, &t2);
    const auto it = g.seen.find(lower(r->name));
    if (it == g.seen.end() || it->second.size != s1 || it->second.size2 != s2 ||
        CompareFileTime(&it->second.time, &t1) != 0 || CompareFileTime(&it->second.time2, &t2) != 0) {
        refresh_keep_status();
        return;
    }
    load_logo(r);
    load_file();
}

/* ---- the picture style window's host (PC 2026-12-09, ROADMAP 145 / 146) -------------------- */

int base_of(const Choice &c) { return c.style == kCustomStyle ? c.customBase : c.style; }

/* The style chosen in the tab's list as the window changed it (its rows). */
void show_style(const Choice &c)
{
    g.filling = true;
    SendMessageW(g.style, CB_SETCURSEL, (WPARAM)c.style, 0);
    fill_wheels();
    g.filling = false;
    enable_controls();
}

/* The figures changed: both pictures drawn again (the tab's: its preview shown). */
void figures_changed()
{
    if (g.dealerView != kViewPreview)
        set_view(kViewPreview);
    want_previews_soon();
}

void AddonHost::state(style_editor::State *s)
{
    const Row *r = selected_row();
    s->why = why_not(r);
    if (r == nullptr)
        return;
    const Choice &c = choice_of(*r);
    s->name = r->name;
    s->can = r->drawable && g.problem.empty();
    s->base = base_of(c);
    s->custom = c.style == kCustomStyle;
    s->views = c.views;
    if (s->base >= 0 && s->base < picture_maker::kDealerStyles) {
        s->wheels[0] = c.wheels[s->base][0];
        s->wheels[1] = c.wheels[s->base][1];
    }
    if (g.colorsCar == r->car && !g.colors.empty()) {
        for (const auto &k : g.colors)
            s->colors.push_back(k.name);
        s->color[0] = std::min(c.color[0], (int)g.colors.size() - 1);
        s->color[1] = std::min(second_color(c), (int)g.colors.size() - 1);
    }
    s->logo = logo_point(*r);
    s->haveBackground = true;
    s->background = c.bg[kDealer];
    s->make = trf(L"Make dealer.png (%d x %d)", c.w[kDealer], c.h[kDealer]);
    s->makeOn = s->can && !s->colors.empty() && g.making[kDealer].serial == 0;
    s->keep = tr(L"A change makes the add-on's style Custom (kept while the Mods window is open); Make dealer.png "
                 L"writes it.");
}

bool AddonHost::logo(style_editor::Logo *out)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return false;
    out->at = logo_point(*r);
    out->size = SIZE{kLogoW, kLogoH};
    out->rgba = &g.logoImage.rgba;
    out->w = g.logoImage.w;
    out->h = g.logoImage.h;
    return true;
}

bool AddonHost::prepare(picture_maker::Request *q)
{
    const Row *r = selected_row();
    if (r == nullptr || !r->drawable || !g.problem.empty())
        return false;
    *q = request_for(*r);
    return true;
}

bool AddonHost::picture(picture_maker::Request *q)
{
    const Row *r = selected_row();
    if (r == nullptr || g.colorsCar != r->car || g.colors.empty())
        return false;                       /* (the colours first: want_selection) */
    return picture_request(kDealer, true, q);
}

/* A style to start from: chosen as in the tab's list (the add-on's own
 * figures kept for Custom). */
void AddonHost::set_base(int style)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    Choice &c = choice_of(*r);
    c.style = style;
    show_style(c);
    show_second_color();
    figures_changed();
}

/* The add-on's own figures - its style Custom from then on (the tab's list
 * says so). */
void AddonHost::set_views(int base, const std::vector<picture_maker::View> &views)
{
    const Row *r = selected_row();
    if (r == nullptr || !r->drawable)
        return;
    Choice &c = choice_of(*r);
    c.customBase = base;
    c.views = views;
    if (c.style != kCustomStyle) {
        c.style = kCustomStyle;
        show_style(c);
    } else {
        enable_controls();                  /* (one car or two: the second colour) */
    }
    figures_changed();
}

/* The style's own figures again: the add-on's own dropped. */
void AddonHost::reset()
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    Choice &c = choice_of(*r);
    c.style = base_of(c);
    c.views.clear();
    show_style(c);
    figures_changed();
    set_status(trf(L"%s: the picture's figures are the style's own again.", r->name.c_str()));
}

void AddonHost::set_color(int k, int color)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    Choice &c = choice_of(*r);
    c.color[k] = color;
    if (k == 1)
        c.color2Picked = true;
    g.filling = true;
    fill_colors();
    g.filling = false;
    figures_changed();
}

/* The logo's place typed or dragged in the window: shown (the tab's
 * numbers, list row and picture too), written by place_logo. */
void AddonHost::move_logo(int x, int y)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    g.logoPending.on = true;
    g.logoPending.addon = r->name;
    g.logoPending.x = x;
    g.logoPending.y = y;
    logo_moved();
}

void AddonHost::place_logo() { commit_logo(); }

void AddonHost::set_background(COLORREF bg)
{
    const Row *r = selected_row();
    if (r == nullptr)
        return;
    choice_of(*r).bg[kDealer] = bg;
    g.filling = true;
    set_number(g.pic[kDealer].bg[0], GetRValue(bg));
    set_number(g.pic[kDealer].bg[1], GetGValue(bg));
    set_number(g.pic[kDealer].bg[2], GetBValue(bg));
    g.filling = false;
    InvalidateRect(g.pic[kDealer].swatch, nullptr, TRUE);
    figures_changed();
}

void AddonHost::make(HWND owner) { make_picture(kDealer, owner); }

/* The window shown: the tab's status in its status line, then why nothing
 * can be drawn, the colours first, else the picture. */
void AddonHost::opened()
{
    wchar_t status[512] = L"";
    GetWindowTextW(g.status, status, 512);
    style_editor::status(this, status);
    want_selection();
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        layout();
        want_previews_soon();               /* (the boxes' sizes) */
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        for (int p = 0; p < kPictures; p++)     /* (PC 2026-12-09: the dealer picture's view chosen) */
            paint_preview(dc, p == kDealer && g.dealerView == kViewFile ? g.file : g.preview[p]);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == kTimerPreview)
            want_previews();
        else if (wp == kTimerWatch)
            watch();                        /* PC (2026-12-09, ROADMAP 144) */
        else if (wp == kTimerLogo)
            commit_logo();
        return 0;
    /* PC (2026-12-09, ROADMAP 144): the logo dragged in the dealer picture */
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && reinterpret_cast<HWND>(wp) == h && drag_cursor(h))
            return TRUE;
        break;
    case WM_LBUTTONDOWN: {
        const POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
        if (drag_start(h, pt))
            SetFocus(h);                    /* (a logo box being typed in: written as it is left) */
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g.drag != Page::kDragNone)
            drag_move(POINT{(short)LOWORD(lp), (short)HIWORD(lp)});
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (g.drag != Page::kDragNone)
            drag_end();
        return 0;
    case WM_NOTIFY: {
        const NMHDR *n = reinterpret_cast<const NMHDR *>(lp);
        if (n->hwndFrom == g.dealerTabs && n->code == TCN_SELCHANGE) {
            set_view(TabCtrl_GetCurSel(g.dealerTabs) == kViewFile ? kViewFile : kViewPreview);   /* PC (2026-12-09) */
            return 0;
        }
        if (n->hwndFrom != g.list)
            return 0;
        if (n->code == LVN_ITEMCHANGED) {
            const NMLISTVIEW *l = reinterpret_cast<const NMLISTVIEW *>(lp);
            if (!(l->uChanged & LVIF_STATE) || g.filling || l->iItem < 0 || l->iItem >= (int)g.rows.size())
                return 0;
            if ((l->uNewState ^ l->uOldState) & LVIS_STATEIMAGEMASK)
                switched(l->iItem, ListView_GetCheckState(g.list, l->iItem) != FALSE);
            if (((l->uNewState ^ l->uOldState) & LVIS_SELECTED) && (l->uNewState & LVIS_SELECTED)) {
                show_choices();
                want_selection();
            }
        } else if (n->code == NM_DBLCLK || n->code == NM_RETURN) {
            open_folder();
        }
        return 0;
    }
    case WM_COMMAND:
        command(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = reinterpret_cast<const DRAWITEMSTRUCT *>(lp);
        for (int p = 0; p < kPictures; p++)
            if (d->hwndItem == g.pic[p].swatch) {
                const Row *r = selected_row();
                HBRUSH b = CreateSolidBrush(r != nullptr ? choice_of(*r).bg[p] : GetSysColor(COLOR_3DFACE));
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
        g.state = (picture_maker::State)wp;
        if (g.state == picture_maker::kStarting)
            set_status(tr(L"Starting the game to draw the pictures (a few seconds)..."));
        else if (g.state == picture_maker::kReady)
            set_status(summary());
        return 0;
    case WM_DESTROY:
        KillTimer(h, kTimerPreview);
        KillTimer(h, kTimerWatch);          /* PC (2026-12-09, ROADMAP 144 / 145) */
        KillTimer(h, kTimerLogo);
        style_editor::close(&host);         /* (PC 2026-12-09, ROADMAP 146: when it is this tab's) */
        picture_maker::close(g.maker);
        if (g.font != nullptr)
            DeleteObject(g.font);
        g = Page();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* The folders read again, the list filled, the selection's pictures asked
 * for anew when what the game reads changed. */
void refresh_rows(bool status)
{
    const Row *was = selected_row();
    const std::wstring keep = was != nullptr ? was->name : std::wstring();
    const std::string car = was != nullptr ? was->car : std::string();
    const uint64_t stamp = g.stamp;
    read_rows();
    fill(keep);
    show_choices();
    const Row *now = selected_row();
    if (now == nullptr || now->car != car || g.stamp != stamp || g.colors.empty())
        want_selection();
    if (status)
        set_status(summary());
}

void refresh_keep_status() { refresh_rows(false); }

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
    g.wnd = CreateWindowExW(WS_EX_CONTROLPARENT, kClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, parent,
                            nullptr, inst, nullptr);
    if (g.wnd == nullptr)
        return nullptr;
    create_controls();
    make_font();
    g.maker = picture_maker::open(g.wnd, kMsgAnswer, ini);   /* (PC 2026-12-06, ROADMAP 126: a maker of its own) */
    picture_maker::usable(g.maker, &g.problem);
    layout();
    refresh();
    SetTimer(g.wnd, kTimerWatch, kWatchMs, nullptr);   /* PC (2026-12-09, ROADMAP 144): watch() */
    return g.wnd;
}

void refresh()
{
    if (g.wnd == nullptr)
        return;
    g.problem.clear();
    style_editor::forget_figures();         /* PC (2026-12-09, ROADMAP 145): asked again (the game built anew?) */
    picture_maker::usable(g.maker, &g.problem);
    addon_folder_row::show(g.folderRow);    /* PC (2026-12-09): the Dealer add-ons tab may have changed it */
    refresh_rows(true);
    if (!g.problem.empty())
        set_status(g.problem);
}

void show(bool shown)
{
    if (g.wnd == nullptr || shown == g.shown)
        return;
    g.shown = shown;
    if (shown)
        want_selection();
}

void dpi_changed(UINT dpi)
{
    if (g.wnd == nullptr)
        return;
    g.dpi = dpi;
    make_font();
    layout();
    want_previews_soon();
}

int min_height()
{
    /* PC (2026-12-07, ROADMAP 130): as layout() places them - the hint, the
     * list at its smallest, the controls, the status line's row */
    if (g.wnd == nullptr)
        return 0;
    const int m = px(kM), gap = px(kGap);
    return m + px(kHintH) + gap + addon_folder_row::height(g.dpi) + gap /* (PC 2026-12-09) */ + px(kListMinH) + gap +
           controls_height() + gap + px(kBtnH) + m;
}

} // namespace addon_cars
