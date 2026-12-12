/* modscript.h - PC (2026-12-02, ROADMAP 114; user: "expanding the modscript
 * format to allow adding data smartly, not just editing: avoiding conflicts
 * with more than one modscript active at once"): the modscripts - text files
 * of changes to the game's databases (docs/database.md "Modscripts") - read,
 * written and applied.  Shared by the game (game/app/pc_param_db.cpp,
 * pc_product_config.cpp: the scripts switched on applied to each database
 * when it is built; platform/param_editor.cpp: its values poked, its list)
 * and the launcher's modscript tool (src/modtools/: made from two databases'
 * differences, and checked).
 *
 * A modscript is modscripts\<name>.txt beside the engine's settings
 * (gt3pc_engine.ini, whose [ModScripts] <name>=on switches it on), UTF-8, a
 * statement a line or a block:
 *
 *     # a comment (also ';')
 *     CHASSIS ch_demio_glx_00_a Weight = 1200     a value of a row (a "set")
 *     + CAR _350z_03                              a new row (an "add"): its
 *         Name1 = Fairlady Z                      values on the indented lines
 *         Chassis = ch__350z_03_a                 under it (the columns not
 *         Price = 26000                           given: 0 / empty)
 *     - ARCADE_CAR _156_25v6_00_188               a row taken out (a "remove")
 *
 * A row is named by its table's key (Table): a label, "label#2" for the
 * second row of a label the table has twice, a colour's code, a text's name,
 * "group/member" in the product configs' lists ("CLASS_A/lupo_cup_00"); a
 * car's colours are one row (CAR_COLOR <car> Colors = 45 46 47; PC
 * 2026-12-06: Count = 3, three colours, the ones Colors does not name new -
 * COLOR rows made, each code from the car's name and its place, the same
 * whatever else is on: modscript.cpp ColorMaker; and Name2 = Graphite
 * Metallic, NameJp2, RGB2 = 60 60 64: colour 2 by its name - the
 * database's colour of that name, else a new COLOR row).  A value is
 * written as the column holds it - a number, a label (empty: none), a text;
 * a text with spaces at an end, a quote first or a character below a space
 * is quoted ("...", with \" \\ \n \t \r \xHH); bytes that are no text (the
 * database keeps them as a BLOB) as x'81B0'.  In the lists an added row
 * goes after its group's last row (a new group's: at the list's end), or
 * after the row its pseudo-value After names (After = CLASS_A/lupo_cup_00;
 * After with nothing: the list's first place).
 *
 * PC (2026-12-06, ROADMAP 123): a race's opponent by the race's name alone -
 * "+ EVENT_OPPONENTS <race>/<ENEMY_CARS row>" (an optional "Color = <code>"
 * under it) puts the opponent at the end of EVENT <race>'s Opponent1 .. 32
 * list, so any number of scripts can join one race (modscript.cpp
 * join_race).
 *
 * PC (2026-12-07, ROADMAP 129): an event's prize car by the event's name
 * alone - "+ EVENT_PRIZES <event>/<car>" (optional "Color = <code>",
 * "Weight = <n>" under it) puts the car at the end of the event's prize set
 * (the product config's prizes; the set's name, or a race of the event:
 * modscript.cpp join_prizes).
 *
 * Applying (apply): the scripts in their names' order, each in its order -
 * first every add and remove, then the races' opponents and the events'
 * prize cars put in, then every set, so a value can be set in a row another
 * script adds.  An add of a row
 * that is there replaces its values (a list row keeps its place unless After
 * is given); a remove, a set of a row
 * or column that is not there is not taken (counted).  Rows are found by
 * name, never by place, so scripts that add different rows never meet; two
 * that change the same value: the later name's.  Standard C++, Windows
 * (file names, the ini) and SQLite. */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct sqlite3;

namespace modscript {

/* ---- a modscript ------------------------------------------------------------ */

enum class Op : uint8_t { Set, Add, Remove };

struct Cell {
    std::string column, value;      /* value: as written, unquoted (UTF-8) */
    int line = 0;
    bool bytes = false;             /* value: bytes, written x'81B0' (a text the game's bytes keep: a BLOB) */
};

struct Statement {
    Op op = Op::Set;
    std::string table, row;         /* row: its name as written ("label#2", "CLASS_A/car") */
    std::vector<Cell> cells;        /* Set: one; Add: the block's; Remove: none */
    int line = 0;                   /* where it starts (1 = the first line) */
};

struct Script {
    std::string name;               /* the file's, without ".txt" */
    std::vector<Statement> statements;
    std::vector<std::string> problems;  /* the lines not understood ("line 7: ...") */
    int adds() const;
    int removes() const;
    int sets() const;
};

/* A modscript's text (UTF-8; a byte order mark, CRLF or LF) as statements. */
Script parse(const std::string &text, const std::string &name);
/* The statements as a modscript's text (CRLF), `header' as comment lines
 * first. */
std::string format(const std::vector<Statement> &statements, const std::vector<std::string> &header);
/* A value as a modscript writes it: quoted when it has to be. */
std::string quote(const std::string &value);

/* A file's text; false when it cannot be read. */
bool read_text(const std::wstring &path, std::string *out);

/* ---- the scripts switched on ------------------------------------------------- */

/* The folder of an engine's modscripts: modscripts\ beside its settings
 * file `ini' (with a trailing '\'). */
std::wstring folder(const std::wstring &ini);
/* The modscripts of `ini's folder that its [ModScripts] switches on, read,
 * in their names' order. */
std::vector<Script> load_on(const std::wstring &ini);

/* ---- the databases' tables ------------------------------------------------------ */

/* The databases a modscript changes (the files of docs/database.md, gameconf). */
enum class Database : uint8_t {
    Region,         /* database/paramdb<r>.sqlite3: the 36 record tables (and any of one's own) */
    Common,         /* database/common.sqlite3: RACE_MODE, RACE_DETAIL, COLOR, CAR_COLOR */
    Product,        /* gameconf/<config>.sqlite3: general, cars, courses, events ... */
    Texts           /* text/realtime.sqlite3: TEXTS */
};

/* How a table's rows are named, kept and ordered. */
struct Table {
    std::string name;               /* as the database has it */
    std::vector<std::string> columns;   /* the database's columns, in its order */
    std::vector<char> types;        /* each one's: 'i' whole, 'f' float (a paramdb F32), 'r' real, 't' text,
                                       'l' a label or a row's (paramdb Label / Id), '?' any */
    int key = -1;                   /* the column naming a row (Label, Code, Name, car ...) */
    int group = -1;                 /* a list's group (category, list, prize_set, Car), else -1 */
    int order = -1;                 /* a list's position column, else -1 */
    bool wholeList = false;         /* CAR_COLOR: a group's rows are one row ("Colors", "Count", "Name<n>" ...) */
    int column(const std::string &name) const;  /* any case; -1 if none */
};

/* A database's table `name' as `db' has it (its columns from the schema),
 * how it is named; false: the table is not there, or has no key (no
 * modscript can name its rows). */
bool table_of(sqlite3 *db, const std::string &name, Table *out);

/* The rows' names of a table as a modscript writes them, in the database's
 * order (rowid): names[i] for rowids[i] ("label", "label#2",
 * "group/member", a CAR_COLOR group's car once). */
void row_names(sqlite3 *db, const Table &t, std::vector<std::string> *names, std::vector<long long> *rowids);

/* ---- applying ----------------------------------------------------------------------- */

enum class Scope : uint8_t {
    All,            /* every statement (the launcher's check) */
    Build           /* what the game builds into its tables at the start: everything but the
                       paramdb tables' numbers and row columns, which the live editor pokes
                       (platform/param_editor.h) */
};

/* What applying did, per script. */
struct Applied {
    std::string script;
    int added = 0, replaced = 0, removed = 0, set = 0;
    int joined = 0;                 /* PC (2026-12-06, ROADMAP 123): opponents put in races (EVENT_OPPONENTS) */
    int prized = 0;                 /* PC (2026-12-07, ROADMAP 129): cars put in prize sets (EVENT_PRIZES) */
    int notTaken = 0;               /* rows / columns / values not there (each also a note) */
    int left = 0;                   /* sets left to the live editor (Scope::Build) */
    std::vector<std::string> notes; /* the first not taken: "line 12: CAR x: no such row" */
};

/* The scripts' statements for `which' database's tables applied to `db' (an
 * in-memory copy: written).  The rows each script added are listed in
 * `added' (table, rowid) when given.  false with the reason when SQLite
 * fails (the copy is then not to be used). */
bool apply(sqlite3 *db, Database which, const std::vector<Script> &scripts, Scope scope, std::vector<Applied> *report,
           std::vector<std::pair<std::string, long long>> *added, std::string *error);

/* The same on a database's bytes: replaced by the result's (unchanged when
 * no statement is for it). */
bool apply_bytes(std::string *bytes, Database which, const std::vector<Script> &scripts, Scope scope,
                 std::vector<Applied> *report, std::vector<std::pair<std::string, long long>> *added,
                 std::string *error);

/* An in-memory database of `bytes' (a copy, writable); nullptr with the
 * reason.  Closed with sqlite3_close. */
sqlite3 *open_copy(const void *bytes, size_t size, std::string *error);
/* Its bytes. */
bool bytes_of(sqlite3 *db, std::string *out);

} // namespace modscript
