/* wheel_addons_page.cpp - the Mods window's Wheel add-ons page
 * (wheel_addons_page.h).  No original: new PC code (2026-12-11, ROADMAP
 * 153), made as the Dealer add-ons page (dealer_addons_page.cpp): its two
 * kinds under the sub-tabs Wheels and Dealers, the selected add-on's preview
 * (dealer_addon_preview.h) and details beside them. */
#include "modtools/wheel_addons_page.h"

#include "launcher/util.h"
#include "modtools/addon_folder_row.h"
#include "modtools/dealer_addon_preview.h"
#include "modtools/picture_maker.h"             /* PC (2026-12-11, ROADMAP 154): Make wheel.png */
#include "platform/addon_folders.h"
#include "platform/wheel_addon_files.h"
#include "platform/ui_text.h"

#include <commctrl.h>
#include <shellapi.h>

#include <algorithm>
#include <vector>

namespace wheel_addons_page {
namespace {

namespace files = wheel_addon_files;
namespace preview = dealer_addon_preview;

constexpr const wchar_t *kClass = L"GT3LauncherWheelAddons";
constexpr const wchar_t *kPreviewClass = L"GT3LauncherWheelPreview";

/* Layout, in 96-DPI units. */
constexpr int kM = 10, kGap = 8, kHintH = 52, kBtnW = 150, kBtnH = 28, kLeftMinW = 300;

/* the wheels' price in the shop: the product config's "wheel" service (one
 * price for every wheel; the discs' 500) */
constexpr int kWheelPrice = 500;

enum : int {
    IDC_HINT = 4201, IDC_DETAILS, IDC_STATUS, IDC_FOLDER, IDC_PREVIEW, IDC_CAPTION, IDC_KINDS, IDC_LIST0, IDC_LIST1,
    IDC_ADDONS_MODE, IDC_ADDONS_BROWSE,
    IDC_PICSIZE, IDC_PICW, IDC_PICH, IDC_MAKE     /* PC (2026-12-11, ROADMAP 154) */
};

/* PC (2026-12-11, ROADMAP 154; user: "Addon wheels don't need any in-depth
 * customization of the thumbnail, just the single preset and resolution
 * options"): Make wheel.png - the game draws the selected wheel add-on's
 * picture (picture_maker.h: its wheel_menu\ model in the game's tyre, as the
 * Picture packs tab's wheel_thumbs) at the size chosen: the discs' 52 x 52
 * times 1 .. 8 (four times first, as the small car pictures), or any. */
constexpr UINT kMsgAnswer = WM_APP + 41;   /* picture_maker's answers; + 1: its state */
constexpr int kTimesMax = 8, kTimesFirst = 4, kRowH = 24, kNumW = 56;
constexpr const wchar_t *kWorkFile = L"wheel_make.png";

struct Row {
    files::Folder f;
    std::vector<size_t> wheels;             /* a dealer: the wheels (g.rows) that name it */
    bool shown = false;                     /* a wheel: sold in the shop; a dealer: shown there */
    std::wstring note;
};

struct Page {
    HWND wnd = nullptr, hint = nullptr, kinds = nullptr, details = nullptr, status = nullptr, folder = nullptr;
    HWND lists[files::kKinds] = {};         /* by kind: wheels, dealers */
    HWND preview = nullptr, caption = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::wstring ini;
    std::vector<Row> rows;
    int kind = files::kWheel;               /* the sub-tab shown */
    int sel[files::kKinds] = {-1, -1};      /* each sub-tab's selected row (g.rows), -1 none */
    preview::Image image;                   /* the selected one's preview */
    RECT right = {};                        /* the column of the preview, its caption and the details */
    int previewH = 0;
    bool filling = false;                   /* the lists being filled: their changes not taken */
    addon_folder_row::Row folderRow;        /* where the add-ons are ([Addons] Folder) */
    /* PC (2026-12-11, ROADMAP 154): Make wheel.png - its row (the Wheels
     * sub-tab's, under the details), the game that draws, what it draws now */
    HWND sizeLabel = nullptr, size = nullptr, picW = nullptr, by = nullptr, picH = nullptr, make = nullptr;
    picture_maker::Maker *maker = nullptr;
    picture_maker::State state = picture_maker::kStopped;
    uint32_t serial = 0, making = 0;        /* the last request's number; the one drawn now (0: none) */
    std::wstring makingFolder, makingTarget;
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

/* A maker's name as its page has it: in capitals (the game's makers' pages
 * do; a dealer add-on's page is Falken's, "FALKEN") - the letters a..z
 * alone, as the game makes it (pc_wheel_addons.cpp). */
std::wstring capitals(std::wstring s)
{
    for (wchar_t &c : s)
        if (c >= L'a' && c <= L'z')
            c = (wchar_t)(c - L'a' + L'A');
    return s;
}

/* A wheel's dealer as the list shows it: the dealer add-on's name, the
 * shop's maker's, else addon.txt's word. */
std::wstring dealer_text(const files::Folder &f)
{
    if (f.kind != files::kWheel)
        return std::wstring();
    if (f.addonDealer >= 0 && f.addonDealer < (int)g.rows.size())  /* (its index in the list: folders()'s order) */
        return util::widen(g.rows[(size_t)f.addonDealer].f.name);
    if (f.gameDealer >= 0)
        return util::widen(files::kGameDealers[f.gameDealer].shown);
    return util::widen(f.dealer);
}

/* ---- the folders read ----------------------------------------------------------------- */

void read_rows()
{
    g.rows.clear();
    const std::vector<files::Folder> all = files::folders(g.ini);
    for (const files::Folder &f : all) {
        Row r;
        r.f = f;
        g.rows.push_back(std::move(r));
    }
    for (size_t i = 0; i < g.rows.size(); i++) {
        Row &r = g.rows[i];
        if (r.f.kind == files::kWheel) {
            r.shown = files::sold(all, all[i]);
            if (r.f.addonDealer >= 0)
                g.rows[(size_t)r.f.addonDealer].wheels.push_back(i);
        } else {
            r.shown = files::shown(all, all[i]);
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
        const bool race = !f.models[files::kRace].empty(), menu = !f.models[files::kMenu].empty();
        if (!f.on)
            r.note = tr(L"switched off");
        else if (f.kind == files::kWheel && !race && !menu)
            r.note = tr(L"no wheel_race\\{id} and wheel_menu\\{id} files: left out");
        else if (f.kind == files::kWheel && !race)
            r.note = tr(L"no wheel_race\\{id} file: left out");
        else if (f.kind == files::kWheel && !menu)
            r.note = tr(L"no wheel_menu\\{id} file: left out");
        else if (f.kind == files::kWheel && f.dealer.empty())
            r.note = tr(L"addon.txt names no Dealer: not sold");
        else if (f.kind == files::kWheel && f.addonDealer >= 0 && !g.rows[(size_t)f.addonDealer].f.on)
            r.note = tr(L"its dealer is switched off: not sold");
        else if (f.kind == files::kWheel && f.addonDealer < 0 && f.gameDealer < 0)
            r.note = trf(L"its Dealer \"%s\" is no wheel maker: not sold", util::widen(f.dealer).c_str());
        else if (f.kind == files::kDealer && f.sameAs >= 0)
            r.note = trf(L"left out: %s has the name \"%s\" too", g.rows[(size_t)f.sameAs].f.folder.c_str(),
                         util::widen(f.name).c_str());
        else if (f.kind == files::kDealer && r.wheels.empty())
            r.note = tr(L"no wheel add-on names it (addon.txt's Dealer): not shown");
        else if (f.kind == files::kDealer && !r.shown)
            r.note = tr(L"none of its wheels is in the game: not shown");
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
    const int s = g.sel[g.kind];
    return s >= 0 && s < (int)g.rows.size() ? &g.rows[(size_t)s] : nullptr;
}

std::wstring summary()
{
    if (g.rows.empty())
        return tr(L"No wheel add-ons yet: a folder in wheel_addons\\wheel or \\dealer is one.");
    int wheels = 0, sold = 0, dealers = 0, shown = 0;
    for (const Row &r : g.rows) {
        (r.f.kind == files::kWheel ? wheels : dealers)++;
        (r.f.kind == files::kWheel ? sold : shown) += r.shown ? 1 : 0;
    }
    return trf(L"%d wheels (%d sold in the shop), %d dealers (%d shown).", wheels, sold, dealers, shown);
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
    if (f.kind == files::kWheel) {
        line(trf(L"Wheel id: %s (its WHEEL row, its model files and its name in a garage)",
                 util::widen(f.id).c_str()));
        if (f.addonDealer >= 0)
            line(trf(L"Dealer: %s - the dealer add-on %s (its page %s)", util::widen(f.dealer).c_str(),
                     g.rows[(size_t)f.addonDealer].f.folder.c_str(),
                     util::widen(files::kDealerPagePrefix + g.rows[(size_t)f.addonDealer].f.id).c_str()));
        else if (f.gameDealer >= 0)
            line(trf(L"Dealer: %s - the shop's maker %s (its page %s)", util::widen(f.dealer).c_str(),
                     util::widen(files::kGameDealers[f.gameDealer].shown).c_str(),
                     util::widen(files::game_page(f.gameDealer)).c_str()));
        else
            line(trf(L"Dealer: %s", f.dealer.empty() ? tr(L"none") : util::widen(f.dealer).c_str()));
        line(L"");
        line(tr(L"Model files:"));
        for (int k = 0; k < files::kModelKinds; k++) {
            const std::wstring game = util::widen(std::string(files::kModelFolders[k].data) + "\\" + f.id);
            if (f.models[k].empty()) {
                line(L"    " + trf(L"%s\\{id}: missing (the game reads it as %s)", files::kModelFolders[k].folder,
                                   game.c_str()));
            } else {
                const size_t slash = f.models[k].find_last_of(L'\\');
                line(L"    " + trf(L"%s\\%s: %d bytes, read as %s", files::kModelFolders[k].folder,
                                   f.models[k].substr(slash + 1).c_str(), (int)f.modelSize[k], game.c_str()));
            }
        }
        for (const std::string &u : f.unused)
            line(L"    " + trf(L"%s: not read (a model file is named {id} or %s)", util::widen(u).c_str(),
                               util::widen(f.id).c_str()));
    } else {
        line(f.named ? trf(L"Name: %s", util::widen(f.name).c_str())
                     : trf(L"Name: %s (the folder's: addon.txt has no Name)", util::widen(f.name).c_str()));
        line(trf(L"Its page: %s", util::widen(files::kDealerPagePrefix + f.id).c_str()));
    }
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
    if (f.kind == files::kDealer) {
        line(L"");
        line(tr(L"Wheel add-ons that name it (addon.txt's Dealer):"));
        for (size_t w : r->wheels)
            line(L"    " + g.rows[w].f.folder + (g.rows[w].shown ? std::wstring() : L" - " + g.rows[w].note));
        if (r->wheels.empty())
            line(L"    " + std::wstring(tr(L"none")));
    }
    if (!r->note.empty()) {
        line(L"");
        line(trf(L"Note: %s", r->note.c_str()));
    }
    SetWindowTextW(g.details, t.c_str());
}

/* ---- the preview -------------------------------------------------------------------------- */

/* A wheel's maker's page while it is focused: the maker's own wheels (the
 * game's: grey), then the wheel add-ons it sells, in their folders' order
 * (this one among them, sold or not). */
preview::WheelPage wheel_page_of(size_t sel)
{
    const files::Folder &f = g.rows[sel].f;
    preview::WheelPage p;
    p.price = kWheelPrice;
    if (f.addonDealer >= 0)
        p.name = capitals(util::widen(g.rows[(size_t)f.addonDealer].f.name));
    else if (f.gameDealer >= 0)
        p.name = capitals(util::widen(files::kGameDealers[f.gameDealer].shown));
    else
        p.name = capitals(util::widen(f.dealer));
    if (f.addonDealer < 0 && f.gameDealer >= 0)
        for (int i = 0; i < files::kGameDealers[f.gameDealer].wheels; i++) {
            preview::ShopButton b;
            b.game = true;
            p.buttons.push_back(b);
        }
    for (size_t i = 0; i < g.rows.size(); i++) {
        const Row &o = g.rows[i];
        const bool same =
            i == sel || (o.f.kind == files::kWheel && o.shown &&
                         (f.addonDealer >= 0 ? o.f.addonDealer == f.addonDealer
                                             : f.gameDealer >= 0 && o.f.addonDealer < 0 && o.f.gameDealer == f.gameDealer));
        if (!same)
            continue;
        preview::ShopButton b;
        b.picture = o.f.pictures[files::kWheelPicture];
        b.focused = i == sel;
        p.buttons.push_back(b);
    }
    return p;
}

/* The shop's first screen while a dealer add-on's button is focused: the
 * nine makers (grey), then the dealer add-ons shown, in their folders'
 * order (this one among them, shown or not). */
preview::WheelMakers wheel_makers_of(size_t sel)
{
    const files::Folder &f = g.rows[sel].f;
    preview::WheelMakers s;
    s.logo = f.pictures[files::kDealerLogo];
    s.name = util::widen(f.name);
    for (int i = 0; i < files::kGameDealerCount; i++) {
        preview::ShopButton b;
        b.game = true;
        s.buttons.push_back(b);
    }
    for (size_t i = 0; i < g.rows.size(); i++) {
        const Row &o = g.rows[i];
        if (i != sel && !(o.f.kind == files::kDealer && o.shown))
            continue;
        preview::ShopButton b;
        b.picture = o.f.pictures[files::kDealerButton];
        b.focused = i == sel;
        s.buttons.push_back(b);
    }
    return s;
}

void place_right();

void make_preview()
{
    const Row *r = selected_row();
    std::wstring caption;
    if (r == nullptr) {
        g.image = preview::Image();
    } else if (r->f.kind == files::kWheel) {
        g.image = preview::wheel_page(wheel_page_of((size_t)g.sel[g.kind]));
        caption = tr(L"Its maker's page in the wheel shop while it is focused. Grey: the game's own wheels; the car "
                     L"and the shop's picture are left out.");
    } else {
        g.image = preview::wheel_makers(wheel_makers_of((size_t)g.sel[g.kind]));
        caption = tr(L"The wheel shop's first screen while its button is focused. Grey: the game's own makers; the "
                     L"shop's picture and banner are left out.");
    }
    SetWindowTextW(g.caption, caption.c_str());
    place_right();                          /* (the caption's lines, the details under them) */
    InvalidateRect(g.preview, nullptr, FALSE);
}

void enable_make();

void selection_changed()
{
    show_details();
    make_preview();
    enable_make();                          /* PC (2026-12-11, ROADMAP 154) */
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

/* A kind's list's columns: a wheel's Add-on, Dealer, Wheel id, Note; a
 * dealer's Add-on, Name, Wheels, Note. */
void columns(int kind)
{
    HWND list = g.lists[kind];
    RECT rc;
    GetClientRect(list, &rc);
    auto width_of = [list](const std::wstring &s) {
        return (int)SendMessageW(list, LVM_GETSTRINGWIDTHW, 0, (LPARAM)s.c_str());
    };
    int inside = (int)rc.right;
    if (!(GetWindowLongW(list, GWL_STYLE) & WS_VSCROLL))
        inside -= GetSystemMetricsForDpi(SM_CXVSCROLL, g.dpi);
    struct Col {
        const wchar_t *text;
        int width;
    };
    Col cols[4];
    if (kind == files::kWheel) {
        /* the dealer and the id as wide as their heading and values (within bounds); the rest shared */
        int dealer = width_of(tr(L"Dealer")), id = width_of(tr(L"Wheel id"));
        for (const Row &r : g.rows)
            if (r.f.kind == kind) {
                dealer = std::max(dealer, width_of(dealer_text(r.f)));
                id = std::max(id, width_of(util::widen(r.f.id)));
            }
        dealer = std::min(std::max(dealer + px(16), px(60)), px(140));
        id = std::min(std::max(id + px(16), px(80)), px(220));
        const int rest = std::max(0, inside - dealer - id);
        const int note = rest / 2, folder = rest - note;
        cols[0] = {N_(L"Add-on"), folder};
        cols[1] = {N_(L"Dealer"), dealer};
        cols[2] = {N_(L"Wheel id"), id};
        cols[3] = {N_(L"Note"), note};
    } else {
        const int wheels = std::max(width_of(tr(L"Wheels")), width_of(L"000")) + px(16);
        const int rest = std::max(0, inside - wheels);
        const int note = rest * 2 / 5, folder = (rest - note) / 2;
        const int name = rest - note - folder;
        cols[0] = {N_(L"Add-on"), folder};
        cols[1] = {N_(L"Name"), name};
        cols[2] = {N_(L"Wheels"), wheels};
        cols[3] = {N_(L"Note"), note};
    }
    for (int i = 0; i < 4; i++) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        col.fmt = LVCFMT_LEFT;
        col.pszText = const_cast<wchar_t *>(tr(cols[i].text));
        col.cx = cols[i].width;
        if (SendMessageW(list, LVM_SETCOLUMNWIDTH, (WPARAM)i, (LPARAM)col.cx) == FALSE)
            SendMessageW(list, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&col);
    }
}

/* A row selected in its kind's list (-1: none there). */
void select_row(int kind, int row)
{
    g.filling = true;
    HWND list = g.lists[kind];
    const int item = row >= 0 ? item_of(list, row) : -1;
    ListView_SetItemState(list, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    if (item >= 0) {
        ListView_SetItemState(list, item, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list, item, FALSE);
    }
    g.filling = false;
    g.sel[kind] = item >= 0 ? row : -1;
}

void fill(const std::wstring keepPath[files::kKinds])
{
    g.filling = true;
    int sel[files::kKinds] = {-1, -1}, first[files::kKinds] = {-1, -1};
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
            const std::wstring cols[] = {
                k == files::kWheel ? dealer_text(r.f) : util::widen(r.f.name),
                k == files::kWheel ? util::widen(r.f.id) : std::to_wstring(r.wheels.size()), r.note};
            for (int c = 0; c < 3; c++)
                ListView_SetItemText(list, at, c + 1, const_cast<wchar_t *>(cols[c].c_str()));
            if (first[k] < 0)
                first[k] = (int)i;
            if (_wcsicmp(r.f.path.c_str(), keepPath[k].c_str()) == 0)
                sel[k] = (int)i;
            n++;
        }
        SendMessageW(list, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(list, nullptr, TRUE);
    }
    g.filling = false;
    for (int k = 0; k < files::kKinds; k++)
        select_row(k, sel[k] >= 0 ? sel[k] : first[k]);
    selection_changed();
}

void refresh_rows(bool status)
{
    std::wstring keep[files::kKinds];
    for (int k = 0; k < files::kKinds; k++)
        if (g.sel[k] >= 0 && g.sel[k] < (int)g.rows.size())
            keep[k] = g.rows[(size_t)g.sel[k]].f.path;
    read_rows();
    for (int k = 0; k < files::kKinds; k++)
        columns(k);                         /* (the Dealer and Wheel id columns: their values' width) */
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
        /* the add-ons folder setting's (addon_folders.h) */
        dir = addon_folders::base(g.ini) + files::kFolder + L"\\" + files::kKindFolder[g.kind];
        util::make_folders(dir);
    }
    ShellExecuteW(GetAncestor(g.wnd, GA_ROOT), L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

/* The sub-tab `kind' shown: its list, its selection's preview and details. */
void show_kind(int kind)
{
    g.kind = kind;
    if (TabCtrl_GetCurSel(g.kinds) != kind)
        TabCtrl_SetCurSel(g.kinds, kind);
    for (int k = 0; k < files::kKinds; k++)
        ShowWindow(g.lists[k], k == kind ? SW_SHOW : SW_HIDE);
    selection_changed();
}

/* ---- Make wheel.png (PC 2026-12-11, ROADMAP 154) ----------------------------------------- */

std::wstring text_of(HWND c)
{
    const int n = GetWindowTextLengthW(c);
    std::wstring t((size_t)n + 1, L'\0');
    GetWindowTextW(c, &t[0], n + 1);
    t.resize((size_t)n);
    return t;
}

void set_number(HWND edit, int v) { SetWindowTextW(edit, std::to_wstring(v).c_str()); }

/* The row shown on the Wheels sub-tab alone; Make while a wheel is selected
 * and nothing is being drawn. */
void enable_make()
{
    const bool wheels = g.kind == files::kWheel, idle = g.making == 0;
    for (HWND c : {g.sizeLabel, g.size, g.picW, g.by, g.picH, g.make})
        ShowWindow(c, wheels ? SW_SHOWNA : SW_HIDE);
    const Row *r = selected_row();
    EnableWindow(g.make, wheels && idle && r != nullptr && r->f.kind == files::kWheel);
    EnableWindow(g.size, idle);
    EnableWindow(g.picW, idle);
    EnableWindow(g.picH, idle);
}

/* The size combo's row of a size: its multiple's, else Custom's (the last). */
int size_row(int w, int h)
{
    for (int i = 1; i <= kTimesMax; i++)
        if (w == picture_maker::kWheelW * i && h == picture_maker::kWheelH * i)
            return i - 1;
    return kTimesMax;
}

void size_changed(bool fromCombo)
{
    g.filling = true;
    if (fromCombo) {
        const int row = (int)SendMessageW(g.size, CB_GETCURSEL, 0, 0);
        if (row >= 0 && row < kTimesMax) {
            set_number(g.picW, picture_maker::kWheelW * (row + 1));
            set_number(g.picH, picture_maker::kWheelH * (row + 1));
        }
    } else {
        SendMessageW(g.size, CB_SETCURSEL,
                     (WPARAM)size_row(_wtoi(text_of(g.picW).c_str()), _wtoi(text_of(g.picH).c_str())), 0);
    }
    g.filling = false;
}

void make_wheel_picture()
{
    const Row *r = selected_row();
    if (r == nullptr || r->f.kind != files::kWheel || g.making != 0)
        return;
    const int w = _wtoi(text_of(g.picW).c_str()), h = _wtoi(text_of(g.picH).c_str());
    if (w < picture_maker::kSideMin || h < picture_maker::kSideMin || w > picture_maker::kSideMax ||
        h > picture_maker::kSideMax) {
        set_status(trf(L"A picture's width and height are %d to %d pixels.", picture_maker::kSideMin,
                       picture_maker::kSideMax));
        return;
    }
    const files::Folder f = r->f;           /* (a copy: the question below may read the rows again) */
    if (f.models[files::kMenu].empty()) {
        set_status(trf(L"%s has no wheel_menu\\{id} file: its picture is drawn from that model.", f.folder.c_str()));
        return;
    }
    if (g.maker == nullptr)
        g.maker = picture_maker::open(g.wnd, kMsgAnswer, g.ini);
    std::wstring why;
    if (!picture_maker::usable(g.maker, &why)) {
        set_status(why);
        return;
    }
    const wchar_t *name = files::kWheelPictures[files::kWheelPicture].file;
    const std::wstring target = f.path + L"\\" + name;
    if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) {
        const SIZE has = png_size(target);
        const std::wstring ask = has.cx > 0 ? trf(L"%s has a %s already (%d x %d).\n\nReplace it?", f.folder.c_str(), name,
                                                  (int)has.cx, (int)has.cy)
                                            : trf(L"%s has a %s already.\n\nReplace it?", f.folder.c_str(), name);
        if (MessageBoxW(GetAncestor(g.wnd, GA_ROOT), ask.c_str(), tr(L"Tools"), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) !=
            IDYES)
            return;
        /* the same add-on still selected, nothing drawn of it meanwhile */
        r = selected_row();
        if (r == nullptr || _wcsicmp(r->f.path.c_str(), f.path.c_str()) != 0 || g.making != 0)
            return;
    }
    picture_maker::Request q;
    q.kind = picture_maker::kPicture;
    q.serial = ++g.serial;
    q.style = picture_maker::kStyleWheel;
    q.wheel = f.id;
    q.wheelFile = f.models[files::kMenu];   /* (its own file: switched off or not, the game draws it) */
    q.width = w;
    q.height = h;
    q.name = kWorkFile;
    g.making = q.serial;
    g.makingFolder = f.folder;
    g.makingTarget = target;
    set_status(trf(L"Drawing %s (%d x %d)...", name, w, h));
    enable_make();
    picture_maker::ask(g.maker, q);
}

/* The picture drawn: into its add-on's folder. */
void made(const picture_maker::Answer &a)
{
    const std::wstring folder = g.makingFolder, target = g.makingTarget;
    g.making = 0;
    g.makingFolder.clear();
    g.makingTarget.clear();
    if (!a.ok) {
        if (!a.why.empty())
            set_status(a.why);
    } else if (!MoveFileExW(a.file.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
        const DWORD e = GetLastError();
        DeleteFileW(a.file.c_str());
        set_status(trf(L"%s could not be written: %s.", target.c_str(), util::system_error_text(e).c_str()));
    } else {
        refresh_rows(false);                /* (its picture, its note, the preview) */
        set_status(trf(L"%s written: %s, %d x %d.", folder.c_str(), files::kWheelPictures[files::kWheelPicture].file,
                       a.width, a.height));
    }
    enable_make();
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
    /* the hint as tall as its lines at this width */
    const int hintH = W > 2 * m ? text_height(g.hint, W - 2 * m, px(20)) : px(kHintH);
    put(g.hint, m, m, W - 2 * m, hintH);
    /* the add-ons folder row under the hint */
    const int folderY = m + hintH + gap;
    addon_folder_row::place(g.folderRow, m, folderY, W - 2 * m, 0, g.dpi);
    /* the sub-tabs: a row of tabs across (their pages' controls under it) */
    const int tabsY = folderY + addon_folder_row::height(g.dpi) + gap;
    RECT tr0 = {0, 0, std::max(1, W - 2 * m), px(200)};
    TabCtrl_AdjustRect(g.kinds, FALSE, &tr0);
    const int tabsH = std::max(px(22), (int)tr0.top);
    put(g.kinds, m, tabsY, W - 2 * m, tabsH);
    const int top = tabsY + tabsH + gap, bottom = H - m - px(kBtnH);
    put(g.status, m, bottom + px(6), W - 3 * m - px(kBtnW), px(20));
    put(g.folder, W - m - px(kBtnW), bottom, px(kBtnW), px(kBtnH));
    const int room = std::max(0, bottom - gap - top);
    /* the list on the left (the larger part) */
    const int inner = std::max(0, W - 2 * m - gap);
    const int leftW = std::min(inner, std::max(px(kLeftMinW), inner * 11 / 20)), rightW = std::max(0, inner - leftW);
    for (int k = 0; k < files::kKinds; k++) {
        put(g.lists[k], m, top, leftW, room);
        columns(k);
    }
    /* the preview on the right (the menus' 4:3), its caption, the details under them */
    g.right = {m + leftW + gap, top, m + leftW + gap + rightW, bottom - gap};
    g.previewH = std::max(0, std::min(rightW * 3 / 4, room * 3 / 5));
    place_right();
}

/* A static's or a button's text's width. */
int text_width(HWND c)
{
    const std::wstring t = text_of(c);
    SIZE s = {};
    HDC dc = GetDC(c);
    HGDIOBJ old = SelectObject(dc, g.font != nullptr ? (HGDIOBJ)g.font : GetStockObject(DEFAULT_GUI_FONT));
    GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &s);
    SelectObject(dc, old);
    ReleaseDC(c, dc);
    return (int)s.cx;
}

/* The preview, its caption as tall as its lines, the details in the rest -
 * PC (2026-12-11, ROADMAP 154): on the Wheels sub-tab above the row of Make
 * wheel.png (its size and the button): on one line when the column is wide
 * enough; else the label and the size list first, the numbers after them
 * when they fit there, the button on the next line (the numbers beside it
 * when they did not); the numbers and the button on lines of their own last.
 * The preview gives up height before the details go under about three
 * lines (the page at its least). */
void place_right()
{
    const RECT &r = g.right;
    const int w = (int)(r.right - r.left);
    auto put = [](HWND c, int x, int y, int cw, int ch) {
        SetWindowPos(c, nullptr, x, y, std::max(0, cw), std::max(0, ch), SWP_NOZORDER | SWP_NOACTIVATE);
    };
    const bool row = g.kind == files::kWheel && g.make != nullptr;
    const int rowH = px(kRowH), lineGap = px(6), comboMin = px(110), comboMax = px(150), numsW = px(2 * kNumW + 18);
    int labelW = 0, btnW = 0, lines = 0;
    enum { kOneLine, kNumbersFirst, kNumbersSecond, kThreeLines } shape = kOneLine;
    if (row) {
        labelW = text_width(g.sizeLabel) + px(8);
        btnW = text_width(g.make) + px(28);
        if (labelW + comboMin + px(6) + numsW + px(8) + btnW <= w)
            shape = kOneLine, lines = 1;
        else if (labelW + comboMin + px(6) + numsW <= w)
            shape = kNumbersFirst, lines = 2;
        else if (numsW + px(8) + btnW <= w)
            shape = kNumbersSecond, lines = 2;
        else
            shape = kThreeLines, lines = 3;
    }
    const int rowsH = row ? lines * rowH + (lines - 1) * lineGap + px(kGap) / 2 : 0;
    const int capH = text_height(g.caption, w, px(18));
    const int previewH =
        std::max(0, std::min(g.previewH, (int)(r.bottom - r.top) - px(4) - capH - px(kGap) - px(56) - rowsH));
    put(g.preview, r.left, r.top, w, previewH);
    const int capY = (int)r.top + previewH + px(4);
    put(g.caption, r.left, capY, w, capH);
    const int dy = capY + capH + px(kGap);
    int bottom = (int)r.bottom;
    if (row) {
        bottom = (int)r.bottom - lines * rowH - (lines - 1) * lineGap;
        const int y = bottom + px(kGap) / 2, line = rowH + lineGap;
        put(g.sizeLabel, r.left, y + px(4), labelW, rowH);
        const int room = shape == kOneLine        ? w - labelW - numsW - px(6) - px(8) - btnW
                         : shape == kNumbersFirst ? w - labelW - numsW - px(6)
                                                  : w - labelW;
        const int combo = std::max(px(80), std::min(comboMax, room));
        put(g.size, (int)r.left + labelW, y, combo, px(300));
        /* the numbers: after the size list, or on the next line (under the
         * list when the button still fits beside them) */
        int nx = (int)r.left + labelW + combo + px(6), ny = y;
        if (shape == kNumbersSecond || shape == kThreeLines) {
            nx = (int)r.left + labelW;
            if (nx + numsW > (int)r.right || (shape == kNumbersSecond && labelW + numsW + px(8) + btnW > w))
                nx = (int)r.left;
            ny = y + line;
        }
        put(g.picW, nx, ny, px(kNumW), rowH);
        put(g.by, nx + px(kNumW), ny + px(4), px(18), rowH);
        put(g.picH, nx + px(kNumW + 18), ny, px(kNumW), rowH);
        put(g.make, (int)r.right - btnW, y + (lines - 1) * line - px(1), btnW, rowH + px(2));
        bottom -= px(kGap) / 2;
    }
    put(g.details, r.left, dy, w, std::max(0, bottom - dy));
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD ex = 0)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g.wnd, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(g.wnd, GWLP_HINSTANCE), nullptr);
}

void create_controls()
{
    g.hint = make(WC_STATICW,
                  tr(L"This engine's wheel add-ons (its wheel_addons folder): Wheels are new wheels for the wheel "
                     L"shop, sold by one of its makers or a dealer add-on. Dealers are new wheel makers, each a "
                     L"button on the shop's first screen and a page of its wheels. You can inspect each addon's art "
                     L"and manage them here."),
                  SS_LEFT | SS_NOPREFIX, IDC_HINT);
    /* the sub-tabs: a row of tabs (the lists under it, not in it) */
    g.kinds = make(WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS, IDC_KINDS);
    const wchar_t *kinds[files::kKinds] = {tr(L"Wheels"), tr(L"Dealers")};
    for (int k = 0; k < files::kKinds; k++) {
        TCITEMW it = {};
        it.mask = TCIF_TEXT;
        it.pszText = const_cast<wchar_t *>(kinds[k]);
        TabCtrl_InsertItem(g.kinds, k, &it);
    }
    TabCtrl_SetCurSel(g.kinds, g.kind);
    for (int k = 0; k < files::kKinds; k++) {
        g.lists[k] = make(WC_LISTVIEWW, L"",
                          WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER, IDC_LIST0 + k,
                          WS_EX_CLIENTEDGE);
        ListView_SetExtendedListViewStyle(g.lists[k], LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES |
                                                          LVS_EX_LABELTIP);
        if (k != g.kind)
            ShowWindow(g.lists[k], SW_HIDE);
    }
    g.preview = make(kPreviewClass, L"", 0, IDC_PREVIEW);
    g.caption = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, IDC_CAPTION);
    g.details = make(WC_EDITW, L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, IDC_DETAILS,
                     WS_EX_CLIENTEDGE);
    g.status = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_STATUS);
    g.folder = make(WC_BUTTONW, tr(L"&Open folder"), WS_TABSTOP | BS_PUSHBUTTON, IDC_FOLDER);
    addon_folder_row::create(g.folderRow, g.wnd, g.ini, IDC_ADDONS_MODE, IDC_ADDONS_BROWSE);
    /* PC (2026-12-11, ROADMAP 154): Make wheel.png - its size (the discs'
     * 52 x 52 times 1 .. 8, or any) and the button */
    g.sizeLabel = make(WC_STATICW, tr(L"Size (width x height):"), SS_LEFT | SS_NOPREFIX, -1);
    g.size = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_PICSIZE);
    for (int i = 1; i <= kTimesMax; i++) {
        const int w = picture_maker::kWheelW * i, h = picture_maker::kWheelH * i;
        const std::wstring t = i == 1 ? trf(L"%d x %d (default)", w, h) : trf(L"%d x %d (%dx)", w, h, i);
        SendMessageW(g.size, CB_ADDSTRING, 0, (LPARAM)t.c_str());
    }
    SendMessageW(g.size, CB_ADDSTRING, 0, (LPARAM)tr(L"Custom"));
    SendMessageW(g.size, CB_SETCURSEL, (WPARAM)(kTimesFirst - 1), 0);
    g.picW = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_PICW, WS_EX_CLIENTEDGE);
    g.by = make(WC_STATICW, L"x", SS_CENTER | SS_NOPREFIX, -1);
    g.picH = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_PICH, WS_EX_CLIENTEDGE);
    SendMessageW(g.picW, EM_SETLIMITTEXT, 4, 0);
    SendMessageW(g.picH, EM_SETLIMITTEXT, 4, 0);
    g.filling = true;
    set_number(g.picW, picture_maker::kWheelW * kTimesFirst);
    set_number(g.picH, picture_maker::kWheelH * kTimesFirst);
    g.filling = false;
    g.make = make(WC_BUTTONW, tr(L"Make &wheel.png"), WS_TABSTOP | BS_PUSHBUTTON, IDC_MAKE);
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        layout();
        return 0;
    case WM_NOTIFY: {
        const NMHDR *n = reinterpret_cast<const NMHDR *>(lp);
        if (n->hwndFrom == g.kinds && n->code == TCN_SELCHANGE) {
            show_kind(std::max(0, std::min(files::kKinds - 1, TabCtrl_GetCurSel(g.kinds))));
            return 0;
        }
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
                g.sel[kind] = row;
                if (kind == g.kind)
                    selection_changed();
            } else if (((l->uNewState ^ l->uOldState) & LVIS_SELECTED) && row == g.sel[kind] &&
                       ListView_GetNextItem(n->hwndFrom, -1, LVNI_SELECTED) < 0) {
                g.sel[kind] = -1;           /* (clicked off it: nothing selected) */
                if (kind == g.kind)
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
        /* PC (2026-12-11, ROADMAP 154): Make wheel.png, its size */
        if (LOWORD(wp) == IDC_MAKE && HIWORD(wp) == BN_CLICKED)
            make_wheel_picture();
        else if (LOWORD(wp) == IDC_PICSIZE && HIWORD(wp) == CBN_SELCHANGE && !g.filling)
            size_changed(true);
        else if ((LOWORD(wp) == IDC_PICW || LOWORD(wp) == IDC_PICH) && HIWORD(wp) == EN_CHANGE && !g.filling)
            size_changed(false);
        /* the add-ons folder changed: its add-ons read */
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
    case kMsgAnswer: {                      /* PC (2026-12-11, ROADMAP 154): a picture drawn, or not */
        picture_maker::Answer *a = reinterpret_cast<picture_maker::Answer *>(lp);
        if (a->serial == g.making && g.making != 0)
            made(*a);
        delete a;
        return 0;
    }
    case kMsgAnswer + 1:
        g.state = (picture_maker::State)wp;
        if (g.making != 0 && g.state == picture_maker::kStarting)
            set_status(tr(L"Starting the game to draw the pictures (a few seconds)..."));
        return 0;
    case WM_DESTROY:
        picture_maker::close(g.maker);      /* PC (2026-12-11, ROADMAP 154): (its game ended, its work folder gone) */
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
    addon_folder_row::show(g.folderRow);    /* (another tab may have changed it) */
    refresh_rows(true);
    layout();
}

void dpi_changed(UINT dpi)
{
    if (g.wnd == nullptr)
        return;
    g.dpi = dpi;
    make_font();
    layout();
}

} // namespace wheel_addons_page
