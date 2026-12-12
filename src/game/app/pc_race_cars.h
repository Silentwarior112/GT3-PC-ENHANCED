/* pc_race_cars.h - PC (ROADMAP 35, no original): races of more cars.
 *
 * [Game] RaceCarsMode=custom (settings::race_cars_mode; PC 2026-11-29:
 * original, every race its own cars) and RaceCars (settings::race_cars, 2 ..
 * 32; 6 .. 32 before 2026-11-29): the races with opponents (the GT mode's
 * races and championships, the arcade's single races: their
 * RaceGTmodeInformation / RaceSinglePlayerInformation, not the attract
 * mode's demos; PC 2026-11-30: the GT mode's preview of a race too, which
 * shows the race as entering it gives it - pc_race_preview, pc_course_pick.h)
 * the game runs with 6 cars run with that many.  Those it
 * runs with fewer (the rally events and the arcade's dirt races 2, the wet
 * courses 4) have that count as their limit: RaceCars' cars up to it, and
 * past it with [Game] RaceCarsOverride on.  The others keep theirs
 * (licences, time trials, the 2-player and i.LINK battles, the demos; a
 * replay its saved race's; a championship the cars it drew).  The arrays of
 * a race are sized PC_RACE_CARS_MAX (game/race/race_cars.h).
 * PC (2026-12-03, user: "increase the number of cars limit from 32 to 99.
 * option should have a new level: Original, Custom, Custom (Extended)"):
 * RaceCarsMode=extended - as custom, RaceCars 2 .. 99 (custom 2 .. 32;
 * settings::race_cars_max); an event's NumEntries up to 32, up to 99 with
 * extended (pc_event_cars).
 *
 * The start grid: a course holds 6 grid places (Trial Mountain 8, Smokey
 * Mountain North 5); a car whose place is past them gets one made along the
 * course's racing line (pc_grid_place): the grid's own pattern - its last
 * two places' offsets across the line, its rows' spacing along it -
 * continued behind the last row, the heading the line's there, on the road,
 * clear of its walls and on the line's side of them (the offset goes toward
 * the line until it is).  A course without a racing line (or a grid too far
 * back for the lap) gives the car an existing place (place % the grid's
 * count).  The player starts last, as the races put it (moveEntryOrder to the
 * back).
 *
 * The log: "PC: race cars: ...", "PC: grid: ...". */
#ifndef GAME_APP_PC_RACE_CARS_H
#define GAME_APP_PC_RACE_CARS_H

#include "types.h"
#include "game/race/race_cars.h"            /* PC_RACE_CARS_MAX */

/* The most bytes of a saved replay's data (retail 0x41940: REPLAY_DATA_LOAD_
 * SIZE, the buffers it is loaded into 0x40 more for the alignment), with the
 * slots of the cars past 8 (pc_race_info_size). */
enum { PC_REPLAY_DATA_SIZE = 0x41940 + (PC_RACE_CARS_MAX - 8) * 0x280 };

class DynamicsConductor;
class RaceCourse;
struct RaceInfoBlock;
struct RaceInfoSlot;

/* A race with opponents' car count `own' (its information's: the
 * constructor's, the race record's, the course kind's): with the custom
 * mode the setting's for the races of 6 cars or more (PC 2026-12-03: more -
 * an event's own count past 6, pc_event_cars), for the races of 2..5 the
 * setting's up to own (with the override: the setting's); else own. */
int pc_race_cars(int own);

/* PC (2026-12-03, user: "let NumEntries raise the count as well as lower
 * it"): a race with opponents' own count - GT3's (its information's
 * `classCount': 6 for a GT mode race, a championship, an arcade race; fewer
 * when the event's EVENT.NumEntries caps it, RaceInformation::setRaceCode,
 * or the arcade course's kind does: wet 4, dirt 2) - raised to the event's
 * NumEntries when that is above 6 (up to PC_RACE_CARS_STANDARD, 32; PC
 * 2026-12-03: up to PC_RACE_CARS_MAX, 99, with RaceCarsMode=extended): an event of the
 * game files with 12 runs 12 cars, one of 6 or fewer as GT3 runs it (the
 * discs' events all have 1, 2, 4 or 6).  A course kind's count stays its
 * own.  Logged ("PC: race cars: N, the event's own"). */
class RaceInformation;
int pc_event_cars(RaceInformation *info, int classCount);

/* DynamicsConductor::initialize: the start of the car at grid place
 * `order' (0 the pole): the front's x, y (the dynamics' axes: the grid
 * record's x, -z), its height and heading, from the course's grid when it
 * has the place (rot0: record 0's heading, as retail), else made
 * (pc_grid_place above).  PC (2026-12-03): returns 1 for a made place behind
 * the start line, else 0 - DynCar_initialize starts a car on lap 1 when its
 * place is before the lap's last checkpoint (retail's places are all near the
 * line), and the back of a long made grid (99 cars, rows 30 m apart: 1.5 km
 * back) reaches past it: such a car starts on lap 0 as one behind the line
 * (DynamicsConductor::initialize, T317), else it finished a lap early.
 * PC (2026-12-04, user: "Mid-field bridge: One car gets mis-placed on the
 * bridge above instead of the road undeath it"): *sector (unless NULL) the
 * runway sector of the road a made place is on - the racing line's there,
 * for DynCar_initialize's road query (DynCar_place): without one it takes
 * the highest road at the place, a bridge over it (Mid-Field's: a 99-car
 * grid reaches under it); -1 for the course's own places, as retail.
 * PC (2026-12-04, user: "fix it by moving such a car a few metres along the
 * line until it is clear"): the made places are worked out for the race's
 * cars (dc->carCount) at once, at the first call after pc_grid_begin; a
 * place with no clear place across the road at its row (the racing line
 * close by a wall) is moved along the line, a metre at a time up to 12 m
 * behind or ahead (then on behind, up to 200 m: a road one car wide), to
 * the first clear one no other car's place is at, still behind the place
 * before it. */
int pc_grid_start(DynamicsConductor *dc, RaceCourse *course, int order, f32 pos[3], f32 *yaw,
                  int *sector = NULL);

/* PC (2026-12-04): DynamicsConductor::initialize, before its cars' starts:
 * the grid (pc_grid_start's) worked out again for this race - its course,
 * its cars (was kept by the course's grid records and lap length, which a
 * course of the same length loaded at the same place keeps). */
void pc_grid_begin(void);

/* PC (2026-11-30; the 2-player battle's START SIDE BY SIDE, pc_split_
 * battle.h): a car's start (pos, *yaw: pc_grid_start's) moved level with
 * another car's (other, otherYaw) - beside it, across its heading, in the
 * lane the car's own place is in (PC_GRID_BESIDE_MIN m from the other at
 * least: the widest cars are 2 m), the other's height and heading.  The
 * place must be on the road with no wall in it or between the two cars
 * (as a made grid place); else nearer the other, else on its other side.
 * 1: moved into its lane, 2: moved to another of those places, 0: none is
 * clear - pos and *yaw as they were. */
#define PC_GRID_BESIDE_MIN 3.0f
int pc_grid_beside(RaceCourse *course, const f32 other[3], f32 otherYaw, f32 pos[3], f32 *yaw);

/* A saved race (replay, ghost: RaceInfoBlock, written by RaceBase::
 * virtual_7) of more than 8 cars: the block keeps its 8 slots; the slots
 * of cars 9.. follow it (from 0x191C, 0x280 bytes each) and its size word
 * starts past them, so the control records (Manager::save appends at the
 * size word) come after them.  Where the records start is known from the
 * block's carCount (the size word counts the records too once they are
 * saved).  A block of 8 cars or fewer is retail's, byte for byte, and a
 * saved race from before still loads. */
/* The bytes of the block of a race of `cars' cars (0x191C up to 8). */
int pc_race_info_size(int cars);
/* Car i's slot of blk (i < 8: blk->slots[i]; else after the block). */
RaceInfoSlot *pc_race_info_slot(RaceInfoBlock *blk, int i);
/* The cars of a saved race's block (its carCount, held to 0 ..
 * PC_RACE_CARS_MAX). */
int pc_race_info_cars(const RaceInfoBlock *blk);
/* What follows the block and its slots: the control records. */
u8 *pc_race_info_end(const RaceInfoBlock *blk);

/* A car whose physics blew up (car_view_update, T302: `what' out of all
 * bounds, value its value): logged once a race, with the car's state (its
 * number, driver, place, speeds, wheels' surfaces, physics threads), so
 * the log tells which car and where.  Game thread. */
class RaceCarState;
void pc_car_runaway(const RaceCarState *car, const char *what, f32 value);

#endif /* GAME_APP_PC_RACE_CARS_H */
