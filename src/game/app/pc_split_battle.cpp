/* pc_split_battle.cpp - the 2-player battle's computer cars, its race to 1st
 * place and its score (pc_split_battle.h).  No original: new PC code. */
#include "game/app/pc_split_battle.h"

#include "game/app/pc_race_cars.h"                      /* pc_race_cars */
#include "game/car/model/T278_show_room_car.h"          /* ShowRoomCar (a car's weight and power) */
#include "game/car/physics/T280_car_condition.h"        /* CarCondition */
#include "game/car/physics/T302_car_state.h"            /* RaceCarState, car_finish */
#include "game/data/T481_car_data_base.h"               /* nameToCode */
#include "game/data/T483_car_information.h"             /* CarInformation */
#include "game/data/T484_race_database.h"               /* RaceDataBase::getCourseKind, COURSE_KIND_* */
#include "game/menu/arcade/arcade_course_select_internal.h" /* g_0030B660 (the class table), g_002924B0 (the arcade's races) */
#include "game/menu/gtmode/T036_garage_car.h"           /* GarageCar */
#include "game/menu/race_menu/T102_race_menu_helpers.h" /* ShortMenuArgs, race_entry_rank */
#include "game/race/ai/T364_ai_corner_speed.h"          /* ai_find_corner */
#include "game/race/core/T121_race_entry.h"             /* RaceEntryBase, RaceEntryCar */
#include "game/race/core/T122_race_event_queue.h"       /* RACE_EVENT_GOAL */
#include "game/race/core/T124_race_information.h"       /* RaceInformation */
#include "game/race/core/T125_race_organization.h"      /* RaceOrganization */
#include "game/race/dynamics/T305_dynamics_conductor.h" /* DynamicsConductor, car_compare */
#include "game/sound/T288_car_sound.h"                  /* DRIVER_PAD, DRIVER_COMPUTER */
#include "platform/score_osd.h"                         /* the scoreboard */
#include "platform/settings.h"                          /* split_bots, split_race_to_first, split_scoreboard, split_wins */

#include "game/race/core/T129_race_base.h"              /* RaceInfoBlock, RaceInfoSlot (the saved race's mark) */

#include "libc.h"                                       /* printf, strcpy, memcpy */
#include <math.h>                                       /* sqrtf */

namespace {

enum { ARCADE_LEVEL_NORMAL = 1, ARCADE_COLUMN_DIRT = 4 };  /* g_002924B0's row and its dirt column */

/* The battle that takes computer cars: run_split_battle's information while
 * it runs, their race and the field. */
RaceInformation *g_botsInfo;
char g_botsRace[0x10];
int g_botsCars;

/* The battle running live (run_split_battle's organization), whether its
 * winner is counted, and the race to 1st place: the clock it fired at and
 * the player (for the battle's replay), fired in this run. */
RaceOrganization *g_org;
int g_decided;
u32 g_firstClock;
int g_firstPlayer = -1;
int g_firstDone;
/* START SIDE BY SIDE, as the setting was when the live race began (its
 * replay starts the same way). */
int g_side;

/* A saved battle being replayed (RaceReplayInformation's organization) and
 * what its block says: started side by side, the race to 1st place's player
 * (-1: none) and clock.  The mark: the first car slot's spare bytes
 * (RaceInfoSlot.unk_1FD, cleared with the slots by RaceBase::virtual_7;
 * [0], [1] are the tyre wear's, pc_tyre_wear.cpp) from kMarkAt - 'B', the
 * version, the side start, the player + 1, the clock's four bytes.  A block
 * without it: GT3's battle. */
struct Loaded {
    const RaceOrganization *org = NULL;
    int side = 0;
    int firstPlayer = -1;
    u32 firstClock = 0;
    int firstDone = 0;
};
Loaded g_loaded;
constexpr u8 kMark = 'B', kVersion = 1;
enum { kMarkAt = 2 };

/* A car's weight over its power, as the arcade's class of a garage car
 * (garage_car_race_code, T026). */
f32 weight_per_power(GarageCar *g)
{
    ShowRoomCar car;
    CarCondition condition;
    int rpm;
    CarInformation &info = *g;
    car.SetupShowRoomCar(&info, &condition);
    const int power = car.pcPowerGame(&rpm, 0);
    return power > 0 ? (f32)car.spec.weight / (f32)power : 1000000.0f;
}

/* A player's race ends here, as at the finish line: the goal event, the
 * computer takes the car (the conductors' lap end, T308 / T309), its lap up
 * and its lap start now (the running order ranks a finisher by them:
 * virtual_18's note, T308); the other players' cars go to the computer. */
void finish_player(RaceOrganization *org, DynamicsConductor *dc, int player)
{
    RaceCarState *c = dc->getCar(player);
    DynCarState *st = &c->st;
    const u32 ms = dc->clockMs(0);
    org->entries->cars[player]->lapTime.add(ms - st->lapStartTime);     /* (the result board's time: the race's so far) */
    org->eventQueue.post(RACE_EVENT_GOAL, player, 2);
    car_finish(c, CAR_FINISH_RACE_END);
    st->lap = st->lap + 1;
    st->lapStartTime = ms;
    for (int i = 0; i < PC_SPLIT_PLAYERS && i < dc->getCarCount(); i++) {
        RaceCarState *other = dc->getCar(i);
        if (i != player && other->st.driver == DRIVER_PAD) {
            other->st.driver = DRIVER_COMPUTER;
            ai_find_corner(&other->ai);
        }
    }
}

} // namespace

const char *pc_split_bots_race(RaceInformation *info, const char *own, const char *course, GarageCar *car1,
                               GarageCar *car2)
{
    g_botsInfo = NULL;
    if (!settings::split_bots() || info == NULL || car1 == NULL || car2 == NULL)
        return own;
    /* the field: an arcade race's of the course (RaceSinglePlayerInformation::
     * setCourseCode's counts), through the cars-in-a-race settings */
    const int kind = info->db.getCourseKind(nameToCode(course));
    const int field = kind == COURSE_KIND_DIRT ? 2 : kind == COURSE_KIND_1 ? 4 : 6;
    int cars = pc_race_cars(field);
    if (cars > PC_RACE_CARS_MAX)
        cars = PC_RACE_CARS_MAX;
    if (cars <= PC_SPLIT_PLAYERS) {
        printf("PC: 2-player battle: computer cars are on, but the field here is %d cars (the course's own %d): "
               "none\n", cars, field);
        return own;
    }
    if (kind == COURSE_KIND_DIRT) {
        strcpy(g_botsRace, g_002924B0[ARCADE_LEVEL_NORMAL][ARCADE_COLUMN_DIRT]);
    } else {
        const f32 r1 = weight_per_power(car1), r2 = weight_per_power(car2);
        const f32 ratio = r1 < r2 ? r1 : r2;
        int row;
        for (row = 0; g_0030B660[row].letter != '-'; row++)
            if (g_0030B660[row].lo <= ratio && ratio < g_0030B660[row].hi)
                break;
        if (g_0030B660[row].letter == '-')
            row = 0;                        /* (no row: the quickest class) */
        strcpy(g_botsRace, g_002924B0[ARCADE_LEVEL_NORMAL][0]);
        g_botsRace[2] = g_0030B660[row].letter;
        g_botsRace[7] += g_0030B660[row].step;
        printf("PC: 2-player battle: the players' cars' weight / power %.2f and %.2f: class %c%s\n", r1, r2,
               g_0030B660[row].letter, g_0030B660[row].step != 0 ? ", its second race" : "");
    }
    g_botsInfo = info;
    g_botsCars = cars;
    printf("PC: 2-player battle: %d computer cars of the arcade's race %s (the field %d cars)\n",
           cars - PC_SPLIT_PLAYERS, g_botsRace, cars);
    return g_botsRace;
}

int pc_split_bots_cars(RaceInformation *info, int own)
{
    return info != NULL && info == g_botsInfo ? g_botsCars : own;
}

void pc_split_battle_begin(RaceOrganization *org)
{
    g_org = org;
    g_decided = 0;
    g_firstClock = 0;
    g_firstPlayer = -1;
    g_firstDone = 0;
    g_side = settings::split_side_start() ? 1 : 0;
}

void pc_split_battle_leave(void)
{
    g_org = NULL;
    g_botsInfo = NULL;
    score_osd::set(0, 0.5f, 0, 0, false);
}

RaceOrganization *pc_split_battle_org(void)
{
    return g_org;
}

void pc_split_battle_bind(RaceOrganization *org)
{
    if (g_loaded.org == org)
        g_loaded = Loaded();
}

void pc_split_battle_store(RaceInfoBlock *blk, const RaceOrganization *org)
{
    int side, player;
    u32 clock;
    if (org == NULL || blk == NULL)
        return;
    if (org == g_org) {
        side = g_side;
        player = g_firstPlayer;
        clock = g_firstClock;
    } else if (org == g_loaded.org) {       /* (a saved battle, saved again: as it was) */
        side = g_loaded.side;
        player = g_loaded.firstPlayer;
        clock = g_loaded.firstClock;
    } else {
        return;
    }
    if (side == 0 && player < 0)
        return;                             /* (nothing to keep: the block as GT3's) */
    u8 *m = &blk->slots[0].unk_1FD[kMarkAt];
    m[0] = kMark;
    m[1] = kVersion;
    m[2] = side != 0 ? 1 : 0;
    m[3] = player >= 0 ? (u8)(player + 1) : 0;
    memcpy(m + 4, &clock, 4);
}

void pc_split_battle_load(RaceOrganization *org, const RaceInfoBlock *blk)
{
    if (org == NULL || blk == NULL)
        return;
    if (g_loaded.org == org)
        g_loaded = Loaded();
    const u8 *m = &blk->slots[0].unk_1FD[kMarkAt];
    if (m[0] != kMark || m[1] == 0)
        return;
    g_loaded = Loaded();
    g_loaded.org = org;
    g_loaded.side = m[2] & 1;
    g_loaded.firstPlayer = m[3] >= 1 && m[3] <= PC_SPLIT_PLAYERS ? m[3] - 1 : -1;
    memcpy(&g_loaded.firstClock, m + 4, 4);
    printf("PC: 2-player battle: the saved race%s%s", g_loaded.side != 0 ? " started side by side" : "",
           g_loaded.side != 0 && g_loaded.firstPlayer >= 0 ? " and" : "");
    if (g_loaded.firstPlayer >= 0)
        printf(" ended when player %d reached 1st place, %.3f s in", g_loaded.firstPlayer + 1,
               (f64)(g_loaded.firstClock / 3) / 1000.0);
    printf("\n");
}

void pc_split_side_start(DynamicsConductor *dc, RaceOrganization *org, int car, f32 pos[3], f32 *yaw)
{
    if (car != 0 || org == NULL || dc == NULL || org->entries->count < PC_SPLIT_PLAYERS)
        return;
    const int side = org == g_org ? g_side : org == g_loaded.org ? g_loaded.side : 0;
    if (side == 0)
        return;
    /* (the handicap start places the two cars itself: DynamicsConductorBattle2P::getSpecialStart, which
     * does not apply it with computer cars) */
    if (org->option.splitBattle.handicap != 0 && org->entries->count <= PC_SPLIT_PLAYERS) {
        printf("PC: 2-player battle: the handicap start (%d) is on: the players do not start side by side\n",
               org->option.splitBattle.handicap);
        return;
    }
    f32 other[4], otherYaw = 0.0f;
    pc_grid_start(dc, org->course, org->entries->cars[1]->order, other, &otherYaw);
    const f32 was[2] = {pos[0], pos[1]};
    const int moved = pc_grid_beside(org->course, other, otherYaw, pos, yaw);
    const f32 dx = pos[0] - other[0], dy = pos[1] - other[1], mx = pos[0] - was[0], my = pos[1] - was[1];
    if (moved == 0)
        printf("PC: 2-player battle: no clear place beside player 2 on this grid: player 1 starts at its own "
               "place\n");
    else
        printf("PC: 2-player battle: player 1 starts beside player 2, %.1f m across (%.1f m from its own place%s)\n",
               sqrtf(dx * dx + dy * dy), sqrtf(mx * mx + my * my),
               moved == 2 ? "; not in its own lane: off the road or a wall there" : "");
}

void pc_split_battle_tick(RaceOrganization *org, DynamicsConductor *dc, int replay)
{
    if (org == NULL || dc == NULL || dc->getCarCount() < PC_SPLIT_PLAYERS)
        return;
    if (replay != 0) {
        /* the battle's replay - run_split_battle's own, or a saved one's
         * (pc_split_battle_load): the rule again at the clock it fired
         * (the same race: the same car leads then) */
        int *done, player;
        u32 clock;
        if (org == g_org) {
            done = &g_firstDone;
            player = g_firstPlayer;
            clock = g_firstClock;
        } else if (org == g_loaded.org) {
            done = &g_loaded.firstDone;
            player = g_loaded.firstPlayer;
            clock = g_loaded.firstClock;
        } else {
            return;
        }
        if (dc->clock < 50)
            *done = 0;                      /* (a replay starts) */
        if (player >= 0 && *done == 0 && dc->clock >= clock && dc->getCar(player)->st.finished == 0) {
            *done = 1;
            finish_player(org, dc, player);
        }
        return;
    }
    if (org != g_org || g_decided != 0)
        return;
    /* the race to 1st place: with computer cars, once the race is on */
    if (settings::split_race_to_first() && dc->getCarCount() > PC_SPLIT_PLAYERS && !dc->isCountingDown() &&
        dc->clock > 0) {
        const int lead = dc->getOrder(0);
        if (lead >= 0 && lead < PC_SPLIT_PLAYERS) {
            RaceCarState *c = dc->getCar(lead);
            if (c->st.finished == 0 && c->st.driver == DRIVER_PAD) {
                printf("PC: 2-player battle: player %d reaches 1st place %.3f s in - the race ends\n", lead + 1,
                       (f64)dc->clockMs(0) / 1000.0);
                g_firstClock = dc->clock;
                g_firstPlayer = lead;
                g_firstDone = 1;
                finish_player(org, dc, lead);
            }
        }
    }
    /* the first player in has won the battle */
    int in = -1;
    for (int p = 0; p < PC_SPLIT_PLAYERS; p++) {
        if (dc->getCar(p)->st.finished == 0)
            continue;
        if (in < 0 || car_compare(&dc->getCar(p)->st, &dc->getCar(in)->st) > 0)
            in = p;
    }
    if (in < 0)
        return;
    g_decided = 1;
    if (settings::split_scoreboard())
        settings::set_split_wins(in, settings::split_wins(in) + 1);
    printf("PC: 2-player battle: player %d wins%s (wins %d - %d)\n", in + 1,
           settings::split_scoreboard() ? "" : " (the scoreboard is off: not counted)", settings::split_wins(0),
           settings::split_wins(1));
}

void pc_split_score_frame(RaceOrganization *org, int side, f32 share, int hidden)
{
    if (org == NULL || org != g_org)
        return;
    score_osd::set(side, share, settings::split_wins(0), settings::split_wins(1),
                   settings::split_scoreboard() && hidden == 0);
}

void pc_split_result_list(RaceOrganization *org, ShortMenuArgs *args)
{
    if (org->entries->count <= PC_SPLIT_PLAYERS)
        return;                             /* (GT3's battle: the list is the two cars) */
    /* (the list is in rank order, sorted: result_list_by_rank) */
    const int first = race_entry_rank(org, 0) < race_entry_rank(org, 1) ? 0 : 1;
    ShortMenuResultEntry line;
    for (int i = 0; i < 6; i++)
        args->list[i] = line;               /* (empty) */
    for (int i = 0; i < PC_SPLIT_PLAYERS; i++) {
        RaceEntryCar *car = org->entries->cars[i == 0 ? first : 1 - first];
        line.car = car->info.carCode;
        line.time = car->state->st.finished != 0 ? (int)car->state->st.lapStartTime : (int)RACE_TIME_INVALID;
        line.points = car->points;
        line.highlight = 0;
        args->list[i] = line;
    }
}
