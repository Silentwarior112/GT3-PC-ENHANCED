/* db_compare.h - PC (2026-12-02, ROADMAP 114; user: "Need a way for modders
 * to diff their databases against the original"): the differences between
 * two databases of one kind (platform/modscript.h Database) - an original
 * and a modded one - as modscript statements, and the check that the
 * original with a modscript gives the modded database.  The modscript
 * tool's engine (modscript_tool.h); no window, standard C++ and SQLite.
 *
 * Rows are matched by their modscript names (modscript::row_names: a label,
 * "label#2", a colour's code, "group/member" in a list, a car's colours).
 * Values are compared as the game reads them: a whole number as one (a text
 * that is none: 0), a paramdb float as a float, a label or a text by its
 * text, nothing as 0 / empty.  A row only the modded database has is an add
 * (its values but the empty ones; in a list its place, After = the row
 * before it), one only the original has a remove, and the values of a row
 * both have that differ a set each.  A list keeps its order: the rows of the
 * longest run both have in the same order stay, the others are taken out
 * and put back where the modded database has them.
 *
 * Not compared (each a note): a table or column only one side has (a
 * modscript cannot make one), a table whose rows have no name. */
#pragma once

#include "platform/modscript.h"

#include <string>
#include <vector>

namespace db_compare {

/* A difference, as a modscript statement. */
struct Change {
    modscript::Database db = modscript::Database::Region;
    modscript::Op op = modscript::Op::Set;
    std::string table, row;                 /* row: its modscript name */
    std::vector<modscript::Cell> cells;     /* an add: its values; a set: the values that differ */
    std::vector<std::string> before;        /* a set: the original's value of each cell */
    std::vector<std::string> uses;          /* the rows its values name: labels, colour codes */
    bool afterAdded = false;                /* a list's add: its After row is an add too (not the original's) */
};

struct Result {
    std::vector<Change> changes;
    std::vector<std::string> notes;         /* what was not compared */
};

/* The differences from `original' to `modded' (two databases' bytes, kind
 * `which'), added to out; false with the reason when one cannot be read. */
bool compare(const std::string &original, const std::string &modded, modscript::Database which, Result *out,
             std::string *error);

/* Changes as statements (a set of several values: a statement each), in
 * the order given.  A list's add whose After row is an add not given goes
 * without it (at its group's end): a part of a list taken alone. */
std::vector<modscript::Statement> statements(const std::vector<const Change *> &changes);

/* The rows `changes' (from one compare) use, from `picked' on: each change
 * whose row a picked change names (a label any table's row has, a car's
 * colour list by the model, a colour by its code), again for the rows those
 * name.  picked: true for the changes in; more set true. */
void with_uses(const std::vector<Change> &changes, std::vector<bool> *picked);

/* The labels `statements' name in the columns that name a row (paramdb's)
 * that no row of `db' has: "CAR _350z_03 Engine: en__350z_03_a". */
std::vector<std::string> missing_rows(const std::string &db, const std::vector<modscript::Statement> &statements);

} // namespace db_compare
