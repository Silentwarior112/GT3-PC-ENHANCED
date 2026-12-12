/* pc_split_battle.h - PC (2026-11-30, ROADMAP 107, no original; user:
 * "Splitscreen with bots"): the arcade's 2-player battle (run_split_battle,
 * T054; RaceSplitBattle, T137) with computer cars, its "race to 1st place"
 * rule and its win tally.
 *
 * Computer cars ([Game] SplitBots, settings::split_bots): the battle takes
 * the arcade's own race of its course in place of its record "yotsuya001" -
 * level Normal, the class of the quicker of the two players' cars by weight
 * / power (the arcade's class table, T026; the dirt race on a dirt course) -
 * so the computer cars and how they drive are that race's.  Its field is an
 * arcade race's: 6 cars (the wet course 4, dirt 2) through pc_race_cars
 * ([Game] RaceCarsMode / RaceCars / RaceCarsOverride, pc_race_cars.h); a
 * field of 2 leaves no room and the battle stays GT3's.  The two players are
 * entries 0 and 1 and start last, player 1 ahead of player 2; the computer
 * cars take the places ahead in the order drawn.  The battle's own options
 * stand (laps, tyre wear, boost); its handicap start is not applied with
 * computer cars (it places the two cars at points of the racing line, where
 * the grid is).
 *
 * The end: GT3's battle ends a player's race when the other player finishes
 * (the computer takes the car, DynamicsConductorBattle2P::virtual_17).  With
 * computer cars only a player's finish does that - a computer car that
 * finishes first leaves the players racing to the line.  The result board
 * comes up at the first player's finish (Result2PBattle::isPlayer).
 *
 * Race to 1st place ([Game] SplitRaceToFirst, with computer cars): the
 * first player whose car leads the race after the start has won; its race
 * ends there as at a finish line (the race time so far its total, the goal
 * event, its lap up: T308's virtual_18 does the same under the course mode
 * forcer) and the other player's car goes to the computer.
 *
 * The score ([Game] SplitScoreboard, SplitWins1 / 2): the first player to
 * finish a battle of run_split_battle (not the Pod race) wins it; the tally
 * is kept in gt3pc.ini and shown by platform/score_osd.h while the two
 * screens are drawn.
 *
 * The log: "PC: 2-player battle: ...". */
#ifndef GAME_APP_PC_SPLIT_BATTLE_H
#define GAME_APP_PC_SPLIT_BATTLE_H

#include "types.h"

class DynamicsConductor;
class GarageCar;
class RaceInformation;
class RaceOrganization;

/* The battle's players: its entries 0 and 1. */
enum { PC_SPLIT_PLAYERS = 2 };

/* run_split_battle, for its information's race code: `own' (GT3's
 * "yotsuya001"), or with computer cars the arcade race they come from (see
 * above); notes info as the battle that takes them (pc_split_bots_cars)
 * until pc_split_battle_leave. */
const char *pc_split_bots_race(RaceInformation *info, const char *own, const char *course, GarageCar *car1,
                               GarageCar *car2);
/* race_organization_create: the cars of info - `own' unless it is the battle
 * pc_split_bots_race noted. */
int  pc_split_bots_cars(RaceInformation *info, int own);
/* run_split_battle: before each live race of org (the score's and the
 * rule's state cleared), and when it returns. */
void pc_split_battle_begin(RaceOrganization *org);
void pc_split_battle_leave(void);
/* RaceSplitBattle::virtual_28, each update: the race to 1st place and the
 * first player in (live: replay 0; the battle's replay repeats the rule at
 * the clock it fired). */
void pc_split_battle_tick(RaceOrganization *org, DynamicsConductor *dc, int replay);
/* RaceSplitBattle::render, each frame the two screens are drawn: `side'
 * pc_split_side's, the second screen from `share' of the picture's height /
 * width; hidden: the pause menu or the result board is up. */
void pc_split_score_frame(RaceOrganization *org, int side, f32 share, int hidden);
/* run_split_battle's result menu: the list's first two lines the two players,
 * the one ahead first (the menu's page has the two rows; with computer cars
 * the race's first two may be theirs). */
struct ShortMenuArgs;
void pc_split_result_list(RaceOrganization *org, ShortMenuArgs *args);

/* START SIDE BY SIDE ([Game] SplitSideStart; user, 2026-11-30: "an option
 * for 2-player battle to place both players at the same position
 * side-by-side.  Player 1 gets placed beside player 2"): DynamicsConductor::
 * initialize, after car `car's grid start (pos, *yaw: pc_grid_start's) -
 * player 1's (car 0) moved level with player 2's place, in its own lane
 * (pc_grid_beside, pc_race_cars.h).  The setting as it was at the live
 * race's start (pc_split_battle_begin), so the race's replay starts the
 * same; not with the handicap start, which places the two cars itself.
 * Nothing for another race or car. */
void pc_split_side_start(DynamicsConductor *dc, RaceOrganization *org, int car, f32 pos[3], f32 *yaw);

/* A saved battle (a replay on a memory card).  RaceBase::virtual_7: what
 * the block must keep for org's battle - that it started side by side, and
 * the race to 1st place's player and clock - in the first car slot's spare
 * bytes; nothing for GT3's battle (the block as before) or another race.
 * RaceReplayInformation::setupOrganization: the same read back for the
 * replay's organization (its start, pc_split_side_start; its end, pc_split_
 * battle_tick).  race_organization_create: a new organization has nothing
 * loaded. */
struct RaceInfoBlock;
void pc_split_battle_store(RaceInfoBlock *blk, const RaceOrganization *org);
void pc_split_battle_load(RaceOrganization *org, const RaceInfoBlock *blk);
void pc_split_battle_bind(RaceOrganization *org);

/* The battle running live or in its replay (pc_split_battle_begin's
 * organization; NULL: none) - for the test harnesses. */
RaceOrganization *pc_split_battle_org(void);

#endif /* GAME_APP_PC_SPLIT_BATTLE_H */
