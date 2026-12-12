/* race_coop.cpp - the co-op mode's race (race_coop.h).  No original: new PC
 * code (2026-12-01, ROADMAP 113 phase 4). */
#include "types.h"
#include "libc.h"                                   /* printf */
#include <stddef.h>

#include "game/race/core/T153_race_course.h"        /* (UnitArena<64>, as the other race classes' files) */
#include "game/race/display/T154_race_display.h"    /* the race displays */
#include "game/race/display/T194_race_display_event.h"  /* RaceDisplayInformationEvent, RD_INFO_START_QUALIFY */
#include "game/race/dynamics/T303_race_time_events.h"   /* car_best_lap */
#include "game/race/modes/race_coop.h"
#include "game/race/core/T121_race_entry.h"         /* RaceEntryBase, RaceEntryCar, RaceEntryInformation */
#include "game/race/core/T122_race_event_queue.h"   /* RACE_EVENT_START */
#include "game/race/core/T125_race_organization.h"  /* RaceOrganization (entries, startAction, eventQueue) */
#include "game/race/core/T129_race_base.h"          /* RACE_REPLAY */
#include "game/race/core/race_organization_internal.h"  /* START_ACTION_NO_COUNTDOWN */
#include "game/race/modes/race_modes_internal.h"    /* INPUT_ID_PLAYER */
#include "game/car/physics/T302_car_state.h"        /* RaceCarState, DynCarState (finished, countdown) */
#include "game/car/physics/T341_gear_mode.h"        /* car_mode_driver */
#include "game/data/T484_race_database.h"           /* RaceDataBase::getChampionshipPoint */
#include "game/menu/records/results_internal.h"     /* CHAMPIONSHIP_RESULT_* */
#include "game/app/pc_aspect.h"                     /* PC (2026-12-11): pc_split_side_take, PC_SPLIT_MONITORS */

namespace {

/* GT3's rolling start (DynamicsConductorSinglePlayer::getSpecialStart):
 * the player's car's start type and every car's speed */
enum { START_TYPE_ROLLING_PLAYER = 8, ROLLING_START_KMH = 80 };

/* Both players' cars are in (finished) */
int both_in(const RaceOrganization *org)
{
    if (org == NULL || org->entries == NULL || org->entries->count < RACE_COOP_PLAYERS)
        return 0;
    for (int p = 0; p < RACE_COOP_PLAYERS; p++)
        if (org->entries->cars[p]->state == NULL || org->entries->cars[p]->state->st.finished == 0)
            return 0;
    return 1;
}

/* Car `number's row down the rank order (-1: none) */
int rank_row(RaceOrganization &org, int number)
{
    int row = 0;
    for (RaceEntryCar *car = org.entries->rankTop; car != NULL; car = car->rankNext, row++)
        if (car->number == number)
            return row;
    return -1;
}

/* Row `row' lit as the player's ("color_mine") beside the one the board's
 * highlight keeps (player 1's); a row past the board's rows: nothing */
void light_row(ResultBoard &board, int row)
{
    if (row >= 0 && row < board.count)
        board.bars[row].setTextColor(&board.colors[0]);
}

} // namespace

/* ======================================================================== */
/* The informations                                                         */
/* ======================================================================== */

RaceCoopInformation::RaceCoopInformation()
{
}

RaceCoopInformation::~RaceCoopInformation()
{
}

void RaceCoopInformation::setupEntry(RaceEntryCar *entry)
{
    if (entry->number == 1) {
        RaceEntryInformation *info = &entry->info;
        static_cast<CarEquipments &>(*info) = car2;
        info->inputId = INPUT_ID_PLAYER + 1;
        return;
    }
    RaceGTmodeInformation::setupEntry(entry);
}

void RaceCoopInformation::setupOrganization(RaceOrganization *org)
{
    RaceEntryBase *list = org->entries;
    if (list->count > RACE_COOP_PLAYERS)
        assignCarRange(org, RACE_COOP_PLAYERS, list->count);
    org->resetEntryOrder();
}

RaceCoopChampionshipInformation::RaceCoopChampionshipInformation()
{
}

RaceCoopChampionshipInformation::~RaceCoopChampionshipInformation()
{
}

void RaceCoopChampionshipInformation::setupEntry(RaceEntryCar *entry)
{
    if (entry->number == 1) {
        RaceEntryInformation *info = &entry->info;
        static_cast<CarEquipments &>(*info) = entries[1].car;
        info->inputId = INPUT_ID_PLAYER + 1;
        return;
    }
    RaceChampionshipInformation::setupEntry(entry);
}

void RaceCoopChampionshipInformation::setupOrganization(RaceOrganization *org)
{
    if (session != 0 || selectEnemies != 0) {
        RaceChampionshipInformation::setupOrganization(org);
        return;
    }
    /* (pickEnemies from entry 2: entry 1 keeps player 2's car) */
    RaceEntryBase *list = org->entries;
    const int count = list->count < PC_RACE_CARS_MAX ? list->count : PC_RACE_CARS_MAX;
    if (count > RACE_COOP_PLAYERS)
        assignCarRange(org, RACE_COOP_PLAYERS, count);
    for (int i = RACE_COOP_PLAYERS; i < count; i++)
        entries[i].car = list->cars[i]->info;
    selectEnemies = 1;
    org->resetEntryOrder();
}

void RaceCoopChampionshipInformation::setPlayer2Car(const CarEquipments &c)
{
    entries[1].car = c;
}

void RaceCoopChampionshipInformation::orderGrid(RaceOrganization *org)
{
    orderByPowerWeight(org);                /* (player 1 last, the others by power) */
    const int count = org->entries->count < PC_RACE_CARS_MAX ? org->entries->count : PC_RACE_CARS_MAX;
    if (count < RACE_COOP_PLAYERS)
        return;
    const int o2 = entries[1].order;
    for (int i = RACE_COOP_PLAYERS; i < count; i++)
        if (entries[i].order > o2)
            entries[i].order--;
    entries[0].order = count - 2;
    entries[1].order = count - 1;
    applyEntryOrder(org);
}

void RaceCoopChampionshipInformation::addSessionPoints(RaceOrganization *org, const int finished[RACE_COOP_PLAYERS])
{
    RaceEntryBase *list = org->entries;
    const int count = list->count;
    RaceEntryCar *car = list->rankTop;
    for (int pos = 0; pos < count && car != NULL; pos++) {
        const int number = car->number;
        const int points = db.getChampionshipPoint(pos);
        car = car->rankNext;
        if (number < 0 || number >= PC_RACE_CARS_MAX)
            continue;
        if (number < RACE_COOP_PLAYERS && finished[number] == 0)
            continue;                       /* (a player who did not finish: none) */
        entries[number].points += points;
    }
}

int RaceCoopChampionshipInformation::leader()
{
    const int best = entries[0].points >= entries[1].points ? 0 : 1;
    for (int i = RACE_COOP_PLAYERS; i < PC_RACE_CARS_MAX; i++)
        if (entries[i].points >= entries[best].points)
            return -1;
    return best;
}

/* ======================================================================== */
/* The conductor                                                            */
/* ======================================================================== */

void DynamicsConductorCoop::virtual_12()
{
    if (org->startAction != START_ACTION_NO_COUNTDOWN)
        return;
    for (int i = 0; i < RACE_COOP_PLAYERS && i < carCount; i++) {
        RaceCarState *c = getCar(i);
        if (c->countdown > 0 && --c->countdown == 0) {
            car_mode_driver(c);
            if (i == 0)
                org->eventQueue.post(RACE_EVENT_START, 0, 0);
        }
    }
}

int DynamicsConductorCoop::getSpecialStart(int car, int *startType, int *startArg, int *speedKmh)
{
    if (org->startAction == START_ACTION_NO_COUNTDOWN) {
        if (car < RACE_COOP_PLAYERS)
            *startType = START_TYPE_ROLLING_PLAYER;
        *speedKmh = ROLLING_START_KMH;
        return ROLLING_START_KMH;
    }
    return startWithLaunchSpeed(car, startType, startArg, speedKmh);
}

/* ======================================================================== */
/* The result boards                                                        */
/* ======================================================================== */

void ResultCoop::start(RaceOrganization &org, int replay)
{
    ResultArcade::start(org, replay);
    coopOrg = &org;
}

void ResultCoop::goal(RaceOrganization &org, int car)
{
    ResultArcade::goal(org, car);
    if (car == 1 && active != 0 && finished[1] != 0)
        light_row(board, rank_row(org, 1));
}

int ResultCoop::isPlayer(int car)
{
    return car < RACE_COOP_PLAYERS && both_in(coopOrg);
}

void ResultCoopChampionship::start(RaceOrganization &org, int replay)
{
    ResultChampionship::start(org, replay);
    coopOrg = &org;
}

void ResultCoopChampionship::update(RaceOrganization &org, Control *pad)
{
    const u32 was = state;
    ResultChampionship::update(org, pad);
    if (active == 0 || state == was)
        return;
    if (was == CHAMPIONSHIP_RESULT_OPEN_POINTS) {
        light_row(board, rank_row(org, 1));
    } else if (was == CHAMPIONSHIP_RESULT_OPEN_STANDINGS) {
        int row = 0;
        for (ChampionshipStanding *s = head; s != NULL; s = s->next, row++) {
            if (s->car->number == 1) {
                light_row(board, row);
                break;
            }
        }
    }
}

void ResultCoopChampionship::goal(RaceOrganization &org, int car)
{
    ResultArcade::goal(org, car);
    if (car == 1 && active != 0 && finished[1] != 0)
        light_row(board, rank_row(org, 1));
}

int ResultCoopChampionship::isPlayer(int car)
{
    return car < RACE_COOP_PLAYERS && both_in(coopOrg);
}

/* ======================================================================== */
/* The race                                                                 */
/* ======================================================================== */

namespace {
RaceCoop *g_current;                                /* (race_coop_current) */
}

RaceCoop::RaceCoop()
    : champ(0)
{
    dc = &dcCoop;
    g_current = this;
}

RaceCoop::~RaceCoop()
{
    if (g_current == this)
        g_current = NULL;
}

RaceCoop *race_coop_current(void)
{
    return g_current;
}

/* PC (2026-12-11, ROADMAP 156): race_coop.h */
void race_coop_split_take(void)
{
    const int side = pc_split_side_take();
    printf("PC: co-op race: split screen (SPLIT SCREEN > SPLIT SCREEN): %s\n",
           side == 0 ? "one view above the other" : side == PC_SPLIT_MONITORS ? "two monitors" : "side by side");
}

void RaceCoop::virtual_8(int replay)
{
    race_coop_split_take();                 /* PC (2026-12-11, ROADMAP 156) */
    RaceSplitBattle::virtual_8(replay);
    if (replay != RACE_REPLAY) {
        if (champ != 0)
            setSubDisplay(&resultChamp);
        else
            setSubDisplay(&resultCoop);
    }
    /* behind the pre-race menus (the background race): no pad drives the
     * cameras, as GT3's own race start leaves view 0 without its input there
     * (RaceBase::virtual_8, T129: only with backgroundMode 0) - the battle's
     * gives both views theirs (user, 2026-12-01: "Players should not be able
     * to control the replay cameras in the background") */
    if (org != NULL && org->backgroundMode != 0) {
        for (int i = 0; i < RACE_COOP_PLAYERS; i++)
            camera.views[i].input = NULL;
    }
}

const char *RaceCoop::virtual_24()
{
    return "RaceCoop";
}

void RaceCoop::virtual_43()
{
    RaceSplitBattle::virtual_43();
    resultCoop.setDisplays(icons);
    resultChamp.setDisplays(icons);
}

void RaceCoop::menuView(int player)
{
    if (player < 0 || player >= RACE_COOP_PLAYERS)
        return;
    camera.setCurrentView(player);
    setDisplayTarget(player);
}

/* ======================================================================== */
/* The qualifying session                                                   */
/* ======================================================================== */

namespace {
/* GT3's free practice's start of its player's car (DynamicsConductor
 * FreePractice::getSpecialStart, car 0): the car's own pit box */
enum { START_TYPE_PIT_BOX = 6 };
RaceCoopQualify *g_qualify;                         /* (race_coop_qualify_current) */
}

int DynamicsConductorCoopQualify::getSpecialStart(int car, int *startType, int *startArg, int *speedKmh)
{
    if (car < RACE_COOP_PLAYERS) {
        *startType = START_TYPE_PIT_BOX;
        *startArg = 0;
        *speedKmh = 0;
        return START_TYPE_PIT_BOX;
    }
    return DynamicsConductorFreePractice::getSpecialStart(car, startType, startArg, speedKmh);
}

void DynamicsConductorCoopQualify::virtual_16(int car, u32 ms, int frac50, f32 t)
{
    DynamicsConductorFreePractice::virtual_16(car, ms, frac50, t);
    if (car == 1) {
        RaceDisplayInformationEvent ev;
        ev.information = RD_INFO_START_QUALIFY;
        ev.car = 1;
        ev.post(org);
    }
}

RaceCoopQualify::RaceCoopQualify()
{
    setRaceMode("RACE_MODE_FREE_PRACTICE");
    dc = &dcQualify;
    g_qualify = this;
}

RaceCoopQualify::~RaceCoopQualify()
{
    if (g_qualify == this)
        g_qualify = NULL;
}

void RaceCoopQualify::virtual_8(int replay)
{
    race_coop_split_take();                 /* PC (2026-12-11, ROADMAP 156) */
    RaceSplitBattle::virtual_8(replay);
    setSubDisplay(NULL);                    /* (the battle's result board) */
}

const char *RaceCoopQualify::virtual_24()
{
    return "RaceCoopQualify";
}

void RaceCoopQualify::virtual_43()
{
    RaceSplitBattle::virtual_43();          /* (the icons made) */
    for (int i = 0; i < RACE_COOP_PLAYERS; i++)
        splitDisplay.getDisplay(i)->setCarIcons(icons);
}

RaceCoopQualify *race_coop_qualify_current(void)
{
    return g_qualify;
}

/* ======================================================================== */
/* The hooks                                                                */
/* ======================================================================== */

int race_coop_cars(RaceInformation *info, int n)
{
    if (dynamic_cast<RaceCoopInformation *>(info) == NULL &&
        dynamic_cast<RaceCoopChampionshipInformation *>(info) == NULL)
        return n;
    if (n < RACE_COOP_MIN_CARS) {
        printf("PC: co-op race: a race of %d cars: %d (a co-op race has %d at least: both players and a computer "
               "car)\n", n, (int)RACE_COOP_MIN_CARS, (int)RACE_COOP_MIN_CARS);
        return RACE_COOP_MIN_CARS;
    }
    return n;
}

void race_coop_grid(RaceOrganization *org)
{
    RaceEntryBase *list = org->entries;
    const int count = list->count;
    if (count < RACE_COOP_PLAYERS)
        return;
    /* (race_order_by_power: player 1 last, the others 0..count - 2) */
    const int o2 = list->cars[1]->order;
    for (int i = RACE_COOP_PLAYERS; i < count; i++)
        if (list->cars[i]->order > o2)
            list->cars[i]->order--;
    list->cars[0]->order = count - 2;
    list->cars[1]->order = count - 1;
}

void race_coop_menu_view(RacePS2Base *race, int player)
{
    RaceCoopViews *coop = dynamic_cast<RaceCoopViews *>(race);
    if (coop != NULL)
        coop->menuView(player);
}

int race_coop_qualified(RaceOrganization *org)
{
    RaceEntryBase *list = org->entries;
    if (list == NULL || list->count < RACE_COOP_PLAYERS)
        return 0;
    for (int p = 0; p < RACE_COOP_PLAYERS; p++)
        if (car_best_lap(list->cars[p]->state) < RACE_TIME_INVALID)
            return 1;
    return 0;
}

int race_coop_order_by_time(RaceOrganization *org)
{
    if (!race_coop_qualified(org))
        return 0;
    /* (GT3's race_order_by_time: a car's place the cars with a better lap,
     * ties in the entry order) */
    RaceEntryBase *list = org->entries;
    const int count = list->count;
    for (int i = 0; i < count; i++) {
        const u32 lap = car_best_lap(list->cars[i]->state);
        int ahead = 0;
        for (int j = 0; j < count; j++) {
            const u32 other = car_best_lap(list->cars[j]->state);
            if (other < lap || (other == lap && j < i))
                ahead++;
        }
        list->cars[i]->order = ahead;
    }
    return 1;
}
