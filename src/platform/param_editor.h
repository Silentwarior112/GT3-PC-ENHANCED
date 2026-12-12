/* param_editor.h - PC (2026-11-30, ROADMAP 109, no original; user: "Live
 * ParamDB Editor in-game"): the live editor of the car database
 * (docs/database.md; platform/param_db.h's schema), an overlay of its own
 * with its own hotkey (the ParamEditor hotkey, platform/input_map.h: Ctrl+F2).
 *
 * What it edits is the game's loaded database - the record tables CarDataBase
 * (T481) reads, in memory: a changed value is poked into its record at once
 * and the game reads it from there (a race's cars are built again from the
 * tables at the game's next step: the backend's `changed').  Nothing is added
 * or deleted: the rows and columns are the database's.  Numbers and the
 * columns that name another row (its label) can be changed; a row's own
 * label and the strings are shown, not edited (a label is the row's place in
 * its table, a string a place in the string files).  A changed value is
 * drawn in another colour; Delete puts back what the database gave.  The
 * edits are gone when the game closes, unless saved:
 *
 *  - as a modscript: a text file in modscripts\ beside the engine's own
 *    settings (paths.h engine_ini_path: gt3pc_engine.ini, the game's folder -
 *    a database is an engine's, as its mod folders) holding every changed
 *    value ("TABLE row Column = value" a line), a new one or over an old one.
 *    The modscripts switched on ([ModScripts] <name>=on in that file) are
 *    applied at each start, in their names' order.  PC (2026-12-02): a
 *    modscript may also add and remove rows (platform/modscript.h; the
 *    launcher's modscript tool makes them) - the game builds those, and the
 *    values of the text columns and of the other databases, into its tables
 *    at the start (game/app/pc_modscripts.h); the editor pokes the values of
 *    the numbers and row columns, its list switching those at once and the
 *    rest at the next start, and never writes over a script with rows;
 *  - into the database file itself (paramdb<r>.sqlite3), after three
 *    warnings each answered Y: the changed values become the database's.
 *
 * Three panes - the tables, the rows (a table's, or the search's finds over
 * every table), the chosen row's columns with the column's meaning under
 * them (the schema's comments).  Keys: Tab / the arrows move, the mouse wheel
 * scrolls the pane under the pointer, a click chooses; typing in the first
 * two panes searches the labels, in the third it writes a value (Enter takes
 * it, Esc leaves it); Left / Right step a number; Ctrl+F on the third pane
 * filters its columns by name; Ctrl+T searches for the car the player is in
 * ("THIS CAR": every row with its label in its own).  The keyboard is the
 * editor's while it is shown; the controllers stay the game's.
 *
 * Its text is English (the database's names); the title alone is translated.
 * Drawn with platform/overlay.h.  No Windows headers.  docs/database.md "The
 * live editor". */
#pragma once

#include <stddef.h>
#include <stdint.h>

struct ID3D11RenderTargetView;

namespace param_editor {

/* The game's side (game/app/pc_param_editor.cpp gives it once the car
 * database is loaded). */
struct Backend {
    /* Table `index' of the loaded car database (the schema's TableDef::index):
     * its first record, the records' count and size; nullptr when there is
     * none.  The buffer stays for the run. */
    uint8_t *(*table)(int index, int *rows, int *rowSize);
    /* The code of the car the player is in (the race's player car, else the
     * menus' chosen car); false: none. */
    bool (*this_car)(uint64_t *code);
    /* Values were poked: what the game built from the tables must be built
     * again (the running race's cars, at the game thread's next step). */
    void (*changed)();
    /* PC (2026-12-02, ROADMAP 114): the car database as the game built it
     * when the modscripts switched on changed it (rows added or removed: an
     * SQLite database's bytes, its rows' labels the tables' own), else
     * nullptr (the file's labels). */
    const void *(*built)(size_t *size);
};
void set_backend(const Backend *backend);

/* The game's thread, once, after the backend is set: the modscripts switched
 * on are applied (the log says what each gave). */
void apply_modscripts();

/* PC (2026-12-09, ROADMAP 142): the game's end (main, the window closed): the
 * temp folder's copy of a disc image's database deleted (a game started on a
 * disc image: the editor converts the image's .db files into
 * %TEMP%\gt3pc_paramdb_disc_<process id>.sqlite3 for its labels and texts;
 * one a crash left is deleted by the next game that makes one). */
void shutdown();

/* The hotkey (the window thread). */
void toggle();
void hide();
bool shown();
/* While it is shown (the window thread): a key went down (true: the editor's -
 * every key but the function keys, which stay the hotkeys'), a character was
 * typed (WM_CHAR), the mouse: its place in the window's client area of
 * clientW x clientH pixels, `click' the left button going down, `wheel' the
 * notches turned (up positive). */
bool key(int vk, bool repeat, bool ctrl, bool shift);
void character(unsigned ch);
void mouse(int x, int y, int clientW, int clientH, bool click, int wheel);

/* The editor over the picture (the present, as the other overlays). */
void present(ID3D11RenderTargetView *backbuffer);

/* ---- for tests (the harnesses): the model without the keys --------------- */

/* The value of `column' of row `label' ("label#2": the second of that
 * label) of `table' as the editor shows it; false: no such cell. */
bool test_get(const char *table, const char *label, const char *column, char *out, size_t n);
/* The same cell written as the editor's field takes a typed value; false:
 * no such cell, not editable or not a value of its type. */
bool test_set(const char *table, const char *label, const char *column, const char *value);
/* The cells that differ from what the database gave. */
int test_edits();
/* The panel's state as a line of text: the pane, what is chosen, the search,
 * the box open, the value being typed, the status line, and the last
 * picture's layout (the panes' places, in back buffer pixels). */
void test_state(char *out, size_t n);

} // namespace param_editor
