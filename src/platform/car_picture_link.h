/* car_picture_link.h - PC (2026-12-05, ROADMAP 121): the game started as the
 * launcher's car picture maker (game/app/pc_car_pictures.h), and the two
 * pipes between them.
 *
 *     gt3pc.exe --car-pictures <in> <out> --shared <work folder> [--data ...]
 *               [--log <file name>]
 *
 * <in>, <out>: the pipe handles the launcher made for it (inherited), in
 * decimal.  The run has no window on the screen, no sound, no controllers,
 * a log of its own (gt3pc_carpics.log beside gt3pc.exe; PC 2026-12-06,
 * ROADMAP 126: --log names another file there - the Tools window's two
 * makers may run at once - a plain "<name>.log") and settings of
 * its own (--shared names a work folder: the user's gt3pc.ini is neither
 * read nor written); src/main/car_picture_run.h.  Lines of UTF-8, fields
 * parted by tabs:
 *
 *     game:      ready <protocol version>          or  error <why> (it ends)
 *     launcher:  car <label>
 *     game:      colors <n> { <RRGGBB> <name> }      or  error <why>
 *     launcher:  make car=<label> style=<n> color1=<i> color2=<i> bg=<RRGGBB>
 *                alpha=<0|1> w=<pixels> h=<pixels> lights=<n> out=<file>
 *                [wheels=<a>,<b>]   (PC 2026-12-07: each car's front wheels,
 *                left / straight / right; left out: the style's own)
 *     game:      done                                or  error <why>
 *     launcher:  quit
 *
 * and, for the picture packs (the licence centre's car pictures car_thumbs\,
 * the small pictures car_mini\: the Tools window's Picture packs tab, PC
 * 2026-12-06; tools/carthumbs before it), the game's own lists - it knows
 * its cars by their codes and has no labels:
 *
 *     tool:      cars
 *     game:      cars <n> { #<code> <model file> <colours> <name> }
 *     tool:      tests
 *     game:      tests <n> { <test> <model file> <colour number> <name> }
 *
 * A <label> may be "#<code>" (a car of the cars list) or "@<test>" (a
 * licence test's car, as the game sets it up).
 *
 * A pipe that ends is a quit.  Standard C++ here (the game's sources read
 * this). */
#pragma once

#include <string>

namespace car_picture_link {

constexpr const char *kArg = "--car-pictures";
constexpr const wchar_t *kArgW = L"--car-pictures";
constexpr const char *kLogName = "gt3pc_carpics.log";
constexpr const char *kLogArg = "--log";    /* PC (2026-12-06, ROADMAP 126) */
constexpr const wchar_t *kLogArgW = L"--log";

/* The command line asks for the picture maker. */
bool wanted(int argc, char **argv);
/* Its pipes taken from the command line; false when they are not there. */
bool open(int argc, char **argv);
/* The launcher's next line (waits for it); false: the pipe ended. */
bool read(std::string *line);
void write(const std::string &line);

std::wstring wide(const std::string &utf8);
/* A text of the game's databases as UTF-8: UTF-8 as it is, else the menu
 * layouts' bytes (platform/car_addons.h game_text, the other way round). */
std::string game_text(const std::string &s);

} // namespace car_picture_link
