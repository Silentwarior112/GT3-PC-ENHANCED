/* pc_coop_trials.cpp - the co-op mode's machine tests and free runs
 * (pc_coop_trials.h).  No original: new PC code (2026-12-02, ROADMAP 113),
 * after GT3's runners run_machine_test (T053) and run_free_run (T052). */
#include "game/app/pc_coop_trials.h"
#include "game/app/pc_coop_race_internal.h"         /* Menus, run_menus, apply_settings, set_entries, player2_car */
#include "game/app/gtmode_races_internal.h"         /* CONTROL_RECORD_SIZE, RECORD_TIME_MAX, RECORD_LINES_SHOWN */
#include <new>                                      /* placement new (the race) */
#include "game/save/T429_game_status.h"             /* getGameStatus, GameStatus; GarageCar */
#include "game/race/core/T153_race_course.h"
#include "game/race/display/T154_race_display.h"
#include "game/race/modes/race_solitaire_coop.h"    /* RaceMachineTestCoop, RaceFreeRunCoop, their informations */
#include "game/app/T000_main.h"                     /* MenuArgs */
#include "game/app/T007_game_init.h"                /* race_begin, race_end */
#include "game/app/T052_arcade_race_modes.h"        /* ShortMenuRankEntry */
#include "game/app/T053_gtmode_races.h"             /* machine_test_new_record */
#include "game/menu/race_menu/T102_race_menu_helpers.h" /* ShortMenuArgs / Params, QM_*, select_race, make_ranking_code,
                                                       race_set_entry_condition / race_get_entry_condition */
#include "game/menu/options/T062_option_control.h"      /* F_0013FE58 (the options menu) */
#include "game/menu/records/T089_records_menu_args.h"   /* gt2k_menu::RecordsMenuArg* */
#include "game/menu/records/T090_records_entry.h"       /* run_records_menu */
#include "game/menu/framework/T097_name_entry_screen.h" /* name_entry */
#include "game/race/core/T121_race_entry.h"         /* RaceEntryBase, RaceEntryCar */
#include "game/race/core/T123_race_setup.h"         /* race_organization_create */
#include "game/race/core/T125_race_organization.h"  /* RaceOrganization */
#include "game/race/core/T128_race_lap_record.h"    /* RACE_TIME_INVALID */
#include "game/race/core/T129_race_base.h"          /* RACE_LIVE, RACE_REPLAY, RACE_DEMO */
#include "game/race/core/T130_race_ps2_base.h"      /* RacePS2Base::virtual_41 */
#include "game/car/physics/T302_car_state.h"        /* RaceCarState (finished, topSpeed) */
#include "game/race/dynamics/T303_race_time_events.h"   /* car_best_lap */
#include "game/save/T415_machine_test_records.h"    /* MachineTestRecords, MACHINE_TEST_* */
#include "game/save/T416_free_run_records.h"        /* FreeRunRecords */
#include "game/save/T427_menu_status.h"             /* gt2k_game::MenuStatus */
#include "game/save/T428_game_options.h"            /* ::GameOptions */
#include "game/save/T431_ranking_code.h"            /* RANKING_KIND_FREE_RUN */
#include "game/data/T481_car_data_base.h"           /* nameToCode */
#include "game/data/T483_car_information.h"         /* CarInformation */
#include "game/app/pc_coop_menus.h"                 /* pc_coop_put_player, PcCoopScreens */
#include "game/app/pc_coop_session.h"               /* pc_coop_take_race, pc_coop_stage_title */
#include "game/enhanced.h"                          /* ENH_MENU_FREE_RUN_ASSISTS */
#include "engine/pdistd/T532_heap.h"                /* memalign, free */

#include <stdio.h>
#include <string.h>

using namespace pc_coop_race_internal;

namespace {

/* T053's machine test menus (its gtMenus, by kind) and T052's free run menu:
 * {file, first page, menu music} */
const ShortMenuParams kMachineTestMenus[3] = {
    {"menu/qm_gt_mt_400.mbl", "root", 0x15},
    {"menu/qm_gt_mt_1000.mbl", "root", 0x15},
    {"menu/qm_gt_mt_max.mbl", "root", 0x15},
};
const ShortMenuParams kFreeRunMenu = {"menu/qm_arc_tt_free.mbl", "root", 0x15};

/* A co-op run's menu offers no ghost and no data logger (the second car is
 * player 2's: shortmenu_root_check, T111) */
void no_ghost(ShortMenuArgs *a)
{
    a->setNoLoadGhost(1);
    a->setCanSaveGhost(0);
    a->setCanLogger(0);
}

/* The stage of a run: both players' menus over the run's race */
void stage_of(Menus *m, const ShortMenuParams &params, ShortMenuArgs args[PLAYERS], RacePS2Base *race,
              RaceOrganization *org, u64 course, GarageCar *car1, GarageCar *car2, const char *event)
{
    m->params = params;
    m->args[0] = &args[0];
    m->args[1] = &args[1];
    m->shown = race;
    m->org = org;
    m->course = course;
    m->car[0] = car1;
    m->car[1] = car2;
    strncpy(m->event, event, sizeof(m->event) - 1);
    m->event[sizeof(m->event) - 1] = '\0';
}

/* The record name of `player' (player 2's on their pad: their state in
 * place, as for their prize screens) */
void name_of(int player, char name[0x40])
{
    const int was = player == 1 ? pc_coop_put_player(1) : -1;
    name_entry(name);
    if (was >= 0)
        pc_coop_put_player(was);
}

/* ---- the machine test ------------------------------------------------------------- */

/* The first places of the test's records and its best into a menu's
 * ranking (GT3's runner, before each menu) */
void machine_test_ranking(int kind, ShortMenuArgs *a)
{
    MachineTestRecords *records = getGameStatus()->getMachineTestRecords();
    ShortMenuRankEntry line;
    if (kind == MACHINE_TEST_MAX_SPEED) {
        a->setBestSpeed(records->getSpeed(MACHINE_TEST_MAX_SPEED, 0));
        for (int i = 0; i < RECORD_LINES_SHOWN; i++) {
            line.speed = records->getSpeed(MACHINE_TEST_MAX_SPEED, i);
            line.name = records->getName(MACHINE_TEST_MAX_SPEED, i);
            a->rank[i] = line;
        }
    } else {
        a->setBestTime(records->getTime(kind, 0));
        for (int i = 0; i < RECORD_LINES_SHOWN; i++) {
            line.time = records->getTime(kind, i);
            line.name = records->getName(kind, i);
            a->rank[i] = line;
        }
    }
}

/* The test's runs: each finished player's line time or top speed; the
 * better run into the records (GT3's machine_test_new_record: the table, the
 * name typed by its player) */
void machine_test_records(int kind, RaceOrganization *org, GarageCar *cars[PLAYERS], u64 course)
{
    const int max = kind == MACHINE_TEST_MAX_SPEED;
    f32 values[PLAYERS];
    int with[PLAYERS];
    for (int p = 0; p < PLAYERS; p++) {
        RaceCarState *state = org->entries->cars[p]->state;
        const u32 time = car_best_lap(state);
        with[p] = state->st.finished != 0 &&
                  (max ? state->topSpeed > RACE_SOLITAIRE_COOP_MOVED : time < RACE_TIME_INVALID);
        values[p] = max ? state->topSpeed : (f32)time;
        printf("PC: co-op machine test: player %d %s: time %u ms, top speed x1000 %d\n", p + 1,
               state->st.finished != 0 ? "finished" : "did not finish", (unsigned)time, (int)(state->topSpeed * 1000.0f));
    }
    const int better = race_solitaire_coop_better(values, with, !max);
    if (better < 0) {
        printf("PC: co-op machine test: no run to record\n");
        return;
    }
    printf("PC: co-op machine test: the better run is player %d's: the records take it\n", better + 1);
    RaceCarState *state = org->entries->cars[better]->state;
    const int was = better == 1 ? pc_coop_put_player(1) : -1;   /* (the name on player 2's pad) */
    machine_test_new_record(kind, car_best_lap(state), cars[better], course, state->topSpeed);
    if (was >= 0)
        pc_coop_put_player(was);
}

/* ---- the free run ----------------------------------------------------------------- */

/* The course's three best (their cars and times) into a menu's lists
 * (GT3's runner, before each menu) */
void free_run_ranking(const char *course, ShortMenuArgs *a)
{
    FreeRunRecords *records = getGameStatus()->getFreeRunRecords();
    ShortMenuResultEntry line;
    ShortMenuRankEntry rankLine;
    for (int i = 0; i < RECORD_LINES_SHOWN; i++) {
        line.car = records->getCar(course, i);
        a->list[i] = line;
    }
    for (int i = 0; i < RECORD_LINES_SHOWN; i++) {
        rankLine.time = records->getTime(course, i);
        a->rank[i] = rankLine;
    }
}

/* The session's best laps: the better one into the course's records (GT3's
 * runner: the place, the name typed by its player, the car, the ranking
 * code) */
void free_run_records(RaceOrganization *org, GarageCar *cars[PLAYERS], const char *course, u64 courseCode)
{
    f32 values[PLAYERS];
    int with[PLAYERS];
    u32 best[PLAYERS];
    for (int p = 0; p < PLAYERS; p++) {
        best[p] = car_best_lap(org->entries->cars[p]->state);
        with[p] = best[p] <= RECORD_TIME_MAX;
        values[p] = (f32)best[p];
        printf("PC: co-op free run: player %d's best lap %u ms%s\n", p + 1, (unsigned)best[p],
               with[p] ? "" : " (none)");
    }
    const int better = race_solitaire_coop_better(values, with, 1);
    if (better < 0) {
        printf("PC: co-op free run: no lap to record\n");
        return;
    }
    FreeRunRecords *records = getGameStatus()->getFreeRunRecords();
    const int place = records->insertTime(course, best[better]);
    printf("PC: co-op free run: the better lap is player %d's: %s\n", better + 1,
           place >= 0 ? "it makes the course's records" : "not in the course's records");
    if (place < 0)
        return;
    char name[0x40];
    char code[0x20];
    name_of(better, name);
    records->setName(course, name, place);
    records->setCar(course, cars[better]->carCode, place);
    make_ranking_code(code, best[better], cars[better], courseCode, RANKING_KIND_FREE_RUN, name);
    records->setCode(course, code, place);
}

} // namespace

/* ======================================================================== */
/* A machine test                                                           */
/* ======================================================================== */

int pc_coop_run_machine_test(void)
{
    if (!pc_coop_take_race())
        return 0;
    gt2k_game::GameStatus *gs = getGameStatus();
    GarageCar *cars[PLAYERS] = {gs->getMenuStatus()->raceCar[0], player2_car()};
    if (cars[0] == NULL || cars[1] == NULL) {
        printf("PC: co-op machine test: player %d has no car: player 1's test alone\n", cars[0] == NULL ? 1 : 2);
        return 0;
    }
    const char *raceName = gs->getMenuStatus()->event;
    int kind = MACHINE_TEST_MAX_SPEED;              /* (GT3's runner: anything else the max speed test) */
    if (strcmp(raceName, "M1000") == 0)
        kind = MACHINE_TEST_1000M;
    if (strcmp(raceName, "M400") == 0)
        kind = MACHINE_TEST_400M;
    printf("PC: co-op machine test: %s - player 1 in %s, player 2 in %s\n", raceName, cars[0]->getName1(),
           cars[1]->getName1());
    PcCoopScreens screens;                          /* (each player's screens on their monitor) */
    pc_coop_stage_title("go_machine_test", raceName);
    race_begin(CONTROL_RECORD_SIZE, RACE_SOLITAIRE_COOP_RECORDS);  /* (GT3's two buffers and player 2's run) */
    select_race(raceName);
    int distance = 0;                               /* driven in the garage cars */
    {
        RaceMachineTestCoopInformation info;
        {
            CarInformation &car = *cars[0];
            CarInformation &car2 = *cars[1];
            info.setCar(car);
            info.car2 = car2;
        }
        info.transmission = gs->getGameOptions()->gearAuto ^ 1;
        info.vibration = gs->getGameOptions()->vibration1p;
        info.setRaceCode(nameToCode(raceName));
        /* two cars: a test's event has one (setRaceCode capped GT3's two:
         * its ghost's car is added when a ghost is set up), player 2's the
         * second (as the co-op licence test's) */
        info.entryCount = PLAYERS;
        RaceOrganization *org = race_organization_create(&info);
        const u64 course = info.getCourseCode();

        void *mem = memalign(64, sizeof(RaceMachineTestCoop));
        RaceMachineTestCoop *race = ::new (mem) RaceMachineTestCoop(kind);
        race->org = org;
        ShortMenuArgs args[PLAYERS];
        for (int p = 0; p < PLAYERS; p++) {
            args[p].setRaceInfo(&info);
            no_ghost(&args[p]);
        }
        Menus m;
        stage_of(&m, kMachineTestMenus[kind], args, race, org, course, cars[0], cars[1], raceName);

        for (int loop = 1; loop != 0;) {
            for (int p = 0; p < PLAYERS; p++)
                machine_test_ranking(kind, &args[p]);
            org->backgroundMode = 1;
            race->virtual_8(RACE_DEMO);
            const int action = run_menus(&m);
            race->virtual_35();
            org->backgroundMode = 0;
            if (apply_settings(&m) != 0)
                for (int p = 0; p < PLAYERS; p++)
                    args[p].setCanReplay(0);        /* (the changed car: no replay of the old one, as GT3's) */

            switch (action) {
            case QM_GO_RACE:
                set_entries(org);
                race_set_entry_condition(cars[0], org, 0);
                race_set_entry_condition(cars[1], org, 1);
                race->virtual_41(RACE_LIVE, 1);
                distance += race_get_entry_condition(cars[0], org, 0);
                distance += race_get_entry_condition(cars[1], org, 1);
                for (int p = 0; p < PLAYERS; p++)
                    args[p].setCanReplay(1);
                machine_test_records(kind, org, cars, course);
                race->virtual_41(RACE_REPLAY, 1);   /* (the run's replay, as GT3's runner) */
                break;
            case QM_REPLAY:
                race->virtual_41(RACE_REPLAY, 1);
                break;
            case QM_RECORDS:
                switch (kind) {
                case MACHINE_TEST_400M: {
                    gt2k_menu::RecordsMenuArg_0_400 recordsArg;
                    run_records_menu(&recordsArg);
                    break;
                }
                case MACHINE_TEST_1000M: {
                    gt2k_menu::RecordsMenuArg_0_1000 recordsArg;
                    run_records_menu(&recordsArg);
                    break;
                }
                default: {
                    gt2k_menu::RecordsMenuArgMaxSpeed recordsArg;
                    run_records_menu(&recordsArg);
                    break;
                }
                }
                break;
            case QM_OPTION:
                F_0013FE58();
                break;
            case QM_EXIT:
                loop = 0;
                break;
            default:
                printf("PC: co-op machine test: action %d is not one of a co-op run's\n", action);
                break;
            }
        }

        race->~RaceMachineTestCoop();
        free(mem);
        delete org;
    }
    gs->incDistance(distance);
    race_end();
    pc_coop_stage_title(NULL, NULL);
    printf("PC: co-op machine test: %s left\n", raceName);
    return 1;
}

/* ======================================================================== */
/* A free run                                                               */
/* ======================================================================== */

int pc_coop_run_free_run(MenuArgs *menuArgs)
{
    if (!pc_coop_take_race())
        return 0;
    gt2k_game::GameStatus *gs = getGameStatus();
    GarageCar *cars[PLAYERS] = {gs->getMenuStatus()->raceCar[0], player2_car()};
    if (cars[0] == NULL || cars[1] == NULL) {
        printf("PC: co-op free run: player %d has no car: player 1's run alone\n", cars[0] == NULL ? 1 : 2);
        return 0;
    }
    const char *raceName = menuArgs->race;
    const char *courseName = menuArgs->course;
    printf("PC: co-op free run: %s on %s - player 1 in %s, player 2 in %s\n", raceName, courseName,
           cars[0]->getName1(), cars[1]->getName1());
    PcCoopScreens screens;                          /* (each player's screens on their monitor) */
    pc_coop_stage_title("go_free_run", courseName);
    race_begin(CONTROL_RECORD_SIZE, RACE_SOLITAIRE_COOP_RECORDS);  /* (GT3's two buffers and player 2's run) */
    select_race(raceName);
    int distance = 0;                               /* driven in the garage cars */
    {
        RaceFreeRunCoopInformation info;
        for (int p = 0; p < PLAYERS; p++) {
            CarInformation &car = *cars[p];
            car.presetCar = 0;                      /* (GT3's runner, a garage car) */
        }
        info.setEquipments(*cars[0]);
        {
            CarInformation &car2 = *cars[1];
            info.car2 = car2;
        }
        ::GameOptions *opt = gs->getGameOptions();
        info.entry.vibration = opt->vibration1p;
        info.entry.tyre = menuArgs->tyre1;
        info.entry.transmission = menuArgs->transmission1;
        info.setRaceCode(nameToCode(raceName));
        info.setCourseCode(nameToCode(courseName));
        RaceOrganization *org = race_organization_create(&info);
        const u64 courseCode = info.getCourseCode();

        void *mem = memalign(64, sizeof(RaceFreeRunCoop));
        RaceFreeRunCoop *race = ::new (mem) RaceFreeRunCoop(courseName);
        race->org = org;
        ShortMenuArgs args[PLAYERS];
        for (int p = 0; p < PLAYERS; p++) {
            args[p].setNoSetting(0);
            args[p].setRaceInfo(&info);
            no_ghost(&args[p]);
        }
        Menus m;
        stage_of(&m, kFreeRunMenu, args, race, org, courseCode, cars[0], cars[1], raceName);

        for (int loop = 1; loop != 0;) {
            for (int p = 0; p < PLAYERS; p++)
                free_run_ranking(courseName, &args[p]);
            org->backgroundMode = 1;
            race->virtual_8(RACE_DEMO);
            const int action = run_menus(&m);
            race->virtual_35();
            org->backgroundMode = 0;
            if (apply_settings(&m) != 0)
                for (int p = 0; p < PLAYERS; p++)
                    args[p].setCanReplay(0);        /* (the changed car: no replay of the old one, as GT3's) */

            switch (action) {
            case QM_GO_RACE:
                set_entries(org);
#if ENH_MENU_FREE_RUN_ASSISTS
                /* Lupo 2 (GT3's run_free_run, the enhanced engine): the
                 * options' ASM / TCS for every car */
                for (int p = 0; p < PLAYERS; p++) {
                    org->setEntryAsm(opt->assistAsm, p);
                    org->setEntryTcs(opt->assistTcs, p);
                }
#endif
                for (int p = 0; p < PLAYERS; p++)
                    if (cars[p]->isCVT() != 0)
                        org->setEntryTransmission(0, p);   /* (Lupo 2: a CVT runs automatic) */
                race_set_entry_condition(cars[0], org, 0);
                race_set_entry_condition(cars[1], org, 1);
                race->virtual_41(RACE_LIVE, 1);
                distance += race_get_entry_condition(cars[0], org, 0);
                distance += race_get_entry_condition(cars[1], org, 1);
                for (int p = 0; p < PLAYERS; p++)
                    args[p].setCanReplay(1);
                free_run_records(org, cars, courseName, courseCode);
                race->virtual_41(RACE_REPLAY, 1);   /* (the session's replay, as GT3's runner) */
                break;
            case QM_REPLAY:
                race->virtual_41(RACE_REPLAY, 1);
                break;
            case QM_RECORDS: {
                gt2k_menu::RecordsMenuArgFreeTT records(courseName);
                run_records_menu(&records);
                break;
            }
            case QM_OPTION:
                F_0013FE58();
                break;
            case QM_EXIT:
                loop = 0;
                break;
            default:
                printf("PC: co-op free run: action %d is not one of a co-op run's\n", action);
                break;
            }
        }

        race->~RaceFreeRunCoop();
        free(mem);
        delete org;
    }
    gs->incDistance(distance);
    race_end();
    pc_coop_stage_title(NULL, NULL);
    printf("PC: co-op free run: %s left\n", raceName);
    return 1;
}
