/* pc_coop_race.cpp - the co-op mode's races (pc_coop_race.h).  No original:
 * new PC code (2026-12-01, ROADMAP 113 phase 4), after GT3's runners
 * run_gtmode_race / run_championship (T053). */
#include "game/app/pc_coop_race.h"
#include "game/app/pc_coop_race_internal.h"         /* the runners' shared parts (defined here) */
#include "game/app/gtmode_races_internal.h"         /* CONTROL_RECORD_*, PODIUM_PLACES, PRIZE_ALL_PLACES_MIN_CARS,
                                                       TROPHY_RANDOM */
#include <new>                                      /* placement new (the race) */
#include "game/save/T429_game_status.h"             /* getGameStatus, GameStatus; GarageCar */
#include "game/race/core/T153_race_course.h"
#include "game/race/display/T154_race_display.h"
#include "game/race/modes/race_coop.h"              /* RaceCoop, the informations, race_coop_grid */
#include "game/app/T007_game_init.h"                /* race_begin, race_end */
#include "game/menu/race_menu/T102_race_menu_helpers.h" /* ShortMenuArgs / Params, QM_*, run_short_menu, the
                                                       result lists, race_order_by_power, select_race, ... */
#include "game/menu/gtmode/T056_trophy_prize_entry.h"   /* trophy_prize_screen */
#include "game/menu/gtmode/T060_trophy_get_entry.h"     /* trophy_get */
#include "game/menu/gtmode/T061_car_get_control.h"      /* CarGetEntry */
#include "game/menu/gtmode/T061_car_get_entry.h"        /* F_0013F508 (the prize cars, the endings) */
#include "game/menu/options/T062_option_control.h"      /* F_0013FE58 (the options menu) */
#include "game/menu/memorycard/T068_memorycard_entry.h" /* gt2k_menu::MEMCARD_GAME_SAVE */
#include "game/menu/car_settings/T080_setting_entry.h"  /* setting_menu */
#include "game/menu/race_menu/T115_race_option.h"       /* race_option_from_game_options */
#include "game/race/core/T121_race_entry.h"         /* RaceEntryBase, RaceEntryCar */
#include "game/race/core/T123_race_setup.h"         /* race_organization_create */
#include "game/race/core/T125_race_organization.h"  /* RaceOrganization */
#include "game/race/core/T129_race_base.h"          /* RACE_LIVE, RACE_REPLAY, RACE_DEMO */
#include "game/race/core/T130_race_ps2_base.h"      /* RacePS2Base::virtual_41 */
#include "game/car/physics/T302_car_state.h"        /* RaceCarState (finished) */
#include "game/race/core/T128_race_lap_record.h"    /* RACE_TIME_INVALID */
#include "game/race/dynamics/T303_race_time_events.h"   /* car_best_lap */
#include "game/save/T427_menu_status.h"             /* gt2k_game::MenuStatus */
#include "game/save/T428_game_options.h"            /* ::GameOptions */
#include "game/data/T481_car_data_base.h"           /* nameToCode */
#include "game/data/T483_car_information.h"         /* CarInformation */
#include "game/data/T484_race_database.h"           /* RaceDataBase (getPrize, event), COURSE_KIND_* */
#include "game/app/pc_coop.h"                       /* pc_coop_car, pc_coop_champ_coop */
#include "game/app/pc_coop_menus.h"                 /* pc_coop_stage, pc_coop_put_player, PcCoopScreens */
#include "game/app/pc_coop_session.h"               /* pc_coop_take_race */
#include "game/app/pc_course_pick.h"                /* pc_course_career, pc_race_laps */
#include "game/app/pc_prize_cars.h"                 /* pc_prize_draw_apart */
#include "game/app/pc_shift.h"                      /* PC (2026-12-09): pc_shift_bind_player2 */
#include "game/data/T435_product_config.h"          /* product_config (the prize sets) */
#include "game/save/T421_prize_set_flags.h"         /* PrizeSetFlags (pcUnset) */
#include "game/save/T419_prize_cars.h"              /* PrizeCarList, prize_reason_valid */
#include "engine/pdistd/T532_heap.h"                /* memalign, free */
#include "platform/osd.h"
#include "platform/settings.h"                      /* coop_p2_manual */
#include "platform/ui_text.h"                       /* trf */

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

/* ---- the runners' shared parts (pc_coop_race_internal.h) ------------------------ */

namespace pc_coop_race_internal {

/* Player 2's car: their running car (by its serial number), NULL none */
GarageCar *player2_car(void)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    const s32 serial = pc_coop_car(1);
    for (int i = 0; serial >= 0 && i < gs->getCarNum(); i++) {
        GarageCar *car = gs->getCar(i);
        if (car != NULL && car->index == serial)
            return car;
    }
    return NULL;
}

/* A player's part of a stage: their menu until a way out both chose (player
 * 1's answer: the stage's action), their car setting between (their own). */
static int menus_job(int p, void *arg)
{
    Menus *m = (Menus *)arg;
    if (p == 1) {
        gt2k_game::MenuStatus *ms = getGameStatus()->getMenuStatus();
        ms->raceCar[0] = m->car[1];                 /* (the car setting's car: player 2's) */
        ms->setEvent(m->event);
    }
    for (;;) {
        if (pc_coop_stage_leave())
            return QM_EXIT;
        ShortMenuParams params = m->params;
        const int action = run_short_menu(&params, m->args[p], m->shown, NULL, NULL);
        if (pc_coop_stage_leave())
            return QM_EXIT;
        if (action == QM_SETTING) {
            if (setting_menu(m->course, m->org) != 0)
                m->changed[p] = 1;
            continue;
        }
        if (p == 0)
            return action;
        /* (player 2's way out is player 1's to take: their request holds it,
         * pc_coop_session.cpp - nothing else leaves player 2's menu) */
    }
}

/* One stage: both menus.  Returns the way out both chose. */
int run_menus(Menus *m)
{
    m->changed[0] = m->changed[1] = 0;
    const int action = pc_coop_stage(menus_job, m);
    printf("PC: co-op race: the menus' way out: %d\n", action);
    return action;
}

/* The cars whose setting changed in the stage into the race, as GT3's
 * runners do after their setting menu - here once no menu shows the race
 * (the other player's menu drew it meanwhile). */
int apply_settings(Menus *m)
{
    int changed = 0;
    for (int p = 0; p < PLAYERS; p++) {
        if (m->changed[p] == 0)
            continue;
        CarInformation &car = *m->car[p];
        m->org->setEntryInfo(p, &car);
        m->org->unloadModels(p);
        changed++;
        printf("PC: co-op race: player %d's car setting changed\n", p + 1);
    }
    return changed;
}

/* The options into the run's two players: player 1's the game's own;
 * player 2's vibration and steering assist the game's player 2 options, their
 * gearbox F2 CO-OP's PLAYER 2'S TRANSMISSION (user, 2026-12-01: "Under CO-OP,
 * add an option to set AT/MT for Player 2"; GT3 has one gearbox option) */
void set_entries(RaceOrganization *org)
{
    ::GameOptions *o = getGameStatus()->getGameOptions();
    race_option_from_game_options(&org->option);
    org->setEntrySteeringAssist(o->steeringAssist1p, 0);
    org->setEntrySteeringAssist(o->steeringAssist2p, 1);
    org->setEntryVibration(o->vibration1p, 0);
    org->setEntryVibration(o->vibration2p, 1);
    org->setEntryTransmission(o->gearAuto ^ 1, 0);
    org->setEntryTransmission(settings::coop_p2_manual() ? 1 : 0, 1);  /* (1: manual, as gearAuto ^ 1) */
    /* PC (2026-12-09, ROADMAP 140): player 2's gear shifts, CO-OP > PLAYER 2'S
     * SHIFT BEHAVIOR (SAME: the race's own) */
    pc_shift_bind_player2(org);
}

} // namespace pc_coop_race_internal

using namespace pc_coop_race_internal;

namespace {

/* T053's short menus (its gtMenus): {file, first page, menu music} */
const ShortMenuParams kEventMenu = {"menu/qm_gt_event.mbl", "root", 0x15};
const ShortMenuParams kResultMenu = {"menu/qm_gt_result.mbl", "root", 0x16};
const ShortMenuParams kChampEventMenu = {"menu/qm_gt_event_champ.mbl", "root", 0x15};
const ShortMenuParams kChampResultMenu = {"menu/qm_gt_result_champ.mbl", "root", 0x16};

enum { LIST_LINES = 6 };                            /* ShortMenuArgs::list */

/* The lists light player 1's line (entry 0); player 2's too: by the grid
 * order, the finishing order, the championship's order */
void light_by_order(RaceOrganization *org, ShortMenuArgs *a)
{
    const int o = org->entries->cars[1]->order;
    if (o >= 0 && o < LIST_LINES)
        a->list[o].highlight = 1;
    if (o >= 0 && o < a->allCount && o < PC_RACE_CARS_MAX)
        a->all[o].highlight = 1;
}

void light_by_rank(RaceOrganization *org, ShortMenuArgs *a)
{
    const int r = race_entry_rank(org, 1);
    if (r >= 0 && r < LIST_LINES)
        a->list[r].highlight = 1;
}

void light_by_entries(RaceCoopChampionshipInformation *info, ShortMenuArgs *a)
{
    const int o = info->entries[1].order;
    if (o >= 0 && o < LIST_LINES)
        a->list[o].highlight = 1;
    if (o >= 0 && o < a->allCount && o < PC_RACE_CARS_MAX)
        a->all[o].highlight = 1;
}

/* ---- the race --------------------------------------------------------------------- */

/* Player p's prize screen for their place, with their state in place (player
 * 2's: their money, their pad), the money paid to both (pc_coop.h); a note
 * says whose it is.  `every': every place gets a screen (consolation off
 * the podium), else a win alone (GT3's runners' rules). */
void prize_screen(int p, RaceOrganization *org, int rank, int every)
{
    const int prize = org->raceDB->getPrize(rank);
    const int type = org->raceDB->event->trophyType;
    if (!every && rank != 0)
        return;
    printf("PC: co-op race: player %d's prize: place %d, %d\n", p + 1, rank + 1, prize);
    const int was = pc_coop_put_player(p);
    osd::show(trf("PLAYER %d'S PRIZE", p + 1).c_str());
    trophy_prize_screen(prize, rank, type, rank < PODIUM_PLACES ? 0 : 1);
    pc_coop_put_player(was);
}

/* The cars player 1's roulettes gave (player 2's leaves them out) */
std::vector<u64> g_won1;
bool g_roulette2;                                   /* player 2's roulette runs */

/* The prize sets flagged won now (GT3 flags a single-car set once given: its
 * PrizeCarList gives it no more) */
std::vector<std::string> sets_won(void)
{
    std::vector<std::string> out;
    PrizeSetFlags *flags = getGameStatus()->getPrizeSetFlags();
    const int n = product_config()->prizeSetCount();
    for (int i = 0; i < n; i++) {
        const char *set = product_config()->prizeSetName(i);
        if (set != NULL && flags->isSet(set) != 0)
            out.push_back(set);
    }
    return out;
}

/* `race' gives prize cars now: a set of car_get_prizes' list with a reason
 * (most wins give none - a series' last race, a championship do).  arg:
 * car_get_prizes' (0 a race or a championship, -1 a licence: T053). */
bool prizes_now(const char *race, int arg)
{
    PrizeCarList prizes(race, arg);
    for (int i = 0; i < prizes.count(); i++)
        if (prize_reason_valid(prizes.getReason(i)) != 0)
            return true;
    return false;
}

/* The prize cars of `race': player 1's roulette, then player 2's (pc_coop_
 * prize_lineup; the randomizer's cars drawn apart from player 1's).  Player
 * 2's sees the prizes as they were before player 1's: the single-car sets
 * player 1's flagged are taken back for it (PrizeSetFlags::pcUnset) and are
 * flagged again after it.  A race without prize cars: GT3's call alone (its
 * endings), no notes (user, 2026-12-01: "'Player 2's prize car' popped
 * unexpectedly, only 1/3 races was completed at that time"). */
void prize_cars(const char *race, int arg)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (!prizes_now(race, arg)) {
        printf("PC: co-op race: %s gives no prize car now\n", race);
        F_0013F508(race, arg);
        return;
    }
    std::vector<s32> before;
    for (int i = 0; i < gs->getCarNum(); i++)
        before.push_back(gs->getCar(i) != NULL ? gs->getCar(i)->index : -1);
    const std::vector<std::string> setsBefore = sets_won();
    osd::show(trf("PLAYER %d'S PRIZE CAR", 1).c_str());
    F_0013F508(race, arg);
    std::vector<std::string> sets1;                 /* (flagged by player 1's) */
    for (const std::string &s : sets_won()) {
        bool had = false;
        for (const std::string &b : setsBefore)
            had = had || b == s;
        if (!had)
            sets1.push_back(s);
    }
    for (const std::string &s : sets1) {
        gs->getPrizeSetFlags()->pcUnset(s.c_str());
        printf("PC: co-op race: player 1's roulette gave prize set %s: for player 2's too\n", s.c_str());
    }
    g_won1.clear();
    for (int i = 0; i < gs->getCarNum(); i++) {
        GarageCar *car = gs->getCar(i);
        bool had = false;
        for (s32 s : before)
            had = had || (car != NULL && car->index == s);
        if (car != NULL && !had)
            g_won1.push_back(car->carCode);
    }
    printf("PC: co-op race: player 1's prize cars: %d; player 2's roulette\n", (int)g_won1.size());
    g_roulette2 = true;
    pc_prize_draw_apart(1);
    const int was = pc_coop_put_player(1);
    osd::show(trf("PLAYER %d'S PRIZE CAR", 2).c_str());
    F_0013F508(race, arg);
    pc_coop_put_player(was);
    pc_prize_draw_apart(0);
    g_roulette2 = false;
    for (const std::string &s : sets1)
        if (gs->getPrizeSetFlags()->isSet(s.c_str()) == 0)
            gs->getPrizeSetFlags()->set(s.c_str());     /* (as player 1's left it: player 2's did not run) */
}

/* A race's places: each player's (-1: not finished), the better one */
struct Places {
    int place[RACE_COOP_PLAYERS];
    int finished[RACE_COOP_PLAYERS];
    int best;
};

Places places_of(RaceOrganization *org)
{
    Places r;
    r.best = -1;
    org->entries->sortByRank();
    for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
        r.finished[p] = org->entries->cars[p]->state->st.finished != 0;
        r.place[p] = r.finished[p] ? race_entry_rank(org, p) : -1;
        if (r.finished[p] && (r.best < 0 || r.place[p] < r.best))
            r.best = r.place[p];
    }
    printf("PC: co-op race: player 1 %s%d, player 2 %s%d: the better place %d\n", r.finished[0] ? "place " : "out ",
           r.place[0] + 1, r.finished[1] ? "place " : "out ", r.place[1] + 1, r.best + 1);
    return r;
}

/* The race object: in the heap (the battle's split screen with a second
 * conductor: larger than GT3's races on the stack) */
RaceCoop *new_race(void **mem, int champ)
{
    if (*mem == NULL)
        *mem = memalign(64, sizeof(RaceCoop));
    RaceCoop *race = ::new (*mem) RaceCoop;
    race->setChampionship(champ);
    return race;
}

/* A best lap for the log: m:ss.mmm, "none" */
std::string lap_text(u32 ms)
{
    if (ms >= RACE_TIME_INVALID)
        return "none";
    char s[32];
    snprintf(s, sizeof(s), "%u:%02u.%03u", ms / 60000, ms / 1000 % 60, ms % 1000);
    return s;
}

/* QUALIFY both players chose (a request: pc_coop_session.cpp; user,
 * 2026-12-01: "Qualify support"): the co-op qualifying session on the race's
 * organization (race_coop.h) - the caller has let go of its race object, as
 * GT3's runners do around their free session.  distance: the cars' driven
 * distance added and their condition kept (a championship's, as GT3's
 * championship runner; NULL: GT3's single race keeps neither).  Returns
 * whether a player set a lap (then the grid goes by time). */
int qualify(RaceOrganization *org, GarageCar *gcar, GarageCar *gcar2, int *distance)
{
    void *mem = memalign(64, sizeof(RaceCoopQualify));
    RaceCoopQualify *session = ::new (mem) RaceCoopQualify;
    session->org = org;
    set_entries(org);
    if (distance != NULL) {
        race_set_entry_condition(gcar, org, 0);
        race_set_entry_condition(gcar2, org, 1);
    }
    org->backgroundMode = 0;
    printf("PC: co-op race: the qualifying session starts (both players)\n");
    session->virtual_41(RACE_LIVE, 1);
    if (distance != NULL) {
        *distance += race_get_entry_condition(gcar, org, 0);
        *distance += race_get_entry_condition(gcar2, org, 1);
    }
    printf("PC: co-op race: the qualifying session ends - best laps: player 1 %s, player 2 %s\n",
           lap_text(car_best_lap(org->entries->cars[0]->state)).c_str(),
           lap_text(car_best_lap(org->entries->cars[1]->state)).c_str());
    session->~RaceCoopQualify();
    free(mem);
    return race_coop_qualified(org);
}

/* The grid for the log: the cars in their places (entry numbers; players
 * P1 / P2) */
void log_grid(RaceOrganization *org)
{
    std::string line;
    const int count = org->entries->count;
    for (int place = 0; place < count; place++) {
        for (int i = 0; i < count; i++) {
            if (org->entries->cars[i]->order != place)
                continue;
            char one[16];
            snprintf(one, sizeof(one), i < RACE_COOP_PLAYERS ? " P%d" : " %d", i < RACE_COOP_PLAYERS ? i + 1 : i);
            line += one;
        }
    }
    printf("PC: co-op race: the grid:%s\n", line.c_str());
}

} // namespace

/* ======================================================================== */
/* A race                                                                   */
/* ======================================================================== */

int pc_coop_run_gtmode_race(void)
{
    if (!pc_coop_take_race())
        return 0;
    gt2k_game::GameStatus *gs = getGameStatus();
    GarageCar *gcar = gs->getMenuStatus()->raceCar[0];
    GarageCar *gcar2 = player2_car();
    if (gcar == NULL || gcar2 == NULL) {
        printf("PC: co-op race: player %d has no car: player 1's race alone\n", gcar == NULL ? 1 : 2);
        return 0;
    }
    const char *raceName = gs->getMenuStatus()->event;
    printf("PC: co-op race: %s - player 1 in %s, player 2 in %s\n", raceName, gcar->getName1(), gcar2->getName1());
    PcCoopScreens screens;                          /* (each player's screens on their monitor) */
    race_begin(CONTROL_RECORD_SIZE, CONTROL_RECORDS);
    int best = -1;                                  /* the last race's better place (-1: none) */
    int distance = 0;
    {
        RaceCoopInformation info;
        select_race(raceName);
        {
            CarInformation &car = *gcar;
            CarInformation &car2 = *gcar2;
            info.setCar(car);
            info.car2 = car2;
        }
        info.vibration = gs->getGameOptions()->vibration1p;
        info.transmission = gs->getGameOptions()->gearAuto ^ 1;
        info.setRaceCode(nameToCode(raceName));
        pc_course_career(&info);                    /* (the course randomizer's draw, as GT3's runner) */
        RaceOrganization *org = race_organization_create(&info);

        ShortMenuArgs args[RACE_COOP_PLAYERS];
        void *mem = NULL;
        RaceCoop *race = new_race(&mem, 0);
        race->org = org;
        race_order_by_power(org);
        race_coop_grid(org);
        for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
            args[p].setRaceInfo(&info);
            /* (GT3's runner: no free session - QUALIFY - on a dirt course;
             * [Game] AllowQualify=always lets it, shortmenu_root_check) */
            args[p].setNoFreeSession(org->raceDB->getCourseKind(org->raceDB->course) == COURSE_KIND_DIRT);
            result_list_by_order(org, &args[p], 1);
            light_by_order(org, &args[p]);
            args[p].laps = pc_race_laps(org, info.db.event->numberOfLaps);
        }
        Menus m;
        m.params = kEventMenu;
        m.args[0] = &args[0];
        m.args[1] = &args[1];
        m.shown = race;
        m.org = org;
        m.course = info.getCourseCode();
        m.car[0] = gcar;
        m.car[1] = gcar2;
        strncpy(m.event, raceName, sizeof(m.event) - 1);
        m.event[sizeof(m.event) - 1] = '\0';

        for (int loop = 1; loop != 0;) {
            org->backgroundMode = 1;
            race->virtual_8(RACE_DEMO);
            const int action = run_menus(&m);
            race->virtual_35();
            org->backgroundMode = 0;
            apply_settings(&m);

            switch (action) {
            case QM_GO_RACE: {
                best = -1;
                gs->incBattleNum();
                set_entries(org);
                race_set_entry_condition(gcar, org, 0);
                race_set_entry_condition(gcar2, org, 1);
                race->virtual_41(RACE_LIVE, 1);
                distance += race_get_entry_condition(gcar, org, 0);
                distance += race_get_entry_condition(gcar2, org, 1);
                for (int p = 0; p < RACE_COOP_PLAYERS; p++)
                    args[p].setCanReplay(1);
                const Places r = places_of(org);
                if (r.best >= 0) {
                    /* GT3's rule: with 6 cars or more every place gets a
                     * screen (the event's own count too: [Game] RaceCars),
                     * with fewer (the rallies) a win alone */
                    const int every = org->entries->count >= PRIZE_ALL_PLACES_MIN_CARS ||
                                      info.getEntryCount() >= PRIZE_ALL_PLACES_MIN_CARS;
                    for (int p = 0; p < RACE_COOP_PLAYERS; p++)
                        if (r.finished[p])
                            prize_screen(p, org, r.place[p], every);
                    best = r.best;
                    event_record_result(best, raceName);
                    if (best == 0)
                        gs->incWinnerNum();
                    for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
                        result_list_by_rank(org, &args[p], 1);
                        light_by_rank(org, &args[p]);
                    }
                } else {
                    for (int p = 0; p < RACE_COOP_PLAYERS; p++)
                        args[p].clearList();
                }
                race->virtual_41(RACE_REPLAY, 1);
                m.params = kResultMenu;
                m.shown = NULL;                     /* (the result menu has no race behind it) */
                break;
            }
            case QM_FREE_RUN:
                /* QUALIFY, both: the session, then the grid by best lap (GT3's
                 * runner: race_order_by_time), the race made again */
                race->~RaceCoop();
                if (qualify(org, gcar, gcar2, NULL) && race_coop_order_by_time(org))
                    log_grid(org);
                race = new_race(&mem, 0);
                race->org = org;
                for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
                    result_list_by_order(org, &args[p], 0);
                    light_by_order(org, &args[p]);
                }
                break;
            case QM_REPLAY:
                race->virtual_41(RACE_REPLAY, 1);
                break;
            case QM_OPTION:
                F_0013FE58();
                break;
            case QM_EXIT:
                loop = 0;
                break;
            default:
                printf("PC: co-op race: action %d is not one of a co-op race's\n", action);
                break;
            }
        }

        race->~RaceCoop();
        free(mem);
        delete org;
    }
    gs->incDistance(distance);
    race_end();
    if (best == 0)
        prize_cars(raceName, 0);
    printf("PC: co-op race: %s left\n", raceName);
    return 1;
}

/* ======================================================================== */
/* A championship                                                           */
/* ======================================================================== */

int pc_coop_run_championship(int cont)
{
    if (cont == 0) {
        if (!pc_coop_take_race())
            return 0;
    } else {
        /* (the save's championship goes on now, whichever runner takes it:
         * its mark is spent) */
        const int coop = pc_coop_latched() && pc_coop_champ_coop();
        pc_coop_set_champ_coop(0);
        if (!coop)
            return 0;
    }
    gt2k_game::GameStatus *gs = getGameStatus();
    GarageCar *gcar = gs->getMenuStatus()->raceCar[0];
    GarageCar *gcar2 = player2_car();
    if (gcar == NULL || gcar2 == NULL) {
        printf("PC: co-op championship: player %d has no car: GT3's championship\n", gcar == NULL ? 1 : 2);
        return 0;
    }
    PcCoopScreens screens;                          /* (each player's screens on their monitor) */
    race_begin(CONTROL_RECORD_SIZE, CONTROL_RECORDS);
    ShortMenuArgs args[RACE_COOP_PLAYERS];
    s64 bonus = 0;
    int distance = 0;                               /* driven in the garage cars */
    int winner = -1, points[RACE_COOP_PLAYERS] = {0, 0};
    char champCode[0x20];
    {
        RaceCoopChampionshipInformation info;
        {
            CarInformation &car = *gcar;
            CarInformation &car2 = *gcar2;
            info.setPlayerCar(car);
            info.setPlayer2Car(car2);
        }
        RaceOrganization *org;
        if (cont == 0) {
            const char *raceName = gs->getMenuStatus()->event;
            select_race(raceName);
            info.setChampionship(raceName, 0);
            pc_course_career(&info);
            org = race_organization_create(&info);  /* (draws the opponents, as GT3's runner) */
            delete org;
        } else {
            info.resume();
            select_race(info.currentRaceCode);
            info.setChampionship(info.currentRaceCode, 1);
            info.selectEnemies = 1;
            pc_course_career(&info);
        }
        printf("PC: co-op championship: %s, session %d of %d - player 1 in %s, player 2 in %s\n",
               info.globalRaceCode, info.session + 1, info.sessions + 1, gcar->getName1(), gcar2->getName1());
        info.transmission = gs->getGameOptions()->gearAuto ^ 1;
        info.vibration = gs->getGameOptions()->vibration1p;
        const u64 carCode = gcar->carCode;

        void *mem = NULL;
        RaceCoop *race = new_race(&mem, 1);
        org = race_organization_create(&info);
        race->org = org;
        info.orderGrid(org);
        for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
            args[p].session = info.session;
            result_list_from_entries(org, &args[p], &info);
            light_by_entries(&info, &args[p]);
        }
        Menus m;
        m.params = cont == 0 ? kChampEventMenu : kChampResultMenu;
        m.args[0] = &args[0];
        m.args[1] = &args[1];
        m.shown = race;
        m.org = org;
        m.course = info.getCourseCode();
        m.car[0] = gcar;
        m.car[1] = gcar2;
        strncpy(m.event, gs->getMenuStatus()->event, sizeof(m.event) - 1);
        m.event[sizeof(m.event) - 1] = '\0';

        for (int loop = 1; loop != 0;) {
            for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
                args[p].laps = pc_race_laps(org, info.db.event->numberOfLaps);
                /* (GT3's runner: no free session on a dirt course, each
                 * session its own course) */
                args[p].setNoFreeSession(org->raceDB->getCourseKind(org->raceDB->course) == COURSE_KIND_DIRT);
            }
            org->backgroundMode = 1;
            race->virtual_8(RACE_DEMO);
            const int action = run_menus(&m);
            race->virtual_35();
            org->backgroundMode = 0;
            apply_settings(&m);

            switch (action) {
            case QM_GO_RACE: {
                gs->incBattleNum();
                {
                    CarInformation &car = *gcar;
                    CarInformation &car2 = *gcar2;
                    org->setEntryInfo(0, &car);
                    org->setEntryInfo(1, &car2);
                    info.setPlayer2Car(car2);       /* (the save keeps its latest setting) */
                }
                RaceEntryBase *entries = org->entries;
                for (int i = 0; i < entries->count; i++)
                    entries->cars[i]->points = info.virtual_9(i);
                set_entries(org);
                race_set_entry_condition(gcar, org, 0);
                race_set_entry_condition(gcar2, org, 1);
                race->virtual_41(RACE_LIVE, 1);
                distance += race_get_entry_condition(gcar, org, 0);
                distance += race_get_entry_condition(gcar2, org, 1);
                for (int p = 0; p < RACE_COOP_PLAYERS; p++)
                    args[p].canReplay = 1;
                const Places r = places_of(org);
                if (r.best >= 0) {
                    for (int p = 0; p < RACE_COOP_PLAYERS; p++)
                        if (r.finished[p])
                            prize_screen(p, org, r.place[p], 1);    /* (GT3's championship: every place) */
                    event_record_result(r.best, info.currentRaceCode);
                    if (r.best == 0)
                        gs->incWinnerNum();
                    for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
                        result_list_by_rank(org, &args[p], 1);
                        light_by_rank(org, &args[p]);
                    }
                }
                info.addSessionPoints(org, r.finished);
                printf("PC: co-op championship: points after session %d: player 1 %d, player 2 %d\n",
                       info.session + 1, info.entries[0].points, info.entries[1].points);
                race->virtual_41(RACE_REPLAY, 1);
                if (info.session >= info.sessions)
                    for (int p = 0; p < RACE_COOP_PLAYERS; p++)
                        args[p].noExit = 1;         /* (the last session was run) */
                m.params = kChampResultMenu;
                m.shown = NULL;
                break;
            }
            case QM_NEXT_SESSION:
                if (args[0].noExit != 0) {
                    loop = 0;                       /* the championship is over */
                } else {
                    race->~RaceCoop();
                    info.nextSession();
                    pc_course_career(&info);
                    delete org;
                    org = race_organization_create(&info);
                    info.orderGrid(org);
                    race = new_race(&mem, 1);
                    race->org = org;
                    for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
                        args[p].session = info.session;
                        result_list_from_entries(org, &args[p], &info);
                        light_by_entries(&info, &args[p]);
                    }
                    m.params = kChampEventMenu;
                    m.shown = race;
                    m.org = org;
                    m.course = info.getCourseCode();
                }
                break;
            case QM_FREE_RUN:
                /* QUALIFY, both: the session (the cars' condition and
                 * distance kept, as GT3's championship runner), then the grid
                 * by best lap when a player set one (GT3's: when its player
                 * did), the race made again */
                race->~RaceCoop();
                {
                    CarInformation &car = *gcar;
                    CarInformation &car2 = *gcar2;
                    info.setPlayerCar(car);
                    info.setPlayer2Car(car2);
                }
                if (qualify(org, gcar, gcar2, &distance)) {
                    info.orderByTime(org);
                    log_grid(org);
                }
                race = new_race(&mem, 1);
                race->org = org;
                for (int p = 0; p < RACE_COOP_PLAYERS; p++) {
                    result_list_from_entries(org, &args[p], &info);
                    light_by_entries(&info, &args[p]);
                }
                break;
            case QM_REPLAY:
                race->virtual_41(RACE_REPLAY, 1);
                break;
            case QM_OPTION:
                F_0013FE58();
                break;
            case QM_SAVE_GAME:
                /* the save's championship a co-op one (its entry 1 player
                 * 2's): the add-on written with the save marks it */
                info.suspend();
                pc_coop_set_champ_coop(1);
                race_memcard(gt2k_menu::MEMCARD_GAME_SAVE, m.course, carCode, info.currentRaceCode, org);
                info.clearSuspend();
                pc_coop_set_champ_coop(0);
                break;
            case QM_EXIT:
                loop = 0;
                break;
            default:
                printf("PC: co-op championship: action %d is not one of a co-op race's\n", action);
                break;
            }
        }

        race->~RaceCoop();
        free(mem);
        delete org;
        gs->incDistance(distance);
        bonus = (s64)info.db.event->bonus * 100;    /* (RaceDataBase::F_00238BC0, as GT3's runner) */
        if (info.db.isJapan() != 0)
            bonus *= 100;
        strncpy(champCode, info.globalRaceCode, sizeof(champCode) - 1);
        champCode[sizeof(champCode) - 1] = '\0';
        if (args[0].noExit != 0)
            winner = info.leader();
        points[0] = info.entries[0].points;
        points[1] = info.entries[1].points;
    }
    race_end();
    if (args[0].noExit != 0) {
        printf("PC: co-op championship %s over: player 1 %d points, player 2 %d: %s\n", champCode, points[0], points[1],
               winner < 0 ? "not won" : winner == 0 ? "player 1 won" : "player 2 won");
    }
    if (winner >= 0) {
        /* user's spec: the prize x (the winner's points + the other's) / the
         * winner's, paid to both (trophy_get pays the player in place and
         * the other alike: pc_coop.h) */
        const s64 w = points[winner], o = points[1 - winner];
        const s64 pay = w > 0 ? bonus * (w + o) / w : bonus;
        printf("PC: co-op championship: the prize %lld x (%lld + %lld) / %lld = %lld, to both\n", (long long)bonus,
               (long long)w, (long long)o, (long long)w, (long long)pay);
        trophy_get((int)pay, TROPHY_RANDOM);
        event_record_result(0, champCode);
        prize_cars(champCode, 0);
    }
    return 1;
}

/* ======================================================================== */
/* Player 2's roulette                                                      */
/* ======================================================================== */

void pc_coop_prize_cars(const char *race, int arg)
{
    prize_cars(race, arg);
}

int pc_coop_prize_lineup(gt2k_menu::CarGetEntry *entries, f32 *weights, int cars)
{
    if (!g_roulette2 || cars <= 1 || g_won1.empty())
        return cars;
    int kept = 0;
    for (int j = 0; j < cars; j++) {
        const u64 code = nameToCode(entries[j].code);
        bool won = false;
        for (u64 w : g_won1)
            won = won || w == code;
        if (won && kept + (cars - j - 1) > 0) {
            printf("PC: co-op race: player 2's roulette leaves out %s (player 1's)\n", entries[j].code);
            continue;
        }
        if (kept != j) {
            entries[kept] = entries[j];
            weights[kept] = weights[j];
        }
        kept++;
    }
    return kept;
}
