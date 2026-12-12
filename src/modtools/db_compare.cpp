/* db_compare.cpp - the differences between two databases (db_compare.h).
 * No original: new PC code (2026-12-02, ROADMAP 114). */
#include "modtools/db_compare.h"

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace db_compare {
namespace {

using modscript::Cell;
using modscript::Op;
using modscript::Table;

std::string lower(std::string s)
{
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
    return s;
}

std::string column_text(sqlite3_stmt *st, int k)
{
    const unsigned char *t = sqlite3_column_text(st, k);
    return t != nullptr ? std::string((const char *)t, (size_t)sqlite3_column_bytes(st, k)) : std::string();
}

/* The shortest decimal that gives the float back, without an exponent while
 * that reads well (as the live editor writes one). */
std::string float_text(double d, bool single)
{
    char b[64];
    int p = 1;
    const int most = single ? 9 : 17;
    for (; p <= most; p++) {
        std::snprintf(b, sizeof(b), "%.*g", p, d);
        const double back = std::strtod(b, nullptr);
        if (single ? (float)back == (float)d : back == d)
            break;
    }
    const double a = std::fabs(d);
    if (std::strchr(b, 'e') != nullptr && a >= 1.0e-5 && a < 1.0e10) {
        const int decimals = std::max(0, std::min(most, p) - 1 - (int)std::floor(std::log10(a)));
        std::snprintf(b, sizeof(b), "%.*f", decimals, d);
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

/* A value as the game reads it (norm: compared) and as a modscript writes it. */
struct Val {
    std::string norm, text;
    bool empty = true;
    bool bytes = false;     /* text: bytes the database keeps as a BLOB */
};

Val value_of(sqlite3_stmt *st, int k, char type)
{
    Val v;
    const int vt = sqlite3_column_type(st, k);
    switch (type) {
    case 'i': {
        long long w = 0;
        if (vt == SQLITE_INTEGER)
            w = sqlite3_column_int64(st, k);
        else if (vt == SQLITE_FLOAT)
            w = (long long)sqlite3_column_double(st, k);
        else if (vt != SQLITE_NULL) {
            const std::string s = column_text(st, k);
            char *e = nullptr;
            w = std::strtoll(s.c_str(), &e, 0);
            if (s.empty() || *e != 0)
                w = 0;
        }
        v.text = v.norm = std::to_string(w);
        v.empty = w == 0;
        return v;
    }
    case 'f':
    case 'r': {
        double d = vt == SQLITE_NULL ? 0.0 : sqlite3_column_double(st, k);
        if (type == 'f')
            d = (double)(float)d;
        char b[32];
        uint64_t bits;
        std::memcpy(&bits, &d, 8);
        std::snprintf(b, sizeof(b), "%016llx", (unsigned long long)bits);
        v.norm = b;
        v.text = float_text(d, type == 'f');
        v.empty = d == 0.0;
        return v;
    }
    case 'l':
        if (vt == SQLITE_INTEGER) {
            char b[24];
            std::snprintf(b, sizeof(b), "#%016llX", (unsigned long long)sqlite3_column_int64(st, k));
            v.text = b;
        } else if (vt != SQLITE_NULL) {
            v.text = column_text(st, k);
        }
        v.norm = v.text;
        v.empty = v.text.empty();
        return v;
    case 't':
        if (vt == SQLITE_BLOB) {
            v.text.assign((const char *)sqlite3_column_blob(st, k), (size_t)sqlite3_column_bytes(st, k));
            v.bytes = true;
        } else if (vt != SQLITE_NULL) {
            v.text = column_text(st, k);
        }
        v.norm = (v.bytes ? "b" : "t") + v.text;
        v.empty = v.text.empty();
        return v;
    default:
        switch (vt) {
        case SQLITE_NULL: v.norm = "n"; return v;
        case SQLITE_INTEGER: v.text = std::to_string(sqlite3_column_int64(st, k)); v.norm = "i" + v.text; break;
        case SQLITE_FLOAT: {
            const double d = sqlite3_column_double(st, k);
            v.text = float_text(d, false);
            v.norm = "r" + v.text;
            break;
        }
        case SQLITE_BLOB:
            v.text.assign((const char *)sqlite3_column_blob(st, k), (size_t)sqlite3_column_bytes(st, k));
            v.norm = "b" + v.text;
            v.bytes = true;
            break;
        default: v.text = column_text(st, k); v.norm = "t" + v.text; break;
        }
        v.empty = false;
        return v;
    }
}

std::vector<std::string> table_names(sqlite3 *db)
{
    std::vector<std::string> out;
    sqlite3_stmt *st = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite_%' "
                               "ORDER BY rowid", -1, &st, nullptr) == SQLITE_OK)
        while (sqlite3_step(st) == SQLITE_ROW)
            out.push_back(column_text(st, 0));
    sqlite3_finalize(st);
    return out;
}

/* A table's rows (by name) as compared. */
struct Side {
    Table t;
    std::vector<std::string> names;                 /* in the database's order (a list's) */
    std::unordered_map<std::string, size_t> at;     /* name -> index */
    std::vector<std::vector<Val>> rows;             /* by index: the table's columns' values */
};

bool load(sqlite3 *db, const std::string &name, Side *s)
{
    if (!modscript::table_of(db, name, &s->t))
        return false;
    std::vector<long long> rowids;
    modscript::row_names(db, s->t, &s->names, &rowids);
    for (size_t i = 0; i < s->names.size(); i++)
        s->at.emplace(s->names[i], i);
    s->rows.assign(s->names.size(), std::vector<Val>());
    if (s->t.wholeList) {
        /* a car's colours: one value, the list */
        std::unordered_map<std::string, std::string> lists;
        const std::string sql = "SELECT \"" + s->t.columns[(size_t)s->t.group] + "\", \"" + s->t.columns[(size_t)s->t.key] +
                                "\" FROM \"" + s->t.name + "\" ORDER BY \"" + s->t.columns[(size_t)s->t.order] + "\", rowid";
        sqlite3_stmt *st = nullptr;
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK)
            while (sqlite3_step(st) == SQLITE_ROW) {
                std::string &l = lists[column_text(st, 0)];
                long long c = sqlite3_column_int64(st, 1);
                l += (l.empty() ? "" : " ") + std::to_string(c);
            }
        sqlite3_finalize(st);
        for (size_t i = 0; i < s->names.size(); i++) {
            Val v;
            v.text = v.norm = lists[s->names[i]];
            v.empty = v.text.empty();
            s->rows[i].push_back(v);
        }
        return true;
    }
    std::unordered_map<long long, size_t> byRowid;
    for (size_t i = 0; i < rowids.size(); i++)
        byRowid.emplace(rowids[i], i);
    sqlite3_stmt *st = nullptr;
    const std::string sql = "SELECT rowid, * FROM \"" + s->t.name + "\"";
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK)
        return false;
    while (sqlite3_step(st) == SQLITE_ROW) {
        auto it = byRowid.find(sqlite3_column_int64(st, 0));
        if (it == byRowid.end())
            continue;
        std::vector<Val> &r = s->rows[it->second];
        for (size_t c = 0; c < s->t.columns.size(); c++)
            r.push_back(value_of(st, (int)c + 1, s->t.types[c]));
    }
    sqlite3_finalize(st);
    return true;
}

/* The name's parts: "base#n" -> base */
std::string base_of(const std::string &name)
{
    const size_t hash = name.find_last_of('#');
    if (hash != std::string::npos && hash > 0 && hash + 1 < name.size() &&
        name.find_first_not_of("0123456789", hash + 1) == std::string::npos)
        return name.substr(0, hash);
    return name;
}

int nth_of(const std::string &name)
{
    const std::string b = base_of(name);
    return b.size() == name.size() ? 1 : std::atoi(name.c_str() + b.size() + 1);
}

/* The longest run of names both sequences have in the same order: kept[i]
 * for a's, kept for b's in bk. */
void lcs(const std::vector<std::string> &a, const std::vector<std::string> &b, std::vector<bool> *ak,
         std::vector<bool> *bk)
{
    const size_t n = a.size(), m = b.size();
    std::vector<std::vector<uint16_t>> L(n + 1, std::vector<uint16_t>(m + 1, 0));
    for (size_t i = n; i-- > 0;)
        for (size_t j = m; j-- > 0;)
            L[i][j] = a[i] == b[j] ? (uint16_t)(L[i + 1][j + 1] + 1) : std::max(L[i + 1][j], L[i][j + 1]);
    ak->assign(n, false);
    bk->assign(m, false);
    size_t i = 0, j = 0;
    while (i < n && j < m) {
        if (a[i] == b[j]) {
            (*ak)[i++] = true;
            (*bk)[j++] = true;
        } else if (L[i + 1][j] >= L[i][j + 1]) {
            i++;
        } else {
            j++;
        }
    }
}

/* The rows a change's values name. */
void uses_of(const Table &t, const std::vector<Cell> &cells, std::vector<std::string> *uses)
{
    for (const Cell &c : cells) {
        if (t.wholeList) {
            size_t i = 0;
            const std::string &s = c.value;
            while (i < s.size()) {
                while (i < s.size() && s[i] == ' ')
                    i++;
                size_t j = s.find(' ', i);
                if (j == std::string::npos)
                    j = s.size();
                if (j > i)
                    uses->push_back(s.substr(i, j - i));
                i = j;
            }
            continue;
        }
        const int k = t.column(c.column);
        if (k >= 0 && t.types[(size_t)k] == 'l' && !c.value.empty())
            uses->push_back(c.value);
    }
}

void compare_table(const std::string &name, const Side &a, const Side &b, modscript::Database which, Result *out)
{
    /* the columns both have (b's spelling), by a's index and b's */
    std::vector<std::pair<int, int>> cols;
    for (size_t j = 0; j < b.t.columns.size(); j++) {
        const int i = a.t.column(b.t.columns[j]);
        if (i >= 0)
            cols.push_back({i, (int)j});
        else if (!b.t.wholeList)
            out->notes.push_back(name + "." + b.t.columns[j] +
                                 ": only the modded database has this column (a modscript makes no columns): its values "
                                 "are not compared");
    }
    for (size_t i = 0; i < a.t.columns.size(); i++)
        if (b.t.column(a.t.columns[i]) < 0 && !a.t.wholeList)
            out->notes.push_back(name + "." + a.t.columns[i] + ": the modded database has no such column: not compared");
    auto value_column = [&](int j) { return j != b.t.key && j != b.t.group && j != b.t.order; };
    auto add_cells = [&](size_t bi) {
        std::vector<Cell> cells;
        if (b.t.wholeList) {
            cells.push_back({"Colors", b.rows[bi][0].text, 0});
            return cells;
        }
        for (const auto &c : cols)
            if (value_column(c.second) && !b.rows[bi][(size_t)c.second].empty) {
                const Val &v = b.rows[bi][(size_t)c.second];
                cells.push_back({b.t.columns[(size_t)c.second], v.text, 0, v.bytes});
            }
        return cells;
    };
    auto change = [&](Op op, const std::string &row) {
        Change ch;
        ch.db = which;
        ch.op = op;
        ch.table = b.t.name;
        ch.row = row;
        return ch;
    };
    std::vector<Change> removes, adds, sets;
    /* the rows to keep (a list: the longest run in the same order) */
    std::vector<bool> ak(a.names.size(), false), bk(b.names.size(), false);
    const bool list = b.t.order >= 0 && !b.t.wholeList;
    if (list) {
        lcs(a.names, b.names, &ak, &bk);
    } else {
        for (size_t i = 0; i < a.names.size(); i++)
            ak[i] = b.at.count(a.names[i]) != 0;
        for (size_t j = 0; j < b.names.size(); j++)
            bk[j] = a.at.count(b.names[j]) != 0;
    }
    /* removes: the rows only the original has (not moved ones: an add puts
     * a moved row where it goes) - of a label's rows the last first, so the
     * names ("label#2") stay right while they go */
    std::vector<std::string> bases;
    std::unordered_map<std::string, std::vector<std::string>> byBase;
    for (size_t i = 0; i < a.names.size(); i++)
        if (!ak[i] && b.at.count(a.names[i]) == 0) {
            std::vector<std::string> &v = byBase[base_of(a.names[i])];
            if (v.empty())
                bases.push_back(base_of(a.names[i]));
            v.push_back(a.names[i]);
        }
    for (const std::string &base : bases) {
        std::vector<std::string> &v = byBase[base];
        std::sort(v.begin(), v.end(), [](const std::string &x, const std::string &y) { return nth_of(x) > nth_of(y); });
        for (const std::string &n : v)
            removes.push_back(change(Op::Remove, n));
    }
    /* adds: the rows only the modded database has, and a list's moved rows,
     * in its order */
    for (size_t j = 0; j < b.names.size(); j++) {
        if (bk[j])
            continue;
        Change ch = change(Op::Add, b.names[j]);
        ch.cells = add_cells(j);
        if (list) {
            /* After: the row before it (a new group's first: the last row
             * before it, so the groups keep their order) */
            std::string after;
            if (j > 0)
                after = b.names[j - 1];
            ch.cells.insert(ch.cells.begin(), Cell{"After", after, 0});
            ch.afterAdded = j > 0 && !bk[j - 1] && a.at.count(after) == 0;
        }
        uses_of(b.t, ch.cells, &ch.uses);
        adds.push_back(ch);
    }
    /* sets: the values of the rows both have that differ */
    for (size_t j = 0; j < b.names.size(); j++) {
        if (!bk[j])
            continue;
        const auto ai = a.at.find(b.names[j]);
        if (ai == a.at.end())
            continue;
        const std::vector<Val> &ra = a.rows[ai->second], &rb = b.rows[j];
        Change ch = change(Op::Set, b.names[j]);
        if (b.t.wholeList) {
            if (ra[0].norm != rb[0].norm) {
                ch.cells.push_back({"Colors", rb[0].text, 0});
                ch.before.push_back(ra[0].text);
            }
        } else {
            for (const auto &c : cols) {
                if (!value_column(c.second))
                    continue;
                const Val &x = ra[(size_t)c.first], &y = rb[(size_t)c.second];
                if (x.norm != y.norm) {
                    ch.cells.push_back({b.t.columns[(size_t)c.second], y.text, 0, y.bytes});
                    ch.before.push_back(x.text);
                }
            }
        }
        if (!ch.cells.empty()) {
            uses_of(b.t, ch.cells, &ch.uses);
            sets.push_back(ch);
        }
    }
    for (std::vector<Change> *v : {&removes, &adds, &sets})
        for (Change &c : *v)
            out->changes.push_back(std::move(c));
}

/* Two tables' contents the same (a table no modscript can name). */
bool same_contents(sqlite3 *a, sqlite3 *b, const std::string &name)
{
    auto dump = [&](sqlite3 *db) {
        std::string s;
        sqlite3_stmt *st = nullptr;
        if (sqlite3_prepare_v2(db, ("SELECT * FROM \"" + name + "\"").c_str(), -1, &st, nullptr) == SQLITE_OK)
            while (sqlite3_step(st) == SQLITE_ROW)
                for (int k = 0; k < sqlite3_column_count(st); k++)
                    s += std::to_string(sqlite3_column_type(st, k)) + ":" +
                         std::string((const char *)sqlite3_column_blob(st, k) ? (const char *)sqlite3_column_blob(st, k) : "",
                                     (size_t)sqlite3_column_bytes(st, k)) + "|";
        sqlite3_finalize(st);
        return s;
    };
    return dump(a) == dump(b);
}

} // namespace

bool compare(const std::string &original, const std::string &modded, modscript::Database which, Result *out,
             std::string *error)
{
    sqlite3 *a = modscript::open_copy(original.data(), original.size(), error);
    if (a == nullptr)
        return false;
    sqlite3 *b = modscript::open_copy(modded.data(), modded.size(), error);
    if (b == nullptr) {
        sqlite3_close(a);
        return false;
    }
    const std::vector<std::string> ta = table_names(a), tb = table_names(b);
    std::set<std::string> inA, inB;
    for (const std::string &t : ta)
        inA.insert(lower(t));
    for (const std::string &t : tb)
        inB.insert(lower(t));
    for (const std::string &name : tb) {
        if (!inA.count(lower(name))) {
            out->notes.push_back(name + ": only the modded database has this table (a modscript makes no tables): not "
                                        "compared");
            continue;
        }
        Side sa, sb;
        const bool okA = load(a, name, &sa), okB = load(b, name, &sb);
        if (!okA || !okB || sa.t.wholeList != sb.t.wholeList || (sa.t.group >= 0) != (sb.t.group >= 0)) {
            if (!same_contents(a, b, name))
                out->notes.push_back(name + ": its rows have no name a modscript can use: not compared");
            continue;
        }
        compare_table(name, sa, sb, which, out);
    }
    for (const std::string &name : ta)
        if (!inB.count(lower(name)))
            out->notes.push_back(name + ": the modded database has no such table: not compared");
    sqlite3_close(a);
    sqlite3_close(b);
    return true;
}

std::vector<modscript::Statement> statements(const std::vector<const Change *> &changes)
{
    std::set<std::pair<std::string, std::string>> adds;
    for (const Change *c : changes)
        if (c->op == Op::Add)
            adds.insert({lower(c->table), c->row});
    std::vector<modscript::Statement> out;
    for (const Change *c : changes) {
        modscript::Statement s;
        s.op = c->op;
        s.table = c->table;
        s.row = c->row;
        if (c->op == Op::Set) {
            for (const Cell &cell : c->cells) {
                s.cells = {cell};
                out.push_back(s);
            }
            continue;
        }
        if (c->op == Op::Add)
            for (const Cell &cell : c->cells)
                if (!(c->afterAdded && cell.column == "After" && !adds.count({lower(c->table), cell.value})))
                    s.cells.push_back(cell);
        out.push_back(s);
    }
    return out;
}

void with_uses(const std::vector<Change> &changes, std::vector<bool> *picked)
{
    /* the changes by their rows' names (a label, a code, a car's colours) */
    std::unordered_map<std::string, std::vector<size_t>> byName;
    for (size_t i = 0; i < changes.size(); i++)
        if (changes[i].op != Op::Remove)
            byName[base_of(changes[i].row)].push_back(i);
    std::vector<size_t> todo;
    for (size_t i = 0; i < changes.size(); i++)
        if ((*picked)[i])
            todo.push_back(i);
    while (!todo.empty()) {
        const size_t i = todo.back();
        todo.pop_back();
        for (const std::string &u : changes[i].uses) {
            auto it = byName.find(u);
            if (it == byName.end())
                continue;
            for (size_t k : it->second)
                if (!(*picked)[k]) {
                    (*picked)[k] = true;
                    todo.push_back(k);
                }
        }
    }
}

std::vector<std::string> missing_rows(const std::string &dbBytes, const std::vector<modscript::Statement> &statements)
{
    std::vector<std::string> out;
    std::string error;
    sqlite3 *db = modscript::open_copy(dbBytes.data(), dbBytes.size(), &error);
    if (db == nullptr)
        return out;
    /* every row's label */
    std::unordered_set<std::string> labels;
    std::map<std::string, Table> tables;
    for (const std::string &name : table_names(db)) {
        Table t;
        if (!modscript::table_of(db, name, &t))
            continue;
        if (t.key >= 0 && t.types[(size_t)t.key] == 'l') {
            sqlite3_stmt *st = nullptr;
            if (sqlite3_prepare_v2(db, ("SELECT \"" + t.columns[(size_t)t.key] + "\" FROM \"" + t.name + "\"").c_str(), -1,
                                   &st, nullptr) == SQLITE_OK)
                while (sqlite3_step(st) == SQLITE_ROW)
                    labels.insert(column_text(st, 0));
            sqlite3_finalize(st);
        }
        tables.emplace(lower(name), t);
    }
    sqlite3_close(db);
    /* (the names the game's code spells: the ends of the lists, no car) */
    for (const char *k : {"-", "-----", "(Null)", "00000"})
        labels.insert(k);
    for (const modscript::Statement &s : statements) {
        auto t = tables.find(lower(s.table));
        if (t == tables.end() || s.op == Op::Remove)
            continue;
        for (const Cell &c : s.cells) {
            const int k = t->second.column(c.column);
            /* (a racing body's Model is a car model's file, no row) */
            if (k < 0 || k == t->second.key || t->second.types[(size_t)k] != 'l' || c.value.empty() ||
                c.value[0] == '#' || _stricmp(c.column.c_str(), "Model") == 0)
                continue;
            if (!labels.count(c.value))
                out.push_back(s.table + " " + s.row + " " + c.column + ": " + c.value);
        }
    }
    return out;
}

} // namespace db_compare
