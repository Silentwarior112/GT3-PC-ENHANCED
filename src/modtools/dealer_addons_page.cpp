/* dealer_addons_page.cpp - the Tools window's Dealer add-ons page
 * (dealer_addons_page.h).  No original: new PC code (2026-12-07, ROADMAP
 * 128).  PC (2026-12-08, ROADMAP 134; user: "the Dealer addons UI. Add a
 * preview for each addon ... UI update: Section each Kind into their own
 * list"): a list of each kind under its heading, the selected add-on's
 * preview (dealer_addon_preview.h) and details beside them. */
#include "modtools/dealer_addons_page.h"

#include "launcher/util.h"
#include "modtools/addon_folder_row.h"
#include "modtools/dealer_addon_preview.h"
#include "platform/addon_folders.h"
#include "platform/car_addon_files.h"
#include "platform/dealer_addon_files.h"
#include "platform/ui_text.h"

#include <commctrl.h>
#include <shellapi.h>

#include <algorithm>
#include <vector>

namespace dealer_addons_page {
namespace {

namespace files = dealer_addon_files;
namespace preview = dealer_addon_preview;

constexpr const wchar_t *kClass = L"GT3LauncherDealerAddons";
constexpr const wchar_t *kPreviewClass = L"GT3LauncherDealerPreview";

/* Layout, in 96-DPI units. */
constexpr int kM = 10, kGap = 8, kHintH = 52, kBtnW = 150, kBtnH = 28, kHeadH = 20, kListMinH = 66, kLeftMinW = 300;

enum : int {
    IDC_HINT = 4101, IDC_DETAILS, IDC_STATUS, IDC_FOLDER, IDC_PREVIEW, IDC_CAPTION,
    IDC_HEAD0, IDC_HEAD1, IDC_HEAD2, IDC_LIST0, IDC_LIST1, IDC_LIST2,
    IDC_ADDONS_MODE, IDC_ADDONS_BROWSE      /* PC (2026-12-09): the add-ons folder row (addon_folder_row.h) */
};

/* An add-on car as the game matches it to the dealer add-ons. */
struct Car {
    std::wstring folder;
    std::string car;                        /* the car it adds ("": none found) */
    std::string dealer, tuner;              /* addon.txt's Dealer, Tuner */
};

struct Row {
    files::Folder f;
    std::vector<size_t> cars;               /* g.cars that name it (a region: its dealers' cars) */
    std::vector<size_t> dealers;            /* a region: the dealers in it (g.rows) */
    bool shown = false;                     /* the game shows it */
    std::wstring note;
};

struct Page {
    HWND wnd = nullptr, hint = nullptr, details = nullptr, status = nullptr, folder = nullptr;
    HWND heads[files::kKinds] = {}, lists[files::kKinds] = {};   /* by kind: regions, dealers, sub-tuners */
    HWND preview = nullptr, caption = nullptr;
    HFONT font = nullptr, bold = nullptr;
    UINT dpi = 96;
    std::wstring ini;
    std::vector<Row> rows;
    std::vector<Car> cars;
    int sel = -1;                           /* the selected row (g.rows), -1 none */
    preview::Image image;                   /* its preview */
    RECT right = {};                        /* the column of the preview, its caption and the details */
    int previewH = 0;
    bool filling = false;                   /* the lists being filled: their changes not taken */
    addon_folder_row::Row folderRow;        /* PC (2026-12-09): where the add-ons are ([Addons] Folder) */
};

Page g;

int px(int v) { return MulDiv(v, (int)g.dpi, 96); }

void set_status(const std::wstring &t) { SetWindowTextW(g.status, t.c_str()); }

/* gt3pc_engine.ini (the ANSI code page's) can keep the name as its key. */
bool ini_can_keep(const std::wstring &s)
{
    BOOL lossy = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, s.c_str(), (int)s.size(), nullptr, 0, nullptr, &lossy);
    return !lossy;
}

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

/* A kind's list's heading. */
const wchar_t *heading_text(int kind)
{
    switch (kind) {
    case files::kRegion:
        return tr(L"Regions");
    case files::kMaker:
        return tr(L"Dealers");
    default:
        return tr(L"Sub-tuners");
    }
}

/* A maker's game region: its index in kStockRegions, -1 none. */
int stock_index(const files::Folder &f)
{
    if (!f.stockRegion.empty())
        for (int i = 0; i < files::kStockRegionCount; i++)
            if (f.stockRegion == files::kStockRegions[i].code)
                return i;
    return -1;
}

/* A maker's region as the list shows it: the game's region's name, the
 * add-on region's, else addon.txt's word. */
std::wstring region_text(const files::Folder &f)
{
    if (f.kind != files::kMaker)
        return std::wstring();
    /* kStockRegions' shown names, in its order (for the catalogue; "United
     * Kingdom": a word of capitals alone is taken for the overlay's) */
    static const wchar_t *const kShown[files::kStockRegionCount] = {
        N_(L"Japan"),   N_(L"USA"),           N_(L"Germany"), N_(L"France"),
        N_(L"Italy"),   N_(L"United Kingdom"), N_(L"Belgium"), N_(L"Australia")};
    const int stock = stock_index(f);
    if (stock >= 0)
        return tr(kShown[stock]);
    if (f.addonRegion >= 0 && f.addonRegion < (int)g.rows.size())   /* (its index in the list: folders()'s order) */
        return util::widen(g.rows[(size_t)f.addonRegion].f.name);
    return util::widen(f.region);
}

/* ---- the folders read ----------------------------------------------------------------- */

void read_rows()
{
    g.rows.clear();
    g.cars.clear();
    for (const files::Folder &f : files::folders(g.ini)) {
        Row r;
        r.f = f;
        g.rows.push_back(std::move(r));
    }
    /* the add-on cars the game adds (switched on, not left out, a car found) */
    for (const car_addon_files::Folder &c : car_addon_files::folders(g.ini)) {
        if (!c.on || !c.sameAs.empty() || c.car.empty())
            continue;
        Car car;
        car.folder = c.name;
        car.car = c.car;
        car.dealer = files::car_setting(c.path, c.id, "Dealer");
        car.tuner = files::car_setting(c.path, c.id, "Tuner");
        g.cars.push_back(std::move(car));
    }
    /* the cars of each maker and sub-tuner (as the game: the first of a
     * kind of that name, switched on) */
    for (size_t i = 0; i < g.rows.size(); i++) {
        Row &r = g.rows[i];
        if (r.f.kind == files::kRegion || !r.f.on || r.f.sameAs >= 0)
            continue;
        const std::string folder = files::utf8_of(r.f.folder);
        for (size_t k = 0; k < g.cars.size(); k++) {
            const std::string &key = r.f.kind == files::kMaker ? g.cars[k].dealer : g.cars[k].tuner;
            if (files::same_name(key, r.f.name) || files::same_name(key, folder))
                r.cars.push_back(k);
        }
    }
    /* what the game shows */
    std::vector<files::Folder> all;
    for (const Row &r : g.rows)
        all.push_back(r.f);
    for (size_t i = 0; i < g.rows.size(); i++) {
        Row &r = g.rows[i];
        if (r.f.kind == files::kMaker) {
            r.shown = files::placed(all, r.f) && !r.cars.empty();
            if (r.f.addonRegion >= 0)
                g.rows[(size_t)r.f.addonRegion].dealers.push_back(i);
        } else if (r.f.kind == files::kSubtuner) {
            r.shown = r.f.on && r.f.sameAs < 0;
        }
    }
    for (Row &r : g.rows) {
        if (r.f.kind != files::kRegion)
            continue;
        for (size_t d : r.dealers) {
            r.shown = r.shown || (g.rows[d].shown && r.f.on && r.f.sameAs < 0);
            for (size_t c : g.rows[d].cars)
                r.cars.push_back(c);
        }
    }
    /* the notes: what keeps the game from showing it, else a missing picture */
    for (Row &r : g.rows) {
        const files::Folder &f = r.f;
        std::vector<std::wstring> missing;
        int count = 0;
        const files::Picture *pics = files::pictures_of(f.kind, &count);
        for (int i = 0; i < count; i++)
            if (f.pictures[(size_t)i].empty())
                missing.push_back(pics[i].file);
        if (!f.on)
            r.note = tr(L"switched off");
        else if (f.sameAs >= 0)
            r.note = trf(L"left out: %s has the name \"%s\" too", g.rows[(size_t)f.sameAs].f.folder.c_str(),
                         util::widen(f.name).c_str());
        else if (f.kind == files::kMaker && f.region.empty())
            r.note = tr(L"addon.txt names no Region: not shown");
        else if (f.kind == files::kMaker && f.stockRegion.empty() && f.addonRegion < 0)
            r.note = trf(L"its Region \"%s\" is no region: not shown", util::widen(f.region).c_str());
        else if (f.kind == files::kMaker && f.addonRegion >= 0 && !g.rows[(size_t)f.addonRegion].f.on)
            r.note = tr(L"its region is switched off: not shown");
        else if (f.kind == files::kMaker && r.cars.empty())
            r.note = tr(L"no add-on car names it (addon.txt's Dealer): not shown");
        else if (f.kind == files::kRegion && !r.shown)
            r.note = tr(L"none of its dealers is shown: not shown");
        else if (!missing.empty()) {
            std::wstring list;
            for (const std::wstring &m : missing)
                list += (list.empty() ? L"" : L", ") + m;
            r.note = trf(L"missing: %s", list.c_str());
        }
    }
}

const Row *selected_row()
{
    return g.sel >= 0 && g.sel < (int)g.rows.size() ? &g.rows[(size_t)g.sel] : nullptr;
}

std::wstring summary()
{
    if (g.rows.empty())
        return tr(L"No dealer add-ons yet: a folder in dealer_addons\\region, \\maker or \\subtuner is one.");
    const int shown = (int)std::count_if(g.rows.begin(), g.rows.end(), [](const Row &r) { return r.shown; });
    return trf(L"%d dealer add-ons, %d shown by the game.", (int)g.rows.size(), shown);
}

/* ---- the details ------------------------------------------------------------------------- */

void show_details()
{
    const Row *r = selected_row();
    if (r == nullptr) {
        SetWindowTextW(g.details, L"");
        return;
    }
    const files::Folder &f = r->f;
    std::wstring t;
    auto line = [&t](const std::wstring &s) { t += s + L"\r\n"; };
    line(trf(L"Folder: %s", f.path.c_str()));
    line(f.named ? trf(L"Name: %s", util::widen(f.name).c_str())
                 : trf(L"Name: %s (the folder's: addon.txt has no Name)", util::widen(f.name).c_str()));
    if (f.kind == files::kRegion)
        line(trf(L"Its page: %s", util::widen("cd/cd_region_" + f.id).c_str()));
    if (f.kind == files::kMaker) {
        line(trf(L"Region: %s", f.region.empty() ? tr(L"none") : region_text(f).c_str()));
        line(trf(L"Its pages: %s", util::widen("cd/cd_dealer_" + f.id + ", cd/cd_dealer_" + f.id + "_car").c_str()));
    }
    if (f.kind == files::kSubtuner)
        line(trf(L"Brand number: %d (its cars' CAR.Brand)", f.brand));
    line(L"");
    line(tr(L"Pictures:"));
    int count = 0;
    const files::Picture *pics = files::pictures_of(f.kind, &count);
    for (int i = 0; i < count; i++) {
        const files::Picture &p = pics[i];
        const std::wstring &path = f.pictures[(size_t)i];
        const SIZE s = path.empty() ? SIZE{0, 0} : png_size(path);
        if (path.empty())
            line(L"    " + trf(L"%s: missing - the game shows it %d x %d (the discs' picture: %d x %d)", p.file, p.showW,
                               p.showH, p.texW, p.texH));
        else if (s.cx <= 0 || s.cy <= 0)
            line(L"    " + trf(L"%s: no PNG file the game can read", p.file));
        else
            line(L"    " + trf(L"%s: %d x %d - the game shows it %d x %d (the discs' picture: %d x %d)", p.file,
                               (int)s.cx, (int)s.cy, p.showW, p.showH, p.texW, p.texH));
    }
    if (f.kind == files::kMaker) {
        std::wstring texts;
        for (const files::Text &x : f.texts)
            texts += (texts.empty() ? L"" : L", ") +
                     (x.lang.empty() ? std::wstring(L"description.txt") : L"description_" + util::widen(x.lang) + L".txt");
        line(L"");
        line(texts.empty() ? std::wstring(tr(L"Texts: none (description.txt: the line its region's page scrolls)"))
                           : trf(L"Texts: %s", texts.c_str()));
    }
    line(L"");
    if (f.kind == files::kRegion) {
        line(tr(L"Its dealers:"));
        for (size_t d : r->dealers)
            line(L"    " + trf(L"%s (add-on cars: %d)", g.rows[d].f.folder.c_str(), (int)g.rows[d].cars.size()));
        if (r->dealers.empty())
            line(L"    " + std::wstring(tr(L"none (a dealer's addon.txt names its Region)")));
    } else {
        line(f.kind == files::kMaker ? tr(L"Add-on cars that name it (addon.txt's Dealer):")
                                     : tr(L"Add-on cars that name it (addon.txt's Tuner):"));
        for (size_t c : r->cars)
            line(L"    " + g.cars[c].folder +
                 (g.cars[c].car.empty() ? std::wstring() : L" (" + util::widen(g.cars[c].car) + L")"));
        if (r->cars.empty())
            line(L"    " + std::wstring(tr(L"none")));
    }
    if (!r->note.empty()) {
        line(L"");
        line(trf(L"Note: %s", r->note.c_str()));
    }
    SetWindowTextW(g.details, t.c_str());
}

/* ---- the preview -------------------------------------------------------------------------- */

/* A dealer's region's page as the game shows it while its button is
 * focused: the region's own dealers (the game's: grey), then the add-on
 * dealers of the region the game shows, in their folders' order (this one
 * among them, shown or not), the region's flag. */
preview::DealerScreen dealer_screen_of(size_t sel)
{
    const files::Folder &f = g.rows[sel].f;
    preview::DealerScreen d;
    d.backdrop = f.pictures[files::kMakerBackdrop];
    d.logo = f.pictures[files::kMakerLogo];
    d.name = util::widen(f.name);
    for (const files::Text &x : f.texts)
        if (x.lang.empty())
            d.text = util::widen(x.utf8);
    const int stock = stock_index(f);
    if (stock >= 0) {
        d.gameFlag = true;
        for (int i = 0; i < preview::kGameDealers[stock]; i++) {
            preview::Button b;
            b.game = true;
            d.buttons.push_back(b);
        }
    } else if (f.addonRegion >= 0 && f.addonRegion < (int)g.rows.size()) {
        d.flag = g.rows[(size_t)f.addonRegion].f.pictures[files::kRegionFlag];
    }
    for (size_t i = 0; i < g.rows.size(); i++) {
        const Row &o = g.rows[i];
        const bool same = i == sel || (o.f.kind == files::kMaker && o.shown &&
                                       (stock >= 0 ? o.f.stockRegion == f.stockRegion
                                                   : f.addonRegion >= 0 && o.f.addonRegion == f.addonRegion));
        if (!same)
            continue;
        preview::Button b;
        b.emblem = o.f.pictures[files::kMakerEmblem];
        b.focused = i == sel;
        d.buttons.push_back(b);
    }
    return d;
}

void place_right();

void make_preview()
{
    const Row *r = selected_row();
    std::wstring caption;
    if (r == nullptr) {
        g.image = preview::Image();
    } else if (r->f.kind == files::kRegion) {
        g.image = preview::region_row(r->f.pictures[files::kRegionFlag], r->f.pictures[files::kRegionName]);
        caption = tr(L"Its row on the dealers' first screen, its name tinted as the game's.");
    } else if (r->f.kind == files::kMaker) {
        g.image = preview::dealer_screen(dealer_screen_of((size_t)g.sel));
        caption = tr(L"Its region's page while its button is focused. Grey: the game's own pictures; its frame and "
                     L"title are left out.");
    } else {
        g.image = preview::tuner_logo(r->f.pictures[files::kSubtunerLogo]);
        caption = tr(L"Its logo in the tune shop.");
    }
    SetWindowTextW(g.caption, caption.c_str());
    place_right();                          /* (the caption's lines, the details under them) */
    InvalidateRect(g.preview, nullptr, FALSE);
}

void selection_changed()
{
    show_details();
    make_preview();
}

LRESULT CALLBACK preview_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        /* (drawn off-screen, then copied: no flicker while resized) */
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, std::max(1, (int)rc.right), std::max(1, (int)rc.bottom));
        HGDIOBJ old = SelectObject(mem, bmp);
        preview::paint(mem, rc, g.image, GetSysColorBrush(COLOR_BTNFACE));
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* ---- the lists ---------------------------------------------------------------------------- */

int kind_of_list(HWND list)
{
    for (int k = 0; k < files::kKinds; k++)
        if (g.lists[k] == list)
            return k;
    return -1;
}

/* the row (g.rows) of a list's item, -1 none */
int row_of(HWND list, int item)
{
    LVITEMW it = {};
    it.mask = LVIF_PARAM;
    it.iItem = item;
    if (item < 0 || !ListView_GetItem(list, &it) || it.lParam < 0 || it.lParam >= (LPARAM)g.rows.size())
        return -1;
    return (int)it.lParam;
}

/* the list's item of a row, -1 none */
int item_of(HWND list, int row)
{
    LVFINDINFOW fi = {};
    fi.flags = LVFI_PARAM;
    fi.lParam = row;
    return (int)SendMessageW(list, LVM_FINDITEMW, (WPARAM)-1, (LPARAM)&fi);
}

/* A kind's list's columns: Add-on, Name, then a region's dealers, a
 * dealer's region or a sub-tuner's brand number, Cars, Note. */
void columns(int kind)
{
    HWND list = g.lists[kind];
    RECT rc;
    GetClientRect(list, &rc);
    auto width_of = [list](const std::wstring &s) {
        return (int)SendMessageW(list, LVM_GETSTRINGWIDTHW, 0, (LPARAM)s.c_str());
    };
    static const wchar_t *const kThird[files::kKinds] = {N_(L"Dealers"), N_(L"Region"), N_(L"Brand")};
    /* the third as wide as its heading and values (Region: its widest name's), Cars as its word; the
     * rest shared, all within the list (its scroll bar's room kept: no sideways scrolling) */
    int third = width_of(tr(kThird[kind]));
    for (const Row &r : g.rows)
        if (r.f.kind == kind)
            third = std::max(third, width_of(kind == files::kMaker ? region_text(r.f) : L"0000"));
    third = std::min(std::max(third + px(16), px(60)), px(160));
    const int cars = std::max(width_of(tr(L"Cars")), width_of(L"000")) + px(16);
    int inside = (int)rc.right;
    if (!(GetWindowLongW(list, GWL_STYLE) & WS_VSCROLL))
        inside -= GetSystemMetricsForDpi(SM_CXVSCROLL, g.dpi);
    const int rest = std::max(0, inside - third - cars);
    const int note = rest * 2 / 5, folder = (rest - note) / 2;
    const int name = rest - note - folder;
    const struct {
        const wchar_t *text;
        int width;
    } cols[] = {{N_(L"Add-on"), folder}, {N_(L"Name"), name}, {kThird[kind], third}, {N_(L"Cars"), cars},
                {N_(L"Note"), note}};
    for (int i = 0; i < 5; i++) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        col.fmt = LVCFMT_LEFT;
        col.pszText = const_cast<wchar_t *>(tr(cols[i].text));
        col.cx = cols[i].width;
        if (SendMessageW(list, LVM_SETCOLUMNWIDTH, (WPARAM)i, (LPARAM)col.cx) == FALSE)
            SendMessageW(list, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&col);
    }
}

/* The row selected in its list, the other lists' selections taken away. */
void select_row(int row)
{
    g.filling = true;
    for (int k = 0; k < files::kKinds; k++) {
        const bool here = row >= 0 && g.rows[(size_t)row].f.kind == k;
        const int item = here ? item_of(g.lists[k], row) : -1;
        ListView_SetItemState(g.lists[k], -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
        if (item >= 0) {
            ListView_SetItemState(g.lists[k], item, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            ListView_EnsureVisible(g.lists[k], item, FALSE);
        }
    }
    g.filling = false;
    g.sel = row;
}

void fill(const std::wstring &keepPath)
{
    g.filling = true;
    int sel = -1;
    for (int k = 0; k < files::kKinds; k++) {
        HWND list = g.lists[k];
        SendMessageW(list, WM_SETREDRAW, FALSE, 0);
        ListView_DeleteAllItems(list);
        int n = 0;
        for (size_t i = 0; i < g.rows.size(); i++) {
            const Row &r = g.rows[i];
            if (r.f.kind != k)
                continue;
            LVITEMW it = {};
            it.mask = LVIF_TEXT | LVIF_PARAM;
            it.iItem = n;
            it.pszText = const_cast<wchar_t *>(r.f.folder.c_str());
            it.lParam = (LPARAM)i;
            const int at = ListView_InsertItem(list, &it);
            ListView_SetCheckState(list, at, r.f.on);
            std::wstring third;
            if (k == files::kRegion)
                third = std::to_wstring(r.dealers.size());
            else if (k == files::kMaker)
                third = region_text(r.f);
            else
                third = std::to_wstring(r.f.brand);
            const std::wstring cols[] = {util::widen(r.f.name), third,
                                         k == files::kRegion && r.dealers.empty() ? std::wstring()
                                                                                  : std::to_wstring(r.cars.size()),
                                         r.note};
            for (int c = 0; c < 4; c++)
                ListView_SetItemText(list, at, c + 1, const_cast<wchar_t *>(cols[c].c_str()));
            if (_wcsicmp(r.f.path.c_str(), keepPath.c_str()) == 0)
                sel = (int)i;
            n++;
        }
        SendMessageW(list, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(list, nullptr, TRUE);
    }
    g.filling = false;
    if (sel < 0 && !g.rows.empty())
        sel = 0;                            /* (the first of the first kind there is: folders()'s order) */
    select_row(sel);
    selection_changed();
}

void refresh_rows(bool status)
{
    const Row *was = selected_row();
    const std::wstring keep = was != nullptr ? was->f.path : std::wstring();
    read_rows();
    for (int k = 0; k < files::kKinds; k++)
        columns(k);                         /* (the Region column: its names' width) */
    fill(keep);
    if (status)
        set_status(summary());
}

/* Ticked or not: the switch written (the item's state put back when the
 * folder's name cannot be a key of the ini). */
void switched(HWND list, int item, int row, bool on)
{
    Row &r = g.rows[(size_t)row];
    if (on == r.f.on)
        return;
    const std::wstring key = std::wstring(files::kKindFolder[r.f.kind]) + L"\\" + r.f.folder;
    if (!ini_can_keep(key)) {
        g.filling = true;
        ListView_SetCheckState(list, item, r.f.on);
        g.filling = false;
        set_status(tr(L"Its name has characters gt3pc_engine.ini cannot keep: rename the folder to switch it."));
        return;
    }
    WritePrivateProfileStringW(files::kIniSection, key.c_str(), on ? L"on" : L"off", g.ini.c_str());
    const std::wstring name = r.f.folder;
    refresh_rows(false);
    set_status((on ? trf(L"%s switched on: the game shows it at its next start.", name.c_str())
                   : trf(L"%s switched off: the game leaves it out at its next start.", name.c_str())) +
               L" " + summary());
}

void open_folder()
{
    const Row *r = selected_row();
    std::wstring dir;
    if (r != nullptr) {
        dir = r->f.path;
    } else {
        /* PC (2026-12-09): the add-ons folder setting's (addon_folders.h) */
        dir = addon_folders::base(g.ini) + files::kFolder;
        util::make_folders(dir);
    }
    ShellExecuteW(GetAncestor(g.wnd, GA_ROOT), L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

/* ---- the window ---------------------------------------------------------------------- */

void make_font()
{
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    HFONT f = nullptr, b = nullptr;
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, g.dpi)) {
        f = CreateFontIndirectW(&ncm.lfMessageFont);
        ncm.lfMessageFont.lfWeight = FW_BOLD;
        b = CreateFontIndirectW(&ncm.lfMessageFont);
    }
    for (HWND c = GetWindow(g.wnd, GW_CHILD); c != nullptr; c = GetWindow(c, GW_HWNDNEXT))
        SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
    for (HWND h : g.heads)
        SendMessageW(h, WM_SETFONT, (WPARAM)(b != nullptr ? b : f), TRUE);
    if (g.font != nullptr)
        DeleteObject(g.font);
    if (g.bold != nullptr)
        DeleteObject(g.bold);
    g.font = f;
    g.bold = b;
}

/* A static's text's height at width w (its lines wrapped). */
int text_height(HWND c, int w, int least)
{
    if (w <= 0)
        return least;
    const int n = GetWindowTextLengthW(c);
    std::wstring text((size_t)n + 1, L'\0');
    GetWindowTextW(c, &text[0], n + 1);
    text.resize((size_t)n);
    if (text.empty())
        return least;
    HDC dc = GetDC(c);
    HGDIOBJ old = SelectObject(dc, g.font != nullptr ? (HGDIOBJ)g.font : GetStockObject(DEFAULT_GUI_FONT));
    RECT r = {0, 0, w, 0};
    DrawTextW(dc, text.c_str(), -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(c, dc);
    return std::max((int)r.bottom + px(2), least);
}

void layout()
{
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int W = rc.right, H = rc.bottom, m = px(kM), gap = px(kGap);
    auto put = [](HWND c, int x, int y, int w, int h) { SetWindowPos(c, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE); };
    /* the hint as tall as its lines at this width (a language's longer text: 4 lines at the window's least) */
    const int hintH = W > 2 * m ? text_height(g.hint, W - 2 * m, px(20)) : px(kHintH);
    put(g.hint, m, m, W - 2 * m, hintH);
    /* PC (2026-12-09): the add-ons folder row under the hint */
    const int folderY = m + hintH + gap;
    addon_folder_row::place(g.folderRow, m, folderY, W - 2 * m, 0, g.dpi);
    const int top = folderY + addon_folder_row::height(g.dpi) + gap, bottom = H - m - px(kBtnH);
    put(g.status, m, bottom + px(6), W - 3 * m - px(kBtnW), px(20));
    put(g.folder, W - m - px(kBtnW), bottom, px(kBtnW), px(kBtnH));
    const int room = std::max(0, bottom - gap - top);
    /* the lists on the left (the larger part), each under its heading, as
     * tall as its rows ask (a few more for each, at least kListMinH) */
    const int inner = std::max(0, W - 2 * m - gap);
    const int leftW = std::min(inner, std::max(px(kLeftMinW), inner * 11 / 20)), rightW = std::max(0, inner - leftW);
    const int headH = px(kHeadH);
    const int lists = std::max(0, room - files::kKinds * headH - (files::kKinds - 1) * gap);
    int weight[files::kKinds], sum = 0;
    for (int k = 0; k < files::kKinds; k++) {
        const int n = (int)std::count_if(g.rows.begin(), g.rows.end(), [k](const Row &r) { return r.f.kind == k; });
        weight[k] = 3 + std::min(n, 8);
        sum += weight[k];
    }
    int y = top, left = lists;
    for (int k = 0; k < files::kKinds; k++) {
        const int later = files::kKinds - 1 - k;     /* (the lists under it keep their least) */
        const int h = later == 0 ? std::max(0, left)
                                 : std::max(0, std::min(std::max(px(kListMinH), lists * weight[k] / sum),
                                                        left - later * px(kListMinH)));
        put(g.heads[k], m, y, leftW, headH);
        put(g.lists[k], m, y + headH, leftW, h);
        y += headH + h + gap;
        left -= h;
    }
    for (int k = 0; k < files::kKinds; k++)
        columns(k);
    /* the preview on the right (the menus' 4:3), its caption, the details under them */
    g.right = {m + leftW + gap, top, m + leftW + gap + rightW, bottom - gap};
    g.previewH = std::max(0, std::min(rightW * 3 / 4, room * 3 / 5));
    place_right();
}

/* The preview, its caption as tall as its lines, the details in the rest. */
void place_right()
{
    const RECT &r = g.right;
    const int w = (int)(r.right - r.left);
    auto put = [](HWND c, int x, int y, int cw, int ch) {
        SetWindowPos(c, nullptr, x, y, cw, ch, SWP_NOZORDER | SWP_NOACTIVATE);
    };
    put(g.preview, r.left, r.top, w, g.previewH);
    const int capY = (int)r.top + g.previewH + px(4), capH = text_height(g.caption, w, px(18));
    put(g.caption, r.left, capY, w, capH);
    const int dy = capY + capH + px(kGap);
    put(g.details, r.left, dy, w, std::max(0, (int)r.bottom - dy));
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD ex = 0)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g.wnd, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(g.wnd, GWLP_HINSTANCE), nullptr);
}

void create_controls()
{
    g.hint = make(WC_STATICW,
                  tr(L"This engine's dealer add-ons (its dealer_addons folder): There are three types of addons: "
                     L"Regions, Dealers, and Sub-tuners. You can inspect each addon's art and manage them here."),
                  SS_LEFT | SS_NOPREFIX, IDC_HINT);
    for (int k = 0; k < files::kKinds; k++) {
        g.heads[k] = make(WC_STATICW, heading_text(k), SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE, IDC_HEAD0 + k);
        g.lists[k] = make(WC_LISTVIEWW, L"",
                          WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER, IDC_LIST0 + k,
                          WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(g.lists[k], LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES |
                                                          LVS_EX_LABELTIP);
    }
    g.preview = make(kPreviewClass, L"", 0, IDC_PREVIEW);
    g.caption = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, IDC_CAPTION);
    g.details = make(WC_EDITW, L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, IDC_DETAILS,
                     WS_EX_CLIENTEDGE);
    g.status = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_STATUS);
    g.folder = make(WC_BUTTONW, tr(L"&Open folder"), WS_TABSTOP | BS_PUSHBUTTON, IDC_FOLDER);
    addon_folder_row::create(g.folderRow, g.wnd, g.ini, IDC_ADDONS_MODE, IDC_ADDONS_BROWSE);
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        layout();
        return 0;
    case WM_NOTIFY: {
        const NMHDR *n = reinterpret_cast<const NMHDR *>(lp);
        const int kind = kind_of_list(n->hwndFrom);
        if (kind < 0)
            return 0;
        if (n->code == LVN_ITEMCHANGED) {
            const NMLISTVIEW *l = reinterpret_cast<const NMLISTVIEW *>(lp);
            if (!(l->uChanged & LVIF_STATE) || g.filling || l->iItem < 0)
                return 0;
            const int row = row_of(n->hwndFrom, l->iItem);
            if (row < 0)
                return 0;
            if ((l->uNewState ^ l->uOldState) & LVIS_STATEIMAGEMASK) {
                switched(n->hwndFrom, l->iItem, row, ListView_GetCheckState(n->hwndFrom, l->iItem) != FALSE);
            } else if (((l->uNewState ^ l->uOldState) & LVIS_SELECTED) && (l->uNewState & LVIS_SELECTED)) {
                select_row(row);
                selection_changed();
            } else if (((l->uNewState ^ l->uOldState) & LVIS_SELECTED) && row == g.sel &&
                       ListView_GetNextItem(n->hwndFrom, -1, LVNI_SELECTED) < 0) {
                g.sel = -1;                 /* (clicked off it: nothing selected) */
                selection_changed();
            }
        } else if (n->code == NM_DBLCLK || n->code == NM_RETURN) {
            open_folder();
        }
        return 0;
    }
    case WM_COMMAND: {
        if (LOWORD(wp) == IDC_FOLDER && HIWORD(wp) == BN_CLICKED)
            open_folder();
        /* PC (2026-12-09): the add-ons folder changed: its add-ons read */
        std::wstring said;
        if (addon_folder_row::command(g.folderRow, LOWORD(wp), HIWORD(wp), &said)) {
            refresh_rows(false);
            layout();
            set_status(said.empty() ? summary() : said + L" " + summary());
        }
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == g.details)
            break;                          /* (the read-only box: its own colours) */
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case WM_DESTROY:
        if (g.font != nullptr)
            DeleteObject(g.font);
        if (g.bold != nullptr)
            DeleteObject(g.bold);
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
        WNDCLASSEXW pc = wc;
        pc.lpfnWndProc = preview_proc;
        pc.hbrBackground = nullptr;
        pc.lpszClassName = kPreviewClass;
        registered = RegisterClassExW(&wc) != 0 && RegisterClassExW(&pc) != 0;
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
    layout();
    refresh();
    return g.wnd;
}

void refresh()
{
    if (g.wnd == nullptr)
        return;
    addon_folder_row::show(g.folderRow);    /* PC (2026-12-09): (the Add-on cars tab may have changed it) */
    refresh_rows(true);
    layout();                               /* (the lists' heights follow their rows) */
}

void dpi_changed(UINT dpi)
{
    if (g.wnd == nullptr)
        return;
    g.dpi = dpi;
    make_font();
    layout();
}

} // namespace dealer_addons_page
