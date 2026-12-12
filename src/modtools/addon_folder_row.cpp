/* addon_folder_row.cpp - the Mods window's add-ons folder row
 * (addon_folder_row.h).  No original: new PC code (2026-12-09). */
#include "modtools/addon_folder_row.h"

#include "launcher/util.h"
#include "platform/addon_folders.h"
#include "platform/ui_text.h"

#include <commctrl.h>

#include <algorithm>

namespace addon_folder_row {
namespace {

constexpr int kRowH = 24, kModeW = 190, kBrowseW = 100, kGap = 6;

int px(UINT dpi, int v) { return MulDiv(v, (int)dpi, 96); }

HWND make(HWND parent, const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD ex = 0)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, parent, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE), nullptr);
}

int text_width(HWND c)
{
    wchar_t t[200] = L"";
    GetWindowTextW(c, t, 200);
    SIZE s = {};
    HDC dc = GetDC(c);
    HGDIOBJ font = (HGDIOBJ)SendMessageW(c, WM_GETFONT, 0, 0);
    HGDIOBJ old = SelectObject(dc, font != nullptr ? font : GetStockObject(DEFAULT_GUI_FONT));
    GetTextExtentPoint32W(dc, t, (int)wcslen(t), &s);
    SelectObject(dc, old);
    ReleaseDC(c, dc);
    return s.cx;
}

bool is_folder(const std::wstring &p)
{
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

/* A folder picked made the one that holds the add-ons' folders: a car_addons
 * or dealer_addons folder its parent; no '\' at the end. */
std::wstring holder_of(std::wstring f, bool *moved)
{
    *moved = false;
    while (f.size() > 3 && (f.back() == L'\\' || f.back() == L'/'))
        f.pop_back();
    const size_t slash = f.find_last_of(L"\\/");
    const std::wstring last = slash == std::wstring::npos ? f : f.substr(slash + 1);
    if (slash != std::wstring::npos && (_wcsicmp(last.c_str(), L"car_addons") == 0 ||
                                        _wcsicmp(last.c_str(), L"dealer_addons") == 0)) {
        f = f.substr(0, slash);
        *moved = true;
    }
    return f;
}

/* A folder chosen in the folder dialog written as the setting; "" when none
 * was chosen. */
std::wstring ask(Row &r, std::wstring *message)
{
    std::wstring start = addon_folders::base(r.ini);
    if (!is_folder(start))
        start = addon_folders::ini_folder(r.ini);   /* (the folder set is gone: this engine's) */
    const std::wstring picked =
        util::choose_folder(GetAncestor(r.mode, GA_ROOT), tr(L"The folder with car_addons and dealer_addons"),
                            tr(L"Use this folder"), start);
    if (picked.empty())
        return std::wstring();
    bool moved = false;
    const std::wstring holder = holder_of(picked, &moved);
    const std::wstring own = addon_folders::ini_folder(r.ini);
    if (_wcsicmp(util::with_slash(holder).c_str(), own.c_str()) == 0) {
        addon_folders::set_custom(r.ini, std::wstring());   /* (this engine's own after all) */
        *message = tr(L"Add-ons folder: this engine's folder.");
        return holder;
    }
    if (!addon_folders::set_custom(r.ini, holder)) {
        *message = trf(L"gt3pc_engine.ini could not be written: %s.", util::system_error_text(GetLastError()).c_str());
        return std::wstring();
    }
    *message = trf(L"Add-ons folder: %s (its car_addons and dealer_addons; the game reads them at its next start).",
                   holder.c_str());
    if (moved)
        *message += L" " + std::wstring(tr(L"(The folder that holds the one picked.)"));
    return holder;
}

} // namespace

void create(Row &r, HWND parent, const std::wstring &ini, int idMode, int idBrowse)
{
    r.ini = ini;
    r.idMode = idMode;
    r.idBrowse = idBrowse;
    r.label = make(parent, WC_STATICW, tr(L"Add-ons folder:"), SS_LEFT | SS_NOPREFIX, -1);
    r.mode = make(parent, WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, idMode);
    SendMessageW(r.mode, CB_ADDSTRING, 0, (LPARAM)tr(L"This engine's folder"));
    SendMessageW(r.mode, CB_ADDSTRING, 0, (LPARAM)tr(L"Another folder"));
    r.path = make(parent, WC_EDITW, L"", ES_READONLY | ES_AUTOHSCROLL, -1, WS_EX_CLIENTEDGE);
    r.browse = make(parent, WC_BUTTONW, tr(L"&Browse..."), WS_TABSTOP | BS_PUSHBUTTON, idBrowse);
    show(r);
}

int height(UINT dpi) { return px(dpi, kRowH); }

void place(Row &r, int x, int y, int w, int labelW, UINT dpi)
{
    auto put = [](HWND c, int x, int y, int w, int h) {
        SetWindowPos(c, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    };
    const int label = labelW > 0 ? labelW : text_width(r.label) + px(dpi, 8);
    const int modeW = px(dpi, kModeW), browseW = px(dpi, kBrowseW), gap = px(dpi, kGap), h = px(dpi, kRowH);
    put(r.label, x, y + px(dpi, 4), label, h);
    put(r.mode, x + label, y, modeW, px(dpi, 200));
    const int pathX = x + label + modeW + gap;
    put(r.browse, x + w - browseW, y - px(dpi, 1), browseW, h + px(dpi, 2));
    put(r.path, pathX, y, std::max(0, x + w - browseW - gap - pathX), h);
}

void show(Row &r)
{
    const std::wstring custom = addon_folders::custom(r.ini);
    SendMessageW(r.mode, CB_SETCURSEL, custom.empty() ? 0 : 1, 0);
    std::wstring shown = addon_folders::base(r.ini);
    if (!custom.empty() && !is_folder(shown))
        shown += L"  " + std::wstring(tr(L"(no such folder)"));
    SetWindowTextW(r.path, shown.c_str());
}

bool command(Row &r, int id, int code, std::wstring *message)
{
    message->clear();
    const std::wstring before = addon_folders::base(r.ini);
    if (id == r.idMode && code == CBN_SELCHANGE) {
        const int row = (int)SendMessageW(r.mode, CB_GETCURSEL, 0, 0);
        if (row == 0) {
            if (!addon_folders::custom(r.ini).empty()) {
                if (addon_folders::set_custom(r.ini, std::wstring()))
                    *message = tr(L"Add-ons folder: this engine's folder.");
                else
                    *message = trf(L"gt3pc_engine.ini could not be written: %s.",
                                   util::system_error_text(GetLastError()).c_str());
            }
        } else if (addon_folders::custom(r.ini).empty()) {
            ask(r, message);                /* (none chosen: this engine's folder stays) */
        }
    } else if (id == r.idBrowse && code == BN_CLICKED) {
        ask(r, message);
    } else {
        return false;
    }
    show(r);
    return _wcsicmp(before.c_str(), addon_folders::base(r.ini).c_str()) != 0 || !message->empty();
}

std::wstring base(const Row &r) { return addon_folders::base(r.ini); }

} // namespace addon_folder_row
