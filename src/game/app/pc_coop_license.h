/* pc_coop_license.h - PC (2026-12-01, ROADMAP 113 phase 5, no original): the
 * co-op mode's licence tests - a test both players chose (docs/coop.md
 * "Licence tests"; the user's spec there verbatim: "License Tests: Both
 * players run the test simultaneously in splitscreen, and whose attempt has
 * the better time is the one that gets used").
 *
 * GT3's licence menu as it is, player 1's alone, full screen (user,
 * 2026-12-01: "Pre-Race menu doesn't need dual screens, player 1 can simply
 * control it by themselves as they do now"), over GT3's demonstration.  GO
 * / TRY AGAIN runs the test for both players at once in the split screen
 * (the race: game/race/modes/race_license_coop.h); REPLAY shows both runs.
 * The ghost (its load, its save, the new ghost's question) and the data
 * logger are not offered in co-op: the ghost's car is player 2's.
 *
 * After a run, the better one counts: a pass before a failure, then the
 * lower time (player 1's on a tie).  It gives the medal and the licence
 * (GT3's license_record_result); a time that makes the test's records is
 * entered by its player (player 2: with pad 2).  A licence passed now: GT3's
 * screen; every test of the licence gold and this session gold: the
 * licence's prize car, a roulette for each player (pc_coop_race.h).
 *
 * The log: "PC: co-op licence test: ...". */
#ifndef GAME_APP_PC_COOP_LICENSE_H
#define GAME_APP_PC_COOP_LICENSE_H

/* run_license_test (T053), first: a test both players chose (the session's
 * request, pc_coop_take_race) runs here: 1; else 0 (GT3's). */
int pc_coop_run_license_test(void);

#endif /* GAME_APP_PC_COOP_LICENSE_H */
