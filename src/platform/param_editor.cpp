/* param_editor.cpp - the live ParamDB editor (param_editor.h).  No original:
 * new PC code. */
#include "platform/param_editor.h"
#include "platform/car_addons.h"                /* PC (2026-12-04): the add-on cars' modscripts */
#include "platform/disc_image.h"                /* PC (2026-12-09): a disc's database converted */
#include "platform/host_file.h"
#include "platform/input_map.h"
#include "platform/language.h"
#include "platform/log.h"
#include "platform/modscript.h"
#include "platform/overlay.h"
#include "platform/param_db.h"
#include "platform/paths.h"
#include "platform/ui_text.h"

#include <sqlite3.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace param_editor {
namespace {

using overlay::rgba;
using paramdb::Column;
using paramdb::Type;

const Backend *g_backend;
std::atomic<bool> g_shown{false};
std::mutex g_lock;                              /* everything below (the window, render and game threads) */

/* ---- the model ----------------------------------------------------------- */

/* A table of the loaded database, with what the database file says of its
 * records: their labels and rowids. */
struct Tab {
    const paramdb::TableDef *def = nullptr;
    uint8_t *recs = nullptr;                    /* the game's records (nullptr: none) */
    int rows = 0, rowSize = 0;
    std::vector<std::string> labels;            /* by record */
    std::vector<int64_t> rowids;                /* the file's rowid of each (0: not known) */
    std::vector<int> order;                     /* the records by label */
    std::vector<int> cols;                      /* the schema's columns shown (no padding) */
    std::vector<uint16_t> rowEdits;             /* changed cells a record */
    int edits = 0;
};
std::vector<Tab> g_tabs;
bool g_built = false;
bool g_haveDb = false;                          /* the labels and rowids are the file's */
bool g_stale = false;                           /* the file no longer matches the loaded records */
bool g_fromBuilt = false;                       /* the labels are the built database's (modscripts' rows: PC 2026-12-02) */
std::string g_dbFile;                           /* its path, UTF-8 ("": none) */
std::string g_dbName;                           /* "paramdb_us.sqlite3" */
/* PC (2026-12-09, ROADMAP 142): g_dbFile is a copy made from a disc image's
 * database files (disc_copy): read for the labels, texts and modscripts,
 * never saved into */
bool g_discCopy = false;
std::wstring g_discCopyPath;                    /* (deleted as the game ends) */
/* A label's code -> its first row (table, record): what a column that names
 * another row shows, and the car of THIS CAR. */
std::unordered_map<uint64_t, std::pair<int, int>> g_byCode;
/* The changed cells -> their bytes as the database gave them. */
std::map<uint64_t, uint64_t> g_orig;
int g_edits = 0;
bool g_poked = false;                           /* since the last backend->changed() */

uint64_t cell_key(int t, int r, int c)
{
    return ((uint64_t)(uint16_t)t << 48) | ((uint64_t)(uint32_t)r << 16) | (uint16_t)c;
}

void key_cell(uint64_t k, int *t, int *r, int *c)
{
    *t = (int)(k >> 48);
    *r = (int)((k >> 16) & 0xFFFFFFFFu);
    *c = (int)(k & 0xFFFF);
}

int type_bytes(Type t)
{
    switch (t) {
    case Type::Label:
    case Type::Id: return 8;
    case Type::U8:
    case Type::S8: return 1;
    case Type::U16:
    case Type::S16:
    case Type::Str:
    case Type::UStr: return 2;
    case Type::U32:
    case Type::S32:
    case Type::F32: return 4;
    default: return 0;
    }
}

bool is_number(Type t)
{
    return t == Type::U8 || t == Type::S8 || t == Type::U16 || t == Type::S16 || t == Type::U32 || t == Type::S32 ||
           t == Type::F32;
}

bool editable(Type t)
{
    return is_number(t) || t == Type::Id;
}

const char *type_name(Type t)
{
    switch (t) {
    case Type::Label: return "LABEL";
    case Type::Id: return "ROW";
    case Type::U8: return "U8";
    case Type::S8: return "S8";
    case Type::U16: return "U16";
    case Type::S16: return "S16";
    case Type::U32: return "U32";
    case Type::S32: return "S32";
    case Type::F32: return "FLOAT";
    case Type::Str:
    case Type::UStr: return "TEXT";
    default: return "";
    }
}

void int_range(Type t, long long *lo, long long *hi)
{
    const bool sgn = t == Type::S8 || t == Type::S16 || t == Type::S32;
    const int bits = 8 * type_bytes(t);
    *lo = sgn ? -(1ll << (bits - 1)) : 0;
    *hi = sgn ? (1ll << (bits - 1)) - 1 : (1ll << bits) - 1;
}

uint64_t raw_get(const Tab &t, int r, const Column &c)
{
    uint64_t v = 0;
    std::memcpy(&v, t.recs + (size_t)r * t.rowSize + c.offset, (size_t)type_bytes(c.type));
    return v;
}

void raw_put(const Tab &t, int r, const Column &c, uint64_t v)
{
    std::memcpy(t.recs + (size_t)r * t.rowSize + c.offset, &v, (size_t)type_bytes(c.type));
}

/* The cell gets v: its bytes before kept the first time, the counts of the
 * changed cells kept in step. */
void poke(int ti, int r, int ci, uint64_t v)
{
    Tab &t = g_tabs[(size_t)ti];
    const Column &c = t.def->columns[ci];
    const uint64_t old = raw_get(t, r, c);
    if (old == v)
        return;
    const uint64_t k = cell_key(ti, r, ci);
    const auto it = g_orig.find(k);
    const bool was = it != g_orig.end();
    const uint64_t orig = was ? it->second : old;
    raw_put(t, r, c, v);
    const bool is = v != orig;
    if (is && !was) {
        g_orig[k] = orig;
        t.rowEdits[(size_t)r]++;
        t.edits++;
        g_edits++;
    } else if (!is && was) {
        g_orig.erase(it);
        t.rowEdits[(size_t)r]--;
        t.edits--;
        g_edits--;
    }
    g_poked = true;
}

bool cell_changed(int ti, int r, int ci)
{
    return g_orig.count(cell_key(ti, r, ci)) != 0;
}

void tell_game()
{
    if (g_poked && g_backend != nullptr && g_backend->changed != nullptr)
        g_backend->changed();
    g_poked = false;
}

std::string lower(std::string s)
{
    for (char &ch : s)
        if (ch >= 'A' && ch <= 'Z')
            ch = (char)(ch - 'A' + 'a');
    return s;
}

std::string hex_code(uint64_t code)
{
    char b[24];
    snprintf(b, sizeof(b), "#%016llX", (unsigned long long)code);
    return b;
}

/* A label's (or #<hex>'s) code, as the game takes the database's text. */
bool text_code(const std::string &s, uint64_t *code)
{
    if (s.empty()) {
        *code = 0;
        return true;
    }
    if (s[0] == '#') {
        char *e = nullptr;
        *code = _strtoui64(s.c_str() + 1, &e, 16);
        return s.size() >= 2 && *e == 0;
    }
    *code = paramdb::name_to_code(s);
    return true;
}

/* Labels typed into a column that are no row's (a course's, a list's end):
 * shown as typed while the game runs. */
std::unordered_map<uint64_t, std::string> g_typed;
/* The rows' labels in lower case -> their codes: the panel's font has
 * capitals only, so a label typed in another case than the database's (its
 * labels are case sensitive: "Gsunday_e_0001") is taken as the row meant. */
std::unordered_map<std::string, uint64_t> g_byLower;

std::string code_text(uint64_t code)
{
    if (code == 0)
        return "";
    const auto it = g_byCode.find(code);
    if (it != g_byCode.end())
        return g_tabs[(size_t)it->second.first].labels[(size_t)it->second.second];
    const auto ty = g_typed.find(code);
    if (ty != g_typed.end())
        return ty->second;
    return hex_code(code);
}

/* The shortest decimal that gives the float back. */
std::string float_text(float v)
{
    char b[64];
    int p = 1;
    for (; p <= 9; p++) {
        snprintf(b, sizeof(b), "%.*g", p, (double)v);
        if ((float)strtod(b, nullptr) == v)
            break;
    }
    /* without an exponent while that reads well: the same digits as a
     * plain decimal ("100", not "1e+02") */
    const double a = std::fabs((double)v);
    if (std::strchr(b, 'e') != nullptr && a >= 1.0e-5 && a < 1.0e10) {
        const int decimals = std::max(0, std::min(9, p) - 1 - (int)std::floor(std::log10(a)));
        snprintf(b, sizeof(b), "%.*f", decimals, (double)v);
        if (std::strchr(b, '.') != nullptr) {
            size_t n = std::strlen(b);
            while (n > 0 && b[n - 1] == '0')
                b[--n] = 0;
            if (n > 0 && b[n - 1] == '.')
                b[--n] = 0;
        }
    }
    return b;
}

std::string raw_text(const Column &c, uint64_t raw)
{
    char b[48];
    switch (c.type) {
    case Type::Id: return code_text(raw);
    case Type::U8:
    case Type::U16:
    case Type::U32: snprintf(b, sizeof(b), "%llu", (unsigned long long)raw); return b;
    case Type::S8: snprintf(b, sizeof(b), "%d", (int)(int8_t)raw); return b;
    case Type::S16: snprintf(b, sizeof(b), "%d", (int)(int16_t)raw); return b;
    case Type::S32: snprintf(b, sizeof(b), "%d", (int)(int32_t)raw); return b;
    case Type::F32: {
        float f;
        const uint32_t u = (uint32_t)raw;
        std::memcpy(&f, &u, 4);
        return float_text(f);
    }
    default: return "";
    }
}

/* A typed value as the column's bytes; false with the reason.  field: typed
 * into the panel's field, where "-" is none (as an empty one is shown); in a
 * modscript (PC 2026-12-02) "-" is the label "-", an opponent list's end. */
bool parse_value(const Column &c, const std::string &textIn, uint64_t *raw, std::string *why, bool field = true)
{
    std::string text = textIn;
    while (!text.empty() && text.back() == ' ')
        text.pop_back();
    while (!text.empty() && text.front() == ' ')
        text.erase(text.begin());
    if (c.type == Type::Id) {
        if (text == "-" && field)
            text.clear();                       /* (how an empty one is shown) */
        if (!text_code(text, raw)) {
            *why = "NOT A LABEL OR #<HEX CODE>";
            return false;
        }
        if (*raw != 0 && !text.empty() && text[0] != '#' && g_byCode.find(*raw) == g_byCode.end()) {
            const auto low = g_byLower.find(lower(text));
            if (low != g_byLower.end())
                *raw = low->second;             /* a row's label in another case */
            else
                g_typed[*raw] = text;
        }
        return true;
    }
    if (text.empty()) {
        *why = "NO VALUE";
        return false;
    }
    char *e = nullptr;
    if (c.type == Type::F32) {
        const double d = strtod(text.c_str(), &e);
        if (*e != 0 || !(d == d) || std::fabs(d) > 3.4e38) {
            *why = "NOT A NUMBER";
            return false;
        }
        const float f = (float)d;
        uint32_t u;
        std::memcpy(&u, &f, 4);
        *raw = u;
        return true;
    }
    /* (decimal, or 0x hex; a leading 0 is not octal) */
    const size_t digits = text[0] == '-' || text[0] == '+' ? 1 : 0;
    const bool hex = text.size() > digits + 2 && text[digits] == '0' && (text[digits + 1] == 'x' || text[digits + 1] == 'X');
    const long long v = _strtoi64(text.c_str(), &e, hex ? 16 : 10);
    if (*e != 0 || text.size() == digits) {
        *why = "NOT A WHOLE NUMBER";
        return false;
    }
    long long lo, hi;
    int_range(c.type, &lo, &hi);
    if (v < lo || v > hi) {
        char b[96];
        snprintf(b, sizeof(b), "OUTSIDE %lld .. %lld", lo, hi);
        *why = b;
        return false;
    }
    *raw = (uint64_t)v & (type_bytes(c.type) == 4 ? 0xFFFFFFFFull : type_bytes(c.type) == 2 ? 0xFFFFull : 0xFFull);
    return true;
}

std::string utf8(const wchar_t *w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? (size_t)n - 1 : 0, '\0');
    if (n > 1)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

sqlite3 *open_db(bool write, std::string *error)
{
    sqlite3 *db = nullptr;
    if (g_dbFile.empty() ||
        sqlite3_open_v2(g_dbFile.c_str(), &db, write ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY, nullptr) !=
            SQLITE_OK) {
        if (error != nullptr)
            *error = db != nullptr ? sqlite3_errmsg(db) : "no database file";
        if (db != nullptr)
            sqlite3_close(db);
        return nullptr;
    }
    sqlite3_busy_timeout(db, 2000);
    return db;
}

/* PC (2026-12-09, ROADMAP 142; user: "Live ParamDB editor not working
 * correctly using an iso. If too complex to support discs, just lock disc
 * play out of using it"): a game started on a disc image reads the region's
 * .db files from the image's volume - there is no database file, so every
 * label showed as its code, the texts were blank and no modscript row was
 * found.  The same files the game loaded (language::car_database) are
 * converted as the launcher's install does (paramdb::write_region) into a
 * file of the temp folder, gt3pc_paramdb_disc_<process id>.sqlite3 - never
 * the disc folder's database\, which the next start would read in place of
 * the image's.  Deleted as the game ends (shutdown); one a game that is gone
 * left is deleted by the next. */
bool read_host(const std::string &rel, std::vector<uint8_t> *out)
{
    out->clear();
    const std::string path = "data/" + rel;
    if (!host_file_present(path.c_str()))
        return false;
    const int fd = host_file_open(path.c_str());
    if (fd < 0)
        return false;
    const int64_t n = host_file_size(fd);
    bool ok = n > 0 && n < (int64_t)1 << 30;
    if (ok) {
        out->resize((size_t)n);
        ok = host_file_read_at(fd, 0, out->data(), (uint32_t)n) == (int)n;
    }
    host_file_close(fd);
    if (!ok)
        out->clear();
    return ok;
}

void remove_disc_copy()
{
    if (!g_discCopyPath.empty())
        DeleteFileW(g_discCopyPath.c_str());
}

/* The copies of games that are gone (a crash's) deleted. */
void sweep_disc_copies(const std::wstring &dir)
{
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"gt3pc_paramdb_disc_*.sqlite3").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        const DWORD pid = (DWORD)wcstoul(fd.cFileName + wcslen(L"gt3pc_paramdb_disc_"), nullptr, 10);
        if (pid == 0 || pid == GetCurrentProcessId())
            continue;
        HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, pid);
        const bool gone = p == nullptr || WaitForSingleObject(p, 0) == WAIT_OBJECT_0;
        if (p != nullptr)
            CloseHandle(p);
        if (gone)
            DeleteFileW((dir + fd.cFileName).c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

/* g_dbFile the disc's database converted; false (logged) when it cannot be */
bool disc_copy()
{
    const DWORD t0 = GetTickCount();
    const std::string dbRel = language::car_database(0);    /* "database/paramdb_us.db" */
    const size_t slash = dbRel.find_last_of('/');
    const std::string dir = slash == std::string::npos ? std::string() : dbRel.substr(0, slash + 1);
    const std::string name = dbRel.substr(dir.size());
    std::string region;                                     /* "_us", "_eu", "" */
    if (name.size() >= 10 && _strnicmp(name.c_str(), "paramdb", 7) == 0 &&
        _stricmp(name.c_str() + name.size() - 3, ".db") == 0)
        region = name.substr(7, name.size() - 10);
    paramdb::RegionFiles f;
    if (!read_host(dbRel, &f.db) || !read_host(language::car_database(1), &f.str) ||
        !read_host(language::car_database(2), &f.ustr)) {
        pclog::write("param editor: the disc image's database files (%s, %s, %s) could not be read: no labels",
                     dbRel.c_str(), language::car_database(1), language::car_database(2));
        return false;
    }
    read_host(dir + ".id_db_idx" + region + ".db", &f.idIdx);   /* (the labels: else #<code>) */
    read_host(dir + ".id_db_str" + region + ".db", &f.idStr);
    wchar_t tmp[MAX_PATH + 1] = L"";
    const DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
    if (n == 0 || n > MAX_PATH)
        return false;
    sweep_disc_copies(tmp);
    const std::wstring path = std::wstring(tmp) + L"gt3pc_paramdb_disc_" + std::to_wstring(GetCurrentProcessId()) +
                              L".sqlite3";
    std::string error;
    std::vector<std::string> notes;
    if (!paramdb::write_region(f, utf8(path.c_str()), &error, &notes)) {
        DeleteFileW(path.c_str());
        pclog::write("param editor: the disc image's database could not be converted (%s): no labels", error.c_str());
        return false;
    }
    g_discCopyPath = path;                                  /* (deleted by shutdown: the game ends with ExitProcess) */
    g_dbFile = utf8(path.c_str());
    g_dbName = "PARAMDB" + region + ".DB (DISC)";
    for (char &c : g_dbName)
        c = (char)toupper((unsigned char)c);
    g_discCopy = true;
    pclog::write("param editor: a disc image's game - its database (%s%s) converted for the labels and texts into %s"
                 " (%lu ms%s); saving into it refused", dbRel.c_str(),
                 f.idIdx.empty() ? ", no label files: codes shown" : "", g_dbFile.c_str(),
                 (unsigned long)(GetTickCount() - t0), notes.empty() ? "" : ("; " + notes[0]).c_str());
    return true;
}

/* The tables, once: the game's records (the backend), and from the database
 * file their labels and rowids - the file's rows of a code, in rowid order,
 * are the records of that code in their order (param_db.cpp's read_table). */
void build()
{
    if (g_built || g_backend == nullptr)
        return;
    g_built = true;
    const std::vector<paramdb::TableDef> &defs = paramdb::param_tables();
    g_tabs.assign(defs.size(), Tab());
    for (size_t i = 0; i < defs.size(); i++) {
        Tab &t = g_tabs[i];
        t.def = &defs[i];
        int rows = 0, rowSize = 0;
        uint8_t *recs = g_backend->table(t.def->index, &rows, &rowSize);
        if (recs != nullptr && rowSize == t.def->rowSize) {
            t.recs = recs;
            t.rows = rows;
            t.rowSize = rowSize;
        }
        for (int c = 0; c < t.def->count; c++)
            if (t.def->columns[c].type != Type::Pad)
                t.cols.push_back(c);
        t.labels.assign((size_t)t.rows, std::string());
        t.rowids.assign((size_t)t.rows, 0);
        t.rowEdits.assign((size_t)t.rows, 0);
    }
    const char *rel = language::param_database();
    wchar_t wide[1024];
    if (rel != nullptr && rel[0] != '\0' &&
        host_file_full_path_w((std::string("data/") + rel).c_str(), wide, 1024) == 0) {
        g_dbFile = utf8(wide);
        const size_t slash = g_dbFile.find_last_of("\\/");
        g_dbName = slash == std::string::npos ? g_dbFile : g_dbFile.substr(slash + 1);
    }
    /* PC (2026-12-09, ROADMAP 142): a disc image's game - no database file
     * (a mod folder's, found above, still wins): its .db files converted */
    if (g_dbFile.empty() && disc_image::mounted())
        disc_copy();
    /* PC (2026-12-02): the labels of the database as the game built it when
     * modscripts added or removed rows (game/app/pc_modscripts.h), else the
     * file's */
    std::string error;
    size_t builtSize = 0;
    const void *built = g_backend->built != nullptr ? g_backend->built(&builtSize) : nullptr;
    sqlite3 *db = built != nullptr ? modscript::open_copy(built, builtSize, &error) : open_db(false, &error);
    g_haveDb = db != nullptr;
    g_fromBuilt = built != nullptr && db != nullptr;
    int unknown = 0;
    for (Tab &t : g_tabs) {
        std::unordered_map<uint64_t, std::vector<std::pair<int64_t, std::string>>> rows;
        sqlite3_stmt *st = nullptr;
        if (db != nullptr && sqlite3_prepare_v2(db, (std::string("SELECT rowid, \"Label\" FROM \"") + t.def->name +
                                                    "\" ORDER BY rowid").c_str(), -1, &st, nullptr) == SQLITE_OK) {
            while (sqlite3_step(st) == SQLITE_ROW) {
                uint64_t code = 0;
                std::string label;
                if (sqlite3_column_type(st, 1) == SQLITE_INTEGER) {
                    code = (uint64_t)sqlite3_column_int64(st, 1);
                    label = hex_code(code);
                } else if (sqlite3_column_type(st, 1) != SQLITE_NULL) {
                    const unsigned char *s = sqlite3_column_text(st, 1);
                    label = s != nullptr ? (const char *)s : "";
                    if (!text_code(label, &code))
                        code = 0;
                }
                if (code != 0)
                    rows[code].push_back({sqlite3_column_int64(st, 0), label});
            }
        }
        sqlite3_finalize(st);
        int same = 0;
        for (int r = 0; r < t.rows; r++) {
            uint64_t code;
            std::memcpy(&code, t.recs + (size_t)r * t.rowSize, 8);
            uint64_t prev = 0;
            if (r > 0)
                std::memcpy(&prev, t.recs + (size_t)(r - 1) * t.rowSize, 8);
            same = r > 0 && prev == code ? same + 1 : 0;
            const auto it = rows.find(code);
            if (it != rows.end() && same < (int)it->second.size()) {
                t.labels[(size_t)r] = it->second[(size_t)same].second;
                t.rowids[(size_t)r] = it->second[(size_t)same].first;
            } else {
                t.labels[(size_t)r] = hex_code(code);
                unknown++;
            }
        }
        t.order.resize((size_t)t.rows);
        for (int r = 0; r < t.rows; r++)
            t.order[(size_t)r] = r;
        std::stable_sort(t.order.begin(), t.order.end(), [&t](int a, int b) {
            return _stricmp(t.labels[(size_t)a].c_str(), t.labels[(size_t)b].c_str()) < 0;
        });
    }
    if (db != nullptr)
        sqlite3_close(db);
    g_stale = g_haveDb && unknown != 0;
    for (size_t i = 0; i < g_tabs.size(); i++)
        for (int r = 0; r < g_tabs[i].rows; r++) {
            uint64_t code;
            std::memcpy(&code, g_tabs[i].recs + (size_t)r * g_tabs[i].rowSize, 8);
            g_byCode.emplace(code, std::make_pair((int)i, r));
            const std::string &label = g_tabs[i].labels[(size_t)r];
            if (!label.empty() && label[0] != '#')
                g_byLower.emplace(lower(label), code);
        }
    int total = 0;
    for (const Tab &t : g_tabs)
        total += t.rows;
    pclog::write("param editor: %d tables, %d rows of the loaded car database; labels from %s%s%s", (int)g_tabs.size(), total,
                 g_haveDb ? g_dbFile.c_str() : "nowhere (no database file: codes shown)",
                 g_fromBuilt ? " with the modscripts' rows (as the game built it)" : "",
                 g_stale ? " - WHICH DOES NOT MATCH WHAT THE GAME LOADED (some rows are not found: no saving into it)" : "");
}

int find_tab(const std::string &name)
{
    for (size_t i = 0; i < g_tabs.size(); i++)
        if (_stricmp(g_tabs[i].def->name, name.c_str()) == 0)
            return (int)i;
    return -1;
}

/* A record's name in a modscript: its label, "#<n>" after it for the n-th
 * record of that label (the database has a few labels twice). */
std::string row_name(const Tab &t, int r)
{
    int nth = 1;
    for (int k = 0; k < t.rows; k++)
        if (k != r && t.labels[(size_t)k] == t.labels[(size_t)r] && k < r)
            nth++;
    if (nth == 1)
        return t.labels[(size_t)r];
    return t.labels[(size_t)r] + "#" + std::to_string(nth);
}

int find_row(const Tab &t, const std::string &nameIn)
{
    std::string name = nameIn;
    int nth = 1;
    const size_t hash = name.find_last_of('#');
    if (hash != std::string::npos && hash > 0 && hash + 1 < name.size() &&
        name.find_first_not_of("0123456789", hash + 1) == std::string::npos) {
        nth = atoi(name.c_str() + hash + 1);
        name.erase(hash);
    }
    /* (the label as written; else in any case) */
    for (int pass = 0; pass < 2; pass++) {
        int left = nth;
        for (int r = 0; r < t.rows; r++)
            if ((pass == 0 ? t.labels[(size_t)r] == name : _stricmp(t.labels[(size_t)r].c_str(), name.c_str()) == 0) &&
                --left == 0)
                return r;
    }
    return -1;
}

int find_col(const Tab &t, const std::string &name)
{
    for (int c : t.cols)
        if (_stricmp(t.def->columns[c].name, name.c_str()) == 0)
            return c;
    return -1;
}

/* ---- the modscripts -------------------------------------------------------- */

const char kIniSection[] = "ModScripts";

/* The engine's own settings file holds which are on, as its mod folders
 * (paths.h engine_ini_path: gt3pc_engine.ini, else gt3pc.ini); the scripts
 * are in modscripts\ beside it - a database is an engine's. */
const std::string &scripts_ini()
{
    return paths::engine_ini_path();
}

std::string scripts_dir()
{
    const std::string &ini = scripts_ini();
    const size_t slash = ini.find_last_of("\\/");
    return (slash == std::string::npos ? std::string() : ini.substr(0, slash + 1)) + "modscripts\\";
}

struct Script {
    std::string name;                           /* the file's, without ".txt" */
    bool on = false;
    int values = 0;                             /* its values (sets) */
    int rows = 0;                               /* its rows added and removed (PC 2026-12-02) */
};

/* A modscript read (platform/modscript.h: PC 2026-12-02, rows added and
 * removed too - which the game builds into its tables at the start, as the
 * values of the text columns and of the other databases; the editor pokes
 * the values of the car database's numbers and row columns). */
modscript::Script read_script(const std::string &name)
{
    std::string text;
    FILE *f = fopen((scripts_dir() + name + ".txt").c_str(), "rb");
    if (f != nullptr) {
        char buf[16384];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
            text.append(buf, n);
        fclose(f);
    }
    return modscript::parse(text, name);
}

bool script_on(const std::string &name)
{
    char v[16];
    GetPrivateProfileStringA(kIniSection, name.c_str(), "off", v, sizeof(v), scripts_ini().c_str());
    return _stricmp(v, "on") == 0 || strcmp(v, "1") == 0;
}

std::vector<Script> list_scripts()
{
    std::vector<Script> out;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((scripts_dir() + "*.txt").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        Script s;
        s.name = fd.cFileName;
        s.name.erase(s.name.size() - 4);
        s.on = script_on(s.name);
        const modscript::Script read = read_script(s.name);
        s.values = read.sets();
        s.rows = read.adds() + read.removes();
        out.push_back(s);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const Script &a, const Script &b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
    return out;
}

/* A modscript's values poked (put: its cells back to the database's when
 * false); the values taken, *missing those whose row, column or value the
 * loaded database does not take, *atStart the statements the game built in
 * at the start (PC 2026-12-02: its rows added and removed, the text
 * columns' values, the other databases' - game/app/pc_modscripts.h). */
/* (PC 2026-12-04: the statements' own function - an add-on car's modscript
 * is no file of modscripts\: apply_addon_scripts) */
int apply_statements(const modscript::Script &script, bool put, int *missing, int *atStart)
{
    int done = 0;
    *missing = 0;
    *atStart = 0;
    for (const modscript::Statement &st : script.statements) {
        const int ti = st.op == modscript::Op::Set && !st.cells.empty() ? find_tab(st.table) : -1;
        if (ti < 0) {
            (*atStart)++;                       /* (a row, or another database's table) */
            continue;
        }
        const Tab &t = g_tabs[(size_t)ti];
        const modscript::Cell &cell = st.cells.front();
        int ci = -1;
        for (int c = 0; c < t.def->count; c++)
            if (t.def->columns[c].type != Type::Pad && _stricmp(t.def->columns[c].name, cell.column.c_str()) == 0)
                ci = c;
        if (ci >= 0 && !editable(t.def->columns[ci].type)) {
            (*atStart)++;                       /* (a text: a place in the string files built at the start) */
            continue;
        }
        const int r = find_row(t, st.row);
        uint64_t raw = 0;
        std::string why;
        if (r < 0 || ci < 0 || !parse_value(t.def->columns[ci], cell.value, &raw, &why, false)) {
            (*missing)++;
            continue;
        }
        if (!put) {
            const auto it = g_orig.find(cell_key(ti, r, ci));
            if (it == g_orig.end())
                continue;
            raw = it->second;
        }
        poke(ti, r, ci, raw);
        done++;
    }
    return done;
}

int apply_script(const std::string &name, bool put, int *missing, int *atStart)
{
    return apply_statements(read_script(name), put, missing, atStart);
}

/* PC (2026-12-04, ROADMAP 120): the add-on cars' own modscripts
 * (platform/car_addons.h) - their values of the car database's numbers and
 * row columns poked, as those of the scripts of modscripts\ are, and before
 * them (a value both set is the user's script's).  log: a line each that
 * has such values. */
void apply_addon_scripts(bool log)
{
    for (const car_addons::Addon &a : car_addons::list()) {
        if (!a.hasScript || a.script.sets() == 0)
            continue;
        int missing = 0, atStart = 0;
        const int done = apply_statements(a.script, true, &missing, &atStart);
        if (log)
            pclog::write("param editor: modscript %s: %d values poked; %d lines not taken (no such row or column in "
                         "this database, or not a value of the column); %d rows and values built in at the start",
                         a.script.name.c_str(), done, missing, atStart);
    }
}

bool addon_scripts_set()
{
    for (const car_addons::Addon &a : car_addons::list())
        if (a.hasScript && a.script.sets() != 0)
            return true;
    return false;
}

/* Every changed value as modscript `name' (replaced); false: not written. */
bool save_script(const std::string &name, int *written)
{
    CreateDirectoryA(scripts_dir().c_str(), nullptr);
    FILE *f = fopen((scripts_dir() + name + ".txt").c_str(), "wb");
    if (f == nullptr)
        return false;
    fprintf(f, "# GT3 PC modscript (the live ParamDB editor): the values it changes in the car database,\r\n"
               "# \"TABLE row Column = value\" a line.  Switched on or off in the editor's MODSCRIPTS list.\r\n");
    *written = 0;
    for (const auto &kv : g_orig) {
        int ti, r, ci;
        key_cell(kv.first, &ti, &r, &ci);
        const Tab &t = g_tabs[(size_t)ti];
        const Column &c = t.def->columns[ci];
        fprintf(f, "%s %s %s = %s\r\n", t.def->name, row_name(t, r).c_str(), c.name, raw_text(c, raw_get(t, r, c)).c_str());
        (*written)++;
    }
    fclose(f);
    return true;
}

/* ---- into the database file ------------------------------------------------- */

/* Every changed value written into the file's rows (one transaction); on
 * success they are what the database gives from now on.  PC (2026-12-02):
 * the values of rows a modscript added are not the file's (*skipped: they
 * stay changed values, for a modscript). */
bool save_database(int *written, int *skipped, std::string *error)
{
    *written = 0;
    *skipped = 0;
    if (g_discCopy) {                           /* PC (2026-12-09): a disc's copy, thrown away */
        *error = "PLAYING FROM A DISC IMAGE: NO PARAMDB FILE TO SAVE INTO";
        return false;
    }
    if (!g_haveDb || g_stale) {
        *error = g_stale ? "THE FILE DOES NOT MATCH WHAT THE GAME LOADED" : "NO DATABASE FILE";
        return false;
    }
    sqlite3 *db = open_db(true, error);
    if (db == nullptr)
        return false;
    char *msg = nullptr;
    bool ok = sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, &msg) == SQLITE_OK;
    if (!ok) {
        *error = msg != nullptr ? msg : "BEGIN";
        sqlite3_free(msg);
    }
    std::vector<uint64_t> saved;
    for (auto it = g_orig.begin(); ok && it != g_orig.end(); ++it) {
        int ti, r, ci;
        key_cell(it->first, &ti, &r, &ci);
        const Tab &t = g_tabs[(size_t)ti];
        const Column &c = t.def->columns[ci];
        const uint64_t raw = raw_get(t, r, c);
        if (g_fromBuilt) {
            /* (a row a modscript added: not in the file) */
            sqlite3_stmt *q = nullptr;
            const std::string sql = std::string("SELECT 1 FROM \"") + t.def->name + "\" WHERE rowid = ?1 AND \"Label\" = ?2";
            bool there = false;
            if (sqlite3_prepare_v2(db, sql.c_str(), -1, &q, nullptr) == SQLITE_OK) {
                sqlite3_bind_int64(q, 1, t.rowids[(size_t)r]);
                sqlite3_bind_text(q, 2, t.labels[(size_t)r].c_str(), -1, SQLITE_TRANSIENT);
                there = sqlite3_step(q) == SQLITE_ROW;
            }
            sqlite3_finalize(q);
            if (!there) {
                (*skipped)++;
                continue;
            }
        }
        sqlite3_stmt *st = nullptr;
        const std::string sql = std::string("UPDATE \"") + t.def->name + "\" SET \"" + c.name +
                                "\" = ?1 WHERE rowid = ?2 AND \"Label\" = ?3";
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) {
            *error = std::string(t.def->name) + "." + c.name + ": " + sqlite3_errmsg(db);
            ok = false;
        } else {
            /* (as the launcher's conversion writes a record: a code its label,
             * none NULL; a float as the double it is; a whole number) */
            const std::string text = raw_text(c, raw);
            if (c.type == Type::Id) {
                if (raw == 0)
                    sqlite3_bind_null(st, 1);
                else
                    sqlite3_bind_text(st, 1, text.c_str(), -1, SQLITE_TRANSIENT);
            } else if (c.type == Type::F32) {
                float f;
                const uint32_t u = (uint32_t)raw;
                std::memcpy(&f, &u, 4);
                sqlite3_bind_double(st, 1, (double)f);
            } else {
                sqlite3_bind_int64(st, 1, _strtoi64(text.c_str(), nullptr, 10));
            }
            sqlite3_bind_int64(st, 2, t.rowids[(size_t)r]);
            sqlite3_bind_text(st, 3, t.labels[(size_t)r].c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(st) != SQLITE_DONE || sqlite3_changes(db) != 1) {
                *error = std::string(t.def->name) + " " + t.labels[(size_t)r] + ": " +
                         (sqlite3_changes(db) != 1 ? "its row is not in the file any more" : sqlite3_errmsg(db));
                ok = false;
            } else {
                (*written)++;
                saved.push_back(it->first);
            }
        }
        sqlite3_finalize(st);
    }
    if (ok && sqlite3_exec(db, "COMMIT", nullptr, nullptr, &msg) != SQLITE_OK) {
        *error = msg != nullptr ? msg : "COMMIT";
        sqlite3_free(msg);
        ok = false;
    }
    if (!ok)
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
    sqlite3_close(db);
    if (!ok) {
        *written = 0;
        *skipped = 0;
        return false;
    }
    /* the file holds them: they are the database's values now */
    for (uint64_t k : saved) {
        int ti, r, ci;
        key_cell(k, &ti, &r, &ci);
        Tab &t = g_tabs[(size_t)ti];
        g_orig.erase(k);
        t.rowEdits[(size_t)r]--;
        t.edits--;
        g_edits--;
    }
    return true;
}

/* ---- the panel's state ------------------------------------------------------ */

enum Pane { kTables, kRows, kFields, kPanes };
enum Modal { kNoModal, kModScripts, kModName, kModConfirm };
enum Action { kNoAction, kActThisCar, kActScripts, kActSaveScript, kActSaveDb, kActResetAll, kActSearch, kActColumn };

int g_pane = kTables;
int g_selTab = 0, g_selRow = 0, g_selField = 0;         /* the tables' line, the rows list's, the fields' */
int g_scroll[kPanes];
bool g_follow[kPanes] = {true, true, true};             /* the view keeps the choice in sight (not after the wheel) */
bool g_eatChar = false;                                 /* the character of the key just taken is not typed */
std::string g_search;
bool g_searching = false;                               /* the keys type into the search box */
/* The columns pane's filter: the columns whose name holds it (a table of 141
 * columns is not read through), kept from row to row. */
std::string g_colFilter;
bool g_colSearching = false;                            /* the keys type into it */
std::vector<int> g_fields;                              /* the columns listed (fields()) */
int g_fieldsTab = -1;
std::string g_fieldsFilter;
std::vector<std::pair<int, int>> g_list;                /* the rows pane: (table, record) */
bool g_listOld = true;
bool g_editing = false, g_editFresh = false;
std::string g_editText;
std::string g_status;                                   /* the last thing done, or why not */
bool g_statusBad = false;

int g_modal = kNoModal;
std::vector<Script> g_scripts;
int g_scriptSel = 0;
std::string g_nameText;                                 /* the modscript's name being typed */
/* a question asked `steps' times over (kModConfirm): its lines by step, what follows the last yes */
std::vector<std::vector<std::string>> g_ask;
int g_askStep = 0;
int g_askAction = kNoAction;

/* the string columns of the row shown, from the file (lazily) */
uint64_t g_textRow = ~0ull;
std::map<int, std::string> g_texts;

/* the last picture's layout, for the mouse */
struct Layout {
    float x[kPanes] = {}, w[kPanes] = {};
    float listY = 0, lineH = 1;
    int lines = 0;
    int bw = 1, bh = 1;
    bool tablesShown = true;
    struct Button {
        float x0, x1, y0, y1;
        int action;
    };
    std::vector<Button> buttons;
};
Layout g_lay;
float g_mouseX = -1, g_mouseY = -1;                     /* in back buffer pixels of the last picture */
ULONGLONG g_mouseMoved = 0, g_lastClick = 0;
int g_lastClickLine = -1;

void status(const std::string &s, bool bad = false)
{
    g_status = s;
    g_statusBad = bad;
}

/* The rows pane's list: the chosen table's records by label, or with a
 * search every table's whose label holds it. */
void rebuild_list()
{
    std::pair<int, int> keep = {-1, -1};
    if (g_selRow >= 0 && g_selRow < (int)g_list.size())
        keep = g_list[(size_t)g_selRow];
    g_list.clear();
    if (g_search.empty()) {
        if (g_selTab >= 0 && g_selTab < (int)g_tabs.size())
            for (int r : g_tabs[(size_t)g_selTab].order)
                g_list.push_back({g_selTab, r});
    } else {
        const std::string find = lower(g_search);
        for (size_t t = 0; t < g_tabs.size(); t++)
            for (int r : g_tabs[t].order)
                if (lower(g_tabs[t].labels[(size_t)r]).find(find) != std::string::npos)
                    g_list.push_back({(int)t, r});
    }
    g_selRow = 0;
    for (size_t i = 0; i < g_list.size(); i++)
        if (g_list[i] == keep)
            g_selRow = (int)i;
    g_listOld = false;
}

bool cur_row(int *ti, int *r)
{
    if (g_listOld)
        rebuild_list();
    if (g_selRow < 0 || g_selRow >= (int)g_list.size())
        return false;
    *ti = g_list[(size_t)g_selRow].first;
    *r = g_list[(size_t)g_selRow].second;
    return true;
}

/* The columns the columns pane lists for table ti: the schema's, those
 * whose name holds the filter. */
const std::vector<int> &fields(int ti)
{
    if (ti != g_fieldsTab || g_colFilter != g_fieldsFilter) {
        g_fieldsTab = ti;
        g_fieldsFilter = g_colFilter;
        g_fields.clear();
        const Tab &t = g_tabs[(size_t)ti];
        const std::string find = lower(g_colFilter);
        for (int c : t.cols)
            if (find.empty() || lower(t.def->columns[c].name).find(find) != std::string::npos)
                g_fields.push_back(c);
    }
    return g_fields;
}

bool cur_cell(int *ti, int *r, int *ci)
{
    if (!cur_row(ti, r))
        return false;
    const std::vector<int> &f = fields(*ti);
    if (g_selField < 0 || g_selField >= (int)f.size())
        return false;
    *ci = f[(size_t)g_selField];
    return true;
}

/* A string column's text of record (ti, r), from the file. */
std::string db_text(int ti, int r, int ci)
{
    const uint64_t key = cell_key(ti, r, 0);
    if (key != g_textRow) {
        g_textRow = key;
        g_texts.clear();
        const Tab &t = g_tabs[(size_t)ti];
        std::string cols;
        std::vector<int> which;
        for (int c : t.cols)
            if (t.def->columns[c].type == Type::Str || t.def->columns[c].type == Type::UStr ||
                t.def->columns[c].type == Type::Id) {   /* (an Id: the label of a code that is no row's) */
                cols += (cols.empty() ? "\"" : ", \"") + std::string(t.def->columns[c].name) + "\"";
                which.push_back(c);
            }
        sqlite3 *db = !cols.empty() && g_haveDb && t.rowids[(size_t)r] != 0 ? open_db(false, nullptr) : nullptr;
        sqlite3_stmt *st = nullptr;
        if (db != nullptr && sqlite3_prepare_v2(db, ("SELECT " + cols + " FROM \"" + t.def->name +
                                                    "\" WHERE rowid = ?1").c_str(), -1, &st, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(st, 1, t.rowids[(size_t)r]);
            if (sqlite3_step(st) == SQLITE_ROW)
                for (size_t k = 0; k < which.size(); k++) {
                    const unsigned char *s = sqlite3_column_text(st, (int)k);
                    g_texts[which[k]] = s != nullptr ? (const char *)s : "";
                }
        }
        sqlite3_finalize(st);
        if (db != nullptr)
            sqlite3_close(db);
    }
    const auto it = g_texts.find(ci);
    return it != g_texts.end() ? it->second : std::string();
}

std::string cell_text(int ti, int r, int ci)
{
    const Tab &t = g_tabs[(size_t)ti];
    const Column &c = t.def->columns[ci];
    if (c.type == Type::Label)
        return t.labels[(size_t)r];
    if (c.type == Type::Str || c.type == Type::UStr)
        return db_text(ti, r, ci);
    const uint64_t raw = raw_get(t, r, c);
    if (c.type == Type::Id && raw != 0 && g_byCode.find(raw) == g_byCode.end() && g_typed.find(raw) == g_typed.end() &&
        !cell_changed(ti, r, ci)) {
        /* another row's code that is no row's here: the file's text of it */
        const std::string s = db_text(ti, r, ci);
        uint64_t code = 0;
        if (!s.empty() && text_code(s, &code) && code == raw)
            return s;
    }
    return raw_text(c, raw);
}

/* The typed text into the cell: true when it was taken. */
bool write_cell(int ti, int r, int ci, const std::string &text, std::string *why)
{
    const Column &c = g_tabs[(size_t)ti].def->columns[ci];
    if (!editable(c.type)) {
        *why = c.type == Type::Label ? "A ROW'S LABEL IS NOT EDITED" : "TEXT IS NOT EDITED";
        return false;
    }
    uint64_t raw;
    if (!parse_value(c, text, &raw, why))
        return false;
    poke(ti, r, ci, raw);
    return true;
}

void commit_edit()
{
    int ti, r, ci;
    std::string why;
    if (!cur_cell(&ti, &r, &ci)) {
        g_editing = false;
        return;
    }
    if (write_cell(ti, r, ci, g_editText, &why)) {
        g_editing = false;
        status("");
        tell_game();
    } else {
        status(why, true);
    }
}

/* Left / Right on a value: a whole number by 1 (x10 with Shift, x100 with
 * Ctrl), a float by a hundredth of itself (a tenth, the whole). */
void step_cell(int dir, bool shift, bool ctrl)
{
    int ti, r, ci;
    if (!cur_cell(&ti, &r, &ci))
        return;
    const Tab &t = g_tabs[(size_t)ti];
    const Column &c = t.def->columns[ci];
    if (!is_number(c.type))
        return;
    const uint64_t raw = raw_get(t, r, c);
    if (c.type == Type::F32) {
        float f;
        const uint32_t u = (uint32_t)raw;
        std::memcpy(&f, &u, 4);
        const float step = std::max(std::fabs(f) * (ctrl ? 1.0f : shift ? 0.1f : 0.01f), 0.001f);
        f += (float)dir * step;
        uint32_t nu;
        std::memcpy(&nu, &f, 4);
        poke(ti, r, ci, nu);
    } else {
        long long lo, hi, v = _strtoi64(raw_text(c, raw).c_str(), nullptr, 10);
        int_range(c.type, &lo, &hi);
        v = std::max(lo, std::min(hi, v + (long long)dir * (ctrl ? 100 : shift ? 10 : 1)));
        poke(ti, r, ci, (uint64_t)v & (type_bytes(c.type) == 4 ? 0xFFFFFFFFull : type_bytes(c.type) == 2 ? 0xFFFFull : 0xFFull));
    }
    status("");
    tell_game();
}

void reset_cell()
{
    int ti, r, ci;
    if (!cur_cell(&ti, &r, &ci))
        return;
    const auto it = g_orig.find(cell_key(ti, r, ci));
    if (it != g_orig.end()) {
        poke(ti, r, ci, it->second);
        tell_game();
    }
}

void reset_all()
{
    const std::map<uint64_t, uint64_t> all = g_orig;
    for (const auto &kv : all) {
        int ti, r, ci;
        key_cell(kv.first, &ti, &r, &ci);
        poke(ti, r, ci, kv.second);
    }
    tell_game();
}

/* THIS CAR: the search set to the label of the car the player is in - a
 * CAR row's own, another table's row's (an arcade or opponent car) the car
 * its Car column names. */
void this_car()
{
    uint64_t code = 0;
    if (g_backend == nullptr || g_backend->this_car == nullptr || !g_backend->this_car(&code) || code == 0) {
        status("THIS CAR: THE PLAYER IS IN NO CAR YET", true);
        return;
    }
    const auto it = g_byCode.find(code);
    if (it == g_byCode.end()) {
        status("THIS CAR: " + hex_code(code) + " IS NOT IN THE DATABASE", true);
        return;
    }
    const Tab &t = g_tabs[(size_t)it->second.first];
    std::string label = t.labels[(size_t)it->second.second];
    if (_stricmp(t.def->name, "CAR") != 0) {
        const int c = find_col(t, "Car");
        if (c >= 0 && t.def->columns[c].type == Type::Id) {
            const std::string base = code_text(raw_get(t, it->second.second, t.def->columns[c]));
            if (!base.empty() && base[0] != '#')
                label = base;
        }
    }
    g_search = label;
    g_searching = false;
    g_listOld = true;
    g_selRow = 0;
    g_scroll[kRows] = 0;
    g_pane = kRows;
    rebuild_list();
    status("THIS CAR: " + label + " - " + std::to_string(g_list.size()) + " ROWS");
}

std::string shown_path(std::string s);     /* (below, with the drawing) */

void ask(std::vector<std::vector<std::string>> steps, int action)
{
    g_ask = std::move(steps);
    g_askStep = 0;
    g_askAction = action;
    g_modal = kModConfirm;
}

void do_save_script(const std::string &name)
{
    int n = 0;
    if (!save_script(name, &n)) {
        status("MODSCRIPT " + name + ": THE FILE COULD NOT BE WRITTEN", true);
        return;
    }
    WritePrivateProfileStringA(kIniSection, name.c_str(), "on", scripts_ini().c_str());
    pclog::write("param editor: modscript %s saved: %d values (%s%s.txt), switched on", name.c_str(), n,
                 scripts_dir().c_str(), name.c_str());
    status("SAVED " + std::to_string(n) + " VALUES AS MODSCRIPT " + name + " (ON)");
}

void do_save_db()
{
    int n = 0, skipped = 0;
    std::string error;
    const int edits = g_edits;
    if (!save_database(&n, &skipped, &error)) {
        pclog::write("param editor: %d values NOT written into %s: %s", edits, g_dbFile.c_str(), error.c_str());
        status("NOT SAVED INTO " + g_dbName + ": " + error, true);
        return;
    }
    pclog::write("param editor: %d values written into %s; %d of rows a modscript adds left (not the file's)", n,
                 g_dbFile.c_str(), skipped);
    status("SAVED " + std::to_string(n) + " VALUES INTO " + g_dbName +
               (skipped != 0 ? "; " + std::to_string(skipped) + " OF A MODSCRIPT'S ROWS LEFT: SAVE THEM AS A MODSCRIPT" : ""),
           skipped != 0);
}

void act(int action)
{
    status("");
    switch (action) {
    case kActThisCar:
        this_car();
        break;
    case kActScripts:
        g_scripts = list_scripts();
        g_scriptSel = std::max(0, std::min(g_scriptSel, (int)g_scripts.size() - 1));
        g_modal = kModScripts;
        break;
    case kActSaveScript:
        if (g_edits == 0) {
            status("NO CHANGED VALUE TO SAVE", true);
            break;
        }
        g_scripts = list_scripts();
        g_scriptSel = -1;
        g_modal = kModName;
        break;
    case kActSaveDb:
        if (g_discCopy) {                       /* PC (2026-12-09, ROADMAP 142) */
            status("PLAYING FROM A DISC IMAGE: NO PARAMDB FILE TO SAVE INTO - SAVE AS A MODSCRIPT (CTRL+S)", true);
        } else if (g_edits == 0) {
            status("NO CHANGED VALUE TO SAVE", true);
        } else if (!g_haveDb || g_stale) {
            status(g_stale ? "THE DATABASE FILE DOES NOT MATCH WHAT THE GAME LOADED: NOT SAVED INTO" : "THE GAME READ NO DATABASE FILE",
                   true);
        } else {
            const std::string n = std::to_string(g_edits);
            ask({{"SAVE TO THE PARAMDB FILE", "", "THIS WRITES " + n + " CHANGED VALUES INTO", shown_path(g_dbFile), "",
                  "THE DATABASE FILE ITSELF IS CHANGED - NOT A MODSCRIPT."},
                 {"SAVE TO THE PARAMDB FILE", "", "THERE IS NO UNDO.", "THE VALUES THE FILE HOLDS NOW ARE GONE ONCE IT IS WRITTEN.",
                  "KEEP A COPY OF THE FILE IF THEY MAY BE WANTED BACK."},
                 {"SAVE TO THE PARAMDB FILE", "", "LAST WARNING.", "EVERY START OF THE GAME READS THIS FILE:",
                  "A WRONG VALUE STAYS UNTIL IT IS EDITED AGAIN.", "", "WRITE " + n + " VALUES INTO " + g_dbName + "?"}},
                kActSaveDb);
        }
        break;
    case kActResetAll:
        if (g_edits == 0)
            status("NO CHANGED VALUE", true);
        else
            ask({{"RESET ALL", "", "PUT BACK ALL " + std::to_string(g_edits) + " CHANGED VALUES", "TO WHAT THE DATABASE GAVE?"}},
                kActResetAll);
        break;
    case kActSearch:
        g_searching = true;
        g_colSearching = false;
        g_editing = false;
        break;
    case kActColumn:
        g_colSearching = true;
        g_searching = false;
        g_editing = false;
        g_pane = kFields;
        break;
    }
}

int pane_count(int pane)
{
    if (pane == kTables)
        return (int)g_tabs.size();
    if (pane == kRows)
        return (int)g_list.size();
    int ti, r;
    return cur_row(&ti, &r) ? (int)fields(ti).size() : 0;
}

int *pane_sel(int pane)
{
    return pane == kTables ? &g_selTab : pane == kRows ? &g_selRow : &g_selField;
}

void select(int pane, int index)
{
    const int n = pane_count(pane);
    if (n <= 0)
        return;
    index = std::max(0, std::min(n - 1, index));
    g_follow[pane] = true;
    if (*pane_sel(pane) == index)
        return;
    *pane_sel(pane) = index;
    if (pane == kTables && g_search.empty()) {
        g_listOld = true;
        g_selRow = 0;
        g_scroll[kRows] = 0;
        rebuild_list();
    }
    if (pane != kFields) {
        g_editing = false;
        int ti, r;
        if (cur_row(&ti, &r))
            g_selField = std::min(g_selField, std::max(0, (int)fields(ti).size() - 1));
    }
}

void set_col_filter(const std::string &s)
{
    g_colFilter = s;
    g_selField = 0;
    g_scroll[kFields] = 0;
    g_follow[kFields] = true;
    g_editing = false;
}

void set_search(const std::string &s)
{
    g_search = s;
    g_listOld = true;
    g_selRow = 0;
    g_scroll[kRows] = 0;
    rebuild_list();
}

/* ---- drawing ---------------------------------------------------------------- */

const uint32_t kBack = rgba(8, 10, 14, 240), kFrame = rgba(120, 170, 230, 255), kTitle = rgba(255, 255, 255, 255);
const uint32_t kText = rgba(214, 220, 228, 255), kDim = rgba(128, 136, 148, 255), kEdit = rgba(255, 190, 60, 255);
const uint32_t kBar = rgba(52, 92, 150, 230), kBarIdle = rgba(48, 54, 64, 230), kBad = rgba(255, 110, 100, 255);
const uint32_t kField = rgba(16, 70, 30, 255), kHead = rgba(150, 190, 240, 255), kBox = rgba(20, 24, 32, 255);
const uint32_t kHover = rgba(34, 40, 52, 255);

/* str cut to `cells' cells ("..": cut). */
std::string fit(const std::string &s, int cells)
{
    if (cells <= 0)
        return "";
    if (overlay::text_cells(s.c_str()) <= cells)
        return s;
    std::string out = s;
    while (!out.empty() && overlay::text_cells(out.c_str()) > cells - 2) {
        out.pop_back();
        while (!out.empty() && ((unsigned char)out.back() & 0xC0) == 0x80)
            out.pop_back();                     /* (a whole UTF-8 character) */
    }
    return out + "..";
}

/* A path as the panel can show it (its font has no backslash). */
std::string shown_path(std::string s)
{
    for (char &ch : s)
        if (ch == '\\')
            ch = '/';
    return s;
}

void frame(float x, float y, float w, float h, float b, uint32_t color)
{
    overlay::rect(x, y, w, b, color);
    overlay::rect(x, y + h - b, w, b, color);
    overlay::rect(x, y, b, h, color);
    overlay::rect(x + w - b, y, b, h, color);
}

void draw(int bw, int bh)
{
    build();
    if (g_listOld)
        rebuild_list();
    const int s = std::max(1, std::min(bh / 540, bw / 960));
    const float cw = 6.0f * s, lh = 11.0f * s, pad = 8.0f * s, b = (float)std::max(1, s / 2);
    const float px = pad, py = pad, pw = (float)bw - 2.0f * pad, ph = (float)bh - 2.0f * pad;
    overlay::rect(px, py, pw, ph, kBack);
    frame(px, py, pw, ph, b, kFrame);
    const float x0 = px + pad, x1 = px + pw - pad;
    const int cols = (int)((x1 - x0) / cw);
    float y = py + pad;
    Layout lay;
    lay.bw = bw;
    lay.bh = bh;
    lay.lineH = lh;

    /* the title line */
    char key[32];
    input_map::hotkey_text(input_map::kHotParamEditor, key, sizeof(key));
    overlay::text(x0, y, s, tr("LIVE PARAMDB EDITOR"), kTitle);
    {
        const std::string edits = std::to_string(g_edits) + (g_edits == 1 ? " CHANGED VALUE" : " CHANGED VALUES");
        const std::string close = std::string(key) + (key[0] != '\0' ? " / " : "") + "ESC CLOSE";
        const float cx = x1 - overlay::text_width(close.c_str(), s);
        overlay::text(cx, y, s, close.c_str(), kDim);
        const float ex = cx - 3.0f * cw - overlay::text_width(edits.c_str(), s);
        overlay::text(ex, y, s, edits.c_str(), g_edits != 0 ? kEdit : kDim);
        const std::string name = g_haveDb ? g_dbName + (g_stale ? " (NOT WHAT THE GAME LOADED)" : "") : "NO DATABASE FILE";
        overlay::text(ex - 3.0f * cw - overlay::text_width(name.c_str(), s), y, s, name.c_str(), g_stale ? kBad : kDim);
    }
    y += lh * 1.5f;

    /* the search box and the buttons */
    {
        float x = x0;
        x = overlay::text(x, y, s, "SEARCH ", g_searching ? kTitle : kDim);
        const int boxCells = 30;
        overlay::rect(x - 2.0f * s, y - 2.0f * s, boxCells * cw + 4.0f * s, lh, g_searching ? kField : kBox);
        const std::string shown = fit(g_search, boxCells - 2) + (g_searching ? "_" : "");
        overlay::text(x, y, s, shown.c_str(), g_search.empty() && !g_searching ? kDim : kText);
        lay.buttons.push_back({x - 2.0f * s, x + boxCells * cw, y - 2.0f * s, y + lh, kActSearch});
        x += (boxCells + 2) * cw;
        static const struct {
            const char *text;
            int action;
        } kButtons[] = {{"CTRL+T THIS CAR", kActThisCar},
                        {"CTRL+M MODSCRIPTS", kActScripts},
                        {"CTRL+S SAVE AS MODSCRIPT", kActSaveScript},
                        {"CTRL+D SAVE TO PARAMDB", kActSaveDb},
                        {"CTRL+R RESET ALL", kActResetAll}};
        for (const auto &bt : kButtons) {
            const float w = overlay::text_width(bt.text, s);
            if (x + w > x1) {                   /* (a narrow window: the rest on a line of their own) */
                x = x0 + 3.0f * s;
                y += lh * 1.3f;
            }
            overlay::rect(x - 3.0f * s, y - 2.0f * s, w + 6.0f * s, lh, kBox);
            /* (PC 2026-12-09: a disc image's game has no file to save into) */
            overlay::text(x, y, s, bt.text, bt.action == kActSaveDb && g_discCopy ? kDim : kHead);
            lay.buttons.push_back({x - 3.0f * s, x + w + 3.0f * s, y - 2.0f * s, y + lh, bt.action});
            x += w + 3.0f * cw;
        }
    }
    y += lh * 1.7f;

    /* the three panes */
    const bool searching = !g_search.empty();
    const int tabCells = 23, rowCells = searching ? 62 : 38;
    const float gap = 2.0f * cw;
    lay.tablesShown = !searching;
    lay.x[kTables] = x0;
    lay.w[kTables] = searching ? 0.0f : tabCells * cw;
    lay.x[kRows] = searching ? x0 : x0 + lay.w[kTables] + gap;
    lay.w[kRows] = std::min(rowCells, cols / 2) * cw;
    lay.x[kFields] = lay.x[kRows] + lay.w[kRows] + gap;
    lay.w[kFields] = x1 - lay.x[kFields];
    const float infoH = lh * 7.0f;
    int ti = -1, r = -1;
    const bool haveRow = cur_row(&ti, &r);
    {
        char head[96];
        if (!searching) {
            overlay::text(lay.x[kTables], y, s, "TABLES", kHead);
            snprintf(head, sizeof(head), "%s: %d ROWS", g_selTab < (int)g_tabs.size() ? g_tabs[(size_t)g_selTab].def->name : "",
                     (int)g_list.size());
        } else {
            snprintf(head, sizeof(head), "FOUND IN EVERY TABLE: %d ROWS", (int)g_list.size());
        }
        overlay::text(lay.x[kRows], y, s, head, kHead);
        /* the columns pane's head: the row, and at its right the filter */
        const int fcells = (int)(lay.w[kFields] / cw);
        std::string find = g_colSearching || !g_colFilter.empty()
                               ? "COLUMNS WITH: " + fit(g_colFilter, 16) + (g_colSearching ? "_" : "")
                               : std::string("CTRL+F FIND A COLUMN");
        int findCells = overlay::text_cells(find.c_str());
        if (findCells + 12 > fcells && !g_colSearching && g_colFilter.empty())
            findCells = 0;                      /* (no room for the hint) */
        if (findCells > 0) {
            const float fx = lay.x[kFields] + lay.w[kFields] - findCells * cw;
            if (g_colSearching)
                overlay::rect(fx - 2.0f * s, y - 2.0f * s, findCells * cw + 4.0f * s, lh, kField);
            overlay::text(fx, y, s, find.c_str(), g_colSearching ? kTitle : g_colFilter.empty() ? kDim : kEdit);
            lay.buttons.push_back({fx - 2.0f * s, fx + findCells * cw, y - 2.0f * s, y + lh, kActColumn});
        }
        if (haveRow) {
            const Tab &t = g_tabs[(size_t)ti];
            const std::string h = std::string(t.def->name) + "  " + t.labels[(size_t)r];
            overlay::text(lay.x[kFields], y, s, fit(h, fcells - (findCells > 0 ? findCells + 2 : 0)).c_str(),
                          t.rowEdits[(size_t)r] != 0 ? kEdit : kHead);
        }
    }
    y += lh * 1.3f;
    lay.listY = y;
    lay.lines = std::max(1, (int)((py + ph - pad - infoH - y) / lh));
    /* each pane's choice kept in view */
    for (int p = 0; p < kPanes; p++) {
        const int n = pane_count(p), sel = *pane_sel(p);
        g_scroll[p] = std::max(0, std::min(g_scroll[p], std::max(0, n - lay.lines)));
        if (g_follow[p]) {
            if (sel < g_scroll[p])
                g_scroll[p] = sel;
            if (sel >= g_scroll[p] + lay.lines)
                g_scroll[p] = sel - lay.lines + 1;
        }
    }
    auto bar = [&](int pane, int line) {
        overlay::rect(lay.x[pane] - 2.0f * s, lay.listY + line * lh - 1.0f * s, lay.w[pane] + 4.0f * s, lh,
                      g_pane == pane ? kBar : kBarIdle);
    };
    /* the line under the pointer, while the mouse is in use (the pointer
     * itself is Windows': window.cpp) */
    if (g_modal == kNoModal && g_mouseX >= 0 && GetTickCount64() - g_mouseMoved < 4000 && g_mouseY >= lay.listY &&
        g_mouseY < lay.listY + lay.lines * lh)
        for (int p = 0; p < kPanes; p++) {
            const int line = (int)((g_mouseY - lay.listY) / lh);
            if (lay.w[p] > 0 && g_mouseX >= lay.x[p] - 4 && g_mouseX < lay.x[p] + lay.w[p] + 4 &&
                g_scroll[p] + line < pane_count(p))
                overlay::rect(lay.x[p] - 2.0f * s, lay.listY + line * lh - 1.0f * s, lay.w[p] + 4.0f * s, lh, kHover);
        }
    if (!searching)
        for (int i = 0; i < lay.lines && g_scroll[kTables] + i < (int)g_tabs.size(); i++) {
            const int k = g_scroll[kTables] + i;
            const Tab &t = g_tabs[(size_t)k];
            if (k == g_selTab)
                bar(kTables, i);
            char n[16];
            snprintf(n, sizeof(n), "%d", t.rows);
            const uint32_t col = t.edits != 0 ? kEdit : t.rows == 0 ? kDim : kText;
            overlay::text(lay.x[kTables], lay.listY + i * lh, s, fit(t.def->name, tabCells - 6).c_str(), col);
            overlay::text(lay.x[kTables] + lay.w[kTables] - overlay::text_width(n, s), lay.listY + i * lh, s, n, kDim);
        }
    for (int i = 0; i < lay.lines && g_scroll[kRows] + i < (int)g_list.size(); i++) {
        const int k = g_scroll[kRows] + i;
        const Tab &t = g_tabs[(size_t)g_list[(size_t)k].first];
        const int rec = g_list[(size_t)k].second;
        if (k == g_selRow)
            bar(kRows, i);
        const uint32_t col = t.rowEdits[(size_t)rec] != 0 ? kEdit : kText;
        float x = lay.x[kRows];
        const int cells = (int)(lay.w[kRows] / cw);
        if (searching) {
            overlay::text(x, lay.listY + i * lh, s, fit(t.def->name, 16).c_str(), kDim);
            x += 17.0f * cw;
        }
        overlay::text(x, lay.listY + i * lh, s, fit(t.labels[(size_t)rec], cells - (searching ? 17 : 0)).c_str(), col);
    }
    const int nameCells = std::max(10, std::min(26, (int)(lay.w[kFields] / cw) - 14));
    if (haveRow) {
        const Tab &t = g_tabs[(size_t)ti];
        const int valueCells = std::max(4, (int)(lay.w[kFields] / cw) - nameCells - 1);
        const std::vector<int> &f = fields(ti);
        if (f.empty())
            overlay::text(lay.x[kFields], lay.listY, s, "NO COLUMN OF THIS TABLE HAS THAT IN ITS NAME", kDim);
        for (int i = 0; i < lay.lines && g_scroll[kFields] + i < (int)f.size(); i++) {
            const int k = g_scroll[kFields] + i, ci = f[(size_t)k];
            const Column &c = t.def->columns[ci];
            const bool changed = cell_changed(ti, r, ci), ro = !editable(c.type);
            const float ly = lay.listY + i * lh, vx = lay.x[kFields] + (nameCells + 1) * cw;
            if (k == g_selField)
                bar(kFields, i);
            overlay::text(lay.x[kFields], ly, s, fit(c.name, nameCells).c_str(), changed ? kEdit : ro ? kDim : kText);
            if (k == g_selField && g_editing) {
                overlay::rect(vx - 2.0f * s, ly - 1.0f * s, valueCells * cw + 4.0f * s, lh, kField);
                overlay::text(vx, ly, s, (fit(g_editText, valueCells - 1) + "_").c_str(), kTitle);
            } else {
                std::string v = cell_text(ti, r, ci);
                if (v.empty() && c.type == Type::Id)
                    v = "-";
                overlay::text(vx, ly, s, fit(v, valueCells).c_str(), changed ? kEdit : ro ? kDim : kText);
            }
        }
    }
    /* the box under the panes: the chosen column, what was done, the keys */
    y = py + ph - pad - infoH + lh * 0.5f;
    overlay::rect(x0, y - lh * 0.3f, x1 - x0, b, kFrame);
    int ci = -1;
    if (haveRow && g_selField >= 0 && g_selField < (int)fields(ti).size()) {
        const Tab &t = g_tabs[(size_t)ti];
        ci = fields(ti)[(size_t)g_selField];
        const Column &c = t.def->columns[ci];
        std::string head = std::string(t.def->name) + "." + c.name + "   " + type_name(c.type);
        if (is_number(c.type) && c.type != Type::F32) {
            long long lo, hi;
            int_range(c.type, &lo, &hi);
            head += " " + std::to_string(lo) + " .. " + std::to_string(hi);
        }
        float x = overlay::text(x0, y, s, head.c_str(), kHead);
        const auto it = g_orig.find(cell_key(ti, r, ci));
        if (it != g_orig.end()) {
            std::string was = raw_text(c, it->second);
            if (was.empty())
                was = "-";
            overlay::text(x + 3.0f * cw, y, s, ("THE DATABASE'S: " + was + "   (DELETE PUTS IT BACK)").c_str(), kEdit);
        }
        /* the column's meaning, on two lines */
        std::string doc = c.doc != nullptr ? c.doc : "";
        for (int line = 0; line < 2 && !doc.empty(); line++) {
            std::string part = doc;
            if ((int)part.size() > cols) {
                size_t cut = part.rfind(' ', (size_t)cols);
                if (cut == std::string::npos || cut < (size_t)cols / 2)
                    cut = (size_t)cols;
                part.erase(cut);
            }
            doc.erase(0, part.size());
            while (!doc.empty() && doc[0] == ' ')
                doc.erase(doc.begin());
            overlay::text(x0, y + lh * (float)(line + 1), s, (line == 1 ? fit(part + (doc.empty() ? "" : " ..."), cols) : part).c_str(),
                          kText);
        }
    }
    overlay::text(x0, y + lh * 3.2f, s, fit(g_status, cols).c_str(), g_statusBad ? kBad : kEdit);
    {
        /* the keys, over two lines */
        static const char *const kKeys[] = {"TAB / ARROWS: MOVE", "TYPE: SEARCH THE LABELS, OR A COLUMN'S VALUE", "ENTER: TAKE IT",
                                            "LEFT / RIGHT: STEP A NUMBER (SHIFT x10, CTRL x100)", "DELETE: THE DATABASE'S VALUE",
                                            "CTRL+F: FIND", "WHEEL: SCROLL", "CLICK: CHOOSE (TWICE: EDIT)", "ESC: BACK"};
        std::string lines[2];
        int at = 0;
        for (const char *k : kKeys) {
            const int need = (int)lines[at].size() + (lines[at].empty() ? 0 : 3) + (int)strlen(k);
            if (need > cols && at == 0 && !lines[0].empty())
                at = 1;
            if ((int)lines[at].size() + (lines[at].empty() ? 0 : 3) + (int)strlen(k) > cols)
                break;
            lines[at] += (lines[at].empty() ? "" : "   ") + std::string(k);
        }
        overlay::text(x0, y + lh * 4.3f, s, lines[0].c_str(), kDim);
        overlay::text(x0, y + lh * 5.3f, s, lines[1].c_str(), kDim);
    }

    /* a question, the modscripts, a modscript's name: a box over the panes */
    if (g_modal != kNoModal) {
        std::vector<std::pair<std::string, uint32_t>> lines;
        if (g_modal == kModConfirm && g_askStep < (int)g_ask.size()) {
            const std::vector<std::string> &q = g_ask[(size_t)g_askStep];
            for (size_t i = 0; i < q.size(); i++)
                lines.push_back({q[i], i == 0 ? kTitle : kText});
            lines.push_back({"", kText});
            if (g_ask.size() > 1)
                lines.push_back({"WARNING " + std::to_string(g_askStep + 1) + " OF " + std::to_string(g_ask.size()), kBad});
            lines.push_back({"Y: YES     ANY OTHER KEY: NO", kEdit});
        } else if (g_modal == kModScripts) {
            lines.push_back({"MODSCRIPTS", kTitle});
            lines.push_back({shown_path(scripts_dir()), kDim});
            lines.push_back({"", kText});
            if (g_scripts.empty())
                lines.push_back({"NONE YET: CTRL+S SAVES THE CHANGED VALUES AS ONE", kDim});
            for (size_t i = 0; i < g_scripts.size(); i++) {
                char l[200];
                snprintf(l, sizeof(l), "%s %-3s  %-40s %5d VALUES %5d ROWS", (int)i == g_scriptSel ? ">" : " ",
                         g_scripts[i].on ? "ON" : "OFF", fit(g_scripts[i].name, 40).c_str(), g_scripts[i].values,
                         g_scripts[i].rows);
                lines.push_back({l, g_scripts[i].on ? kEdit : kText});
            }
            lines.push_back({"", kText});
            lines.push_back({"UP / DOWN CHOOSE   ENTER: ON / OFF (ITS VALUES POKED / PUT BACK)   ESC CLOSE", kDim});
            lines.push_back({"ROWS ADDED OR REMOVED AND TEXTS: AT THE NEXT START OF THE GAME", kDim});
        } else if (g_modal == kModName) {
            lines.push_back({"SAVE ALL " + std::to_string(g_edits) + " CHANGED VALUES AS A MODSCRIPT", kTitle});
            lines.push_back({"", kText});
            lines.push_back({"NAME: " + g_nameText + "_", kText});
            lines.push_back({"", kText});
            for (size_t i = 0; i < g_scripts.size(); i++)
                lines.push_back({std::string((int)i == g_scriptSel ? "> " : "  ") + g_scripts[i].name, (int)i == g_scriptSel ? kEdit : kDim});
            lines.push_back({"", kText});
            lines.push_back({"TYPE A NEW NAME, OR UP / DOWN: ONE TO OVERWRITE   ENTER SAVES   ESC CANCELS", kDim});
        }
        int wide = 30;
        for (const auto &l : lines)
            wide = std::max(wide, overlay::text_cells(l.first.c_str()));
        wide = std::min(wide, cols - 6);
        const float mw = (wide + 4) * cw, mh = ((float)lines.size() + 2.0f) * lh;
        const float mx = std::floor(((float)bw - mw) * 0.5f), my = std::floor(((float)bh - mh) * 0.5f);
        overlay::rect(mx, my, mw, mh, rgba(14, 18, 26, 252));
        frame(mx, my, mw, mh, b, g_modal == kModConfirm && g_ask.size() > 1 ? kBad : kFrame);
        for (size_t i = 0; i < lines.size(); i++) {
            std::string l = lines[i].first;
            /* a path too long for the box keeps its end (the file's name) */
            if (l.size() > 3 && l[1] == ':' && l[2] == '/' && overlay::text_cells(l.c_str()) > wide) {
                l = l.substr(l.size() - (size_t)std::min((int)l.size(), std::max(1, wide - 2)));
                while (!l.empty() && ((unsigned char)l[0] & 0xC0) == 0x80)
                    l.erase(l.begin());         /* (a whole UTF-8 character) */
                l = ".." + l;
            }
            overlay::text(mx + 2.0f * cw, my + lh * ((float)i + 1.0f), s, fit(l, wide).c_str(), lines[i].second);
        }
    }
    g_lay = lay;
}

/* ---- the keys ---------------------------------------------------------------- */

bool name_char(unsigned ch)
{
    return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_' || ch == '-' ||
           ch == '.' || ch == ' ';
}

void modal_key(int vk)
{
    if (g_modal == kModConfirm) {
        g_eatChar = true;                       /* (the answer's character is not typed into what comes after) */
        if (vk != 'Y') {
            g_modal = kNoModal;
            status("NOT DONE", true);
            return;
        }
        if (++g_askStep < (int)g_ask.size())
            return;
        g_modal = kNoModal;
        if (g_askAction == kActSaveDb) {
            do_save_db();
        } else if (g_askAction == kActResetAll) {
            reset_all();
            status("EVERY VALUE AS THE DATABASE GAVE IT");
        } else if (g_askAction == kActSaveScript) {
            do_save_script(g_nameText);
        }
        return;
    }
    if (g_modal == kModScripts) {
        const int n = (int)g_scripts.size();
        if (vk == VK_ESCAPE)
            g_modal = kNoModal;
        else if (vk == VK_UP && n > 0)
            g_scriptSel = (g_scriptSel + n - 1) % n;
        else if (vk == VK_DOWN && n > 0)
            g_scriptSel = (g_scriptSel + 1) % n;
        else if ((vk == VK_RETURN || vk == VK_SPACE) && g_scriptSel >= 0 && g_scriptSel < n) {
            Script &sc = g_scripts[(size_t)g_scriptSel];
            sc.on = !sc.on;
            WritePrivateProfileStringA(kIniSection, sc.name.c_str(), sc.on ? "on" : "off", scripts_ini().c_str());
            /* off: its cells back to the database's.  Then every script on, in
             * their names' order - what the next start will give (its rows,
             * texts and other databases' values: at the next start) */
            int missing = 0, atStart = 0, done = apply_script(sc.name, sc.on, &missing, &atStart);
            apply_addon_scripts(false);         /* PC (2026-12-04): the add-on cars' values, under the scripts' */
            for (const Script &o : g_scripts)
                if (o.on) {
                    int m = 0, s0 = 0;
                    apply_script(o.name, true, &m, &s0);
                }
            tell_game();
            pclog::write("param editor: modscript %s %s: %d values; %d lines not taken (no such row or column in this "
                         "database, or not a value of the column); %d rows or values at the next start",
                         sc.name.c_str(), sc.on ? "on" : "off", done, missing, atStart);
            status("MODSCRIPT " + sc.name + (sc.on ? " ON: " : " OFF: ") + std::to_string(done) + " VALUES" +
                       (missing != 0 ? ", " + std::to_string(missing) + " LINES NOT IN THIS DATABASE" : "") +
                       (atStart != 0 ? ", " + std::to_string(atStart) + " ROWS / TEXTS AT THE NEXT START" : ""),
                   missing != 0);
        }
        return;
    }
    if (g_modal == kModName) {
        const int n = (int)g_scripts.size();
        if (vk == VK_ESCAPE) {
            g_modal = kNoModal;
        } else if ((vk == VK_UP || vk == VK_DOWN) && n > 0) {
            g_scriptSel = g_scriptSel < 0 ? (vk == VK_DOWN ? 0 : n - 1) : (g_scriptSel + (vk == VK_DOWN ? 1 : n - 1)) % n;
            g_nameText = g_scripts[(size_t)g_scriptSel].name;
        } else if (vk == VK_BACK) {
            if (!g_nameText.empty())
                g_nameText.pop_back();
            g_scriptSel = -1;
        } else if (vk == VK_RETURN) {
            while (!g_nameText.empty() && g_nameText.back() == ' ')
                g_nameText.pop_back();
            if (g_nameText.empty()) {
                status("A MODSCRIPT NEEDS A NAME", true);
                return;
            }
            bool exists = false;
            int rows = 0;
            for (const Script &sc : g_scripts)
                if (_stricmp(sc.name.c_str(), g_nameText.c_str()) == 0) {
                    exists = true;
                    rows = sc.rows;
                }
            if (rows != 0) {
                /* PC (2026-12-02): an add-on's rows would be lost (the
                 * editor writes values only) */
                status("MODSCRIPT " + g_nameText + " ADDS OR REMOVES ROWS: SAVE UNDER ANOTHER NAME", true);
                return;
            }
            if (exists) {
                ask({{"OVERWRITE MODSCRIPT " + g_nameText + "?", "", "ITS VALUES ARE REPLACED BY THE " + std::to_string(g_edits) +
                                                                          " CHANGED NOW."}},
                    kActSaveScript);
            } else {
                g_modal = kNoModal;
                do_save_script(g_nameText);
            }
        }
        return;
    }
}

} // namespace

void set_backend(const Backend *backend)
{
    std::lock_guard<std::mutex> l(g_lock);
    g_backend = backend;
}

void apply_modscripts()
{
    std::lock_guard<std::mutex> l(g_lock);
    const std::vector<Script> scripts = list_scripts();
    bool any = addon_scripts_set();             /* PC (2026-12-04): the add-on cars' modscripts */
    for (const Script &s : scripts)
        any = any || s.on;
    if (!any)
        return;                                 /* (the tables are read when the editor first opens) */
    build();
    apply_addon_scripts(true);
    for (const Script &s : scripts) {
        if (!s.on)
            continue;
        int missing = 0, atStart = 0;
        const int done = apply_script(s.name, true, &missing, &atStart);
        pclog::write("param editor: modscript %s: %d values poked; %d lines not taken (no such row or column in this "
                     "database, or not a value of the column); %d rows and values built in at the start",
                     s.name.c_str(), done, missing, atStart);
    }
    g_poked = false;                            /* (nothing is built from the tables yet) */
}

void shutdown()
{
    std::lock_guard<std::mutex> l(g_lock);
    remove_disc_copy();
}

void toggle()
{
    std::lock_guard<std::mutex> l(g_lock);
    const bool on = !g_shown.load();
    if (on) {
        build();
        g_editing = false;
        g_searching = false;
        g_colSearching = false;
        g_modal = kNoModal;
        g_listOld = true;
    }
    g_shown = on;
}

void hide()
{
    g_shown = false;
}

bool shown()
{
    return g_shown.load(std::memory_order_relaxed);
}

bool key(int vk, bool repeat, bool ctrl, bool shift)
{
    if (vk >= VK_F1 && vk <= VK_F24)
        return false;                           /* the hotkeys' */
    if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LSHIFT ||
        vk == VK_RSHIFT)
        return true;
    std::lock_guard<std::mutex> l(g_lock);
    if (!g_shown.load())
        return false;
    g_eatChar = false;
    if (g_modal != kNoModal) {
        if (!repeat || vk == VK_UP || vk == VK_DOWN || vk == VK_BACK)
            modal_key(vk);
        return true;
    }
    if (ctrl) {
        if (repeat)
            return true;
        switch (vk) {
        case 'F': act(g_pane == kFields ? kActColumn : kActSearch); break;
        case 'T': act(kActThisCar); break;
        case 'M': act(kActScripts); break;
        case 'S': act(kActSaveScript); g_nameText.clear(); break;
        case 'D': act(kActSaveDb); break;
        case 'R': act(kActResetAll); break;
        case VK_LEFT:
        case VK_RIGHT:
            if (g_pane == kFields && !g_editing)
                step_cell(vk == VK_RIGHT ? 1 : -1, shift, true);
            break;
        }
        return true;
    }
    if (g_editing) {
        if (vk == VK_RETURN)
            commit_edit();
        else if (vk == VK_ESCAPE)
            g_editing = false;
        else if (vk == VK_BACK) {
            if (g_editFresh)
                g_editText.clear();
            else if (!g_editText.empty())
                g_editText.pop_back();
            g_editFresh = false;
        } else if (vk == VK_UP || vk == VK_DOWN) {
            commit_edit();
            if (!g_editing)
                select(kFields, g_selField + (vk == VK_DOWN ? 1 : -1));
        }
        return true;
    }
    if (g_colSearching) {
        if (vk == VK_ESCAPE) {
            if (g_colFilter.empty())
                g_colSearching = false;
            else
                set_col_filter("");
        } else if (vk == VK_BACK) {
            if (!g_colFilter.empty()) {
                std::string f = g_colFilter;
                f.pop_back();
                set_col_filter(f);
            }
        } else if (vk == VK_RETURN || vk == VK_DOWN || vk == VK_TAB) {
            g_colSearching = false;
        }
        return true;
    }
    if (g_searching) {
        if (vk == VK_ESCAPE) {
            if (g_search.empty())
                g_searching = false;
            else
                set_search("");
        } else if (vk == VK_BACK) {
            if (!g_search.empty()) {
                std::string sr = g_search;
                sr.pop_back();
                set_search(sr);
            }
        } else if (vk == VK_RETURN || vk == VK_DOWN || vk == VK_TAB) {
            g_searching = false;
            g_pane = kRows;
        }
        return true;
    }
    const int page = std::max(1, g_lay.lines - 1);
    switch (vk) {
    case VK_ESCAPE:
        if (g_pane == kFields && !g_colFilter.empty())
            set_col_filter("");
        else if (!g_search.empty())
            set_search("");
        else
            g_shown = false;
        break;
    case VK_TAB: {
        const int first = g_search.empty() ? kTables : kRows;
        g_pane = shift ? (g_pane <= first ? kFields : g_pane - 1) : (g_pane >= kFields ? first : g_pane + 1);
        break;
    }
    case VK_UP: select(g_pane, *pane_sel(g_pane) - 1); break;
    case VK_DOWN: select(g_pane, *pane_sel(g_pane) + 1); break;
    case VK_PRIOR: select(g_pane, *pane_sel(g_pane) - page); break;
    case VK_NEXT: select(g_pane, *pane_sel(g_pane) + page); break;
    case VK_HOME: select(g_pane, 0); break;
    case VK_END: select(g_pane, pane_count(g_pane) - 1); break;
    case VK_LEFT:
        if (g_pane == kFields)
            step_cell(-1, shift, false);
        else if (g_pane == kRows && g_search.empty())
            g_pane = kTables;
        break;
    case VK_RIGHT:
        if (g_pane == kFields)
            step_cell(1, shift, false);
        else
            g_pane = g_pane + 1;
        break;
    case VK_RETURN:
        if (g_pane == kFields) {
            int ti, r, ci;
            if (cur_cell(&ti, &r, &ci)) {
                if (editable(g_tabs[(size_t)ti].def->columns[ci].type)) {
                    g_editing = true;
                    g_editFresh = true;
                    g_editText = cell_text(ti, r, ci);
                } else {
                    status("THIS COLUMN IS SHOWN, NOT EDITED", true);
                }
            }
        } else {
            g_pane = g_pane + 1;
        }
        break;
    case VK_DELETE:
        if (g_pane == kFields)
            reset_cell();
        break;
    case VK_BACK:
        if (g_pane != kFields && !g_search.empty()) {
            std::string sr = g_search;
            sr.pop_back();
            set_search(sr);
        }
        break;
    }
    return true;
}

void character(unsigned ch)
{
    if (ch < 0x20 || ch == 0x7F || ch > 0x7E)
        return;                                 /* (the control characters are the keys'; the names are ASCII) */
    std::lock_guard<std::mutex> l(g_lock);
    if (!g_shown.load())
        return;
    if (g_eatChar) {
        g_eatChar = false;
        return;
    }
    if (g_modal == kModName) {
        if (name_char(ch) && g_nameText.size() < 40) {
            g_nameText.push_back((char)ch);
            g_scriptSel = -1;
        }
        return;
    }
    if (g_modal != kNoModal)
        return;
    if (g_editing) {
        if (g_editFresh)
            g_editText.clear();
        g_editFresh = false;
        if (g_editText.size() < 60)
            g_editText.push_back((char)ch);
        return;
    }
    if (g_colSearching) {
        if (g_colFilter.size() < 27)
            set_col_filter(g_colFilter + (char)ch);
        return;
    }
    if (g_pane == kFields && !g_searching) {
        /* a value typed over the chosen column's */
        int ti, r, ci;
        if (cur_cell(&ti, &r, &ci) && editable(g_tabs[(size_t)ti].def->columns[ci].type)) {
            g_editing = true;
            g_editFresh = false;
            g_editText.assign(1, (char)ch);
        }
        return;
    }
    if (g_search.size() < 40)
        set_search(g_search + (char)ch);
}

void mouse(int x, int y, int clientW, int clientH, bool click, int wheel)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (!g_shown.load() || clientW <= 0 || clientH <= 0)
        return;
    const Layout &lay = g_lay;
    const float mx = (float)x * (float)lay.bw / (float)clientW, my = (float)y * (float)lay.bh / (float)clientH;
    if (mx != g_mouseX || my != g_mouseY || click || wheel != 0)
        g_mouseMoved = GetTickCount64();
    g_mouseX = mx;
    g_mouseY = my;
    if (g_modal != kNoModal || (!click && wheel == 0))
        return;
    int pane = -1;
    for (int p = 0; p < kPanes; p++)
        if (lay.w[p] > 0 && mx >= lay.x[p] - 4 && mx < lay.x[p] + lay.w[p] + 4 && my >= lay.listY &&
            my < lay.listY + lay.lines * lay.lineH)
            pane = p;
    if (wheel != 0) {
        const int p = pane >= 0 ? pane : g_pane;
        const int n = pane_count(p);
        /* the view alone: the choice stays where it is (a key brings the
         * view back to it) */
        g_scroll[p] = std::max(0, std::min(std::max(0, n - lay.lines), g_scroll[p] - wheel * 3));
        g_follow[p] = false;
        return;
    }
    for (const Layout::Button &bt : lay.buttons)
        if (mx >= bt.x0 && mx < bt.x1 && my >= bt.y0 && my < bt.y1) {
            if (g_editing)
                g_editing = false;
            if (bt.action == kActSaveScript)
                g_nameText.clear();
            g_searching = false;
            g_colSearching = false;
            act(bt.action);
            return;
        }
    if (pane < 0)
        return;
    const int line = g_scroll[pane] + (int)((my - lay.listY) / lay.lineH);
    if (line >= pane_count(pane))
        return;
    const ULONGLONG now = GetTickCount64();
    const bool again = pane == kFields && g_pane == kFields && line == g_lastClickLine && now - g_lastClick < 500;
    g_lastClick = now;
    g_lastClickLine = pane == kFields ? line : -1;
    g_searching = false;
    g_colSearching = false;
    if (g_editing && !(pane == kFields && line == g_selField))
        g_editing = false;
    g_pane = pane;
    select(pane, line);
    if (again && !g_editing) {
        int ti, r, ci;
        if (cur_cell(&ti, &r, &ci) && editable(g_tabs[(size_t)ti].def->columns[ci].type)) {
            g_editing = true;
            g_editFresh = true;
            g_editText = cell_text(ti, r, ci);
        }
    }
}

void present(ID3D11RenderTargetView *bb)
{
    if (bb == nullptr || !g_shown.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> l(g_lock);
    if (!g_shown.load() || !overlay::begin())
        return;
    int bw, bh;
    overlay::size(&bw, &bh);
    draw(bw, bh);
    overlay::end(bb);
}

/* ---- for tests ---------------------------------------------------------------- */

namespace {
bool test_cell(const char *table, const char *label, const char *column, int *ti, int *r, int *ci)
{
    build();
    *ti = find_tab(table);
    *r = *ti >= 0 ? find_row(g_tabs[(size_t)*ti], label) : -1;
    *ci = *r >= 0 ? find_col(g_tabs[(size_t)*ti], column) : -1;
    return *ci >= 0;
}
} // namespace

bool test_get(const char *table, const char *label, const char *column, char *out, size_t n)
{
    std::lock_guard<std::mutex> l(g_lock);
    int ti, r, ci;
    if (!test_cell(table, label, column, &ti, &r, &ci))
        return false;
    snprintf(out, n, "%s", cell_text(ti, r, ci).c_str());
    return true;
}

bool test_set(const char *table, const char *label, const char *column, const char *value)
{
    std::lock_guard<std::mutex> l(g_lock);
    int ti, r, ci;
    std::string why;
    if (!test_cell(table, label, column, &ti, &r, &ci) || !write_cell(ti, r, ci, value, &why))
        return false;
    tell_game();
    return true;
}

int test_edits()
{
    std::lock_guard<std::mutex> l(g_lock);
    return g_edits;
}

void test_state(char *out, size_t n)
{
    std::lock_guard<std::mutex> l(g_lock);
    int ti = -1, r = -1, ci = -1;
    const bool row = g_built && cur_row(&ti, &r);
    const bool cell = row && cur_cell(&ti, &r, &ci);
    std::string buttons;
    for (const Layout::Button &b : g_lay.buttons)
        buttons += " b" + std::to_string(b.action) + "=" + std::to_string((int)((b.x0 + b.x1) / 2)) + "," +
                   std::to_string((int)((b.y0 + b.y1) / 2));
    snprintf(out, n,
             "shown=%d pane=%d table=%s row=%s col=%s rows=%d search=[%s] searching=%d colfilter=[%s] colsearching=%d fields=%d "
             "modal=%d step=%d editing=%d edit=[%s] "
             "edits=%d scroll=%d,%d,%d sel=%d,%d,%d lines=%d listY=%d lineH=%d x=%d,%d,%d w=%d,%d,%d bb=%dx%d%s status=[%s]",
             (int)g_shown.load(), g_pane, row ? g_tabs[(size_t)ti].def->name : "-",
             row ? g_tabs[(size_t)ti].labels[(size_t)r].c_str() : "-", cell ? g_tabs[(size_t)ti].def->columns[ci].name : "-",
             (int)g_list.size(), g_search.c_str(), (int)g_searching, g_colFilter.c_str(), (int)g_colSearching,
             row ? (int)fields(ti).size() : 0, g_modal, g_askStep, (int)g_editing, g_editText.c_str(),
             g_edits, g_scroll[0], g_scroll[1], g_scroll[2], g_selTab, g_selRow, g_selField, g_lay.lines, (int)g_lay.listY,
             (int)g_lay.lineH, (int)g_lay.x[0], (int)g_lay.x[1], (int)g_lay.x[2], (int)g_lay.w[0], (int)g_lay.w[1],
             (int)g_lay.w[2], g_lay.bw, g_lay.bh, buttons.c_str(), g_status.c_str());
}

} // namespace param_editor
