/* db_source.h - PC (2026-12-02, ROADMAP 114): where the modscript tool
 * (modscript_tool.h) reads the databases it compares - a data folder, or a
 * folder laid out as one: an installed version (data_US ...), a disc image
 * added on the Play tab's Disc sub-tab (its files read from the image:
 * src/launcher/disc_files.h), a mod folder of the Mods window's list, or any
 * folder chosen.
 *
 * A database is its .sqlite3 file (docs/database.md); a source that has only
 * the older files it is made of (a disc image always: paramdb<r>.db and its
 * string and label files, carcolor.db ..., <config>.gcf, realtime.dat) gets
 * it made as the launcher makes it (src/launcher/databases.h, gameconf.h),
 * in a temporary folder that is deleted again: the same rows, the same
 * names.  Nothing is written into a source. */
#pragma once

#include <string>
#include <vector>

namespace db_source {

struct Source {
    std::wstring name;          /* as the lists show it ("Installed version: data_EU - GT3.iso") */
    std::wstring folder;        /* the data folder, or the folder laid out as one (no final '\') */
    bool disc = false;          /* its files are a disc image's (Disc sub-tab: discs\<boot>_<id>) */
};

/* An engine's sources (its settings file `ini': its folder's installed
 * versions and discs\, [Discs], [Mods]): the installed versions, the disc
 * images, the mod folders. */
std::vector<Source> list(const std::wstring &ini);
/* A folder chosen as a source ("Folder: <path>"). */
Source folder(const std::wstring &path);

/* The car databases a source has, by their files' names: "paramdb_eu",
 * "paramdb_us", "paramdb" (the Japanese). */
std::vector<std::string> regions(const Source &s);

/* The database `rel' ("database/paramdb_eu.sqlite3", "database/
 * common.sqlite3", "gameconf/product_eu.sqlite3", "text/realtime.sqlite3")
 * of a source as bytes: the file, else made from the older files; false
 * (why: "" when the source has neither) otherwise. */
bool read(const Source &s, const std::string &rel, std::string *bytes, std::wstring *why);

} // namespace db_source
