/* pc_modscripts.h - PC (2026-12-02, ROADMAP 114): the modscripts switched on
 * (platform/modscript.h; docs/database.md "Modscripts") applied to the
 * game's databases as they are built at the start - the car database, the
 * colours and race modes, the product config, the texts: every row added or
 * removed and every value but the car database's numbers and row columns,
 * which the live editor pokes over the built tables (platform/
 * param_editor.h).  The scripts are read once, from modscripts\ beside the
 * engine's settings (paths.h engine_ini_path), its [ModScripts] saying which
 * are on.  The log: a line a script and database that changed something,
 * with the statements not taken.
 *
 * PC (2026-12-04, ROADMAP 120): the add-on cars' own modscripts
 * (platform/car_addons.h: car_addons\<folder>\modscript.txt) are applied
 * with them, first, named "car add-on <folder>" in the log. */
#pragma once

#include "platform/modscript.h"

#include <string>
#include <vector>

/* The modscripts switched on, in their names' order (read at the first call). */
const std::vector<modscript::Script> &pc_modscripts(void);

/* The scripts applied to a database's bytes (`what': its path for the log);
 * the bytes stay as they are when SQLite cannot (logged).  true when they
 * changed. */
bool pc_modscripts_apply(std::string *bytes, modscript::Database which, const char *what);

/* A modscript switched off takes its rows out of the car database, while a
 * save may hold a car of them (user: "Keep it hidden" - GameStatus::load
 * leaves such a car or wheel out of the garage and every save writes it back
 * as it was).  1: the car database has every row the car names - the car,
 * each part fitted, its wheel; 0: it lacks one.  The wheel: its name's row
 * (the car's own wheel, "": 1). */
struct CarSaveEquipments;
int pc_car_rows_there(const CarSaveEquipments *car);
int pc_wheel_row_there(const char *name);
