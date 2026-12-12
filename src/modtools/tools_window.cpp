/* tools_window.cpp - the Tools window (tools_window.h).  No original: new PC
 * code (2026-12-02, ROADMAP 114).  PC (2026-12-08, ROADMAP 135): the Mods
 * window, the mod manager its first tab. */
#include "modtools/tools_window.h"

#include "launcher/mod_manager.h"           /* PC (2026-12-08, ROADMAP 135): the Mod folders page */
#include "modtools/addon_cars.h"            /* PC (2026-12-05, ROADMAP 121): the Add-on cars page */
#include "modtools/picture_packs.h"         /* PC (2026-12-06, ROADMAP 126): the Picture packs page */
#include "modtools/dealer_addons_page.h"    /* PC (2026-12-07, ROADMAP 128): the Dealer add-ons page */
#include "modtools/wheel_addons_page.h"     /* PC (2026-12-11, ROADMAP 153): the Wheel add-ons page */
#include "modtools/modscript_list.h"
#include "modtools/modscript_tool.h"
#include "modtools/style_editor.h"          /* PC (2026-12-09, ROADMAP 146): the picture style window */
#include "platform/ui_text.h"

#include <commctrl.h>

#include <algorithm>                        /* PC (2026-12-07, ROADMAP 130) */

namespace tools_window {
namespace {

constexpr const wchar_t *kClass = L"GT3LauncherTools";

/* Layout, in 96-DPI units. */
/* (PC 2026-12-07, ROADMAP 130: kH 640 before - the Add-on cars page's two
 * wheel rows, its list as high as before) */
/* (PC 2026-12-08, ROADMAP 131: kW 900 before - the Picture packs page's
 * dealer pictures' cars beside its packs) */
constexpr int kW = 1240, kH = 700, kM = 10, kBtnW = 120, kBtnH = 28;

enum : int { IDC_TABS = 3501 };
/* the pages' tabs.  (PC 2026-12-08, ROADMAP 135: Mod folders the first, the
 * others one on - Modscripts 0 before) */
constexpr int kModFolders = 0;              /* PC (2026-12-08, ROADMAP 135): the mod manager's */
constexpr int kModscripts = 1;
constexpr int kCompare = 2;
constexpr int kAddonCars = 3;               /* PC (2026-12-05, ROADMAP 121): the Add-on cars page's tab */
constexpr int kPicturePacks = 4;            /* PC (2026-12-06, ROADMAP 126): the Picture packs page's */
constexpr int kDealerAddons = 5;            /* PC (2026-12-07, ROADMAP 128): the Dealer add-ons page's */
constexpr int kWheelAddons = 6;             /* PC (2026-12-11, ROADMAP 153): the Wheel add-ons page's */
constexpr int kPages = 7;                   /* PC (2026-12-07, ROADMAP 128): 4 before; PC (2026-12-08, ROADMAP 135): 5;
                                               PC (2026-12-11, ROADMAP 153): 6 */

struct Tools {
    HWND wnd = nullptr, owner = nullptr, tabs = nullptr, close = nullptr;
    /* a tool a tab: Mod folders (PC 2026-12-08, ROADMAP 135), Modscripts (the list), Compare databases,
     * Add-on cars (PC 2026-12-05, ROADMAP 121), Picture packs (PC 2026-12-06, ROADMAP 126), Dealer
     * add-ons (PC 2026-12-07, ROADMAP 128), Wheel add-ons (PC 2026-12-11, ROADMAP 153) */
    HWND pages[kPages] = {};
    HFONT font = nullptr;
    UINT dpi = 96;
};

Tools g;

int px(int v) { return MulDiv(v, (int)g.dpi, 96); }

void make_font()
{
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    HFONT f = nullptr;
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, g.dpi))
        f = CreateFontIndirectW(&ncm.lfMessageFont);
    SendMessageW(g.tabs, WM_SETFONT, (WPARAM)f, TRUE);
    SendMessageW(g.close, WM_SETFONT, (WPARAM)f, TRUE);
    if (g.font != nullptr)
        DeleteObject(g.font);
    g.font = f;
}

void layout()
{
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int m = px(kM);
    const int bottom = rc.bottom - m - px(kBtnH);
    SetWindowPos(g.tabs, nullptr, m, m, rc.right - 2 * m, bottom - px(8) - m, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(g.close, nullptr, rc.right - m - px(kBtnW), bottom, px(kBtnW), px(kBtnH), SWP_NOZORDER | SWP_NOACTIVATE);
    /* the pages in the tabs' display area */
    RECT area;
    GetWindowRect(g.tabs, &area);
    MapWindowPoints(nullptr, g.wnd, (POINT *)&area, 2);
    TabCtrl_AdjustRect(g.tabs, FALSE, &area);
    for (HWND p : g.pages)
        if (p != nullptr)
            SetWindowPos(p, HWND_TOP, area.left, area.top, area.right - area.left, area.bottom - area.top,
                         SWP_NOACTIVATE);
}

void show_page(int i)
{
    for (int k = 0; k < (int)(sizeof(g.pages) / sizeof(g.pages[0])); k++)
        if (g.pages[k] != nullptr)
            ShowWindow(g.pages[k], k == i ? SW_SHOW : SW_HIDE);
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_NOTIFY: {
        const NMHDR *n = reinterpret_cast<const NMHDR *>(lp);
        if (n->hwndFrom == g.tabs && n->code == TCN_SELCHANGE) {
            const int page = TabCtrl_GetCurSel(g.tabs);
            if (page == kModFolders)
                mod_manager::activated();   /* PC (2026-12-08, ROADMAP 135): (a mod.txt edited meanwhile) */
            if (page == kModscripts)
                modscript_list::refresh();  /* (a modscript saved meanwhile, a switch flipped in the game) */
            if (page == kAddonCars)
                addon_cars::refresh();      /* PC (2026-12-05, ROADMAP 121): (a folder added, a modscript edited) */
            if (page == kPicturePacks)
                picture_packs::refresh();   /* PC (2026-12-06, ROADMAP 126): (a version installed, pictures made) */
            if (page == kDealerAddons)
                dealer_addons_page::refresh();  /* PC (2026-12-07, ROADMAP 128): (a folder added, addon.txt edited) */
            if (page == kWheelAddons)
                wheel_addons_page::refresh();   /* PC (2026-12-11, ROADMAP 153): the same */
            show_page(page);
            addon_cars::show(page == kAddonCars);   /* (its pictures are drawn while it is the page shown) */
            picture_packs::show(page == kPicturePacks);    /* PC (2026-12-08, ROADMAP 131): the same */
        }
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL) {           /* Close, Esc */
            DestroyWindow(h);
            return 0;
        }
        break;
    case WM_SIZE:
        layout();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE && TabCtrl_GetCurSel(g.tabs) == kModFolders)
            mod_manager::activated();       /* PC (2026-12-08, ROADMAP 135): as its own window's did */
        if (LOWORD(wp) != WA_INACTIVE && TabCtrl_GetCurSel(g.tabs) == kModscripts)
            modscript_list::refresh();      /* (the folder changed while away: a file added, edited) */
        if (LOWORD(wp) != WA_INACTIVE && TabCtrl_GetCurSel(g.tabs) == kAddonCars)
            addon_cars::refresh();          /* PC (2026-12-05, ROADMAP 121): the same */
        if (LOWORD(wp) != WA_INACTIVE && TabCtrl_GetCurSel(g.tabs) == kPicturePacks)
            picture_packs::refresh();       /* PC (2026-12-06, ROADMAP 126) */
        if (LOWORD(wp) != WA_INACTIVE && TabCtrl_GetCurSel(g.tabs) == kDealerAddons)
            dealer_addons_page::refresh();  /* PC (2026-12-07, ROADMAP 128) */
        if (LOWORD(wp) != WA_INACTIVE && TabCtrl_GetCurSel(g.tabs) == kWheelAddons)
            wheel_addons_page::refresh();   /* PC (2026-12-11, ROADMAP 153) */
        break;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = reinterpret_cast<MINMAXINFO *>(lp);
        /* PC (2026-12-05, ROADMAP 121): 640 x 480 before - the Add-on cars page's controls and its picture */
        mm->ptMinTrackSize.x = px(720);
        mm->ptMinTrackSize.y = px(620);
        /* PC (2026-12-07, ROADMAP 130): no lower than the Add-on cars page's
         * controls need (its wheel rows; at 620 its last button already ran
         * into its status line) - the window's frame and the tabs around the
         * page added - though never higher than the screen's work area */
        HWND page = g.pages[kAddonCars];
        if (page != nullptr && addon_cars::min_height() > 0) {
            RECT w, p;
            GetWindowRect(h, &w);
            GetWindowRect(page, &p);
            int need = addon_cars::min_height() + (w.bottom - w.top) - (p.bottom - p.top);
            MONITORINFO mi = {sizeof(mi)};
            if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi))
                need = std::min(need, (int)(mi.rcWork.bottom - mi.rcWork.top));
            mm->ptMinTrackSize.y = std::max(mm->ptMinTrackSize.y, (LONG)need);
        }
        /* PC (2026-12-08, ROADMAP 131): no narrower than the Picture packs
         * page's two columns need (the same frame added; the work area's
         * width at the most) */
        HWND packs = g.pages[kPicturePacks];
        if (packs != nullptr && picture_packs::min_width() > 0) {
            RECT w, p;
            GetWindowRect(h, &w);
            GetWindowRect(packs, &p);
            int need = picture_packs::min_width() + (w.right - w.left) - (p.right - p.left);
            MONITORINFO mi = {sizeof(mi)};
            if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi))
                need = std::min(need, (int)(mi.rcWork.right - mi.rcWork.left));
            mm->ptMinTrackSize.x = std::max(mm->ptMinTrackSize.x, (LONG)need);
        }
        return 0;
    }
    case WM_DPICHANGED: {
        g.dpi = HIWORD(wp);
        const RECT *r = reinterpret_cast<const RECT *>(lp);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        make_font();
        mod_manager::dpi_changed(g.dpi);    /* PC (2026-12-08, ROADMAP 135) */
        modscript_list::dpi_changed(g.dpi);
        modscript_tool::dpi_changed(g.dpi);
        addon_cars::dpi_changed(g.dpi);     /* PC (2026-12-05, ROADMAP 121) */
        picture_packs::dpi_changed(g.dpi);  /* PC (2026-12-06, ROADMAP 126) */
        dealer_addons_page::dpi_changed(g.dpi);     /* PC (2026-12-07, ROADMAP 128) */
        wheel_addons_page::dpi_changed(g.dpi);      /* PC (2026-12-11, ROADMAP 153) */
        layout();
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        if (g.font != nullptr)
            DeleteObject(g.font);
        if (g.owner != nullptr)
            SetForegroundWindow(g.owner);
        g = Tools();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

void open(HWND owner, const std::wstring &ini, const std::vector<std::wstring> &data, void (*changed)())
{
    if (g.wnd != nullptr) {
        mod_manager::set_data(data);        /* PC (2026-12-08, ROADMAP 135): (a version installed meanwhile) */
        ShowWindow(g.wnd, SW_RESTORE);
        SetForegroundWindow(g.wnd);
        return;
    }
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(owner, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.hIcon = (HICON)SendMessageW(owner, WM_GETICON, ICON_BIG, 0);
        wc.hIconSm = (HICON)SendMessageW(owner, WM_GETICON, ICON_SMALL, 0);
        wc.lpszClassName = kClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    g = Tools();
    g.owner = owner;
    g.dpi = GetDpiForWindow(owner);
    const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, ex = WS_EX_CONTROLPARENT;
    RECT r = {0, 0, px(kW), px(kH)};
    AdjustWindowRectExForDpi(&r, style, FALSE, ex, g.dpi);
    RECT o = {};
    GetWindowRect(owner, &o);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    int wx = o.left + ((o.right - o.left) - ww) / 2, wy = o.top + ((o.bottom - o.top) - wh) / 2;
    /* PC (2026-12-07, ROADMAP 130): kept on the owner's screen (its work
     * area: not under the taskbar) - a high DPI on a small screen */
    MONITORINFO mi = {sizeof(mi)};
    if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi)) {
        const RECT &a = mi.rcWork;
        ww = std::min(ww, (int)(a.right - a.left));
        wh = std::min(wh, (int)(a.bottom - a.top));
        wx = std::max((int)a.left, std::min(wx, (int)a.right - ww));
        wy = std::max((int)a.top, std::min(wy, (int)a.bottom - wh));
    }
    /* PC (2026-12-08, ROADMAP 135): titled Mods (Tools before) */
    g.wnd = CreateWindowExW(ex, kClass, tr(L"Mods"), style, wx, wy, ww, wh, owner, nullptr, inst, nullptr);
    if (g.wnd == nullptr)
        return;
    g.tabs = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS, 0, 0, 10, 10,
                             g.wnd, (HMENU)(INT_PTR)IDC_TABS, inst, nullptr);
    g.close = CreateWindowExW(0, WC_BUTTONW, tr(L"Close"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 10,
                              10, g.wnd, (HMENU)(INT_PTR)IDCANCEL, inst, nullptr);
    const wchar_t *tabs[kPages] = {tr(L"Mod folders"),   /* PC (2026-12-08, ROADMAP 135): the first */
                                   tr(L"Modscripts"), tr(L"Compare databases"), tr(L"Add-on cars"), tr(L"Picture packs"),
                                   tr(L"Dealer add-ons"),     /* PC (2026-12-07, ROADMAP 128) */
                                   tr(L"Wheel add-ons")};     /* PC (2026-12-11, ROADMAP 153): the last */
    for (int i = 0; i < kPages; i++) {
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<wchar_t *>(tabs[i]);
        TabCtrl_InsertItem(g.tabs, i, &item);
    }
    make_font();
    g.pages[kModFolders] = mod_manager::create(g.wnd, ini, data, changed);    /* PC (2026-12-08, ROADMAP 135) */
    g.pages[kModscripts] = modscript_list::create(g.wnd, ini);
    g.pages[kCompare] = modscript_tool::create(g.wnd, ini);
    g.pages[kAddonCars] = addon_cars::create(g.wnd, ini);  /* PC (2026-12-05, ROADMAP 121) */
    g.pages[kPicturePacks] = picture_packs::create(g.wnd, ini);    /* PC (2026-12-06, ROADMAP 126) */
    g.pages[kDealerAddons] = dealer_addons_page::create(g.wnd, ini);  /* PC (2026-12-07, ROADMAP 128) */
    g.pages[kWheelAddons] = wheel_addons_page::create(g.wnd, ini);    /* PC (2026-12-11, ROADMAP 153) */
    layout();
    show_page(kModFolders);
    ShowWindow(g.wnd, SW_SHOW);
    mod_manager::focus();                   /* PC (2026-12-08, ROADMAP 135): as the Mods window's own did */
}

bool is_open()
{
    return g.wnd != nullptr;
}

bool filter(MSG &m)
{
    /* PC (2026-12-09, ROADMAP 145): the picture style window (its own: Tab, Esc; ROADMAP 146: style_editor.h's,
     * the Add-on cars and Picture packs pages') */
    if (style_editor::filter(m))
        return true;
    if (g.wnd == nullptr || (m.hwnd != g.wnd && !IsChild(g.wnd, m.hwnd)))
        return false;
    /* PC (2026-12-08, ROADMAP 135): Tab and Esc in a page's multi-line box
     * (a read-only text: the Mod folders page's description, the Modscripts
     * page's detail ...) are the window's.  Under IsDialogMessage such a box
     * hands them to its parent as a dialog's: WM_NEXTDLGCTL, which a page (no
     * dialog) leaves alone - Tab stayed in the box - and WM_CLOSE, which
     * closed the page itself: its tab left empty (found by the ROADMAP 135
     * harness, the Modscripts page's since ROADMAP 114) */
    if (m.message == WM_KEYDOWN && (m.wParam == VK_TAB || m.wParam == VK_ESCAPE)) {
        wchar_t cls[16] = L"";
        GetClassNameW(m.hwnd, cls, 16);
        if (_wcsicmp(cls, WC_EDITW) == 0 && (GetWindowLongW(m.hwnd, GWL_STYLE) & ES_MULTILINE)) {
            if (m.wParam == VK_ESCAPE) {
                SendMessageW(g.wnd, WM_COMMAND, IDCANCEL, 0);   /* (Close's: as Esc anywhere else) */
            } else {
                HWND next = GetNextDlgTabItem(g.wnd, m.hwnd, GetKeyState(VK_SHIFT) < 0);
                if (next != nullptr)
                    SetFocus(next);
            }
            return true;
        }
    }
    return IsDialogMessageW(g.wnd, &m);
}

} // namespace tools_window
