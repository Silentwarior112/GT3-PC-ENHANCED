/* pc_disc_db.h - PC (2026-12-09, ROADMAP 143): the databases of a game that
 * has none (a disc image's) made of the disc's files, for the modscripts.
 * No original: new PC code.
 *
 * An installed game reads its databases (database/paramdb<r>.sqlite3,
 * database/common.sqlite3, text/realtime.sqlite3, gameconf/<config>.sqlite3),
 * which the launcher's install made of the disc's files, and the modscripts
 * switched on - the add-on cars' first - are applied to them in memory
 * (pc_modscripts.h).  A disc image's game (docs/database.md "Playing from a
 * disc image") has none: it reads the disc's files (.db, .dat, .gcf) from the
 * image's volume, and no modscript was applied - no add-on car was in the
 * game, and the car pictures' game, which plays what the engine plays,
 * failed every add-on preview ("the game has no car addon_..."; user,
 * 2026-12-09: "Addon car Preview no longer works").
 *
 * Now, with modscripts on, each of those files is converted as the install
 * converts it (launcher/databases.cpp, launcher/gameconf.cpp) - through a
 * file of the temp folder, gt3pc_disc_<process id>_<name>.sqlite3, read back
 * and deleted at once - and the modscripts are applied to that.  A database
 * no modscript changes is dropped: the disc's file is read as it is.  The
 * disc's files are never written.  Each says in the log what it converted
 * and how long that took. */
#ifndef GAME_APP_PC_DISC_DB_H
#define GAME_APP_PC_DISC_DB_H

#include <string>

/* The car database of this run (language::car_database's three files and
 * the region's label files) as an SQLite database's bytes into *out, *what
 * its name for the log ("database/paramdb_us.db (converted)"); false (logged)
 * when a file is missing or the conversion fails. */
bool pc_disc_region_db(std::string *out, std::string *what);

/* The same for the shared database (database/carcolor.db, carcolor.sdb,
 * racemode.db, racedetail.db, the cars named by every region's label files
 * there). */
bool pc_disc_common_db(std::string *out, std::string *what);

/* The same for the real-time texts (text/realtime.dat). */
bool pc_disc_texts_db(std::string *out, std::string *what);

/* The same for a product config (`gcfPath', "gameconf/product.gcf"). */
bool pc_disc_product_db(const char *gcfPath, std::string *out, std::string *what);

#endif /* GAME_APP_PC_DISC_DB_H */
