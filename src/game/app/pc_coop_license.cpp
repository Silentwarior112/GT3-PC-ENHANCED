/* pc_coop_license.cpp - the co-op mode's licence tests (pc_coop_license.h).
 * No original: new PC code (2026-12-01, ROADMAP 113 phase 5), after GT3's
 * runner run_license_test (T053). */
#include "game/app/pc_coop_license.h"
#include "game/app/gtmode_races_internal.h"         /* CONTROL_RECORD_SIZE, RECORD_TIME_MAX, LICENSE_FLAG_*,
                                                       LICENSE_MEDAL_WORST */
#include <new>                                      /* placement new (the race) */
#include "game/save/T429_game_status.h"             /* getGameStatus, GameStatus; GarageCar */
#include "game/race/core/T153_race_course.h"
#include "game/race/display/T154_race_display.h"
#include "game/race/modes/race_license_coop.h"      /* RaceLicenseCoop */
#include "game/app/T007_game_init.h"                /* race_begin, race_end */
#include "game/menu/race_menu/T102_race_menu_helpers.h" /* ShortMenuArgs / Params, QM_*, run_short_menu_license,
                                                       load_demo_setting, select_race, license_record_result,
                                                       strcpy_lower, make_ranking_code */
#include "game/menu/gtmode/T059_license_get_entry.h"    /* license_get_screen */
#include "game/menu/options/T062_option_control.h"      /* F_0013FE58 (the options menu) */
#include "game/menu/records/T089_records_menu_args.h"   /* gt2k_menu::RecordsMenuArgLicense */
#include "game/menu/records/T090_records_entry.h"       /* run_records_menu */
#include "game/menu/framework/T097_name_entry_screen.h" /* name_entry */
#include "game/menu/race_menu/T115_race_option.h"       /* race_option_from_game_options */
#include "game/race/core/T121_race_entry.h"         /* RaceEntryBase, RaceEntryCar */
#include "game/race/core/T123_race_setup.h"         /* race_organization_create */
#include "game/race/core/T125_race_organization.h"  /* RaceOrganization, RaceResult */
#include "game/race/core/T129_race_base.h"          /* RACE_LIVE, RACE_REPLAY */
#include "game/race/core/T130_race_ps2_base.h"      /* RacePS2Base::virtual_41 */
#include "game/race/modes/T148_race_machine_test.h" /* RaceMachineTestInformation */
#include "game/car/physics/T302_car_state.h"        /* RaceCarState (finished) */
#include "game/race/dynamics/T303_race_time_events.h"   /* car_best_lap */
#include "game/save/T420_license_records.h"         /* LicenseRecords, LICENSE_*, LicenseMedal */
#include "game/save/T427_menu_status.h"             /* gt2k_game::MenuStatus */
#include "game/save/T428_game_options.h"            /* ::GameOptions */
#include "game/save/T431_ranking_code.h"            /* RankingCode, RANKING_KIND_LICENSE */
#include "game/data/T481_car_data_base.h"           /* nameToCode */
#include "game/data/T482_car_equipments.h"          /* CarEquipments */
#include "game/data/T483_car_information.h"         /* CarInformation */
#include "game/data/T484_race_database.h"           /* RaceDataBase */
#include "game/data/T489_car_database.h"            /* race_name_split, RACE_KIND_* */
#include "game/app/pc_coop_menus.h"                 /* pc_coop_put_player, PcCoopScreens */
#include "game/app/pc_coop_race.h"                  /* pc_coop_prize_cars */
#include "game/app/pc_coop_race_internal.h"         /* set_entries */
#include "game/app/pc_coop_session.h"               /* pc_coop_take_race */
#include "engine/pdistd/T532_heap.h"                /* memalign, free */
#include "platform/settings.h"                      /* coop_p2_manual */

#include <stdio.h>
#include <string.h>

namespace {

/* T053's licence menu (its gtMenus' last): {file, first page, menu music} */
const ShortMenuParams kLicenseMenu = {"menu/qm_gt_license.mbl", "root", 0x15};

/* The licence (LicenseRecords' index) of a test's race kind, -1 none */
int licence_of(int kind)
{
    switch (kind) {
    case RACE_KIND_LICENSE_B:
        return LICENSE_B;
    case RACE_KIND_LICENSE_A:
        return LICENSE_A;
    case RACE_KIND_LICENSE_IB:
        return LICENSE_IB;
    case RACE_KIND_LICENSE_IA:
        return LICENSE_IA;
    case RACE_KIND_LICENSE_S:
        return LICENSE_S;
    case RACE_KIND_LICENSE_R:
        return LICENSE_R;
    }
    return -1;
}

/* Both players' options into the run: a co-op race's (player 1's the game's
 * own, as GT3's runner) */
using pc_coop_race_internal::set_entries;

/* The run that counts (user's spec: "whose attempt has the better time is
 * the one that gets used"): a pass (rank > 0: a medal) before a failure, then
 * the lower time; player 1's on a tie.  -1: neither passed. */
int better_run(const RaceResult runs[RACE_LICENSE_COOP_PLAYERS])
{
    const int pass0 = runs[0].rank > 0, pass1 = runs[1].rank > 0;
    if (!pass0 && !pass1)
        return -1;
    if (pass0 && pass1)
        return runs[1].time < runs[0].time ? 1 : 0;
    return pass0 ? 0 : 1;
}

/* A run's line for the log */
void log_run(int p, const RaceResult &r)
{
    if (r.rank > 0)
        printf("PC: co-op licence test: player %d passed: rank %d (2 gold, 3 silver, 4 bronze), %u ms\n", p + 1,
               r.rank, (unsigned)r.time);
    else
        printf("PC: co-op licence test: player %d: no pass (rank %d: -2 not judged, -1 disqualified, 0 time over)\n",
               p + 1, r.rank);
}

/* The race object: in the heap (a licence race with a second conductor and
 * two displays) */
RaceLicenseCoop *new_race(void **mem)
{
    *mem = memalign(64, sizeof(RaceLicenseCoop));
    return ::new (*mem) RaceLicenseCoop;
}

} // namespace

int pc_coop_run_license_test(void)
{
    if (!pc_coop_take_race())
        return 0;
    gt2k_game::GameStatus *gs = getGameStatus();
    const char *raceName = gs->getMenuStatus()->event;
    printf("PC: co-op licence test: %s - both players\n", raceName);
    PcCoopScreens screens;                          /* (each player's screens on their monitor) */
    /* GT3's two record buffers and player 2's run */
    race_begin(CONTROL_RECORD_SIZE, RACE_LICENSE_COOP_RECORDS);
    int licence = -1;
    int bestMedal = LICENSE_MEDAL_WORST;            /* the session's best medal */
    select_race(raceName);
    int resultFlags = 0;                            /* license_record_result's LICENSE_FLAG_* */
    int resultLicence = -1;
    {
        /* the test's car, as GT3's runner: entry car 0 of the race record,
         * or entry car 1 in the UK when car 0 is not sold there, in the
         * record's colour for it; both players drive it */
        RaceMachineTestInformation info;
        info.vibration = gs->getGameOptions()->vibration1p;
        info.transmission = gs->getGameOptions()->gearAuto ^ 1;
        info.setRaceCode(nameToCode(raceName));
        CarEquipments car;
        RaceDataBase &db = info.db;
        int entry = 0;
        db.setupEntryCar(0, &car);
        if (db.isUK() != 0 && car.F_00236A38() != 0) {
            entry = 1;
            db.setupEntryCar(1, &car);
        }
        const u64 color = (u32)db.getEntryColor(entry);
        if (color != 0xFFFFFFFF)
            car.setColorCode(color);
        car.presetCar = 1;
        info.setCar(car);
        /* two cars: a test's event has one (setRaceCode capped GT3's two:
         * its ghost's car is added when a ghost is set up); player 2's is the
         * second (RaceMachineTestInformation::setupEntry: the test's car,
         * input id 0x101) */
        info.entryCount = RACE_LICENSE_COOP_PLAYERS;
        RaceOrganization *org = race_organization_create(&info);

        void *mem = NULL;
        RaceLicenseCoop *race = new_race(&mem);
        race->org = org;
        const u64 courseCode = info.getCourseCode();

        int kind, test;
        race_name_split(raceName, &kind, &test);
        licence = licence_of(kind);

        ShortMenuArgs menuArgs;
        menuArgs.setRaceInfo(&info);
        menuArgs.setNoLoadGhost(1);                 /* (the ghost's car is player 2's; no ghost to save or ask
                                                       about: canSaveGhost / ghostAsk stay 0, no logger) */
        char pageArg[0x20];
        strcpy_lower(pageArg, raceName);
        ShortMenuParams params = kLicenseMenu;
        load_demo_setting(race, raceName);

        for (int loop = 1; loop != 0;) {
            org->demonstration = 1;
            const int ghostShown = race->showGhost;     /* (GT3's runner: SELECT's ghost display off over the menu) */
            org->backgroundMode = 1;
            race->showGhost = 0;
            const int action = run_short_menu_license(&params, &menuArgs, race, pageArg, NULL, 1);
            race->showGhost = ghostShown;
            org->backgroundMode = 0;
            org->demonstration = 0;

            switch (action) {
            case QM_TRY_AGAIN:
            case QM_GO_RACE: {
                set_entries(org);
                race->virtual_41(RACE_LIVE, 1);
                menuArgs.setCanReplay(1);
                org->entries->sortByRank();
                RaceResult runs[RACE_LICENSE_COOP_PLAYERS];
                runs[0] = org->result;
                runs[1] = *race->dcCoop.result(1);
                int finished = 0;
                for (int p = 0; p < RACE_LICENSE_COOP_PLAYERS; p++) {
                    log_run(p, runs[p]);
                    finished |= org->entries->cars[p]->state->st.finished != 0;
                }
                if (finished == 0) {
                    /* neither finished (the run left from the pause menu):
                     * the demonstration again, no replay (GT3's) */
                    load_demo_setting(race, raceName);
                    menuArgs.setCanReplay(0);
                }
                const int better = better_run(runs);
                if (better < 0)
                    break;
                printf("PC: co-op licence test: player %d's run counts\n", better + 1);
                org->result = runs[better];         /* (license_record_result reads the organization's) */
                const u32 time = car_best_lap(org->entries->cars[better]->state);
                if (time == RACE_TIME_INVALID)
                    break;
                const int medal = license_record_result(org, raceName, &resultLicence, &resultFlags);
                if (medal == LICENSE_MEDAL_NONE)
                    break;
                if (medal < bestMedal)
                    bestMedal = medal;
                if (time > RECORD_TIME_MAX)
                    break;
                const int place = gs->getLicenseRecords()->insertTime(licence, test, time);
                if (place < 0)
                    break;
                /* the record's name by its player (player 2's state and pad
                 * in place for player 2's) */
                char name[0x40];
                const int was = better == 1 ? pc_coop_put_player(1) : -1;
                name_entry(name);
                if (was >= 0)
                    pc_coop_put_player(was);
                gs->getLicenseRecords()->insertName(licence, test, name, place);
                {
                    GarageCar codeCar;
                    codeCar.loadCar(car.carCode);
                    RankingCode code;
                    make_ranking_code(code.s, time, &codeCar, courseCode, RANKING_KIND_LICENSE, name);
                    gs->getLicenseRecords()->insertCode(licence, test, &code, place);
                }
                break;
            }

            case QM_REPLAY:
                race->virtual_41(RACE_REPLAY, 1);
                break;

            case QM_OPTION:
                F_0013FE58();
                break;

            case QM_RECORDS: {
                gt2k_menu::RecordsMenuArgLicense recordsArg(licence, test);
                run_records_menu(&recordsArg);
                break;
            }

            case QM_DEMO: {
                /* the demonstration (GT3's: car 0's transmission kept over
                 * it; the run's replay gone with its record) */
                const int transmission = org->entries->cars[0]->transmission;
                org->demonstration = 1;
                load_demo_setting(race, raceName);
                race->virtual_41(RACE_REPLAY, 1);
                org->entries->cars[0]->transmission = transmission;
                menuArgs.setCanReplay(0);
                org->demonstration = 0;
                break;
            }

            case QM_EXIT:
                loop = 0;
                break;

            default:
                /* (the ghost's and the data logger's are not offered) */
                printf("PC: co-op licence test: action %d is not one of a co-op test's\n", action);
                break;
            }
        }

        delete org;
        race->~RaceLicenseCoop();
        free(mem);
    }
    race_end();
    if (resultFlags != 0 && (resultFlags & LICENSE_FLAG_PASSED) != 0)
        license_get_screen(resultLicence);
    if (gs->getLicenseRecords()->isAllGold(licence) != 0 && bestMedal == LICENSE_MEDAL_GOLD)
        pc_coop_prize_cars(raceName, -1);
    printf("PC: co-op licence test: %s left\n", raceName);
    return 1;
}
