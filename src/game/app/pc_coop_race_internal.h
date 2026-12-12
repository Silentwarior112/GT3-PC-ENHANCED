/* pc_coop_race_internal.h - PC (2026-12-02, ROADMAP 113): the parts the
 * co-op mode's runners share (defined in pc_coop_race.cpp): the menus of both
 * players before and after a run (a stage), the cars' options, player 2's
 * car.  The runners: the races and championships (pc_coop_race.cpp), the
 * licence tests (pc_coop_license.cpp), the machine tests and free runs
 * (pc_coop_trials.cpp). */
#ifndef GAME_APP_PC_COOP_RACE_INTERNAL_H
#define GAME_APP_PC_COOP_RACE_INTERNAL_H

#include "game/game.h"
#include "game/menu/race_menu/T102_race_menu_helpers.h" /* ShortMenuParams, ShortMenuArgs */

class GarageCar;
class RaceOrganization;
class RacePS2Base;

namespace pc_coop_race_internal {

enum { PLAYERS = 2 };

/* Both players' menus of one stage: each their own short menu (`params')
 * with their own arguments, over their own view of the race behind
 * (race_coop_menu_view: a co-op race's, a co-op solitaire race's). */
struct Menus {
    ShortMenuParams params;
    ShortMenuArgs *args[PLAYERS];
    RacePS2Base *shown;                             /* the race behind the menus (NULL: none) */
    RaceOrganization *org;
    u64 course;
    GarageCar *car[PLAYERS];
    char event[0x40];                               /* player 1's event (player 2's menu state gets it) */
    int changed[PLAYERS];                           /* the player's car setting changed */
};

/* Player 2's car: their running car (by its serial number), NULL none. */
GarageCar *player2_car(void);
/* One stage: both menus (each player's SETTING their own, between).
 * Returns the way out both chose (player 1's answer). */
int  run_menus(Menus *m);
/* The cars whose setting changed in the stage into the race, as GT3's
 * runners do after their setting menu - once no menu shows the race.
 * Returns how many changed. */
int  apply_settings(Menus *m);
/* The options into the run's two players: player 1's the game's own;
 * player 2's vibration and steering assist the game's player 2 options,
 * their gearbox F2 CO-OP's PLAYER 2'S TRANSMISSION. */
void set_entries(RaceOrganization *org);

} // namespace pc_coop_race_internal

#endif /* GAME_APP_PC_COOP_RACE_INTERNAL_H */
