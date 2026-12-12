/* race_license_coop.cpp - the co-op mode's licence test (race_license_coop.h).
 * No original: new PC code (2026-12-01, ROADMAP 113 phase 5), on GT3's
 * licence test (T144, T147, T312, T352).  The split screen's parts (player
 * 2's input, the screens' frame, the render, the cars apart): the co-op
 * solitaire races', race_solitaire_coop.cpp (2026-12-02). */
#include "types.h"
#include "libc.h"                                   /* printf */
#include <stddef.h>

#include "game/race/core/T153_race_course.h"        /* (UnitArena<64>, as the other race classes' files) */
#include "game/race/display/T154_race_display.h"    /* the race displays */
#include "game/race/modes/race_license_coop.h"
#include "game/race/core/T122_race_event_queue.h"   /* RACE_EVENT_LICENSE_FAILED, _END, _RECORD_FULL */
#include "game/race/core/T125_race_organization.h"  /* RaceOrganization (result, eventQueue, demonstration) */
#include "game/race/core/T129_race_base.h"          /* RACE_LIVE */

namespace {

RaceLicenseCoop *g_current;                         /* (race_license_coop_current) */

/* Car `car''s failures taken off the queue: 1 if there was one (GT3's
 * licence display takes the first failure whatever its car, and a failure
 * nobody took ends the race: RaceBase::update) */
int take_failures(RaceEventQueue *q, int car)
{
    int taken = 0;
    for (int i = 0; i < q->count;) {
        if (q->events[i].type == RACE_EVENT_LICENSE_FAILED && q->events[i].arg == car) {
            q->remove(i);
            taken = 1;
        } else {
            i++;
        }
    }
    return taken;
}

} // namespace

/* ======================================================================== */
/* The conductor                                                            */
/* ======================================================================== */

DynamicsConductorLicenseCoop::DynamicsConductorLicenseCoop()
{
    p2Result.reset();
    kept.reset();
    failed[0] = failed[1] = 0;
}

void DynamicsConductorLicenseCoop::initialize(int mode)
{
    DynamicsConductorLicense::initialize(mode);
    p2Result = org->result;
    failed[0] = failed[1] = 0;
}

/* Car 1's judgement: player 2's result in the organization's place (GT3's
 * judging, T352, writes org->result) */
void DynamicsConductorLicenseCoop::judgeBegin(int car)
{
    if (car != 1)
        return;
    kept = org->result;
    org->result = p2Result;
}

void DynamicsConductorLicenseCoop::judgeEnd(int car)
{
    if (car == 1) {
        p2Result = org->result;
        org->result = kept;
    }
    if (car < RACE_LICENSE_COOP_PLAYERS && org->demonstration == 0 && take_failures(&org->eventQueue, car) != 0) {
        failed[car] = 1;
        printf("PC: co-op licence test: player %d failed\n", car + 1);
    }
}

void DynamicsConductorLicenseCoop::virtual_13()
{
    /* DynamicsConductorLicense::virtual_13, each car as its player's */
    for (int i = 0; i < carCount; i++) {
        judgeBegin(i);
        licenseCheckStop(getCar(i));
        judgeEnd(i);
    }
    DynamicsConductor::virtual_13();
}

void DynamicsConductorLicenseCoop::virtual_17(int car, int lap, u32 raw, u32 ms, u32 split, int frac50, f32 t)
{
    judgeBegin(car);
    DynamicsConductorLicense::virtual_17(car, lap, raw, ms, split, frac50, t);
    judgeEnd(car);
}

int DynamicsConductorLicenseCoop::virtual_18(int car, int lap, u32 raw, u32 ms, u32 split)
{
    judgeBegin(car);
    const int r = DynamicsConductorLicense::virtual_18(car, lap, raw, ms, split);
    judgeEnd(car);
    return r;
}

void DynamicsConductorLicenseCoop::getEachEntrantInfo_(int car, int *tyreFlag, int *transMode, int *driver,
                                                       int *noController)
{
    DynamicsConductorLicense::getEachEntrantInfo_(car, tyreFlag, transMode, driver, noController);
    if (car == 1 && org->demonstration == 0)
        *noController = 0;                  /* (GT3's ghost has none) */
}

RaceResult *DynamicsConductorLicenseCoop::result(int player)
{
    return player == 1 ? &p2Result : &org->result;
}

int DynamicsConductorLicenseCoop::takeFailure(int player)
{
    const int f = failed[player];
    failed[player] = 0;
    return f;
}

/* ======================================================================== */
/* The screens                                                              */
/* ======================================================================== */

void RaceLicenseCoopScreen::virtual_2(f32 dt)
{
    if (done()) {
        /* held: the race display alone (GT3's phases 5 and 6 end the race,
         * which waits for the other player here) */
        RaceDisplay::virtual_2(dt);
        return;
    }
    if (phase[0] == 0 && dcCoop->takeFailure(player) != 0)
        setPhase(0, 3);                     /* (GT3's takes the failure event: the conductor took it for this player) */
    RaceResult *mine = dcCoop->result(player);
    const RaceResult kept = org->result;
    org->result = *mine;
    RaceLicenseDisplay::virtual_2(dt);
    org->result = kept;
}

void RaceLicenseCoopScreen::virtual_16(RaceOrganization *organization, int car, int myCar)
{
    if (car == player)
        RaceLicenseDisplay::virtual_16(organization, car, myCar);
}

/* ======================================================================== */
/* The race display of a co-op run                                          */
/* ======================================================================== */

RaceLicenseCoopDisplay::RaceLicenseCoopDisplay()
    : ended(0)
{
    for (int i = RACE_LICENSE_COOP_PLAYERS - 1; i >= 0; i--)
        screens[i].player = i;
}

RaceLicenseCoopDisplay::~RaceLicenseCoopDisplay()
{
}

void RaceLicenseCoopDisplay::virtual_0(RaceOrganization *org, int raceMode, int replay)
{
    RaceSolitaireCoopDisplayBase::virtual_0(org, raceMode, replay);
    ended = 0;
}

void RaceLicenseCoopDisplay::virtual_2(f32 dt)
{
    RaceSolitaireCoopDisplayBase::virtual_2(dt);    /* (each screen's car, view and mount; their frame) */
    if (ended != 0)
        return;
    for (int i = 0; i < RACE_LICENSE_COOP_PLAYERS; i++)
        if (!screens[i].done())
            return;
    screens[0].getOrganization()->eventQueue.post(RACE_EVENT_END, 0, 0);
    ended = 1;
    printf("PC: co-op licence test: both players judged: the race ends\n");
}

/* ======================================================================== */
/* The race                                                                 */
/* ======================================================================== */

RaceLicenseCoop::RaceLicenseCoop()
{
    dc = &dcCoop;
    for (int i = 0; i < RACE_LICENSE_COOP_PLAYERS; i++)
        coopDisplay.screens[i].dcCoop = &dcCoop;
    coopDisplay.screens[0].setInput(&input0);  /* (each sequence's skip button: its player's pad) */
    coopDisplay.screens[1].setInput(&p2Input);
    g_current = this;
}

RaceLicenseCoop::~RaceLicenseCoop()
{
    if (g_current == this)
        g_current = NULL;
}

int RaceLicenseCoop::coopRun() const
{
    return org != NULL && org->demonstration == 0;
}

const char *RaceLicenseCoop::virtual_24()
{
    return "RaceLicenseCoop";
}

RaceLicenseCoop *race_license_coop_current(void)
{
    return g_current;
}
