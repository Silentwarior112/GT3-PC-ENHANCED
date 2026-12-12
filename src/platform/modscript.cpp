/* modscript.cpp - the modscripts (modscript.h).  No original: new PC code
 * (2026-12-02, ROADMAP 114). */
#include "platform/modscript.h"
#include "platform/param_db.h"

#include <sqlite3.h>
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>                    /* PC (2026-12-07, ROADMAP 129): Rows::groups */

namespace modscript {
namespace {

/* ---- text ------------------------------------------------------------------------ */

std::string trim(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos)
        return std::string();
    const size_t b = s.find_last_not_of(" \t");
    return s.substr(a, b - a + 1);
}

std::string lower(std::string s)
{
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
    return s;
}

bool same_name(const std::string &a, const std::string &b)
{
    return _stricmp(a.c_str(), b.c_str()) == 0;
}

std::string utf8(const std::wstring &w)
{
    if (w.empty())
        return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* A value's text as written (trimmed) unquoted; false with the reason when a
 * quoted one does not end well. */
bool unquote(const std::string &in, std::string *out, std::string *why)
{
    const std::string s = trim(in);
    if (s.empty() || s[0] != '"') {
        *out = s;
        return true;
    }
    std::string v;
    size_t i = 1;
    for (; i < s.size() && s[i] != '"'; i++) {
        if (s[i] != '\\') {
            v += s[i];
            continue;
        }
        if (++i >= s.size())
            break;
        switch (s[i]) {
        case 'n': v += '\n'; break;
        case 't': v += '\t'; break;
        case 'r': v += '\r'; break;
        case 'x': {
            const int h = i + 2 < s.size() ? hex_digit(s[i + 1]) : -1, l = h >= 0 ? hex_digit(s[i + 2]) : -1;
            if (l < 0) {
                *why = "\\x without two hexadecimal digits";
                return false;
            }
            v += (char)(h * 16 + l);
            i += 2;
            break;
        }
        default: v += s[i]; break;          /* \" \\ and any other: the character itself */
        }
    }
    if (i >= s.size() || i + 1 != s.size()) {
        *why = i >= s.size() ? "a quoted value without its closing quote" : "text after a quoted value";
        return false;
    }
    *out = v;
    return true;
}

/* x'81B0': a value's bytes (as written, trimmed); false for any other text. */
bool bytes_literal(const std::string &s, std::string *out)
{
    if (s.size() < 3 || (s[0] != 'x' && s[0] != 'X') || s[1] != '\'' || s.back() != '\'' || (s.size() - 3) % 2 != 0)
        return false;
    std::string b;
    for (size_t i = 2; i + 1 < s.size(); i += 2) {
        const int h = hex_digit(s[i]), l = hex_digit(s[i + 1]);
        if (h < 0 || l < 0)
            return false;
        b += (char)(h * 16 + l);
    }
    if (out != nullptr)
        *out = b;
    return true;
}

/* A cell's value as written (after the '='): unquoted, or bytes. */
bool cell_value(const std::string &raw, Cell *c, std::string *why)
{
    const std::string s = trim(raw);
    if (bytes_literal(s, &c->value)) {
        c->bytes = true;
        return true;
    }
    return unquote(s, &c->value, why);
}

/* The words of a statement's head (a quoted one may hold spaces). */
bool words(const std::string &s, std::vector<std::string> *out, std::string *why)
{
    out->clear();
    size_t i = 0;
    while (true) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
            i++;
        if (i >= s.size())
            return true;
        if (s[i] == '"') {
            size_t j = i + 1;
            while (j < s.size() && !(s[j] == '"' && s[j - 1] != '\\'))
                j++;
            std::string w;
            if (j >= s.size() || !unquote(s.substr(i, j - i + 1), &w, why)) {
                if (why->empty())
                    *why = "a quoted name without its closing quote";
                return false;
            }
            out->push_back(w);
            i = j + 1;
        } else {
            size_t j = i;
            while (j < s.size() && s[j] != ' ' && s[j] != '\t')
                j++;
            out->push_back(s.substr(i, j - i));
            i = j;
        }
    }
}

/* ---- numbers ---------------------------------------------------------------------- */

bool whole_of(const std::string &s, long long *v)
{
    if (s.empty())
        return false;
    const size_t sign = s[0] == '-' || s[0] == '+' ? 1 : 0;
    const bool hex = s.size() > sign + 2 && s[sign] == '0' && (s[sign + 1] == 'x' || s[sign + 1] == 'X');
    char *e = nullptr;
    *v = _strtoi64(s.c_str(), &e, hex ? 16 : 10);
    return e != nullptr && *e == 0 && s.size() > sign;
}

bool real_of(const std::string &s, double *v)
{
    if (s.empty())
        return false;
    char *e = nullptr;
    *v = std::strtod(s.c_str(), &e);
    return e != nullptr && *e == 0 && *v == *v;
}

/* ---- the tables --------------------------------------------------------------------- */

struct Known {
    const char *table, *group, *key, *order;
    bool whole;
};
/* The tables whose rows are not named by a Label (the rest are, else by
 * Code, else by Name): the colours, the texts, the product configs'. */
const Known kKnown[] = {
    {"CAR_COLOR", "Car", "Color", "Position", true},
    {"COLOR", nullptr, "Code", nullptr, false},
    {"TEXTS", nullptr, "Name", nullptr, false},
    {"general", nullptr, "setting", nullptr, false},
    {"events", nullptr, "event", nullptr, false},
    {"best_times", nullptr, "course", nullptr, false},
    {"services", nullptr, "service", nullptr, false},
    {"cars", "category", "car", "position", false},
    {"courses", "list", "course", "position", false},
    {"prizes", "prize_set", "car", "position", false},
    {"demos", nullptr, "race", "position", false},
    {"card_demos", nullptr, "demo", "position", false},
};

const char kColors[] = "Colors";        /* CAR_COLOR's row: a car's colours */
const char kCount[] = "Count";          /* PC (2026-12-06): CAR_COLOR's row: how many (the ones Colors does not
                                           name: new colours, their codes made here) */
/* PC (2026-12-06): CAR_COLOR's row: a colour by its name, at place <n> (1 ..):
 * Name<n>, its Japanese name NameJp<n>, its swatch RGB<n> */
const char kName[] = "Name";
const char kNameJp[] = "NameJp";
const char kRgb[] = "RGB";
const char kAfter[] = "After";          /* a list's added row: its place */
const int kMaxCarColors = 255;
/* PC (2026-12-06, ROADMAP 123): a race's opponent added by its name, no
 * place (join_race) */
const char kOpponents[] = "EVENT_OPPONENTS";
const char kOpponentColor[] = "Color";
const int kOpponentPlaces = 32;         /* EVENT Opponent1 .. 32 */
/* PC (2026-12-07, ROADMAP 129): a car put in an event's prize set by the
 * event's name, no place (join_prizes) */
const char kPrizes[] = "EVENT_PRIZES";
const char kPrizeWeight[] = "Weight";

const paramdb::TableDef *schema_of(const std::string &name, bool *region)
{
    *region = false;
    for (const paramdb::TableDef &d : paramdb::param_tables())
        if (same_name(d.name, name)) {
            *region = true;
            return &d;
        }
    for (const paramdb::TableDef &d : paramdb::race_tables())
        if (same_name(d.name, name))
            return &d;
    return nullptr;
}

char schema_type(paramdb::Type t)
{
    switch (t) {
    case paramdb::Type::Label:
    case paramdb::Type::Id: return 'l';
    case paramdb::Type::F32: return 'f';
    case paramdb::Type::Str:
    case paramdb::Type::UStr: return 't';
    default: return 'i';
    }
}

char declared_type(const std::string &decl)
{
    const std::string d = lower(decl);
    if (d.find("int") != std::string::npos)
        return 'i';
    if (d.find("real") != std::string::npos || d.find("floa") != std::string::npos ||
        d.find("doub") != std::string::npos)
        return 'r';
    if (d.find("text") != std::string::npos || d.find("char") != std::string::npos ||
        d.find("clob") != std::string::npos)
        return 't';
    return '?';
}

std::string column_text(sqlite3_stmt *st, int k)
{
    const unsigned char *t = sqlite3_column_text(st, k);
    return t != nullptr ? std::string((const char *)t, (size_t)sqlite3_column_bytes(st, k)) : std::string();
}

/* "label#2" -> "label", 2; "label" -> 1 */
std::string split_nth(const std::string &name, int *nth)
{
    *nth = 1;
    const size_t hash = name.find_last_of('#');
    if (hash != std::string::npos && hash > 0 && hash + 1 < name.size() &&
        name.find_first_not_of("0123456789", hash + 1) == std::string::npos) {
        *nth = std::atoi(name.c_str() + hash + 1);
        if (*nth < 1)
            *nth = 1;
        return name.substr(0, hash);
    }
    return name;
}

std::string with_nth(const std::string &base, int nth)
{
    return nth <= 1 ? base : base + "#" + std::to_string(nth);
}

bool exec(sqlite3 *db, const char *sql, std::string *error)
{
    char *msg = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &msg) == SQLITE_OK)
        return true;
    *error = msg != nullptr ? msg : sqlite3_errmsg(db);
    sqlite3_free(msg);
    return false;
}

/* ---- applying: a table's rows by name ------------------------------------------------ */

/* A value put into a column: the column's index, its text (bytes: a BLOB). */
struct Put {
    int column;
    std::string value;
    bool bytes = false;
};
using Puts = std::vector<Put>;

/* A table being changed: its rows by name (and a list's order), kept in
 * step with what the statements do. */
class Rows {
public:
    Rows(sqlite3 *db, const Table &t) : db_(db), t_(t) {}
    ~Rows()
    {
        for (sqlite3_stmt *s : {ins_, upd_, del_})
            sqlite3_finalize(s);
    }
    bool load(std::string *error);
    bool list() const { return t_.order >= 0 && !t_.wholeList; }

    /* the rowid of row `name' ("base#n"), 0 if none; *base, *nth: its parts.
     * anyCase: a name in another case than the row's finds it too (one row
     * of that spelling: a set's, a remove's - not an add's, whose label in
     * another case is another row) */
    long long find(const std::string &name, bool anyCase, std::string *base = nullptr, int *nth = nullptr) const;
    /* a CAR_COLOR car's rows (by place) */
    const std::vector<long long> *car(const std::string &name) const;

    bool insert(const std::string &base, const Puts &cells, long long *rowid,
                std::string *why);
    bool update(long long rowid, const Puts &cells, bool all, std::string *why);
    bool remove(long long rowid);
    /* a list's row placed after `after' (0: the list's first, -1: after its
     * group's last - a new group's at the list's end) */
    void place(long long rowid, long long after);
    bool set_colors(const std::string &car, const std::vector<long long> &colors, std::string *why);
    bool remove_car(const std::string &car);
    bool finish(std::string *error);    /* a list's positions written in its order */
    /* PC (2026-12-06, ROADMAP 123): a row's columns as text (NULL: ""), in
     * the table's order; false: no such row */
    bool values(long long rowid, std::vector<std::string> *out) const;

    const Table &table() const { return t_; }
    long long group_last(const std::string &group) const;
    /* PC (2026-12-07, ROADMAP 129): a list's groups (its order), a group's
     * rows (its order) */
    std::vector<std::string> groups() const;
    std::vector<long long> group_rows(const std::string &group) const;

private:
    std::string group_of(long long rowid) const;
    bool bind(sqlite3_stmt *st, int arg, const Put &put, std::string *why);
    sqlite3 *db_;
    const Table &t_;
    std::unordered_map<std::string, std::vector<long long>> byName_;  /* base name -> rowids (#1, #2 ...) */
    std::unordered_map<std::string, std::string> lowerName_;            /* lower case -> the base name (one) */
    std::unordered_map<long long, std::string> nameOf_;                 /* rowid -> base name */
    std::vector<long long> seq_;                                       /* a list's rows in order */
    bool reordered_ = false;
    sqlite3_stmt *ins_ = nullptr, *upd_ = nullptr, *del_ = nullptr;
};

bool Rows::load(std::string *error)
{
    std::string cols = "rowid, \"" + t_.columns[(size_t)t_.key] + "\"";
    if (t_.group >= 0)
        cols += ", \"" + t_.columns[(size_t)t_.group] + "\"";
    std::string sql = "SELECT " + cols + " FROM \"" + t_.name + "\" ORDER BY ";
    sql += t_.order >= 0 ? "\"" + t_.columns[(size_t)t_.order] + "\", rowid" : "rowid";
    sqlite3_stmt *st = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) {
        *error = t_.name + ": " + sqlite3_errmsg(db_);
        return false;
    }
    while (sqlite3_step(st) == SQLITE_ROW) {
        const long long rowid = sqlite3_column_int64(st, 0);
        std::string base = column_text(st, 1);
        if (t_.wholeList)
            base = column_text(st, 2);      /* (a car's rows: by the car) */
        else if (t_.group >= 0)
            base = column_text(st, 2) + "/" + base;
        byName_[base].push_back(rowid);
        nameOf_[rowid] = base;
        if (list())
            seq_.push_back(rowid);
    }
    sqlite3_finalize(st);
    for (const auto &kv : byName_) {
        auto it = lowerName_.emplace(lower(kv.first), kv.first);
        if (!it.second && it.first->second != kv.first)
            it.first->second.clear();       /* (two names of one spelling in other cases: neither by case) */
    }
    /* the statements: every column but the rowid */
    std::string names, args, sets;
    for (size_t i = 0; i < t_.columns.size(); i++) {
        names += (i ? ", \"" : "\"") + t_.columns[i] + "\"";
        args += i ? ", ?" : "?";
        sets += (i ? ", \"" : "\"") + t_.columns[i] + "\" = ?" + std::to_string(i + 1);
    }
    const std::string ins = "INSERT INTO \"" + t_.name + "\" (" + names + ") VALUES (" + args + ")";
    const std::string upd = "UPDATE \"" + t_.name + "\" SET " + sets + " WHERE rowid = ?" +
                            std::to_string(t_.columns.size() + 1);
    const std::string del = "DELETE FROM \"" + t_.name + "\" WHERE rowid = ?1";
    if (sqlite3_prepare_v2(db_, ins.c_str(), -1, &ins_, nullptr) != SQLITE_OK ||
        sqlite3_prepare_v2(db_, upd.c_str(), -1, &upd_, nullptr) != SQLITE_OK ||
        sqlite3_prepare_v2(db_, del.c_str(), -1, &del_, nullptr) != SQLITE_OK) {
        *error = t_.name + ": " + sqlite3_errmsg(db_);
        return false;
    }
    return true;
}

long long Rows::find(const std::string &name, bool anyCase, std::string *baseOut, int *nthOut) const
{
    int nth = 1;
    std::string base = split_nth(name, &nth);
    auto it = byName_.find(base);
    if (it == byName_.end() && anyCase) {
        auto low = lowerName_.find(lower(base));
        if (low != lowerName_.end() && !low->second.empty() && byName_.count(low->second)) {
            base = low->second;             /* (the name in another case: the row meant) */
            it = byName_.find(base);
        }
    }
    if (baseOut != nullptr)
        *baseOut = base;
    if (nthOut != nullptr)
        *nthOut = nth;
    if (it == byName_.end() || nth > (int)it->second.size())
        return 0;
    return it->second[(size_t)nth - 1];
}

const std::vector<long long> *Rows::car(const std::string &name) const
{
    auto it = byName_.find(name);
    return it != byName_.end() ? &it->second : nullptr;
}

bool Rows::bind(sqlite3_stmt *st, int arg, const Put &put, std::string *why)
{
    const int column = put.column;
    const std::string &value = put.value;
    const char type = t_.types[(size_t)column];
    if (put.bytes) {
        sqlite3_bind_blob(st, arg, value.data(), (int)value.size(), SQLITE_TRANSIENT);
        return true;
    }
    if (value.empty()) {
        if (type == 't')
            sqlite3_bind_text(st, arg, "", 0, SQLITE_STATIC);
        else
            sqlite3_bind_null(st, arg);
        return true;
    }
    long long w = 0;
    double r = 0;
    switch (type) {
    case 'i':
        if (!whole_of(value, &w)) {
            *why = t_.columns[(size_t)column] + " \"" + value + "\" is not a whole number";
            return false;
        }
        sqlite3_bind_int64(st, arg, w);
        return true;
    case 'f':
    case 'r':
        if (!real_of(value, &r)) {
            *why = t_.columns[(size_t)column] + " \"" + value + "\" is not a number";
            return false;
        }
        sqlite3_bind_double(st, arg, type == 'f' ? (double)(float)r : r);
        return true;
    case '?':
        if (whole_of(value, &w)) {
            sqlite3_bind_int64(st, arg, w);
            return true;
        }
        if (real_of(value, &r)) {
            sqlite3_bind_double(st, arg, r);
            return true;
        }
        break;
    default:
        break;
    }
    sqlite3_bind_text(st, arg, value.c_str(), (int)value.size(), SQLITE_TRANSIENT);
    return true;
}

bool Rows::insert(const std::string &base, const Puts &cells, long long *rowid,
                  std::string *why)
{
    sqlite3_reset(ins_);
    sqlite3_clear_bindings(ins_);           /* (every column not given: NULL) */
    for (const auto &c : cells)
        if (!bind(ins_, c.column + 1, c, why))
            return false;
    if (sqlite3_step(ins_) != SQLITE_DONE) {
        *why = sqlite3_errmsg(db_);
        return false;
    }
    *rowid = sqlite3_last_insert_rowid(db_);
    byName_[base].push_back(*rowid);
    nameOf_[*rowid] = base;
    auto low = lowerName_.emplace(lower(base), base);
    if (!low.second && low.first->second != base)
        low.first->second.clear();
    return true;
}

bool Rows::update(long long rowid, const Puts &cells, bool all, std::string *why)
{
    /* every column bound: the cells given, the others their own value (a
     * set) or NULL (an add over the row: the row is the add's) */
    std::vector<int> given(t_.columns.size(), -1);
    for (size_t i = 0; i < cells.size(); i++)
        given[(size_t)cells[i].column] = (int)i;
    sqlite3_reset(upd_);
    sqlite3_clear_bindings(upd_);
    std::string sql = "SELECT * FROM \"" + t_.name + "\" WHERE rowid = ?1";
    sqlite3_stmt *cur = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &cur, nullptr) != SQLITE_OK) {
        *why = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_int64(cur, 1, rowid);
    if (sqlite3_step(cur) != SQLITE_ROW) {
        sqlite3_finalize(cur);
        *why = "the row is gone";
        return false;
    }
    bool ok = true;
    for (size_t i = 0; ok && i < t_.columns.size(); i++) {
        const int arg = (int)i + 1;
        const bool keep = (int)i == t_.key || (int)i == t_.group || (int)i == t_.order;
        if (given[i] >= 0 && !keep)
            ok = bind(upd_, arg, cells[(size_t)given[i]], why);
        else if (keep || !all)
            sqlite3_bind_value(upd_, arg, sqlite3_column_value(cur, (int)i));
        /* (else NULL) */
    }
    sqlite3_finalize(cur);
    if (!ok)
        return false;
    sqlite3_bind_int64(upd_, (int)t_.columns.size() + 1, rowid);
    if (sqlite3_step(upd_) != SQLITE_DONE) {
        *why = sqlite3_errmsg(db_);
        return false;
    }
    return true;
}

bool Rows::remove(long long rowid)
{
    sqlite3_reset(del_);
    sqlite3_bind_int64(del_, 1, rowid);
    if (sqlite3_step(del_) != SQLITE_DONE)
        return false;
    auto n = nameOf_.find(rowid);
    if (n != nameOf_.end()) {
        auto it = byName_.find(n->second);
        if (it != byName_.end()) {
            it->second.erase(std::remove(it->second.begin(), it->second.end(), rowid), it->second.end());
            if (it->second.empty()) {
                auto low = lowerName_.find(lower(n->second));
                if (low != lowerName_.end() && low->second == n->second)
                    lowerName_.erase(low);
                byName_.erase(it);
            }
        }
        nameOf_.erase(n);
    }
    auto s = std::find(seq_.begin(), seq_.end(), rowid);
    if (s != seq_.end()) {
        seq_.erase(s);
        reordered_ = true;
    }
    return true;
}

std::string Rows::group_of(long long rowid) const
{
    auto n = nameOf_.find(rowid);
    if (n == nameOf_.end())
        return std::string();
    const size_t slash = n->second.find('/');
    return slash == std::string::npos ? std::string() : n->second.substr(0, slash);
}

long long Rows::group_last(const std::string &group) const
{
    for (size_t i = seq_.size(); i-- > 0;)
        if (group_of(seq_[i]) == group)
            return seq_[i];
    return 0;
}

std::vector<std::string> Rows::groups() const
{
    std::vector<std::string> out;
    std::unordered_set<std::string> seen;
    for (long long r : seq_) {
        const std::string g = group_of(r);
        if (!g.empty() && seen.insert(g).second)
            out.push_back(g);
    }
    return out;
}

std::vector<long long> Rows::group_rows(const std::string &group) const
{
    std::vector<long long> out;
    for (long long r : seq_)
        if (group_of(r) == group)
            out.push_back(r);
    return out;
}

void Rows::place(long long rowid, long long after)
{
    auto at = std::find(seq_.begin(), seq_.end(), rowid);
    if (at != seq_.end())
        seq_.erase(at);
    if (after == 0) {
        seq_.insert(seq_.begin(), rowid);
    } else {
        if (after < 0)
            after = group_last(group_of(rowid));
        auto a = after != 0 ? std::find(seq_.begin(), seq_.end(), after) : seq_.end();
        seq_.insert(a != seq_.end() ? a + 1 : seq_.end(), rowid);
    }
    reordered_ = true;
}

bool Rows::set_colors(const std::string &car, const std::vector<long long> &colors, std::string *why)
{
    remove_car(car);
    for (size_t i = 0; i < colors.size(); i++) {
        long long rowid = 0;
        const Puts cells = {{t_.group, car}, {t_.order, std::to_string(i)}, {t_.key, std::to_string(colors[i])}};
        if (!insert(car, cells, &rowid, why))
            return false;
    }
    return true;
}

bool Rows::remove_car(const std::string &car)
{
    auto it = byName_.find(car);
    if (it == byName_.end())
        return false;
    const std::vector<long long> rows = it->second;
    for (long long r : rows)
        remove(r);
    return true;
}

bool Rows::finish(std::string *error)
{
    if (!list() || !reordered_)
        return true;
    sqlite3_stmt *st = nullptr;
    const std::string sql = "UPDATE \"" + t_.name + "\" SET \"" + t_.columns[(size_t)t_.order] + "\" = ?1 WHERE rowid = ?2";
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) {
        *error = t_.name + ": " + sqlite3_errmsg(db_);
        return false;
    }
    bool ok = true;
    for (size_t i = 0; ok && i < seq_.size(); i++) {
        sqlite3_reset(st);
        sqlite3_bind_int64(st, 1, (long long)i + 1);
        sqlite3_bind_int64(st, 2, seq_[i]);
        ok = sqlite3_step(st) == SQLITE_DONE;
    }
    if (!ok)
        *error = t_.name + ": " + sqlite3_errmsg(db_);
    sqlite3_finalize(st);
    return ok;
}

bool Rows::values(long long rowid, std::vector<std::string> *out) const
{
    out->clear();
    sqlite3_stmt *st = nullptr;
    const std::string sql = "SELECT * FROM \"" + t_.name + "\" WHERE rowid = ?1";
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &st, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_int64(st, 1, rowid);
    const bool ok = sqlite3_step(st) == SQLITE_ROW;
    if (ok)
        for (int i = 0; i < sqlite3_column_count(st); i++)
            out->push_back(column_text(st, i));
    sqlite3_finalize(st);
    return ok && out->size() == t_.columns.size();
}

/* ---- applying: the statements --------------------------------------------------------- */

const int kNotes = 20;                      /* notes kept a script */

/* A statement (or a value of it) not taken: counted (not: only noted - a
 * list's row put at its group's end, its After missing). */
void note(Applied *a, const Statement &s, const std::string &what, int line = 0, bool counted = true)
{
    if (counted)
        a->notTaken++;
    if ((int)a->notes.size() < kNotes)
        a->notes.push_back("line " + std::to_string(line != 0 ? line : s.line) + ": " + s.table + " " + s.row + ": " +
                           what);
}

/* A row's name's parts in a list: "group/member" -> group, member. */
void list_parts(const Table &t, const std::string &base, std::string *group, std::string *member)
{
    if (t.group < 0) {
        group->clear();
        *member = base;
        return;
    }
    const size_t slash = base.find('/');
    *group = slash == std::string::npos ? std::string() : base.substr(0, slash);
    *member = slash == std::string::npos ? base : base.substr(slash + 1);
}

bool colors_of(const std::string &text, std::vector<long long> *out)
{
    out->clear();
    std::string s = text;
    for (char &c : s)
        if (c == ',' || c == '\t')
            c = ' ';
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == ' ')
            i++;
        size_t j = i;
        while (j < s.size() && s[j] != ' ')
            j++;
        if (j > i) {
            long long v = 0;
            if (!whole_of(s.substr(i, j - i), &v) || v < 0 || v > 0xFFFFFFFFll)
                return false;
            out->push_back(v);
        }
        i = j;
    }
    return true;
}

/* A colour a car's CAR_COLOR row asks for at one place: Name<n>, NameJp<n>,
 * RGB<n> (each may be missing; rgb -1: none). */
struct Wanted {
    std::string name, jp;
    int rgb = -1;                           /* 0xRRGGBB */
    int line = 0;
};

const int kGrey = 0x808080;                 /* a new colour's swatch when none is given */

/* "r g b" (spaces or commas, 0 .. 255 each) or "#RRGGBB" -> 0xRRGGBB; -1 if neither. */
int rgb_of(const std::string &text)
{
    const std::string s = trim(text);
    if (s.size() == 7 && s[0] == '#') {
        int v = 0;
        for (size_t i = 1; i < 7; i++) {
            const int d = hex_digit(s[i]);
            if (d < 0)
                return -1;
            v = v * 16 + d;
        }
        return v;
    }
    std::vector<long long> parts;
    if (!colors_of(s, &parts) || parts.size() != 3)
        return -1;
    for (long long p : parts)
        if (p > 255)
            return -1;
    return (int)((parts[0] << 16) | (parts[1] << 8) | parts[2]);
}

/* A car's colour cell named <part><n> (Name2, NameJp2, RGB2): its part, n. */
bool color_part(const std::string &column, const char **part, int *n)
{
    for (const char *p : {kNameJp, kName, kRgb}) {      /* (NameJp before Name: its start) */
        const size_t len = std::strlen(p);
        if (column.size() <= len || _strnicmp(column.c_str(), p, len) != 0 ||
            column.find_first_not_of("0123456789", len) != std::string::npos)
            continue;
        *part = p;
        *n = column.size() - len > 3 ? 0 : std::atoi(column.c_str() + len);
        return true;
    }
    return false;
}

/* PC (2026-12-06; the user: "The CAR_COLOR data looks like it should have
 * the color ID values generated instead of manually set, as mods from
 * different authors could easily conflict. User should just need to specify
 * how many colors the model has and let the tool / game handle the database
 * part of that"): a car's new colours, made for its CAR_COLOR row's Count.
 * A new colour's code is its car's and place's - the same whatever other
 * scripts are on, as a save keeps a car's colour by its code: a hash (FNV-1a)
 * of "<car>#<place>" in 0x40000000 .. 0x7FFFFFFF (the discs' codes are
 * below 2000; under 2^31 for the game's signed compares), the next free one
 * when the database has it.  Its COLOR row: named "Color <place + 1>" in
 * both languages, a grey swatch.
 *
 * PC (2026-12-06; the user: "Needs to support adding on names in the COLOR
 * database in the modscript, that way addon cars can get their color names,
 * especially if it doesn't already exist"): a colour by its name (Name<n>,
 * named()): the database's own colour of that name when it has one (with
 * that swatch and Japanese name, when they are given; the lowest code of
 * them), else a new COLOR row of that name - its code from its name,
 * Japanese name and swatch, so one colour of two add-ons is one row, and a
 * car's code does not hang on which other add-ons are on (the database's
 * names are the ones it had before this apply's statements). */
struct ColorMaker {
    struct Known {
        uint32_t code;
        std::string name, jp;
        int rgb;
    };
    Rows *colors = nullptr;                 /* the COLOR table's rows (nullptr: the database has none) */
    std::map<std::string, uint32_t> made;   /* "car#place" (lower case) -> its code, made in this apply */
    std::vector<Known> stock;               /* the database's colours before this apply, by code */
    std::map<uint32_t, Known> mine;         /* the named colours made in this apply, by code */
    std::vector<std::pair<std::string, long long>> *added = nullptr;

    /* the database's colours (before any statement) */
    void load(sqlite3 *db)
    {
        stock.clear();
        if (colors == nullptr)
            return;
        const Table &t = colors->table();
        const int kc[6] = {t.key, t.column("NameIntl"), t.column("NameJp"), t.column("Red"), t.column("Green"),
                           t.column("Blue")};
        if (kc[1] < 0)
            return;
        std::string sql = "SELECT ";
        for (int i = 0; i < 6; i++)
            sql += (i ? ", " : "") + (kc[i] >= 0 ? "\"" + t.columns[(size_t)kc[i]] + "\"" : std::string("NULL"));
        sql += " FROM \"" + t.name + "\"";
        sqlite3_stmt *st = nullptr;
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK)
            return;
        while (sqlite3_step(st) == SQLITE_ROW) {
            const long long code = sqlite3_column_int64(st, 0);
            if (sqlite3_column_type(st, 0) != SQLITE_INTEGER || code < 0 || code > 0xFFFFFFFFll)
                continue;
            Known k;
            k.code = (uint32_t)code;
            k.name = column_text(st, 1);
            k.jp = column_text(st, 2);
            k.rgb = 0;
            for (int i = 0; i < 3; i++)
                k.rgb = (k.rgb << 8) | (int)(std::min)((std::max)(sqlite3_column_int64(st, 3 + i), 0ll), 255ll);
            stock.push_back(std::move(k));
        }
        sqlite3_finalize(st);
        std::sort(stock.begin(), stock.end(), [](const Known &a, const Known &b) { return a.code < b.code; });
    }

    /* a COLOR row of its own: code c (the next free one from it), named
     * name / jp, swatch rgb; its code in *code */
    bool insert(uint32_t c, const std::string &name, const std::string &jp, int rgb, const char *what,
                uint32_t *code, Applied *a, std::string *why)
    {
        for (int tries = 0; colors->find(std::to_string(c), false) != 0; tries++) {
            if (tries > 4096) {
                *why = std::string(what) + ": no free colour code";
                return false;
            }
            c = 0x40000000u | ((c + 1) & 0x3FFFFFFFu);
        }
        const Table &t = colors->table();
        Puts cells = {{t.key, std::to_string(c)}};
        const int kn[2] = {t.column("NameIntl"), t.column("NameJp")};
        if (kn[0] >= 0)
            cells.push_back({kn[0], name});
        if (kn[1] >= 0)
            cells.push_back({kn[1], jp});
        const char *rgbCols[3] = {"Red", "Green", "Blue"};
        for (int i = 0; i < 3; i++) {
            const int k = t.column(rgbCols[i]);
            if (k >= 0)
                cells.push_back({k, std::to_string((rgb >> (16 - 8 * i)) & 0xFF)});
        }
        long long rowid = 0;
        if (!colors->insert(std::to_string(c), cells, &rowid, why))
            return false;
        a->added++;
        if (added != nullptr)
            added->push_back({t.name, rowid});
        *code = c;
        return true;
    }

    static uint32_t hash_code(const std::string &key)
    {
        uint32_t h = 2166136261u;
        for (unsigned char ch : key) {
            h ^= ch;
            h *= 16777619u;
        }
        return 0x40000000u | (h & 0x3FFFFFFFu);
    }

    /* place `place''s colour without a name (Count's): "Color <place + 1>";
     * w: its Japanese name / swatch, if given */
    bool make(const std::string &car, int place, const Wanted &w, uint32_t *code, Applied *a, std::string *why)
    {
        const std::string key = lower(car) + "#" + std::to_string(place);
        auto it = made.find(key);
        if (it != made.end()) {             /* (the car's list again, from another statement) */
            *code = it->second;
            return true;
        }
        if (colors == nullptr) {
            *why = "Count: the database has no COLOR table for the new colours";
            return false;
        }
        const std::string name = "Color " + std::to_string(place + 1);
        if (!insert(hash_code(key), name, w.jp.empty() ? name : w.jp, w.rgb >= 0 ? w.rgb : kGrey, "Count", code, a,
                    why))
            return false;
        made.emplace(key, *code);
        return true;
    }

    /* a colour by its name (Name<n>): the database's, else a new one */
    bool named(const Wanted &w, uint32_t *code, Applied *a, std::string *why)
    {
        if (colors == nullptr) {
            *why = "Name: the database has no COLOR table for the colours' names";
            return false;
        }
        for (const Known &k : stock)
            if (same_name(k.name, w.name) && (w.rgb < 0 || k.rgb == w.rgb) && (w.jp.empty() || k.jp == w.jp) &&
                colors->find(std::to_string(k.code), false) != 0) {
                *code = k.code;
                return true;
            }
        const int rgb = w.rgb >= 0 ? w.rgb : kGrey;
        const std::string jp = w.jp.empty() ? w.name : w.jp;
        char swatch[8];
        std::snprintf(swatch, sizeof swatch, "%06X", (unsigned)rgb);
        uint32_t c = hash_code("name#" + lower(w.name) + "#" + jp + "#" + swatch);
        /* (another add-on's same colour, made in this apply: that row) */
        for (int tries = 0; tries <= 4096 && colors->find(std::to_string(c), false) != 0; tries++) {
            auto m = mine.find(c);
            if (m != mine.end() && same_name(m->second.name, w.name) && m->second.jp == jp && m->second.rgb == rgb) {
                *code = c;
                return true;
            }
            c = 0x40000000u | ((c + 1) & 0x3FFFFFFFu);
        }
        if (!insert(c, w.name, jp, rgb, "Name", code, a, why))
            return false;
        mine[*code] = Known{*code, w.name, jp, rgb};
        return true;
    }
};

/* A car's colour list from its CAR_COLOR row's cells.  Place n (1 ..): its
 * Name<n> (a colour by its name: ColorMaker::named), else Colors' n-th code,
 * else a new colour (ColorMaker::make, "Color <n>").  As many places as
 * Count, else as Colors and the highest Name / NameJp / RGB <n> ask for.
 * false (noted) when it cannot be made. */
bool car_colors(const Statement &s, const std::string &car, const std::vector<Cell> &cells, ColorMaker *mk,
                Applied *a, std::vector<long long> *out)
{
    out->clear();
    long long count = -1;
    std::map<int, Wanted> wanted;           /* place (0 ..) -> its Name / NameJp / RGB */
    for (const Cell &c : cells) {
        if (same_name(c.column, kCount)) {
            if (!whole_of(c.value, &count) || count < 1 || count > kMaxCarColors) {
                note(a, s, "Count \"" + c.value + "\" is not a number of colours (1 .. " +
                     std::to_string(kMaxCarColors) + ")", c.line);
                return false;
            }
            continue;
        }
        const char *part = nullptr;
        int n = 0;
        if (color_part(c.column, &part, &n)) {
            if (n < 1 || n > kMaxCarColors) {
                note(a, s, c.column + ": a car's colours are 1 .. " + std::to_string(kMaxCarColors), c.line);
                continue;
            }
            Wanted &w = wanted[n - 1];
            if (w.line == 0)
                w.line = c.line;
            if (part == kRgb) {
                if ((w.rgb = rgb_of(c.value)) < 0)
                    note(a, s, c.column + " \"" + c.value + "\" is not a swatch (red green blue, 0 .. 255 each, or "
                         "#RRGGBB)", c.line);
            } else if (c.bytes || c.value.empty()) {
                note(a, s, c.column + ": a colour's name is a text", c.line);
            } else {
                (part == kName ? w.name : w.jp) = c.value;
            }
            continue;
        }
        if (!same_name(c.column, kColors)) {
            note(a, s, c.column + ": a car's colours are its Colors, Count, Name<n>, NameJp<n> and RGB<n>", c.line);
            continue;
        }
        if (!colors_of(c.value, out)) {
            note(a, s, "Colors \"" + c.value + "\" is not a list of colour codes", c.line);
            return false;
        }
    }
    long long places = (long long)out->size();
    if (!wanted.empty())
        places = (std::max)(places, (long long)wanted.rbegin()->first + 1);
    if (count >= 0) {
        if ((long long)out->size() > count) {
            note(a, s, "Colors names more colours than Count: the first " + std::to_string(count) + " taken");
            out->resize((size_t)count);
        }
        for (auto it = wanted.lower_bound((int)count); it != wanted.end(); it = wanted.erase(it))
            note(a, s, "colour " + std::to_string(it->first + 1) + " (its Name / NameJp / RGB): more than Count (" +
                 std::to_string(count) + ")", it->second.line);
        places = count;
    }
    const std::vector<long long> codes = *out;
    out->clear();
    for (int place = 0; place < places; place++) {
        auto w = wanted.find(place);
        uint32_t code = 0;
        std::string why;
        if (w != wanted.end() && !w->second.name.empty()) {
            if (!mk->named(w->second, &code, a, &why)) {
                note(a, s, why, w->second.line);
                return false;
            }
            out->push_back(code);
            continue;
        }
        if (place < (int)codes.size()) {
            if (w != wanted.end())
                note(a, s, "colour " + std::to_string(place + 1) + " is Colors' " + std::to_string(codes[(size_t)place]) +
                     ": its NameJp / RGB not taken (a colour of the database keeps its own; give it a Name" +
                     std::to_string(place + 1) + " for one of its own)", w->second.line);
            out->push_back(codes[(size_t)place]);
            continue;
        }
        if (!mk->make(car, place, w != wanted.end() ? w->second : Wanted(), &code, a, &why)) {
            note(a, s, why);
            return false;
        }
        out->push_back(code);
    }
    return true;
}

/* The add or remove `s' on table `rows'. */
void structural(Rows &rows, const Statement &s, Applied *a, std::vector<std::pair<std::string, long long>> *added,
                ColorMaker *mk)
{
    const Table &t = rows.table();
    if (t.wholeList) {
        int nth = 1;
        const std::string car = split_nth(s.row, &nth);
        if (s.op == Op::Remove) {
            if (rows.remove_car(car))
                a->removed++;
            else
                note(a, s, "no such car");
            return;
        }
        std::vector<long long> colors;
        if (!car_colors(s, car, s.cells, mk, a, &colors))
            return;
        const bool was = rows.car(car) != nullptr;
        std::string why;
        if (!rows.set_colors(car, colors, &why)) {
            note(a, s, why);
            return;
        }
        (was ? a->replaced : a->added)++;
        return;
    }
    std::string base;
    int nth = 1;
    const long long rowid = rows.find(s.row, s.op == Op::Remove, &base, &nth);
    if (s.op == Op::Remove) {
        if (rowid == 0 || !rows.remove(rowid)) {
            note(a, s, "no such row");
            return;
        }
        a->removed++;
        return;
    }
    /* the cells: the table's columns (the row's name, a list's place are not values) */
    Puts cells;
    bool hasAfter = false;
    std::string after;
    for (const Cell &c : s.cells) {
        if (rows.list() && same_name(c.column, kAfter)) {
            hasAfter = true;
            after = c.value;
            continue;
        }
        const int k = t.column(c.column);
        if (k < 0) {
            note(a, s, c.column + ": no such column", c.line);
            continue;
        }
        if (k == t.key || k == t.group || k == t.order) {
            note(a, s, c.column + ": the row's name or place, not a value", c.line);
            continue;
        }
        cells.push_back({k, c.value, c.bytes});
    }
    std::string why;
    long long at = rowid;
    if (rowid != 0) {
        if (!rows.update(rowid, cells, true, &why)) {
            note(a, s, why);
            return;
        }
        a->replaced++;
    } else {
        std::string group, member;
        list_parts(t, base, &group, &member);
        if (t.group >= 0 && group.empty()) {
            note(a, s, "a list's row is named group/member");
            return;
        }
        cells.push_back({t.key, member});
        if (t.group >= 0)
            cells.push_back({t.group, group});
        if (t.order >= 0)
            cells.push_back({t.order, "0"});
        if (!rows.insert(base, cells, &at, &why)) {
            note(a, s, why);
            return;
        }
        a->added++;
        if (added != nullptr)
            added->push_back({t.name, at});
    }
    if (rows.list() && (hasAfter || rowid == 0)) {
        long long target = -1;              /* (its group's end) */
        if (hasAfter) {
            if (after.empty()) {
                target = 0;
            } else {
                std::string group, member;
                list_parts(t, base, &group, &member);
                const std::string name = t.group >= 0 && after.find('/') == std::string::npos ? group + "/" + after : after;
                target = rows.find(name, true);
                if (target == 0) {
                    note(a, s, "After " + after + ": no such row (put at its group's end)", 0, false);
                    target = -1;
                }
            }
        }
        rows.place(at, target);
    }
}

/* PC (2026-12-06, ROADMAP 123; user: "build a way for an add-on to append
 * itself to a race's opponent list by the race's name alone, with no slot
 * number, so any number of add-ons can join the same race"):
 *
 *     + EVENT_OPPONENTS Gsunday_e_0001/sun_e_{id}
 *         Color = 1153                            (optional)
 *
 * puts the ENEMY_CARS row sun_e_{id} in race Gsunday_e_0001's opponent list
 * (EVENT Opponent1 .. 32) at its end: the first place holding "-" - where
 * the game's list ends (RaceDataBase::getNumEntryCars) - its OpponentColor
 * Color (a COLOR code; -1, also without Color: one of the car's colours at
 * random, as almost every race has), the place after it "-" again (names
 * past the old end were none of the race's: they stay none).  An opponent
 * the list has: taken, nothing moved (its colour Color's, if given).  Not
 * taken (noted): no such race; no ENEMY_CARS row of that name (the game
 * would set a car up from no row: RaceDataBase::setupEntryCar's 0 is not
 * looked at by RaceInformation::assignCars); the 32 places full.  Run after
 * every script's adds and removes (both rows may be a script's), before the
 * sets, the scripts in their order: the add-ons' (folders' names), then
 * modscripts\'s - so each race's places are given out the same way at every
 * start.  `enemies': ENEMY_CARS (nullptr: the database has none). */
void join_race(Rows &events, const Rows *enemies, const Statement &s, Applied *a)
{
    if (s.op != Op::Add) {
        note(a, s, s.op == Op::Remove ? "an opponent is not taken out of a race by EVENT_OPPONENTS (+ puts one in)"
                                      : "an opponent is put in a race by \"+ EVENT_OPPONENTS race/opponent\"");
        return;
    }
    const size_t slash = s.row.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= s.row.size()) {
        note(a, s, "named race/opponent: an EVENT row's label, an ENEMY_CARS row's");
        return;
    }
    const std::string race = s.row.substr(0, slash), car = s.row.substr(slash + 1);
    std::string color = "-1";
    bool colorGiven = false;
    for (const Cell &c : s.cells) {
        long long v = 0;
        if (!same_name(c.column, kOpponentColor)) {
            note(a, s, c.column + ": not a value of a race's opponent (Color is)", c.line);
        } else if (c.value.empty()) {
            colorGiven = true;
        } else if (whole_of(c.value, &v) && v >= -1 && v <= 0x7FFFFFFFll) {
            color = std::to_string(v);
            colorGiven = true;
        } else {
            note(a, s, "Color \"" + c.value + "\" is not a colour's code (-1: one of the car's at random)", c.line);
        }
    }
    const long long ev = events.find(race, true);
    if (ev == 0) {
        note(a, s, "no such race (EVENT row " + race + ")");
        return;
    }
    if (enemies == nullptr || enemies->find(car, false) == 0) {
        note(a, s, "no ENEMY_CARS row " + car + ": not put in (the race would set up a car of no row)");
        return;
    }
    const Table &t = events.table();
    int opp[kOpponentPlaces], col[kOpponentPlaces];
    for (int i = 0; i < kOpponentPlaces; i++) {
        opp[i] = t.column("Opponent" + std::to_string(i + 1));
        col[i] = t.column("OpponentColor" + std::to_string(i + 1));
        if (opp[i] < 0 || col[i] < 0) {
            note(a, s, "the EVENT table has no Opponent" + std::to_string(i + 1) + " / OpponentColor" + std::to_string(i + 1));
            return;
        }
    }
    std::vector<std::string> v;
    if (!events.values(ev, &v)) {
        note(a, s, "the race's row is not read");
        return;
    }
    int n = 0;                              /* the list: the places before the first "-" */
    while (n < kOpponentPlaces && v[(size_t)opp[n]] != "-")
        n++;
    std::string why;
    for (int i = 0; i < n; i++)
        if (v[(size_t)opp[i]] == car) {
            if (colorGiven && v[(size_t)col[i]] != color && !events.update(ev, {{col[i], color}}, false, &why)) {
                note(a, s, why);
                return;
            }
            a->replaced++;
            return;
        }
    if (n == kOpponentPlaces) {
        note(a, s, "the race's " + std::to_string(kOpponentPlaces) + " opponent places are taken");
        return;
    }
    Puts puts = {{opp[n], car}, {col[n], color}};
    if (n + 1 < kOpponentPlaces && v[(size_t)opp[n + 1]] != "-")
        puts.push_back({opp[n + 1], "-"});
    if (!events.update(ev, puts, false, &why)) {
        note(a, s, why);
        return;
    }
    a->joined++;
}

/* PC (2026-12-07, ROADMAP 129; user: "I want the modscript to have the
 * ability to append an addon car to an event's prize car roster including
 * events that only have 1"):
 *
 *     + EVENT_PRIZES Gsunday_e_0000/{id}
 *         Color = 1153                            (optional)
 *         Weight = 2                              (optional)
 *
 * puts car {id} at the end of an event's prize set (the product config's
 * prizes table, group prize_set): the set named, else the one set whose
 * name is the name's but for their last 4 characters - a race of the event
 * names its set ("Gsunday_e_0001": Gsunday_e_0000, "Gtt_e_0503": Gtt_e_0500,
 * "L0B0004": L0B0000; race_same_series).  Its colour Color (a COLOR code; -1,
 * also without Color: one of the car's colours at random), its Weight (its
 * chance against the set's other cars; 1, as every car of the discs').  A
 * car the set has in that colour: taken, nothing put in (its weight
 * Weight's, if given).  Not taken (noted): no set of that name or event; an
 * event two sets share.  How the game gives a set with cars put in
 * (game/save/T419 pc_prize_set_once, game/app/pc_prize_cars.h
 * pc_prize_lineup): a set of the discs' given once stays given once, a
 * roulette over its cars; a screen shows 4 cars of a set of more, drawn by
 * their weights.  Run with the races' opponents: after every script's adds
 * and removes, before the sets, the scripts in their order. */
void join_prizes(Rows &prizes, const Statement &s, Applied *a, std::vector<std::pair<std::string, long long>> *added)
{
    if (s.op != Op::Add) {
        note(a, s, s.op == Op::Remove ? "a car is not taken out of a prize set by EVENT_PRIZES (- prizes set/car is)"
                                      : "a prize car is put in by \"+ EVENT_PRIZES event/car\"");
        return;
    }
    const size_t slash = s.row.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= s.row.size()) {
        note(a, s, "named event/car: a prize set's name or a race of it, a CAR row's label");
        return;
    }
    const std::string event = s.row.substr(0, slash), car = s.row.substr(slash + 1);
    std::string color = "-1", weight = "1";
    bool weightGiven = false;
    for (const Cell &c : s.cells) {
        long long v = 0;
        if (same_name(c.column, kOpponentColor)) {
            if (c.value.empty())
                continue;
            if (whole_of(c.value, &v) && v >= -1 && v <= 0x7FFFFFFFll)
                color = std::to_string(v);
            else
                note(a, s, "Color \"" + c.value + "\" is not a colour's code (-1: one of the car's at random)", c.line);
        } else if (same_name(c.column, kPrizeWeight)) {
            if (whole_of(c.value, &v) && v >= 1 && v <= 1000000) {
                weight = std::to_string(v);
                weightGiven = true;
            } else {
                note(a, s, "Weight \"" + c.value + "\" is not a whole number from 1 (the car's chance against the "
                           "set's others)", c.line);
            }
        } else {
            note(a, s, c.column + ": not a value of a prize car (Color and Weight are)", c.line);
        }
    }
    const Table &t = prizes.table();
    const int colorAt = t.column("color"), weightAt = t.column("weight"), unknownAt = t.column("unknown");
    if (t.group < 0 || t.order < 0 || colorAt < 0 || weightAt < 0) {
        note(a, s, "the prizes table has no prize_set / position / color / weight");
        return;
    }
    /* the set: by its name (any case: one of that spelling), else by a race of it */
    const std::vector<std::string> sets = prizes.groups();
    std::string set;
    std::vector<std::string> found;
    for (const std::string &g : sets)
        if (g == event)
            set = g;
    if (set.empty()) {
        for (const std::string &g : sets)
            if (lower(g) == lower(event))
                found.push_back(g);
        if (found.size() == 1)
            set = found[0];
    }
    if (set.empty() && event.size() >= 5) {
        found.clear();
        const std::string base = lower(event.substr(0, event.size() - 4));
        for (const std::string &g : sets)
            if (g.size() >= 5 && lower(g.substr(0, g.size() - 4)) == base)
                found.push_back(g);
        if (found.size() == 1) {
            set = found[0];
        } else if (found.size() > 1) {
            std::string list;
            for (const std::string &g : found)
                list += (list.empty() ? "" : ", ") + g;
            note(a, s, "the event's race names more than one prize set (" + list + "): name the set");
            return;
        }
    }
    if (set.empty()) {
        note(a, s, "no prize set " + event + " or of its event (a set's name - Gsunday_e_0000, L0B0000, "
                   "gtmode_complete - or a race of it - Gsunday_e_0001)");
        return;
    }
    std::string why;
    std::vector<std::string> v;
    for (long long r : prizes.group_rows(set)) {
        if (!prizes.values(r, &v) || v[(size_t)t.key] != car || v[(size_t)colorAt] != color)
            continue;
        if (weightGiven && v[(size_t)weightAt] != weight && !prizes.update(r, {{weightAt, weight}}, false, &why)) {
            note(a, s, why);
            return;
        }
        a->replaced++;                      /* (the set has it) */
        return;
    }
    Puts cells = {{t.key, car}, {t.group, set}, {t.order, "0"}, {colorAt, color}, {weightAt, weight}};
    if (unknownAt >= 0)
        cells.push_back({unknownAt, "0"});
    long long at = 0;
    if (!prizes.insert(set + "/" + car, cells, &at, &why)) {
        note(a, s, why);
        return;
    }
    prizes.place(at, -1);                   /* (the set's end) */
    if (added != nullptr)
        added->push_back({t.name, at});
    a->prized++;
}

/* The set `s' (one cell) on table `rows'; left: a value the live editor
 * pokes (Scope::Build). */
void set_value(Rows &rows, const Statement &s, bool region, Scope scope, Applied *a, ColorMaker *mk)
{
    const Table &t = rows.table();
    const Cell &c = s.cells.front();
    if (t.wholeList) {
        int nth = 1;
        const std::string car = split_nth(s.row, &nth);
        std::vector<long long> colors;
        if (!same_name(c.column, kColors) && !same_name(c.column, kCount)) {
            const char *part = nullptr;
            int n = 0;
            /* PC (2026-12-06): a colour's Name / NameJp / RGB <n> with the
             * others of the car: its + block (a set is one value) */
            note(a, s, color_part(c.column, &part, &n)
                           ? c.column + ": a car's colours by name go in its + CAR_COLOR block (with the others)"
                           : c.column + ": a car's colours are its Colors and Count");
            return;
        }
        if (rows.car(car) == nullptr) {
            note(a, s, "no such car");
            return;
        }
        if (!car_colors(s, car, s.cells, mk, a, &colors))
            return;
        std::string why;
        if (!rows.set_colors(car, colors, &why)) {
            note(a, s, why);
            return;
        }
        a->set++;
        return;
    }
    const int k = t.column(c.column);
    if (k < 0) {
        note(a, s, c.column + ": no such column");
        return;
    }
    if (k == t.key || k == t.group || k == t.order) {
        note(a, s, c.column + ": the row's name or place, not a value");
        return;
    }
    bool schemaRegion = false;
    const paramdb::TableDef *def = schema_of(t.name, &schemaRegion);
    bool inSchema = false;
    if (def != nullptr)
        for (int i = 0; i < def->count; i++)
            if (def->columns[i].name != nullptr && same_name(def->columns[i].name, t.columns[(size_t)k]))
                inSchema = true;
    if (scope == Scope::Build && region && schemaRegion && inSchema && t.types[(size_t)k] != 't') {
        a->left++;                          /* (the live editor pokes it: param_editor.h) */
        return;
    }
    const long long rowid = rows.find(s.row, true);
    if (rowid == 0) {
        note(a, s, "no such row");
        return;
    }
    std::string why;
    if (!rows.update(rowid, {{k, c.value, c.bytes}}, false, &why)) {
        note(a, s, why);
        return;
    }
    a->set++;
}

} // namespace

/* ---- a modscript ------------------------------------------------------------------- */

int Script::adds() const
{
    /* (the "+" lines, as written: "+ EVENT_OPPONENTS race/opponent" too - PC
     * 2026-12-06, ROADMAP 123; "+ EVENT_PRIZES event/car", PC 2026-12-07,
     * ROADMAP 129; what applying did is Applied's) */
    return (int)std::count_if(statements.begin(), statements.end(), [](const Statement &s) { return s.op == Op::Add; });
}

int Script::removes() const
{
    return (int)std::count_if(statements.begin(), statements.end(), [](const Statement &s) { return s.op == Op::Remove; });
}

int Script::sets() const
{
    return (int)std::count_if(statements.begin(), statements.end(), [](const Statement &s) { return s.op == Op::Set; });
}

Script parse(const std::string &textIn, const std::string &name)
{
    Script out;
    out.name = name;
    std::string text = textIn;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        text.erase(0, 3);
    int open = -1;                          /* the add whose values come (its statement) */
    size_t at = 0;
    for (int lineNo = 1; at <= text.size(); lineNo++) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        auto problem = [&](const std::string &what) {
            out.problems.push_back("line " + std::to_string(lineNo) + ": " + what);
        };
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos)
            continue;
        const char c0 = line[first];
        if (c0 == '#' || c0 == ';')
            continue;
        const bool indented = first > 0;
        const size_t eq = line.find('=');
        std::string why;
        if (indented && open >= 0) {
            /* a value of the add above: "Column = value" */
            Cell cell;
            cell.column = eq != std::string::npos ? trim(line.substr(0, eq)) : std::string();
            cell.line = lineNo;
            if (cell.column.empty() || cell.column.find_first_of(" \t") != std::string::npos) {
                problem("not \"Column = value\" under a + line");
                continue;
            }
            if (!cell_value(line.substr(eq + 1), &cell, &why)) {
                problem(why);
                continue;
            }
            out.statements[(size_t)open].cells.push_back(cell);
            continue;
        }
        open = -1;
        if (c0 == '+' || c0 == '-') {
            std::vector<std::string> w;
            if (!words(line.substr(first + 1), &w, &why) || w.size() != 2) {
                problem(why.empty() ? std::string("not \"") + c0 + " TABLE row\"" : why);
                continue;
            }
            Statement s;
            s.op = c0 == '+' ? Op::Add : Op::Remove;
            s.table = w[0];
            s.row = w[1];
            s.line = lineNo;
            out.statements.push_back(s);
            if (s.op == Op::Add)
                open = (int)out.statements.size() - 1;
            continue;
        }
        std::vector<std::string> w;
        if (eq == std::string::npos || !words(line.substr(first, eq - first), &w, &why) || w.size() != 3) {
            problem(why.empty() ? (indented ? "a value with no + line above it" : "not \"TABLE row Column = value\"")
                                : why);
            continue;
        }
        Cell cell;
        cell.column = w[2];
        cell.line = lineNo;
        if (!cell_value(line.substr(eq + 1), &cell, &why)) {
            problem(why);
            continue;
        }
        Statement s;
        s.op = Op::Set;
        s.table = w[0];
        s.row = w[1];
        s.cells.push_back(cell);
        s.line = lineNo;
        out.statements.push_back(s);
    }
    return out;
}

namespace {

/* v in quotes, escaped */
std::string quoted(const std::string &v)
{
    std::string q = "\"";
    for (unsigned char c : v) {
        switch (c) {
        case '"': q += "\\\""; break;
        case '\\': q += "\\\\"; break;
        case '\n': q += "\\n"; break;
        case '\t': q += "\\t"; break;
        case '\r': q += "\\r"; break;
        default:
            if (c < 0x20 || c == 0x7F) {
                char b[8];
                std::snprintf(b, sizeof(b), "\\x%02X", c);
                q += b;
            } else {
                q += (char)c;
            }
        }
    }
    return q + "\"";
}

/* A table's or row's name in a statement's head: quoted when it holds a
 * space or a quote (or is empty). */
std::string name_word(const std::string &w)
{
    bool need = w.empty();
    for (unsigned char c : w)
        if (c <= 0x20 || c == '"' || c == 0x7F)
            need = true;
    return need ? quoted(w) : w;
}

} // namespace

std::string quote(const std::string &v)
{
    bool need = !v.empty() && (v.front() == ' ' || v.front() == '\t' || v.back() == ' ' || v.back() == '\t' ||
                               v.front() == '"');
    for (unsigned char c : v)
        if (c < 0x20 || c == 0x7F)
            need = true;
    return need || bytes_literal(v, nullptr) ? quoted(v) : v;  /* (a text spelled as bytes: quoted) */
}

namespace {

/* A cell as a modscript writes it, after its "=" (nothing for an empty one). */
std::string cell_text(const Cell &c)
{
    if (c.bytes) {
        std::string s = " x'";
        char b[4];
        for (unsigned char ch : c.value) {
            std::snprintf(b, sizeof(b), "%02X", ch);
            s += b;
        }
        return s + "'";
    }
    return c.value.empty() ? std::string() : " " + quote(c.value);
}

} // namespace

std::string format(const std::vector<Statement> &statements, const std::vector<std::string> &header)
{
    std::string out;
    for (const std::string &h : header)
        out += (h.empty() ? std::string("#") : "# " + h) + "\r\n";
    bool blank = !header.empty();
    for (const Statement &s : statements) {
        const std::string head = name_word(s.table) + " " + name_word(s.row);
        switch (s.op) {
        case Op::Set:
            if (s.cells.empty())
                break;
            out += head + " " + s.cells.front().column + " =" + cell_text(s.cells.front()) + "\r\n";
            blank = false;
            break;
        case Op::Remove:
            out += "- " + head + "\r\n";
            blank = false;
            break;
        case Op::Add:
            if (!blank && !out.empty())
                out += "\r\n";
            out += "+ " + head + "\r\n";
            for (const Cell &c : s.cells)
                out += "    " + c.column + " =" + cell_text(c) + "\r\n";
            out += "\r\n";
            blank = true;
            break;
        }
    }
    return out;
}

bool read_text(const std::wstring &path, std::string *out)
{
    out->clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size = {};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart < (64ll << 20);
    if (ok) {
        out->resize((size_t)size.QuadPart);
        DWORD got = 0;
        ok = size.QuadPart == 0 || (ReadFile(f, &(*out)[0], (DWORD)size.QuadPart, &got, nullptr) && got == size.QuadPart);
    }
    CloseHandle(f);
    if (!ok)
        out->clear();
    return ok;
}

/* ---- the scripts switched on --------------------------------------------------------- */

std::wstring folder(const std::wstring &ini)
{
    const size_t slash = ini.find_last_of(L"\\/");
    return (slash == std::wstring::npos ? std::wstring() : ini.substr(0, slash + 1)) + L"modscripts\\";
}

std::vector<Script> load_on(const std::wstring &ini)
{
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((folder(ini) + L"*.txt").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            std::wstring name = fd.cFileName;
            name.erase(name.size() - 4);
            wchar_t v[16] = L"";
            GetPrivateProfileStringW(L"ModScripts", name.c_str(), L"off", v, 16, ini.c_str());
            if (_wcsicmp(v, L"on") == 0 || wcscmp(v, L"1") == 0)
                names.push_back(name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(names.begin(), names.end(), [](const std::wstring &a, const std::wstring &b) {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    });
    std::vector<Script> out;
    for (const std::wstring &n : names) {
        std::string text;
        if (read_text(folder(ini) + n + L".txt", &text))
            out.push_back(parse(text, utf8(n)));
    }
    return out;
}

/* ---- the databases' tables ------------------------------------------------------------ */

int Table::column(const std::string &n) const
{
    for (size_t i = 0; i < columns.size(); i++)
        if (same_name(columns[i], n))
            return (int)i;
    return -1;
}

bool table_of(sqlite3 *db, const std::string &name, Table *out)
{
    *out = Table();
    sqlite3_stmt *st = nullptr;
    const std::string sql = "PRAGMA table_info(\"" + name + "\")";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK)
        return false;
    std::vector<std::string> decl;
    while (sqlite3_step(st) == SQLITE_ROW) {
        out->columns.push_back(column_text(st, 1));
        decl.push_back(column_text(st, 2));
    }
    sqlite3_finalize(st);
    if (out->columns.empty())
        return false;
    /* the table's own spelling */
    if (sqlite3_prepare_v2(db, "SELECT name FROM sqlite_master WHERE type = 'table' AND name = ?1 COLLATE NOCASE", -1, &st,
                           nullptr) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        out->name = sqlite3_step(st) == SQLITE_ROW ? column_text(st, 0) : name;
    }
    sqlite3_finalize(st);
    /* the columns' types: the schema's, else as declared */
    bool region = false;
    const paramdb::TableDef *def = schema_of(out->name, &region);
    for (size_t i = 0; i < out->columns.size(); i++) {
        char type = declared_type(decl[i]);
        if (def != nullptr)
            for (int c = 0; c < def->count; c++)
                if (def->columns[c].name != nullptr && def->columns[c].type != paramdb::Type::Pad &&
                    same_name(def->columns[c].name, out->columns[i]))
                    type = schema_type(def->columns[c].type);
        out->types.push_back(type);
    }
    for (const Known &k : kKnown)
        if (same_name(k.table, out->name)) {
            out->key = out->column(k.key);
            out->group = k.group != nullptr ? out->column(k.group) : -1;
            out->order = k.order != nullptr ? out->column(k.order) : -1;
            out->wholeList = k.whole;
            if (out->key < 0 || (k.group != nullptr && out->group < 0) || (k.order != nullptr && out->order < 0)) {
                out->key = -1;              /* (not the table it is known as) */
                return false;
            }
            return true;
        }
    for (const char *k : {"Label", "Code", "Name"})
        if ((out->key = out->column(k)) >= 0)
            return true;
    return false;
}

void row_names(sqlite3 *db, const Table &t, std::vector<std::string> *names, std::vector<long long> *rowids)
{
    names->clear();
    rowids->clear();
    std::string cols = "rowid, \"" + t.columns[(size_t)t.key] + "\"";
    if (t.group >= 0)
        cols += ", \"" + t.columns[(size_t)t.group] + "\"";
    std::string sql = "SELECT " + cols + " FROM \"" + t.name + "\" ORDER BY ";
    sql += t.order >= 0 ? "\"" + t.columns[(size_t)t.order] + "\", rowid" : "rowid";
    sqlite3_stmt *st = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK)
        return;
    std::unordered_map<std::string, int> seen;
    while (sqlite3_step(st) == SQLITE_ROW) {
        std::string base = column_text(st, 1);
        if (t.wholeList) {
            base = column_text(st, 2);
            if (seen.count(base))
                continue;
            seen[base] = 1;
            names->push_back(base);
        } else {
            if (t.group >= 0)
                base = column_text(st, 2) + "/" + base;
            names->push_back(with_nth(base, ++seen[base]));
        }
        rowids->push_back(sqlite3_column_int64(st, 0));
    }
    sqlite3_finalize(st);
}

/* ---- applying ------------------------------------------------------------------------- */

bool apply(sqlite3 *db, Database which, const std::vector<Script> &scripts, Scope scope, std::vector<Applied> *report,
           std::vector<std::pair<std::string, long long>> *added, std::string *error)
{
    if (report != nullptr)
        report->clear();
    /* the tables the statements name that this database has */
    std::map<std::string, Table> tables;    /* lower-case name -> table */
    std::map<std::string, bool> missing;
    bool any = false;
    bool opponents = false;                 /* PC (2026-12-06, ROADMAP 123): EVENT_OPPONENTS lines (join_race) */
    bool prizeCars = false;                 /* PC (2026-12-07, ROADMAP 129): EVENT_PRIZES lines (join_prizes) */
    for (const Script &s : scripts)
        for (const Statement &st : s.statements) {
            const std::string low = lower(st.table);
            if (same_name(st.table, kOpponents)) {
                opponents = true;
                continue;
            }
            if (same_name(st.table, kPrizes)) {
                prizeCars = true;
                continue;
            }
            if (tables.count(low) || missing.count(low))
                continue;
            Table t;
            if (table_of(db, st.table, &t))
                tables.emplace(low, std::move(t));
            else
                missing[low] = true;
        }
    /* PC (2026-12-06): a car's new colours (CAR_COLOR's Count, Name<n>) are
     * COLOR rows: that table too */
    if (tables.count("car_color") && !tables.count("color")) {
        Table t;
        if (table_of(db, "COLOR", &t))
            tables.emplace("color", std::move(t));
    }
    /* PC (2026-12-06, ROADMAP 123): a race's opponents are EVENT's columns,
     * named ENEMY_CARS rows (the car database: Database::Region) */
    if (opponents)
        for (const char *name : {"EVENT", "ENEMY_CARS"}) {
            Table t;
            if (!tables.count(lower(name)) && table_of(db, name, &t))
                tables.emplace(lower(name), std::move(t));
        }
    opponents = opponents && tables.count("event") != 0;
    /* PC (2026-12-07, ROADMAP 129): an event's prize cars are the product
     * config's prizes rows (Database::Product) */
    if (prizeCars && !tables.count("prizes")) {
        Table t;
        if (table_of(db, "prizes", &t))
            tables.emplace("prizes", std::move(t));
    }
    prizeCars = prizeCars && tables.count("prizes") != 0;
    for (const Script &s : scripts) {
        Applied a;
        a.script = s.name;
        if (report != nullptr)
            report->push_back(a);
        for (const Statement &st : s.statements)
            if (tables.count(lower(st.table)) || (opponents && same_name(st.table, kOpponents)) ||
                (prizeCars && same_name(st.table, kPrizes)))
                any = true;
    }
    if (!any)
        return true;
    if (!exec(db, "BEGIN", error))
        return false;
    std::map<std::string, std::unique_ptr<Rows>> rows;
    bool ok = true;
    for (auto &kv : tables) {
        std::unique_ptr<Rows> r(new Rows(db, kv.second));
        if (!r->load(error)) {
            ok = false;
            break;
        }
        rows.emplace(kv.first, std::move(r));
    }
    ColorMaker maker;                       /* PC (2026-12-06): CAR_COLOR's Count, Name<n> */
    if (ok) {
        auto cr = rows.find("color");
        maker.colors = cr != rows.end() ? cr->second.get() : nullptr;
        maker.added = added;
        if (tables.count("car_color"))
            maker.load(db);                 /* (the database's names: before any statement) */
    }
    /* the adds and removes, then (PC 2026-12-06, ROADMAP 123) the races'
     * opponents put in, then the sets */
    Rows *events = nullptr, *enemies = nullptr;
    if (ok && opponents) {
        events = rows.find("event") != rows.end() ? rows["event"].get() : nullptr;
        enemies = rows.find("enemy_cars") != rows.end() ? rows["enemy_cars"].get() : nullptr;
    }
    Rows *prizeRows = nullptr;              /* PC (2026-12-07, ROADMAP 129) */
    if (ok && prizeCars)
        prizeRows = rows.find("prizes") != rows.end() ? rows["prizes"].get() : nullptr;
    for (int pass = 0; ok && pass < 3; pass++)
        for (size_t si = 0; si < scripts.size(); si++) {
            Applied scratch;
            Applied *a = report != nullptr ? &(*report)[si] : &scratch;
            for (const Statement &st : scripts[si].statements) {
                if (pass == 1) {
                    if (events != nullptr && same_name(st.table, kOpponents))
                        join_race(*events, enemies, st, a);
                    else if (prizeRows != nullptr && same_name(st.table, kPrizes))
                        join_prizes(*prizeRows, st, a, added);   /* (PC 2026-12-07, ROADMAP 129) */
                    continue;
                }
                auto r = rows.find(lower(st.table));
                if (r == rows.end())
                    continue;
                if (pass == 0 && st.op != Op::Set)
                    structural(*r->second, st, a, added, &maker);
                else if (pass == 2 && st.op == Op::Set && !st.cells.empty())
                    set_value(*r->second, st, which == Database::Region, scope, a, &maker);
            }
        }
    for (auto &kv : rows)
        if (ok && !kv.second->finish(error))
            ok = false;
    rows.clear();
    if (ok)
        ok = exec(db, "COMMIT", error);
    if (!ok)
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
    return ok;
}

sqlite3 *open_copy(const void *bytes, size_t size, std::string *error)
{
    sqlite3 *db = nullptr;
    if (sqlite3_open_v2(":memory:", &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
        *error = "SQLite does not start";
        sqlite3_close(db);
        return nullptr;
    }
    unsigned char *copy = (unsigned char *)sqlite3_malloc64(size > 0 ? size : 1);
    if (copy == nullptr) {
        sqlite3_close(db);
        *error = "no memory for it";
        return nullptr;
    }
    std::memcpy(copy, bytes, size);
    if (sqlite3_deserialize(db, "main", copy, (sqlite3_int64)size, (sqlite3_int64)size,
                            SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_RESIZEABLE) != SQLITE_OK ||
        sqlite3_exec(db, "SELECT count(*) FROM sqlite_master", nullptr, nullptr, nullptr) != SQLITE_OK) {
        *error = sqlite3_errmsg(db);
        sqlite3_close(db);
        return nullptr;
    }
    return db;
}

bool bytes_of(sqlite3 *db, std::string *out)
{
    sqlite3_int64 size = 0;
    unsigned char *b = sqlite3_serialize(db, "main", &size, 0);
    if (b == nullptr)
        return false;
    out->assign((const char *)b, (size_t)size);
    sqlite3_free(b);
    return true;
}

bool apply_bytes(std::string *bytes, Database which, const std::vector<Script> &scripts, Scope scope,
                 std::vector<Applied> *report, std::vector<std::pair<std::string, long long>> *added,
                 std::string *error)
{
    std::vector<Applied> done;
    std::vector<std::pair<std::string, long long>> rows;
    if (report != nullptr)
        report->clear();
    if (added != nullptr)
        added->clear();
    if (scripts.empty())
        return true;
    sqlite3 *db = open_copy(bytes->data(), bytes->size(), error);
    if (db == nullptr)
        return false;
    bool ok = apply(db, which, scripts, scope, &done, &rows, error);
    bool changed = false;
    for (const Applied &a : done)
        changed = changed || a.added || a.replaced || a.removed || a.set || a.joined || a.prized;
    if (ok && changed)
        ok = bytes_of(db, bytes);
    sqlite3_close(db);
    if (report != nullptr)
        *report = done;
    if (added != nullptr)
        *added = rows;
    return ok;
}

} // namespace modscript
