/* modscript_list.cpp - the Tools window's Modscripts page (modscript_list.h).
 * No original: new PC code (2026-12-02, ROADMAP 114). */
#include "modtools/modscript_list.h"

#include "launcher/util.h"
#include "platform/modscript.h"
#include "platform/ui_text.h"

#include <commctrl.h>
#include <shellapi.h>

#include <algorithm>
#include <map>
#include <vector>

namespace modscript_list {
namespace {

constexpr const wchar_t *kClass = L"GT3LauncherModscriptList";
constexpr const wchar_t *kSection = L"ModScripts";     /* (the game's: game/app/pc_modscripts.h) */

/* Layout, in 96-DPI units. */
constexpr int kM = 10, kGap = 8, kHintH = 40, kBtnW = 150, kBtnH = 28, kDetailH = 170;
constexpr int kNumberW = 90, kNoteW = 170;

enum : int { IDC_HINT = 4101, IDC_LIST, IDC_DETAIL, IDC_STATUS, IDC_FOLDER };

/* A modscript as the list shows it. */
struct Entry {
    std::wstring name, path;
    bool on = false;
    int adds = 0, removes = 0, sets = 0;
    std::vector<std::string> head;          /* its first comment lines */
    std::vector<std::string> problems;      /* the lines not understood */
    std::vector<std::string> tables;        /* the tables it changes, in its order */
    ULONGLONG size = 0;
    FILETIME time = {};                     /* (the file as read: read again when it changes) */
};

struct Page {
    HWND wnd = nullptr, hint = nullptr, list = nullptr, detail = nullptr, status = nullptr, folder = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::wstring ini;
    std::vector<Entry> entries;             /* the list's rows, in the game's order (their names') */
    std::map<std::wstring, Entry> read;     /* the files read, by their names in lower case */
    bool filling = false;                   /* (the list being filled: its check boxes not taken) */
};

Page g;

int px(int v) { return MulDiv(v, (int)g.dpi, 96); }

std::wstring lower(std::wstring s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return (wchar_t)towlower(c); });
    return s;
}

void set_status(const std::wstring &t) { SetWindowTextW(g.status, t.c_str()); }

std::wstring summary()
{
    if (g.entries.empty())
        return tr(L"No modscripts yet: Compare databases saves one, or put one into the modscripts folder.");
    const int on = (int)std::count_if(g.entries.begin(), g.entries.end(), [](const Entry &e) { return e.on; });
    return trf(L"%d modscripts, %d switched on.", (int)g.entries.size(), on);
}

/* gt3pc_engine.ini (the ANSI code page's) can keep the name as its key. */
bool ini_can_keep(const std::wstring &s)
{
    BOOL lossy = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, s.c_str(), (int)s.size(), nullptr, 0, nullptr, &lossy);
    return !lossy;
}

bool switched_on(const std::wstring &name)
{
    wchar_t v[16] = L"";
    GetPrivateProfileStringW(kSection, name.c_str(), L"off", v, 16, g.ini.c_str());
    return _wcsicmp(v, L"on") == 0 || wcscmp(v, L"1") == 0;
}

/* A modscript file read: what it does, its head, its tables. */
Entry read_entry(const std::wstring &name, const std::wstring &path)
{
    Entry e;
    e.name = name;
    e.path = path;
    std::string text;
    modscript::read_text(path, &text);
    const modscript::Script s = modscript::parse(text, util::narrow(name));
    e.adds = s.adds();
    e.removes = s.removes();
    e.sets = s.sets();
    e.problems = s.problems;
    for (const modscript::Statement &st : s.statements)
        if (std::none_of(e.tables.begin(), e.tables.end(),
                         [&](const std::string &t) { return _stricmp(t.c_str(), st.table.c_str()) == 0; }))
            e.tables.push_back(st.table);
    /* the head: the comment lines it begins with */
    size_t at = text.size() >= 3 && (unsigned char)text[0] == 0xEF ? 3 : 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos) {
            if (!e.head.empty())
                e.head.push_back(std::string());
            continue;
        }
        if (line[first] != '#' && line[first] != ';')
            break;
        line.erase(0, first + 1);
        if (!line.empty() && line[0] == ' ')
            line.erase(0, 1);
        e.head.push_back(line);
    }
    while (!e.head.empty() && e.head.back().empty())
        e.head.pop_back();
    return e;
}

int selected()
{
    return ListView_GetNextItem(g.list, -1, LVNI_SELECTED);
}

void show_detail()
{
    const int i = selected();
    if (i < 0 || i >= (int)g.entries.size()) {
        SetWindowTextW(g.detail, L"");
        return;
    }
    const Entry &e = g.entries[(size_t)i];
    std::wstring t = e.path + L"\r\n";
    if (!e.head.empty()) {
        t += L"\r\n";
        for (const std::string &h : e.head)
            t += util::widen(h) + L"\r\n";
    }
    if (!e.tables.empty()) {
        std::wstring tables;
        for (const std::string &n : e.tables)
            tables += (tables.empty() ? L"" : L", ") + util::widen(n);
        t += L"\r\n" + trf(L"Tables: %s", tables.c_str()) + L"\r\n";
    }
    if (!e.problems.empty()) {
        t += L"\r\n" + std::wstring(tr(L"Lines not understood:")) + L"\r\n";
        for (const std::string &p : e.problems)
            t += util::widen(p) + L"\r\n";
    }
    SetWindowTextW(g.detail, t.c_str());
}

void fill(const std::wstring &keep)
{
    g.filling = true;
    SendMessageW(g.list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g.list);
    int sel = -1;
    for (size_t i = 0; i < g.entries.size(); i++) {
        const Entry &e = g.entries[i];
        LVITEMW it = {};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.pszText = const_cast<wchar_t *>(e.name.c_str());
        ListView_InsertItem(g.list, &it);
        ListView_SetCheckState(g.list, (int)i, e.on);
        const std::wstring cols[] = {std::to_wstring(e.adds), std::to_wstring(e.removes), std::to_wstring(e.sets),
                                     e.problems.empty()
                                         ? (e.adds + e.removes + e.sets == 0 ? std::wstring(tr(L"empty")) : std::wstring())
                                         : e.problems.size() == 1 ? std::wstring(tr(L"1 line not understood"))
                                                                  : trf(L"%d lines not understood", (int)e.problems.size())};
        for (int c = 0; c < 4; c++)
            ListView_SetItemText(g.list, (int)i, c + 1, const_cast<wchar_t *>(cols[c].c_str()));
        if (_wcsicmp(e.name.c_str(), keep.c_str()) == 0)
            sel = (int)i;
    }
    if (sel < 0 && !g.entries.empty())
        sel = 0;
    if (sel >= 0) {
        ListView_SetItemState(g.list, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(g.list, sel, FALSE);
    }
    SendMessageW(g.list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g.list, nullptr, TRUE);
    g.filling = false;
    show_detail();
}

/* Ticked or not: the switch written (the row's state put back when the
 * file's name cannot be a key of the ini). */
void switched(int i, bool on)
{
    Entry &e = g.entries[(size_t)i];
    if (on == e.on)
        return;
    if (!ini_can_keep(e.name)) {
        g.filling = true;
        ListView_SetCheckState(g.list, i, e.on);
        g.filling = false;
        set_status(tr(L"Its name has characters gt3pc_engine.ini cannot keep: rename the file to switch it."));
        return;
    }
    e.on = on;
    WritePrivateProfileStringW(kSection, e.name.c_str(), on ? L"on" : L"off", g.ini.c_str());
    set_status((on ? trf(L"%s switched on: the game builds it in at its next start.", e.name.c_str())
                   : trf(L"%s switched off: the game leaves it out at its next start.", e.name.c_str())) +
               L" " + summary());
}

void open_selected()
{
    const int i = selected();
    if (i >= 0 && i < (int)g.entries.size())
        ShellExecuteW(GetAncestor(g.wnd, GA_ROOT), L"open", g.entries[(size_t)i].path.c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
}

void open_folder()
{
    const std::wstring dir = modscript::folder(g.ini);
    util::make_folders(dir);
    ShellExecuteW(GetAncestor(g.wnd, GA_ROOT), L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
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

void columns()
{
    RECT rc;
    GetClientRect(g.list, &rc);
    const int number = px(kNumberW), note = px(kNoteW);
    const int name = std::max(px(140), (int)rc.right - 3 * number - note);
    const struct {
        const wchar_t *text;
        int width;
        bool right;
    } cols[] = {{N_(L"Modscript"), name, false},
                {N_(L"Rows added"), number, true},
                {N_(L"Rows removed"), number, true},
                {N_(L"Values"), number, true},
                {N_(L"Note"), note, false}};
    for (int i = 0; i < 5; i++) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        col.fmt = cols[i].right ? LVCFMT_RIGHT : LVCFMT_LEFT;
        col.pszText = const_cast<wchar_t *>(tr(cols[i].text));
        col.cx = cols[i].width;
        if (SendMessageW(g.list, LVM_SETCOLUMNWIDTH, (WPARAM)i, (LPARAM)col.cx) == FALSE)
            SendMessageW(g.list, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&col);
    }
}

void layout()
{
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int W = rc.right, H = rc.bottom, m = px(kM), gap = px(kGap);
    auto put = [](HWND c, int x, int y, int w, int h) { SetWindowPos(c, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE); };
    put(g.hint, m, m, W - 2 * m, px(kHintH));
    const int top = m + px(kHintH) + gap, bottom = H - m - px(kBtnH);
    const int listH = std::max(px(80), bottom - gap - px(kDetailH) - gap - top);
    put(g.list, m, top, W - 2 * m, listH);
    put(g.detail, m, top + listH + gap, W - 2 * m, px(kDetailH));
    put(g.status, m, bottom + px(6), W - 3 * m - px(kBtnW), px(20));
    put(g.folder, W - m - px(kBtnW), bottom, px(kBtnW), px(kBtnH));
    columns();
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD ex = 0)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g.wnd, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(g.wnd, GWLP_HINSTANCE), nullptr);
}

void create_controls()
{
    g.hint = make(WC_STATICW,
                  tr(L"This engine's parameter database modscripts (its modscripts folder). Modscripts edit the database safely "
                     L"without affecting the database files on disk, so you can always turn these back off without issues."),
                  SS_LEFT | SS_NOPREFIX, IDC_HINT);
    g.list = make(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                  IDC_LIST, WS_EX_CLIENTEDGE);
    SendMessageW(g.list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_CHECKBOXES);
    g.detail = make(WC_EDITW, L"", WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                    IDC_DETAIL, WS_EX_CLIENTEDGE);
    g.status = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_STATUS);
    g.folder = make(WC_BUTTONW, tr(L"&Open folder"), WS_TABSTOP | BS_PUSHBUTTON, IDC_FOLDER);
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        layout();
        return 0;
    case WM_NOTIFY: {
        const NMHDR *n = reinterpret_cast<const NMHDR *>(lp);
        if (n->hwndFrom != g.list)
            return 0;
        if (n->code == LVN_ITEMCHANGED) {
            const NMLISTVIEW *l = reinterpret_cast<const NMLISTVIEW *>(lp);
            if (!(l->uChanged & LVIF_STATE) || g.filling || l->iItem < 0 || l->iItem >= (int)g.entries.size())
                return 0;
            if ((l->uNewState ^ l->uOldState) & LVIS_STATEIMAGEMASK)
                switched(l->iItem, ListView_GetCheckState(g.list, l->iItem) != FALSE);
            if ((l->uNewState ^ l->uOldState) & LVIS_SELECTED)
                show_detail();
        } else if (n->code == NM_DBLCLK || n->code == NM_RETURN) {
            open_selected();
        }
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_FOLDER) {
            open_folder();
            return 0;
        }
        break;
    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == g.detail) {         /* (read-only sends this: a box like the list) */
            SetBkColor((HDC)wp, GetSysColor(COLOR_WINDOW));
            return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
        }
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case WM_DESTROY:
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
    const int sel = selected();
    const std::wstring keep = sel >= 0 && sel < (int)g.entries.size() ? g.entries[(size_t)sel].name : std::wstring();
    /* the folder's .txt files, each read again only when it changed */
    const std::wstring dir = modscript::folder(g.ini);
    std::vector<Entry> now;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((dir + L"*.txt").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            std::wstring name = fd.cFileName;
            name.erase(name.size() - 4);
            const ULONGLONG size = ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            auto it = g.read.find(lower(name));
            if (it == g.read.end() || it->second.size != size ||
                CompareFileTime(&it->second.time, &fd.ftLastWriteTime) != 0 || it->second.name != name) {
                Entry e = read_entry(name, dir + fd.cFileName);
                e.size = size;
                e.time = fd.ftLastWriteTime;
                it = g.read.insert_or_assign(lower(name), e).first;
            }
            Entry e = it->second;
            e.on = switched_on(name);
            now.push_back(e);
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    /* the game's order: the names' (modscript::load_on) */
    std::sort(now.begin(), now.end(), [](const Entry &a, const Entry &b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
    g.entries = std::move(now);
    fill(keep);
    set_status(summary());
}

void dpi_changed(UINT dpi)
{
    if (g.wnd == nullptr)
        return;
    g.dpi = dpi;
    make_font();
    layout();
}

} // namespace modscript_list
