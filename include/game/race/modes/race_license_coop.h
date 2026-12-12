/* race_license_coop.h - PC (2026-12-01, ROADMAP 113 phase 5, no original):
 * the co-op mode's licence test - both players run the test at once in the
 * split screen (docs/coop.md "Licence tests"; the user's spec there
 * verbatim: "License Tests: Both players run the test simultaneously in
 * splitscreen, and whose attempt has the better time is the one that gets
 * used").
 *
 * GT3's licence test (RaceLicense, T144) with player 2 in its second car.
 * GT3's licence race has one car; a ghost is a second, car 1, without a
 * controller (RaceOrganization::setupGhost).  Here car 1 is player 2's from
 * the start (the runner gives the race two entries): the test's car, input
 * id 0x101 (RaceMachineTestInformation's), pad 2 (an input of its own,
 * recorded into a third control record buffer for the replay).  The two
 * cars pass through each other, as the ghost does (user, 2026-11-30): a
 * licence test collides each car with the walls alone, and the two make no
 * pair (no slipstream: race_solitaire_coop_apart, T349).  Each player is
 * judged on their own - their result, their failure (GT3's wall rule judges
 * car 0 alone: player 2's car too, race_solitaire_coop_judged, T324), their
 * pass or fail sequence in their screen - and the race ends once both
 * sequences are over.
 * The ghost and the data logger are off in co-op (car 1 is player 2's).
 *
 * The demonstrations (org->demonstration: the race behind the licence menu,
 * DEMONSTRATION) are GT3's licence race: car 1 GT3's car without a
 * controller or an input (not drawn, silent: as a ghost's car with no
 * ghost), one view, GT3's display.
 *
 * PC (2026-12-02): the split screen's parts - player 2's input, the two
 * screens, the render, the cars apart - are the co-op solitaire races'
 * (race_solitaire_coop.h), shared with the machine test and the free run.
 *
 * The runner (GT3's licence menu, player 1's alone; the results):
 * game/app/pc_coop_license.h. */
#ifndef GAME_RACE_LICENSE_COOP_H
#define GAME_RACE_LICENSE_COOP_H

#include "game/game.h"
#include "game/race/modes/T144_race_license.h"           /* base RaceLicense; RaceLicenseDisplay, DynamicsConductorLicense */
#include "game/race/modes/race_solitaire_coop.h"         /* RaceSolitaireCoop, RaceSolitaireCoopDisplay */
#include "game/race/core/T125_race_organization.h"       /* RaceResult (held by value) */

class GSBuffer;
class RaceOrganization;
class RacePS2Base;
class DynamicsConductor;

/* The players and the control record buffers (race_solitaire_coop.h's). */
enum {
    RACE_LICENSE_COOP_PLAYERS = RACE_SOLITAIRE_COOP_PLAYERS,
    RACE_LICENSE_COOP_RECORDS = RACE_SOLITAIRE_COOP_RECORDS,
    RACE_LICENSE_COOP_P2_RECORD = RACE_SOLITAIRE_COOP_P2_RECORD
};

/* The conductor: GT3's licence conductor.  GT3's judging (T352) writes the
 * organization's one result and posts a failure that the licence display
 * takes whatever its car: here player 2's judgement runs with their result
 * in the organization's place, and each player's failures are taken off the
 * event queue for their own screen (a co-op run; a demonstration posts
 * none). */
class DynamicsConductorLicenseCoop : public DynamicsConductorLicense {
public:
    DynamicsConductorLicenseCoop();
    /* The base's (the organization's result reset); player 2's the same, no
     * failure yet. */
    virtual void initialize(int mode);
    /* GT3's checks of every car (licenseCheckStop), each as its player's;
     * then the base's clock. */
    virtual void virtual_13();
    /* GT3's, as car `car''s player. */
    virtual void virtual_17(int car, int lap, u32 raw, u32 ms, u32 split, int frac50, f32 t);
    virtual int  virtual_18(int car, int lap, u32 raw, u32 ms, u32 split);
    /* GT3's (getEntrantInfoTrial); outside a demonstration car 1 is player
     * 2's: a car with a controller. */
    virtual void getEachEntrantInfo_(int car, int *tyreFlag, int *transMode, int *driver, int *noController);

    /* Player p's result (player 1's is the organization's). */
    RaceResult *result(int player);
    /* Player p failed since the last call (their screen's: 1 once). */
    int takeFailure(int player);

    RaceResult p2Result;                    /* player 2's, as GT3 keeps the organization's */

private:
    void judgeBegin(int car);
    void judgeEnd(int car);

    RaceResult kept;                        /* the organization's result during player 2's judgement */
    int failed[RACE_LICENSE_COOP_PLAYERS];
};

/* One player's screen: GT3's licence display for that player - their
 * result in the organization's place while it runs, their failure (the
 * conductor's), their goals.  At its end (GT3's phase 5, where its display
 * ends the race) it holds, the race display going on, until the race's
 * display ends the race. */
class RaceLicenseCoopScreen : public RaceLicenseDisplay {
public:
    RaceLicenseCoopScreen() : player(0), dcCoop(NULL) {}
    virtual void virtual_2(f32 dt);
    /* A goal: GT3's for this player's car only (in a replay: the finish's
     * music, the time limit stopped). */
    virtual void virtual_16(RaceOrganization *org, int car, int myCar);

    /* The pass or fail sequence is over. */
    int done() const { return phase[0] >= 5; }

    int player;
    DynamicsConductorLicenseCoop *dcCoop;
};

/* The race display of a co-op run: the two players' screens (the co-op
 * solitaire races'); once both sequences are over, the end of the race, once
 * (as the Pod 2P race's display ends its race). */
class RaceLicenseCoopDisplay : public RaceSolitaireCoopDisplay<RaceLicenseCoopScreen> {
public:
    RaceLicenseCoopDisplay();
    virtual ~RaceLicenseCoopDisplay();
    /* Both screens' set-up; not ended. */
    virtual void virtual_0(RaceOrganization *org, int raceMode, int replay);
    /* The screens' frame, then the end once both are over. */
    virtual void virtual_2(f32 dt);

    int ended;                              /* the end of the race is posted */
};

/* The co-op licence test: a co-op solitaire race on GT3's licence test (a
 * co-op run: the two screens, two camera views, player 2's pad; a
 * demonstration: GT3's).  Not a registered race class (its replay is not
 * saved).  Lives in the heap (a licence race plus a second conductor and two
 * displays). */
class RaceLicenseCoop : public RaceSolitaireCoop<RaceLicense, RaceLicenseCoopDisplay> {
public:
    RaceLicenseCoop();
    virtual ~RaceLicenseCoop();
    virtual const char *virtual_24();       /* "RaceLicenseCoop" */

    /* A co-op run or its replay (not a demonstration). */
    virtual int coopRun() const;
    /* PC (2026-12-11, ROADMAP 155, user: "Licence tests need the other
     * player's car semi-transparent so they don't block the view"): a co-op
     * run (coopRun) draws each screen's other player's car see-through. */
    virtual int coopSeeThrough() const { return coopRun(); }

    DynamicsConductorLicenseCoop dcCoop;    /* RaceBase::dc (RaceLicense's dcLicense unused) */
};

/* The co-op licence test while one exists (NULL: none) - for the test
 * harnesses. */
RaceLicenseCoop *race_license_coop_current(void);

#endif /* GAME_RACE_LICENSE_COOP_H */
