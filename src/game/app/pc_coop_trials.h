/* pc_coop_trials.h - PC (2026-12-02, ROADMAP 113, no original): the co-op
 * mode's machine tests and free runs - both players at once in the split
 * screen (user, 2026-12-02: "Machine Test and Free run support"; the race:
 * game/race/modes/race_solitaire_coop.h).
 *
 * A machine test or free run both players chose on the pages (the session's
 * request, pc_coop_take_race) runs here in place of GT3's runner
 * (run_machine_test, T053; run_free_run, T052: the GT mode's).  The user's
 * answers that day:
 *   - "Each player's own" pre-race menu, as a co-op race's (a stage:
 *     pc_coop_race_internal.h): each over their own view; START, REPLAY,
 *     RECORDS, OPTIONS and EXIT are requests both choose (the records and the
 *     options then player 1's, full screen); SETTING is each player's own
 *     car.  LOAD GHOST, SAVE GHOST and DATA LOGGER are not offered: the
 *     second car is player 2's.
 *   - "Better run only": the records (the machine test's tables, the free
 *     run's course records) take the better of the two runs - the faster
 *     line time, the higher top speed, the better best lap - its player
 *     typing the name (player 2 on their own pad, their state in place).
 *   - "Pass through": the two cars pass through each other.
 * The run: both cars at once, each player's own (their screen, their result
 * in their HUD); the result board, once both are in, shows the better run;
 * the pause menu's EXIT is both players'.  Each run's replay follows, as in
 * GT3.
 *
 * The log: "PC: co-op machine test: ...", "PC: co-op free run: ...". */
#ifndef GAME_APP_PC_COOP_TRIALS_H
#define GAME_APP_PC_COOP_TRIALS_H

#include "game/game.h"

struct MenuArgs;

/* run_machine_test (T053), first: a machine test both chose runs here: 1;
 * else 0 (GT3's). */
int pc_coop_run_machine_test(void);
/* run_free_run (T052), first, for the GT mode's free run (main_free_run):
 * a free run both chose runs here: 1; else 0 (GT3's). */
int pc_coop_run_free_run(MenuArgs *args);

#endif /* GAME_APP_PC_COOP_TRIALS_H */
