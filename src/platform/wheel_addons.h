/* wheel_addons.h - PC (2026-12-11, ROADMAP 153; user: "another addon
 * system, this is for wheel models ... Overall, a nearly identical framework
 * to the Car Dealer addon system"): the wheel add-ons the game shows - the
 * wheels and wheel makers (dealers) of the folder wheel_addons\ beside the
 * engine's settings (platform/wheel_addon_files.h has the folders and their
 * files), read once and said in the log.  A wheel is a WHEEL row of the car
 * database (script(): applied with the modscripts, game/app/
 * pc_modscripts.cpp), its two model files (platform/host_file.cpp, as the
 * data folder's) and its buttons in the wheel shop and the garage's wheels
 * (game/app/pc_wheel_addons.h).  docs/modding.md "Wheel add-ons".  Standard
 * C++, no Windows headers (the game's sources read this). */
#pragma once

#include "platform/modscript.h"

#include <string>
#include <vector>

namespace wheel_addons {

struct Wheel {
    std::string folder;                     /* the folder's name (UTF-8) */
    std::string id;                         /* its name in the game: WHEEL row, model files, the garage's */
    std::wstring picture;                   /* wheel.png ("": not there) */
    /* where it is sold: a maker of the shop (game_dealer_code's index), else
     * a dealer add-on (dealers()'s index), else nowhere (its row and files
     * are there: a garage that has it shows it) */
    int gameDealer = -1;
    int dealer = -1;
};

struct Dealer {
    std::string folder, id, name;           /* its page: "at/ws/ws_addon_<id>" */
    std::wstring button, logo;              /* button.png, logo.png ("": not there) */
};

/* The wheels in the game (on, both model files), the dealers shown (on, not
 * left out, selling a wheel), in their folders' order.  Read at the first
 * call of any (any thread). */
const std::vector<Wheel> &wheels();
const std::vector<Dealer> &dealers();

/* The wheels' WHEEL rows as a modscript ("+ WHEEL <id>": Price, Filename);
 * false: no wheel. */
bool script(modscript::Script *out);

/* The wheel shop's makers (gt_mode.mbl at/ws/ws's buttons, in their order):
 * their count, each one's code (its page "at/ws/ws_<code>"). */
int game_dealer_count();
const char *game_dealer_code(int i);

} // namespace wheel_addons
