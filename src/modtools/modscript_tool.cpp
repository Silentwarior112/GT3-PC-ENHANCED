/* modscript_tool.cpp - the Tools window's Compare databases page (modscript_tool.h).
 * No original: new PC code (2026-12-02, ROADMAP 114). */
#include "modtools/modscript_tool.h"

#include "modtools/db_compare.h"
#include "modtools/db_source.h"
#include "launcher/util.h"
#include "platform/modscript.h"
#include "platform/ui_text.h"

#include <commctrl.h>
#include <commdlg.h>

#include <algorithm>
#include <atomic>
#include <ctime>
#include <memory>
#include <set>
#include <thread>

namespace modscript_tool {
namespace {

constexpr const wchar_t *kClass = L"GT3LauncherModscriptTool";
constexpr UINT WM_COMPARED = WM_APP + 1;

/* Layout, in 96-DPI units. */
constexpr int kM = 10, kGap = 8, kRowH = 24, kLabelW = 120, kBtnW = 150, kBtnH = 28, kDetailH = 150;

enum : int {
    IDC_ORIG_LABEL = 4001,
    IDC_ORIG,
    IDC_MOD_LABEL,
    IDC_MOD,
    IDC_REGION_LABEL,
    IDC_REGION,
    IDC_COMPARE,
    IDC_FILTER_LABEL,
    IDC_FILTER,
    IDC_USES,
    IDC_LIST,
    IDC_DETAIL,
    IDC_STATUS,
    IDC_SAVE,
};

/* The four databases of a region (modscript::Database order). */
struct Part {
    modscript::Database db;
    std::string rel;
    std::string original, modded;           /* their bytes (empty: not compared) */
};

/* A comparison's result (the thread's, handed over whole). */
struct Compared {
    std::vector<Part> parts;
    db_compare::Result result;
    std::vector<std::wstring> problems;     /* a source's database that could not be read */
    std::wstring original, modded, region;  /* what was compared (for the modscript's head) */
    std::wstring moddedFolder;              /* (the file name offered for the whole difference) */
};

struct Page {
    HWND wnd = nullptr;
    HWND origLabel = nullptr, orig = nullptr, modLabel = nullptr, mod = nullptr, regionLabel = nullptr,
         region = nullptr, compare = nullptr, filterLabel = nullptr, filter = nullptr, uses = nullptr, list = nullptr,
         detail = nullptr, status = nullptr, save = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::wstring ini;
    std::vector<db_source::Source> sources;  /* the lists' entries (then "Choose a folder...") */
    std::vector<std::string> regions;        /* the region list's entries: paramdb_eu ... */
    std::unique_ptr<Compared> done;          /* the last comparison */
    std::vector<size_t> shown;               /* the list's rows: indexes into done->result.changes */
    std::atomic<bool> busy{false};
    std::thread worker;
};

Page g;

int px(int v) { return MulDiv(v, (int)g.dpi, 96); }

std::wstring w(const std::string &s) { return util::widen(s); }

std::wstring lower(std::wstring s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return (wchar_t)towlower(c); });
    return s;
}

void set_status(const std::wstring &t) { SetWindowTextW(g.status, t.c_str()); }

/* ---- the sources and regions ----------------------------------------------------------- */

const wchar_t *region_name(const std::string &r)
{
    return r == "paramdb_eu" ? tr(L"Europe") : r == "paramdb_us" ? tr(L"USA") : tr(L"Japan");
}

std::string config_of(const std::string &region)
{
    return region == "paramdb_eu" ? "product_eu" : "product";
}

void fill_sources(HWND combo, int select)
{
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (const db_source::Source &s : g.sources)
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)s.name.c_str());
    SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)tr(L"Choose a folder..."));
    SendMessageW(combo, CB_SETCURSEL, (WPARAM)select, 0);
}

int chosen(HWND combo)
{
    const int i = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
    return i >= 0 && i < (int)g.sources.size() ? i : -1;
}

/* The regions both chosen sources have (the modded one's when the original
 * is not chosen yet). */
void fill_regions()
{
    const int o = chosen(g.orig), m = chosen(g.mod);
    std::vector<std::string> have = m >= 0 ? db_source::regions(g.sources[(size_t)m]) : std::vector<std::string>();
    if (o >= 0) {
        const std::vector<std::string> a = db_source::regions(g.sources[(size_t)o]);
        have.erase(std::remove_if(have.begin(), have.end(),
                                  [&](const std::string &r) { return std::find(a.begin(), a.end(), r) == a.end(); }),
                   have.end());
    }
    const int was = (int)SendMessageW(g.region, CB_GETCURSEL, 0, 0);
    const std::string keep = was >= 0 && was < (int)g.regions.size() ? g.regions[(size_t)was] : std::string();
    g.regions = have;
    SendMessageW(g.region, CB_RESETCONTENT, 0, 0);
    int sel = 0;
    for (size_t i = 0; i < have.size(); i++) {
        const std::wstring t = std::wstring(region_name(have[i])) + L" - database\\" + w(have[i]) + L".sqlite3, gameconf\\" +
                               w(config_of(have[i])) + L".sqlite3";
        SendMessageW(g.region, CB_ADDSTRING, 0, (LPARAM)t.c_str());
        if (have[i] == keep)
            sel = (int)i;
    }
    SendMessageW(g.region, CB_SETCURSEL, have.empty() ? (WPARAM)-1 : (WPARAM)sel, 0);
}

/* "Choose a folder..." picked in `combo': a folder source added (and chosen
 * in it), else the choice before. */
void source_picked(HWND combo, int *last)
{
    const int i = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (i == (int)g.sources.size()) {
        const std::wstring f = util::choose_folder(g.wnd, tr(L"Choose a folder laid out as the game's data folder"),
                                                   tr(L"Choose"));
        if (f.empty()) {
            SendMessageW(combo, CB_SETCURSEL, (WPARAM)*last, 0);
            return;
        }
        g.sources.push_back(db_source::folder(f));
        const int o = chosen(g.orig), m = chosen(g.mod);
        fill_sources(g.orig, combo == g.orig ? (int)g.sources.size() - 1 : std::max(o, 0));
        fill_sources(g.mod, combo == g.mod ? (int)g.sources.size() - 1 : std::max(m, 0));
    }
    *last = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
    fill_regions();
}

/* ---- comparing ------------------------------------------------------------------------- */

void compare_thread(db_source::Source a, db_source::Source b, std::string region)
{
    std::unique_ptr<Compared> c(new Compared());
    c->original = a.name;
    c->modded = b.name;
    c->moddedFolder = b.folder.substr(b.folder.find_last_of(L"\\/") + 1);
    c->region = w(region) + L", " + w(config_of(region));
    const struct {
        modscript::Database db;
        std::string rel;
    } parts[] = {{modscript::Database::Region, "database/" + region + ".sqlite3"},
                 {modscript::Database::Common, "database/common.sqlite3"},
                 {modscript::Database::Product, "gameconf/" + config_of(region) + ".sqlite3"},
                 {modscript::Database::Texts, "text/realtime.sqlite3"}};
    for (const auto &p : parts) {
        Part part;
        part.db = p.db;
        part.rel = p.rel;
        std::wstring why;
        if (!db_source::read(b, p.rel, &part.modded, &why)) {
            if (!why.empty())
                c->problems.push_back(trf(L"the modded data's %s: %s", w(p.rel).c_str(), why.c_str()));
            continue;                       /* (the modded data does not change it) */
        }
        if (!db_source::read(a, p.rel, &part.original, &why)) {
            c->problems.push_back(why.empty() ? trf(L"the original has no %s: not compared", w(p.rel).c_str())
                                              : trf(L"the original's %s: %s", w(p.rel).c_str(), why.c_str()));
            continue;
        }
        std::string error;
        if (!db_compare::compare(part.original, part.modded, p.db, &c->result, &error)) {
            c->problems.push_back(trf(L"%s: %s", w(p.rel).c_str(), w(error).c_str()));
            continue;
        }
        c->parts.push_back(std::move(part));
    }
    Compared *raw = c.release();
    if (!PostMessageW(g.wnd, WM_COMPARED, 0, (LPARAM)raw))
        delete raw;
}

void start_compare()
{
    const int o = chosen(g.orig), m = chosen(g.mod), r = (int)SendMessageW(g.region, CB_GETCURSEL, 0, 0);
    if (g.busy.load())
        return;
    if (o < 0 || m < 0 || r < 0 || r >= (int)g.regions.size()) {
        set_status(tr(L"Choose the original, the modded data and a region both have."));
        return;
    }
    if (g.worker.joinable())
        g.worker.join();
    g.busy = true;
    EnableWindow(g.compare, FALSE);
    EnableWindow(g.save, FALSE);
    set_status(tr(L"Comparing..."));
    SetCursor(LoadCursorW(nullptr, IDC_APPSTARTING));
    g.worker = std::thread(compare_thread, g.sources[(size_t)o], g.sources[(size_t)m], g.regions[(size_t)r]);
}

/* ---- the list ---------------------------------------------------------------------------- */

const db_compare::Change &change_at(size_t row) { return g.done->result.changes[g.shown[row]]; }

std::wstring change_kind(const db_compare::Change &c)
{
    switch (c.op) {
    case modscript::Op::Add: return tr(L"added");
    case modscript::Op::Remove: return tr(L"removed");
    default: return tr(L"changed");
    }
}

/* A value shown in the list: its text, bytes as hex, cut when long. */
std::wstring shown_value(const modscript::Cell &c, const std::string &text)
{
    std::wstring v = w(c.bytes ? std::string("x'..'") : text);
    if (v.size() > 40)
        v = v.substr(0, 39) + L"\x2026";
    return v;
}

std::wstring change_values(const db_compare::Change &c)
{
    if (c.op == modscript::Op::Remove)
        return std::wstring();
    if (c.op == modscript::Op::Add) {
        int n = 0;
        std::wstring after;
        for (const modscript::Cell &cell : c.cells)
            if (cell.column == "After")
                after = cell.value.empty() ? std::wstring(tr(L"first")) : w(cell.value);
            else
                n++;
        std::wstring s = n == 1 ? std::wstring(tr(L"1 value")) : trf(L"%d values", n);
        if (!after.empty())
            s += L"; " + trf(L"after %s", after.c_str());
        return s;
    }
    std::wstring s;
    for (size_t i = 0; i < c.cells.size() && i < 4; i++) {
        if (!s.empty())
            s += L"; ";
        s += w(c.cells[i].column) + L": " + shown_value(c.cells[i], i < c.before.size() ? c.before[i] : std::string()) +
             L" \x2192 " + shown_value(c.cells[i], c.cells[i].value);
    }
    if (c.cells.size() > 4)
        s += L"; \x2026";
    return s;
}

/* The rows shown: the filter's, with the rows they use when asked. */
void refilter()
{
    g.shown.clear();
    if (g.done == nullptr) {
        ListView_SetItemCountEx(g.list, 0, 0);
        return;
    }
    wchar_t buf[256] = L"";
    GetWindowTextW(g.filter, buf, 256);
    const std::string text = util::narrow(lower(buf));
    const std::vector<db_compare::Change> &all = g.done->result.changes;
    std::vector<bool> picked(all.size(), false);
    auto low = [](std::string s) {
        for (char &ch : s)
            if (ch >= 'A' && ch <= 'Z')
                ch = (char)(ch - 'A' + 'a');
        return s;
    };
    for (size_t i = 0; i < all.size(); i++)
        picked[i] = text.empty() || low(all[i].row).find(text) != std::string::npos ||
                    low(all[i].table).find(text) != std::string::npos;
    if (!text.empty() && SendMessageW(g.uses, BM_GETCHECK, 0, 0) == BST_CHECKED)
        db_compare::with_uses(all, &picked);
    for (size_t i = 0; i < all.size(); i++)
        if (picked[i])
            g.shown.push_back(i);
    ListView_SetItemCountEx(g.list, (int)g.shown.size(), 0);
    InvalidateRect(g.list, nullptr, FALSE);
    int adds = 0, removes = 0, sets = 0;
    for (size_t i : g.shown)
        (all[i].op == modscript::Op::Add ? adds : all[i].op == modscript::Op::Remove ? removes : sets)++;
    set_status(trf(L"%d of %d differences shown: %d rows added, %d removed, %d with values changed.", (int)g.shown.size(),
                   (int)all.size(), adds, removes, sets));
    EnableWindow(g.save, !g.shown.empty());
}

/* The selected row as its modscript lines (a set: each value's original
 * after it); nothing selected: what was not compared. */
void show_detail()
{
    const int sel = ListView_GetNextItem(g.list, -1, LVNI_SELECTED);
    std::wstring t;
    if (g.done != nullptr && sel >= 0 && sel < (int)g.shown.size()) {
        const db_compare::Change &c = change_at((size_t)sel);
        const std::string text = modscript::format(db_compare::statements({&c}), {});
        if (c.op == modscript::Op::Set) {
            size_t at = 0;
            for (size_t i = 0; i < c.cells.size(); i++) {
                const size_t end = text.find("\r\n", at);
                if (end == std::string::npos)
                    break;
                t += w(text.substr(at, end - at)) + L"      # " +
                     trf(L"the original: %s", w(i < c.before.size() ? c.before[i] : std::string()).c_str()) + L"\r\n";
                at = end + 2;
            }
        } else {
            t = w(text);
        }
    } else if (g.done != nullptr) {
        for (const std::wstring &p : g.done->problems)
            t += p + L"\r\n";
        for (const std::string &n : g.done->result.notes)
            t += w(n) + L"\r\n";
    }
    SetWindowTextW(g.detail, t.c_str());
}

void compared(Compared *c)
{
    if (g.worker.joinable())
        g.worker.join();
    g.busy = false;
    g.done.reset(c);
    EnableWindow(g.compare, TRUE);
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    ListView_SetItemState(g.list, -1, 0, LVIS_SELECTED);
    refilter();
    show_detail();
    if (g.done->parts.empty())
        set_status(tr(L"Nothing compared: the sources have none of the region's databases (see below)."));
}

/* ---- saving --------------------------------------------------------------------------------- */

/* A file name of `s' (no characters Windows refuses). */
std::wstring file_name(std::wstring s)
{
    for (wchar_t &c : s)
        if (wcschr(L"\\/:*?\"<>|", c) != nullptr || c < 32)
            c = L'_';
    while (!s.empty() && (s.back() == L' ' || s.back() == L'.'))
        s.pop_back();
    return s.empty() ? std::wstring(L"modscript") : s;
}

/* The shown rows checked against what they were made of: the original with
 * them must have each of these rows as the modded data has it (a list's
 * place aside, when a part of it is taken), and the rows they name must be
 * in one of the two (or be missing from the modded data too).  The
 * findings, as lines. */
std::vector<std::wstring> check(const std::vector<modscript::Statement> &statements)
{
    std::vector<std::wstring> out;
    modscript::Script script;
    script.name = "check";
    script.statements = statements;
    std::set<std::pair<std::string, std::string>> rows;
    for (const modscript::Statement &s : statements)
        rows.insert({util::narrow(lower(w(s.table))), s.row});
    for (const Part &p : g.done->parts) {
        std::string applied = p.original, error;
        std::vector<modscript::Applied> report;
        if (!modscript::apply_bytes(&applied, p.db, {script}, modscript::Scope::All, &report, nullptr, &error)) {
            out.push_back(trf(L"%s: %s", w(p.rel).c_str(), w(error).c_str()));
            continue;
        }
        for (const modscript::Applied &a : report)
            for (const std::string &n : a.notes)
                out.push_back(w(p.rel) + L": " + w(n));
        db_compare::Result again;
        db_compare::compare(applied, p.modded, p.db, &again, &error);
        for (const db_compare::Change &c : again.changes) {
            if (!rows.count({util::narrow(lower(w(c.table))), c.row}))
                continue;
            /* (a list's row put at its group's end, its After not taken: its place only) */
            bool placeOnly = c.op == modscript::Op::Add;
            for (const modscript::Cell &cell : c.cells)
                placeOnly = placeOnly && cell.column == "After";
            if (!placeOnly)
                out.push_back(trf(L"%s %s: still differs from the modded data", w(c.table).c_str(), w(c.row).c_str()));
        }
        if (p.db == modscript::Database::Region) {
            /* (a name the modded data lacks too is the mod's own, not the modscript's) */
            const std::vector<std::string> modded = db_compare::missing_rows(p.modded, statements);
            const std::set<std::string> theirs(modded.begin(), modded.end());
            for (const std::string &m : db_compare::missing_rows(applied, statements))
                if (!theirs.count(m))
                    out.push_back(trf(L"%s: no such row in the original or the modscript", w(m).c_str()));
        }
    }
    return out;
}

void save()
{
    if (g.done == nullptr || g.shown.empty())
        return;
    /* the statements: the databases in their order, each change's */
    std::vector<const db_compare::Change *> picked;
    for (size_t i : g.shown)
        picked.push_back(&g.done->result.changes[i]);
    std::stable_sort(picked.begin(), picked.end(),
                     [](const db_compare::Change *a, const db_compare::Change *b) { return (int)a->db < (int)b->db; });
    const std::vector<modscript::Statement> statements = db_compare::statements(picked);
    wchar_t filterText[256] = L"";
    GetWindowTextW(g.filter, filterText, 256);
    /* where: the engine's modscripts\ (made when missing) */
    const std::wstring dir = modscript::folder(g.ini);
    util::make_folders(dir);
    wchar_t file[MAX_PATH];
    wcsncpy(file, file_name(filterText[0] != 0 ? std::wstring(filterText) : g.done->moddedFolder).c_str(), MAX_PATH - 5);
    file[MAX_PATH - 5] = 0;
    OPENFILENAMEW of = {};
    of.lStructSize = sizeof(of);
    of.hwndOwner = GetAncestor(g.wnd, GA_ROOT);
    const std::wstring types = std::wstring(tr(L"Modscripts")) + L" (*.txt)" + L'\0' + L"*.txt" + L'\0';
    of.lpstrFilter = types.c_str();
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrInitialDir = dir.c_str();
    of.lpstrDefExt = L"txt";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&of))
        return;
    /* the head: what it was made of (names, no paths) */
    time_t now = time(nullptr);
    char date[32];
    strftime(date, sizeof(date), "%Y-%m-%d", localtime(&now));
    /* PC (2026-12-08, ROADMAP 135): the Mods window's tabs named (Mods >
     * Tools... and the Tools window before) */
    std::vector<std::string> head = {
        "GT3 PC modscript, made by the launcher's modscript tool (Mods > Compare databases) on " + std::string(date),
        "original: " + util::narrow(g.done->original), "modded:   " + util::narrow(g.done->modded),
        "region:   " + util::narrow(g.done->region)};
    if (filterText[0] != 0)
        head.push_back("shown:    \"" + util::narrow(filterText) + "\"" +
                       (SendMessageW(g.uses, BM_GETCHECK, 0, 0) == BST_CHECKED ? " with the rows they use" : ""));
    head.push_back("");
    head.push_back("Switched on in the launcher's Mods window (Modscripts), the game's live editor (Ctrl+F2, Ctrl+M) or");
    head.push_back("gt3pc_engine.ini [ModScripts] <this file's name>=on; its rows are built into the game's tables at the");
    head.push_back("start (docs/database.md, Modscripts).");
    const std::string text = modscript::format(statements, head);
    HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD put = 0;
    const bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, text.data(), (DWORD)text.size(), &put, nullptr) &&
                    put == (DWORD)text.size();
    if (f != INVALID_HANDLE_VALUE)
        CloseHandle(f);
    if (!ok) {
        MessageBoxW(GetAncestor(g.wnd, GA_ROOT), trf(L"%s could not be written.", file).c_str(), tr(L"Tools"),
                    MB_OK | MB_ICONWARNING);
        return;
    }
    int adds = 0, removes = 0, sets = 0;
    for (const modscript::Statement &s : statements)
        (s.op == modscript::Op::Add ? adds : s.op == modscript::Op::Remove ? removes : sets)++;
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    const std::vector<std::wstring> findings = check(statements);
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
    std::wstring msg = trf(L"Saved %s: %d rows added, %d removed, %d values.", file, adds, removes, sets) + L"\n\n";
    if (findings.empty()) {
        msg += tr(L"Checked: the original with this modscript has these rows as the modded data has them, and every row "
                  L"they name is there.");
    } else {
        msg += trf(L"Checked: %d findings:", (int)findings.size()) + L"\n";
        for (size_t i = 0; i < findings.size() && i < 12; i++)
            msg += findings[i] + L"\n";
        if (findings.size() > 12)
            msg += trf(L"and %d more.", (int)findings.size() - 12);
    }
    msg += L"\n\n" + std::wstring(tr(L"It is switched off: tick it on the Modscripts tab to switch it on."));
    MessageBoxW(GetAncestor(g.wnd, GA_ROOT), msg.c_str(), tr(L"Tools"),
                MB_OK | (findings.empty() ? MB_ICONINFORMATION : MB_ICONWARNING));
    set_status(trf(L"Saved %s.", file));
}

/* ---- the window ---------------------------------------------------------------------------- */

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
    const int table = px(130), row = px(220), kind = px(80);
    const int values = std::max(px(120), (int)rc.right - table - row - kind - GetSystemMetrics(SM_CXVSCROLL));
    const struct {
        const wchar_t *name;
        int width;
    } cols[] = {{N_(L"Table"), table}, {N_(L"Row"), row}, {N_(L"Change"), kind}, {N_(L"Values"), values}};
    for (int i = 0; i < 4; i++) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = const_cast<wchar_t *>(tr(cols[i].name));
        col.cx = cols[i].width;
        if (SendMessageW(g.list, LVM_SETCOLUMNWIDTH, (WPARAM)i, (LPARAM)col.cx) == FALSE)
            SendMessageW(g.list, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&col);
    }
}

void layout()
{
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int W = rc.right, H = rc.bottom, m = px(kM), gap = px(kGap), rowH = px(kRowH), label = px(kLabelW);
    auto put = [](HWND c, int x, int y, int w, int h) { SetWindowPos(c, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE); };
    const int field = W - 2 * m - label - gap - px(kBtnW) - gap;
    int y = m;
    put(g.origLabel, m, y + px(4), label, rowH);
    put(g.orig, m + label, y, field, px(300));
    y += rowH + gap;
    put(g.modLabel, m, y + px(4), label, rowH);
    put(g.mod, m + label, y, field, px(300));
    y += rowH + gap;
    put(g.regionLabel, m, y + px(4), label, rowH);
    put(g.region, m + label, y, field, px(200));
    put(g.compare, W - m - px(kBtnW), y - px(2), px(kBtnW), px(kBtnH));
    y += rowH + gap + px(4);
    put(g.filterLabel, m, y + px(4), label, rowH);
    put(g.filter, m + label, y, field / 2, px(22));
    put(g.uses, m + label + field / 2 + gap, y, field - field / 2 - gap + px(kBtnW), rowH);
    y += rowH + gap;
    const int bottom = H - m - px(kBtnH);
    const int listH = std::max(px(80), bottom - gap - px(kDetailH) - gap - y);
    put(g.list, m, y, W - 2 * m, listH);
    put(g.detail, m, y + listH + gap, W - 2 * m, px(kDetailH));
    put(g.status, m, bottom + px(6), W - 3 * m - px(kBtnW), px(20));
    put(g.save, W - m - px(kBtnW), bottom, px(kBtnW), px(kBtnH));
    columns();
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD ex = 0)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g.wnd, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(g.wnd, GWLP_HINSTANCE), nullptr);
}

void create_controls()
{
    g.origLabel = make(WC_STATICW, tr(L"Original:"), SS_LEFT | SS_NOPREFIX, IDC_ORIG_LABEL);
    g.orig = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_ORIG);
    g.modLabel = make(WC_STATICW, tr(L"Modded:"), SS_LEFT | SS_NOPREFIX, IDC_MOD_LABEL);
    g.mod = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_MOD);
    g.regionLabel = make(WC_STATICW, tr(L"Region:"), SS_LEFT | SS_NOPREFIX, IDC_REGION_LABEL);
    g.region = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_REGION);
    g.compare = make(WC_BUTTONW, tr(L"&Compare"), WS_TABSTOP | BS_PUSHBUTTON, IDC_COMPARE);
    g.filterLabel = make(WC_STATICW, tr(L"Show:"), SS_LEFT | SS_NOPREFIX, IDC_FILTER_LABEL);
    g.filter = make(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, IDC_FILTER, WS_EX_CLIENTEDGE);
    SendMessageW(g.filter, EM_SETCUEBANNER, TRUE, (LPARAM)tr(L"a table or row name (a car's label: its rows)"));
    g.uses = make(WC_BUTTONW, tr(L"With the rows they &use"), WS_TABSTOP | BS_AUTOCHECKBOX, IDC_USES);
    SendMessageW(g.uses, BM_SETCHECK, BST_CHECKED, 0);
    g.list = make(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_OWNERDATA,
                  IDC_LIST, WS_EX_CLIENTEDGE);
    SendMessageW(g.list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    g.detail = make(WC_EDITW, L"", WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                    IDC_DETAIL, WS_EX_CLIENTEDGE);
    g.status = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_STATUS);
    g.save = make(WC_BUTTONW, tr(L"&Save as modscript..."), WS_TABSTOP | BS_PUSHBUTTON, IDC_SAVE);
    EnableWindow(g.save, FALSE);
}

int g_lastOrig = 0, g_lastMod = 0;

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
        if (n->code == LVN_GETDISPINFOW) {
            NMLVDISPINFOW *d = reinterpret_cast<NMLVDISPINFOW *>(lp);
            if ((d->item.mask & LVIF_TEXT) && g.done != nullptr && d->item.iItem >= 0 &&
                d->item.iItem < (int)g.shown.size()) {
                const db_compare::Change &c = change_at((size_t)d->item.iItem);
                std::wstring t = d->item.iSubItem == 0 ? w(c.table)
                                 : d->item.iSubItem == 1 ? w(c.row)
                                 : d->item.iSubItem == 2 ? change_kind(c)
                                                         : change_values(c);
                lstrcpynW(d->item.pszText, t.c_str(), d->item.cchTextMax);
            }
        } else if (n->code == LVN_ITEMCHANGED) {
            const NMLISTVIEW *l = reinterpret_cast<const NMLISTVIEW *>(lp);
            if ((l->uChanged & LVIF_STATE) && ((l->uNewState ^ l->uOldState) & LVIS_SELECTED))
                show_detail();
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_ORIG:
            if (HIWORD(wp) == CBN_SELCHANGE)
                source_picked(g.orig, &g_lastOrig);
            return 0;
        case IDC_MOD:
            if (HIWORD(wp) == CBN_SELCHANGE)
                source_picked(g.mod, &g_lastMod);
            return 0;
        case IDC_COMPARE:
            start_compare();
            return 0;
        case IDC_FILTER:
            if (HIWORD(wp) == EN_CHANGE) {
                refilter();
                show_detail();
            }
            return 0;
        case IDC_USES:
            refilter();
            show_detail();
            return 0;
        case IDC_SAVE:
            save();
            return 0;
        }
        break;
    case WM_COMPARED:
        compared(reinterpret_cast<Compared *>(lp));
        return 0;
    case WM_SETCURSOR:
        if (g.busy.load() && LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, IDC_APPSTARTING));
            return TRUE;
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
        if (g.worker.joinable())
            g.worker.join();                /* (its result's message goes nowhere: freed below) */
        {
            MSG m;
            while (PeekMessageW(&m, h, WM_COMPARED, WM_COMPARED, PM_REMOVE))
                delete reinterpret_cast<Compared *>(m.lParam);
        }
        if (g.font != nullptr)
            DeleteObject(g.font);
        g.font = nullptr;
        g.wnd = nullptr;
        g.done.reset();
        g.shown.clear();
        g.sources.clear();
        g.busy = false;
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
    g.ini = ini;
    g.dpi = GetDpiForWindow(parent);
    g.wnd = CreateWindowExW(WS_EX_CONTROLPARENT, kClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, parent,
                            nullptr, inst, nullptr);
    if (g.wnd == nullptr)
        return nullptr;
    create_controls();
    make_font();
    g.sources = db_source::list(ini);
    /* (nothing tells which is which: the first two sources) */
    g_lastMod = 0;
    g_lastOrig = g.sources.size() > 1 ? 1 : 0;
    fill_sources(g.orig, g.sources.empty() ? -1 : g_lastOrig);
    fill_sources(g.mod, g.sources.empty() ? -1 : g_lastMod);
    fill_regions();
    set_status(tr(L"Choose the original and the modded data, then Compare."));
    return g.wnd;
}

void dpi_changed(UINT dpi)
{
    if (g.wnd == nullptr)
        return;
    g.dpi = dpi;
    make_font();
    layout();
}

} // namespace modscript_tool
