/* T123_race_setup.cpp - the race object pool and the RaceOrganization
 * factory (0x00179878..0x00179B78).
 *
 * g_002B3BF0 is a pdistd::Allocator; game_init gives it its memory
 * (race_pool_assign) and the race classes' operator new / delete use it.
 * race_organization_create turns a RaceInformation into a ready
 * RaceOrganization: course, race database, entries, options, codes, time
 * limit and the cars.
 */
/* Retail's .rodata (0x00327440..0x00327461, no code reference): "bad_alloc"
 * (<new>'s inline what(), written when the header is read) and the type
 * name of UnitArena<64> only. */
// DATA_START 0x00327440
#include <new>
#define GAME_T153_EMITS_TYPEINFO            /* UnitArena<64>'s type name */
#include "game/race/core/T153_race_course.h"          /* RaceCourse (new RaceCourse) */
#include "game/race/core/T123_race_setup.h"           /* T530 pdistd::Allocator */
#include "game/race/core/T121_race_entry.h"           /* RaceEntryBase, RaceEntryCar */
#include "game/race/core/T124_race_information.h"     /* RaceInformation; T484 RaceDataBase, T115 RaceOption */
#include "game/race/core/T125_race_organization.h"    /* RaceOrganization (race_organization_create, the set-up slots) */
#include "game/app/pc_course_scale.h"                 /* PC: pc_course_scale_bind */
#include "game/app/pc_course_pick.h"                  /* PC: pc_course_force, pc_race_run_bind */
#include "game/app/pc_car_tuning.h"                   /* PC: pc_car_tuning_bind */
#include "game/app/pc_rev_cut.h"                      /* PC (2026-11-08): pc_rev_cut_bind */
#include "game/app/pc_shift.h"                        /* PC (2026-11-08): pc_shift_bind */
#include "game/app/pc_tyre_wear.h"                    /* PC (2026-11-28): pc_tyre_wear_bind */
#include "game/app/pc_race_cars.h"                    /* PC: pc_race_cars (the cars of a race) */
#include "game/app/pc_split_battle.h"                 /* PC (2026-11-30): pc_split_bots_cars (the 2-player battle's computer cars) */
#include "game/race/core/T152_race_gtmode_information.h"  /* PC: RaceGTmodeInformation */
#include "game/race/modes/T133_race_single_player.h"  /* PC: RaceSinglePlayerInformation */
#include "game/race/modes/T135_race_arcade_demo.h"    /* PC: RaceArcadeDemoInformation */
#include "game/race/modes/T151_race_championship.h"   /* PC: RaceChampionshipInformation (pcChosenCars) */
#include "game/race/modes/race_coop.h"                /* PC (2026-12-01, ROADMAP 113): race_coop_cars */

/* The race object pool (.data 0x002B3BF0, 0x18 bytes: a public object with a
 * constructor, zero in the file).  egcs generates its static initialiser
 * and destructor, named after the unit's first global, g_002B3BF0, and
 * emits them at the end of the unit, the destructor first.  (The markers
 * sit at the lines egcs gives the two functions in its stabs: the
 * initialiser's is this definition, the destructor's the end of the file;
 * tools/funcmap.py maps functions to markers by line.) */
// FUNC 0x00179B50 race_pool_static_ctor (_GLOBAL_$I$g_002B3BF0)
//   The .ctors entry (0x0028F0E4): pdistd::Allocator::Allocator(0).
pdistd::Allocator g_002B3BF0(0);            /* 0x002B3BF0 */

// FUNC 0x00179878 race_pool_assign
//   Caller: game_init (T007).  Returns what pdistd::Allocator::assign
//   returns (the previous arena).
void *race_pool_assign(void *base, u32 size)
{
    return g_002B3BF0.assign(base, size);
}

// FUNC 0x001798A0 race_organization_create
//   13 callers (the race set-up of every mode).  The new-expressions give
//   their memory back when a constructor throws (RaceCourse::operator
//   delete(p, 0x14), operator delete, RaceOrganization::operator delete(p,
//   0x8C8)).  A refused entry (addEntry -1) is deleted (virtual destructor).
RaceOrganization *race_organization_create(RaceInformation *info)
{
    pc_course_force(info);                  /* PC: [Debug] CourseForcer: a race entered on the forced course */
    RaceCourse *course = new RaceCourse;    /* RaceCourse::operator new(0x14) */
    RaceDataBase *db = new RaceDataBase;    /* operator new(0x28) */
    /* implicit: operator new, operator delete (new RaceDataBase and the
     * landing pads) */
    RaceEntryBase *entries = info->createEntries();
    RaceOrganization *org = new RaceOrganization;   /* RaceOrganization::operator new(0x8C8) */

    org->setRaceDB(db);
    org->option = info->option;
    org->setEntries(entries);
    org->setCourse(course);
    org->setRaceCode(info->getRaceCode());
    org->setCourseCode(info->getCourseCode());
    org->timeLimit = info->getTimeLimit();
    int n = info->getEntryCount();
    /* PC: a race with opponents (the GT mode's, the arcade's: not the
     * attract mode's demos) runs [Game] RaceCars' cars when it would run 6
     * (or fewer: up to its own count, past it with RaceCarsOverride;
     * RaceCarsMode=custom; game/app/pc_race_cars.h) */
    /* PC (2026-11-30, user: "Previews ignore force car count"): the GT
     * mode's preview of a race is a demo by its class, but shows the race
     * as entering it gives it (pc_race_is_preview, pc_course_pick.h) */
    if ((dynamic_cast<RaceGTmodeInformation *>(info) != NULL ||
         dynamic_cast<RaceSinglePlayerInformation *>(info) != NULL) &&
        (dynamic_cast<RaceArcadeDemoInformation *>(info) == NULL || pc_race_is_preview(info))) {
        /* PC (2026-12-03, user: "let NumEntries raise the count as well as
         * lower it"): the event's own count past GT3's 6 (pc_event_cars) */
        n = pc_event_cars(info, n);
        const int own = n;
        RaceChampionshipInformation *champ = dynamic_cast<RaceChampionshipInformation *>(info);
        const int chosen = champ != NULL ? champ->pcChosenCars() : 0;
        n = chosen > 0 ? chosen : pc_race_cars(n);  /* (a championship keeps the cars it drew) */
        if (n != own)
            printf("PC: race cars: %d (the race's own %d%s)\n", n, own, chosen > 0 ? "; the championship's" : "");
    }
    /* PC (2026-11-30, user: "Splitscreen with bots"): the 2-player battle
     * with computer cars - its two entries and theirs (game/app/pc_split_
     * battle.h; any other information: n) */
    n = pc_split_bots_cars(info, n);
    /* PC (2026-12-01, ROADMAP 113 phase 4): a co-op race - player 2 in a
     * computer car's place, added to a race of 2 (game/race/modes/
     * race_coop.h; any other information: n) */
    n = race_coop_cars(info, n);
    for (int i = 0; i < n; i++) {           /* (loop.c reverses it: bnel at the bottom) */
        RaceEntryCar *car = entries->createEntry();
        if (org->entries->addEntry(car) != -1)
            info->setupEntry(car);
        else if (car != 0)
            delete car;
    }
    pc_course_scale_bind(course, NULL);     /* PC: the settings' course scale (a saved race's: T149) */
    pc_race_run_bind(org, info);            /* PC: the forcers' / the randomizer's laps and time (a saved race's: T149) */
    pc_car_tuning_bind(org, info);          /* PC: the car multipliers (a saved race's: T149) */
    pc_rev_cut_bind(org, info);             /* PC (2026-11-08): the rev limiter (a saved race's: T149) */
    pc_shift_bind(org, info);               /* PC (2026-11-08): the gear shifts (a saved race's: T149) */
    pc_tyre_wear_bind(org);                 /* PC (2026-11-28): the tyre wear GT3's (a race saved before: T149) */
    pc_split_battle_bind(org);              /* PC (2026-11-30): no saved 2-player battle's start / end (one loaded: T149) */
    info->setupOrganization(org);
    org->updateColorIndices();              /* F_0017A900 */
    return org;
}

/* Compiler-generated: egcs's static destructor of the pool (its initialiser:
 * see g_002B3BF0 above). */
// FUNC 0x00179B28 race_pool_static_dtor (_GLOBAL_$D$g_002B3BF0)
//   The .dtors entry (0x0028F20C): pdistd::Allocator::~Allocator (flags 2).
/* implicit: ~Allocator (the static destructor of g_002B3BF0) */
