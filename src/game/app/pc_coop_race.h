/* pc_coop_race.h - PC (2026-12-01, ROADMAP 113 phase 4, no original): the
 * co-op mode's races - a GT mode race or a championship both players chose
 * (docs/coop.md "Races"; the user's spec there verbatim).  The race itself:
 * game/race/modes/race_coop.h.
 *
 * The menus before and after a race are both players' at once (a stage:
 * game/app/pc_coop_menus.h), each over their own view of the race: START,
 * REPLAY, OPTIONS, NEXT RACE (a championship), SAVE (a championship's SAVE
 * GAME) and EXIT are requests both players choose (user, 2026-12-01: Options
 * "Request, like Save"); what follows is player 1's (the options and the
 * memory card screens full screen).  SETTING is each player's own, for their
 * own car (its memory card load / save is refused there).  SAVE REPLAY is not
 * offered until phase 6.  PC (2026-12-01, user: "Qualify support"): QUALIFY
 * (GT3's free session, where GT3 offers it) is a request too - both players'
 * qualifying session in the split screen (game/race/modes/race_coop.h), then
 * the grid by best lap, both players among the computer cars by their times
 * (as GT3's after its player's session; without a lap of either player the
 * grid stays).
 *
 * With the split screen on two monitors each player's full-screen screens
 * (their prize screen, their roulette) are shown on their monitor
 * (pc_coop_frame_screen, game/app/pc_coop_menus.h).
 *
 * After a race (user's spec):
 *   - "Whichever player has the better result, is the one that gets used":
 *     the better place is recorded (the event's result, a win, the prize
 *     car's trigger);
 *   - money: each player's prize screen for their own place, one after the
 *     other (player 1's, then player 2's with their money and pad), each
 *     paying its prize to both players (pc_coop.h) - so both get "Player 1's
 *     and Player 2's prize combined";
 *   - a championship: each player scores their own points; won when a
 *     player leads at the end, its prize x (the winner's points + the other
 *     player's) / the winner's points, paid to both;
 *   - prize cars: two roulettes, one after the other (two at once do not fit
 *     the GS memory): player 2's leaves player 1's car out of a set of more
 *     than one car, and with the prize car randomizer its cars are drawn
 *     apart from player 1's.
 * A co-op championship saved mid-way resumes as a co-op one with CO-OP MODE
 * on (the add-on's mark: pc_coop_champ_coop); else GT3's runner takes it,
 * player 2's car a computer car with their points (user, 2026-12-01:
 * "Resume in its own mode").  Race Rewind and Quick Save are off in a co-op
 * race (the race state does not keep a split race).
 *
 * The log: "PC: co-op race: ...". */
#ifndef GAME_APP_PC_COOP_RACE_H
#define GAME_APP_PC_COOP_RACE_H

#include "game/game.h"

namespace gt2k_menu {
struct CarGetEntry;
}

/* run_gtmode_race (T053), first: a race both players chose (the session's
 * request, pc_coop_take_race) runs here as a co-op race: 1; else 0 (GT3's). */
int pc_coop_run_gtmode_race(void);
/* run_championship (T053), first: a championship both chose (cont 0), or a
 * co-op one resumed from a save with CO-OP MODE on (cont 1), runs here: 1;
 * else 0. */
int pc_coop_run_championship(int cont);

/* The prize cars of `race' (GT3's F_0013F508(race, arg): 0 a race or a
 * championship, -1 a licence): player 1's roulette, then player 2's, as
 * after a co-op race (PC 2026-12-01, phase 5: the co-op licence test's,
 * game/app/pc_coop_license.h).  No car due: GT3's call alone. */
void pc_coop_prize_cars(const char *race, int arg);

/* car_get_prizes (T061), before its roulette: player 2's leaves out the car
 * player 1's roulettes gave, in a set of more than one car (the entries and
 * weights moved up).  Returns the cars shown (`cars' outside player 2's
 * roulette). */
int pc_coop_prize_lineup(gt2k_menu::CarGetEntry *entries, f32 *weights, int cars);

#endif /* GAME_APP_PC_COOP_RACE_H */
