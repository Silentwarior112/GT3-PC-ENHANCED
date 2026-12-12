/* race_solitaire_coop.h - PC (2026-12-02, ROADMAP 113, no original): the
 * co-op mode's solitaire races - GT3's one-player races (RaceSolitaire,
 * T139: car 0 the player's, car 1 the ghost) with player 2 in car 1, both
 * players at once in the split screen: the licence test (race_license_coop.h,
 * phase 5), the machine test and the free run (user, 2026-12-02: "Machine
 * Test and Free run support"; their answers that day: each player's own
 * pre-race menu, the better run only into the records, the cars pass through
 * each other).
 *
 * RaceSolitaireCoop<Base, Display> is GT3's race Base with:
 *   - player 2's input: pad 2 (pad slot 0x15), recording into a third
 *     control record buffer (the replay of both), input id 0x101 (car 1);
 *   - the race display of a co-op run, Display: the two players' screens
 *     (RaceSolitaireCoopDisplay: each screen its player's car, their camera
 *     view's target and mount);
 *   - two camera views, view i following car i with player i's pad (none
 *     behind the pre-race menus);
 *   - its render: the two screens in the split screen's layout
 *     (race_split_screens, T137: one above the other, side by side or one
 *     per monitor), then the result board and the pause menu over both (on
 *     each monitor); a replay one screen, unless the replays are split;
 *   - the view behind each player's pre-race menu (RaceCoopViews).
 * coopRun() tells a co-op run from GT3's own race (the licence test's
 * demonstrations).  The two cars pass through each other, as GT3's ghost
 * does: a solitaire race collides its cars with the walls alone, and the two
 * make no pair (no slipstream: race_solitaire_coop_apart, T349); GT3's wall
 * rule, which judges car 0 alone, judges player 2's car too
 * (race_solitaire_coop_judged, T324).  PC (2026-12-11, ROADMAP 155): in the
 * licence test each screen draws the other player's car see-through (as
 * GT3's ghost: race_solitaire_coop_see_through, T131); in the machine test
 * player 2 starts beside player 1 (race_solitaire_coop_start, T317) - GT3
 * puts both cars at the course's first grid place.
 *
 * The machine test and the free run: GT3's (T148 / T142, their conductors
 * T311 / T313) with player 2's car as entry 1 and each player's run their
 * own; the result board waits until both players are in and shows the better
 * run (its car: RaceResultBase::player).  The pause menu's EXIT ends both
 * players' runs (the max speed test, a free run past its first lap) or leaves
 * the race, as GT3's does for its player.  The free run has no ghost in
 * co-op: its conductor's lap and ghost records (car 1 put back to the ghost's
 * lap at each of car 0's laps, the new ghost set up) are left out.
 *
 * The runners: game/app/pc_coop_license.h, pc_coop_trials.h. */
#ifndef GAME_RACE_SOLITAIRE_COOP_H
#define GAME_RACE_SOLITAIRE_COOP_H

#include "game/game.h"
#include "game/race/modes/race_coop.h"                   /* RaceCoopViews */
#include "game/race/modes/T139_race_solitaire.h"         /* RaceSolitaire, RaceSolitaireInformation */
#include "game/race/modes/T142_race_free_run.h"          /* base RaceFreeRun, RaceFreeRunInformation */
#include "game/race/modes/T148_race_machine_test.h"      /* base RaceMachineTest, RaceMachineTestInformation */
#include "game/race/display/T155_race_pod2p_display.h"   /* base RaceSplitDisplayBase */
#include "game/race/display/T143_race_free_run_display.h"    /* RaceFreeRunDisplay */
#include "game/race/core/T413_race_input.h"              /* RaceInput (held by value) */

class GSBuffer;
class RaceBasic;
class RaceOrganization;
class RacePS2Base;
class DynamicsConductor;

/* The players: 0 player 1 (car 0), 1 player 2 (car 1).  The control record
 * buffers of a co-op run: GT3's two (player 1's run; the ghost's / the lap
 * records) and player 2's run. */
enum {
    RACE_SOLITAIRE_COOP_PLAYERS = 2,
    RACE_SOLITAIRE_COOP_RECORDS = 3,
    RACE_SOLITAIRE_COOP_P2_RECORD = 2,
    RACE_SOLITAIRE_COOP_P2_INPUT = 0x101     /* car 1's input id (race_modes_internal.h: INPUT_ID_PLAYER + 1) */
};

/* ======================================================================== */
/* The two screens                                                          */
/* ======================================================================== */

/* The race display of a co-op run: two screens (the split display base's
 * forwarding to the target screen); each frame each screen gets its car
 * (its player's), its camera view's target and mount, then both update. */
class RaceSolitaireCoopDisplayBase : public RaceSplitDisplayBase {
public:
    RaceSolitaireCoopDisplayBase() : race(NULL), target(0) {}
    virtual void virtual_2(f32 dt);

    void setTargetDisplay(int i) { target = i; }

    RacePS2Base *race;                      /* its camera views */
    int target;                             /* the screen the queries and drawTarget go to */
};

template <class Screen>
class RaceSolitaireCoopDisplay : public RaceSolitaireCoopDisplayBase {
public:
    RaceSolitaireCoopDisplay()
    {
        for (int i = RACE_SOLITAIRE_COOP_PLAYERS - 1; i >= 0; i--)
            screens[i].setDisplayNumber(i); /* (the replay camera's view events; a qualifying-type message's car) */
    }
    virtual ~RaceSolitaireCoopDisplay() {}
    virtual RaceDisplay *getDisplay(int i) { return &screens[i]; }
    virtual RaceDisplay *getTargetDisplay() { return &screens[target]; }
    virtual const RaceDisplay *getTargetDisplay() const { return &screens[target]; }

    Screen screens[RACE_SOLITAIRE_COOP_PLAYERS];
};

/* ======================================================================== */
/* The race                                                                 */
/* ======================================================================== */

/* What the engine's hooks and the race state ask of a co-op solitaire race,
 * whatever its GT3 base: one exists at a time (current). */
class RaceSolitaireCoopCore : public RaceCoopViews {
public:
    RaceSolitaireCoopCore();
    virtual ~RaceSolitaireCoopCore();
    /* A co-op run: player 2's car 1 (the licence test's demonstrations are
     * GT3's). */
    virtual int coopRun() const = 0;
    virtual const DynamicsConductor *coopConductor() const = 0;
    /* PC (2026-12-11, ROADMAP 155, user: "Licence tests need the other
     * player's car semi-transparent so they don't block the view"): each
     * screen draws the other player's car see-through
     * (race_solitaire_coop_see_through) - the licence test's co-op run. */
    virtual int coopSeeThrough() const { return 0; }
    /* PC (2026-12-11, ROADMAP 155, user: "Machine test: Player 2 should be
     * offset side by side"): player 2's car starts beside player 1's
     * (race_solitaire_coop_start) - the machine test. */
    virtual int coopSideBySide() const { return 0; }

    static RaceSolitaireCoopCore *current();
};

/* The parts every co-op solitaire race shares (race_solitaire_coop.cpp):
 * player 2's input set up (pad slot 0x15, buffer 2, port 1); the two camera
 * views of a co-op run; player 2's record full posted (a live run); the
 * render of a co-op run; the overlays of the screen being drawn. */
void race_solitaire_coop_attach(RaceInput *p2);
void race_solitaire_coop_views(RacePS2Base *race, RaceInput *p2);
void race_solitaire_coop_frame(RacePS2Base *race, RaceInput *p2);
void race_solitaire_coop_render(RaceBasic *race, RaceSolitaireCoopDisplayBase *display, GSBuffer &buf);
void race_solitaire_coop_overlays(RaceSolitaireCoopDisplayBase *display, GSBuffer *buf);

template <class Base, class Display>
class RaceSolitaireCoop : public Base, public RaceSolitaireCoopCore {
public:
    RaceSolitaireCoop() { setup(); }
    template <class A>
    explicit RaceSolitaireCoop(A arg) : Base(arg) { setup(); }
    virtual ~RaceSolitaireCoop() { p2Input.detach(); }

    virtual void render(GSBuffer &buf)
    {
        if (coopRun())
            race_solitaire_coop_render(this, &coopDisplay, buf);
        else
            Base::render(buf);
    }
    /* The race display (a co-op run: the two screens; else GT3's), GT3's
     * start, then a co-op run's two camera views. */
    virtual void virtual_8(int replay)
    {
        if (coopRun()) {
            race_coop_split_take();         /* PC (2026-12-11, ROADMAP 156: race_coop.h) */
            this->setRaceDisplay(&coopDisplay);
        } else {
            this->setRaceDisplay(&this->display);
        }
        Base::virtual_8(replay);
        if (coopRun())
            race_solitaire_coop_views(this, &p2Input);
    }
    /* Player 2's input records (a race) or plays its record (a replay),
     * before the cars take their inputs; then GT3's. */
    virtual void virtual_9()
    {
        p2Input.setReplayMode(this->replayMode);
        Base::virtual_9();
    }
    /* Input id 0x101 (car 1): player 2's in a co-op run. */
    virtual RaceInput *virtual_26(int id)
    {
        if (id == RACE_SOLITAIRE_COOP_P2_INPUT && coopRun())
            return &p2Input;
        return Base::virtual_26(id);
    }
    virtual void virtual_28(float dt)
    {
        Base::virtual_28(dt);
        if (coopRun())
            race_solitaire_coop_frame(this, &p2Input);
    }
    /* A co-op run: the screen being drawn (its display); else GT3's. */
    virtual void virtual_45(GSBuffer *buf)
    {
        if (coopRun())
            race_solitaire_coop_overlays(&coopDisplay, buf);
        else
            Base::virtual_45(buf);
    }
    virtual void menuView(int player)
    {
        if (!coopRun() || player < 0 || player >= RACE_SOLITAIRE_COOP_PLAYERS)
            return;
        this->camera.setCurrentView(player);
        coopDisplay.setTargetDisplay(player);
    }
    virtual int coopRun() const { return 1; }
    virtual const DynamicsConductor *coopConductor() const { return this->dc; }

    RaceInput p2Input;                      /* player 2's pad (car 1) */
    Display   coopDisplay;

private:
    void setup()
    {
        race_solitaire_coop_attach(&p2Input);
        coopDisplay.race = this;
    }
};

/* dc_car_pairs (T349): a co-op solitaire race's two cars make no pair (they
 * pass through each other, as GT3's ghost, whose missing controller keeps it
 * out of the pairs). */
int  race_solitaire_coop_apart(const DynamicsConductor *dc);
/* The solitaire races' wall rule (DynamicsConductor::F_001DA130, T324)
 * judges car 0 alone - GT3's second car is a ghost: car `car' is a co-op
 * run's player 2 (car 1), judged as car 0. */
int  race_solitaire_coop_judged(const DynamicsConductor *dc, int car);
/* PC (2026-12-11, ROADMAP 155): RacePS2Base::drawCars (T131), a car shown in
 * full - drawn as GT3's ghost instead (at half strength): `car' is a
 * player's car of a co-op run that draws the other player's see-through
 * (coopSeeThrough) and not the view's target - on each screen the other
 * player's car, in its mirror too; in a replay's one view the car the camera
 * does not follow.  RACE_SOLITAIRE_COOP_SEE_LAST: after the other cars, as
 * T131 draws GT3's ghosts (whatever is drawn after a half-strength car loses
 * its parts behind it; the two cars are often one inside the other, at a
 * licence test's start always).  RACE_SOLITAIRE_COOP_SEE_IN_ORDER: more than
 * RACE_SOLITAIRE_COOP_SEE_APART m farther from the eye than the view's car
 * (RaceEntryCar::distance, sortByDistance's) - in the far-to-near order,
 * before it, so the view's car's glass shows it (drawn last it was hidden
 * there).  0: drawn as GT3 draws it.  As GT3's ghost it has no reflection on
 * the road (drawCarReflections / drawLampReflections leave it out too).
 * Drawing alone: the car's sound, its dot on the map and the cameras'
 * choice stay a full car's. */
enum {
    RACE_SOLITAIRE_COOP_SEE_LAST = 1,
    RACE_SOLITAIRE_COOP_SEE_IN_ORDER = 2
};
#define RACE_SOLITAIRE_COOP_SEE_APART 6.0f      /* m: a car's length and more, the two cannot overlap */
int  race_solitaire_coop_see_through(const DynamicsConductor *dc, const RaceEntryCar *car,
                                     const RaceEntryCar *target);
/* PC (2026-12-11, ROADMAP 155): DynamicsConductor::initialize (T317), after
 * car `car's grid start (pos, *yaw: pc_grid_start's) - in a co-op run that
 * starts the players side by side (coopSideBySide), player 2's car (car 1;
 * GT3's place is player 1's: grid place 0 for both) moved level with player
 * 1's, a lane across (pc_grid_beside, pc_race_cars.h: 3 m between their
 * middles, on the side of +across (cos, sin) - player 1's right - when that
 * place is on the road with no wall, else on the left; neither clear: where
 * GT3 puts it).  The race's replay starts the same (the same race class). */
void race_solitaire_coop_start(DynamicsConductor *dc, RaceOrganization *org, int car, f32 pos[3], f32 *yaw);
/* A max speed run's car moved: its top speed above this (GT3's test,
 * RaceMachineTest::onExit) */
#define RACE_SOLITAIRE_COOP_MOVED 1.0f
/* The better of the two players' runs, the result board's and the records':
 * values[p] each player's (with[p]: they have one), lower: the smaller is
 * better; player 1's on a tie.  -1: neither has one. */
int  race_solitaire_coop_better(const f32 values[RACE_SOLITAIRE_COOP_PLAYERS],
                                const int with[RACE_SOLITAIRE_COOP_PLAYERS], int lower);

/* ======================================================================== */
/* The machine test                                                         */
/* ======================================================================== */

/* Entry 1 is player 2's car (GT3's: the test car, input id 0x100 + n). */
class RaceMachineTestCoopInformation : public RaceMachineTestInformation {
public:
    virtual void setupEntry(RaceEntryCar *entry);

    CarEquipments car2;                     /* player 2's car */
};

/* GT3's machine test conductor (its finish line ends any car's run); car 1
 * is player 2's: a car with a controller. */
class DynamicsConductorMachineTestCoop : public DynamicsConductorMachineTest {
public:
    virtual void getEachEntrantInfo_(int car, int *tyreFlag, int *transMode, int *driver, int *noController);
};

class RaceMachineTestCoop : public RaceSolitaireCoop<RaceMachineTest, RaceSolitaireCoopDisplay<RaceDisplay> > {
public:
    typedef RaceSolitaireCoop<RaceMachineTest, RaceSolitaireCoopDisplay<RaceDisplay> > Coop;

    explicit RaceMachineTestCoop(int kind);
    virtual ~RaceMachineTestCoop();
    /* The base's; a run: the result board waits for both players. */
    virtual void virtual_8(int replay);
    virtual const char *virtual_24();       /* "RaceMachineTestCoop" */
    /* The base's; a run: once both players are in, the result board with the
     * better run (the faster line time, the higher top speed). */
    virtual void virtual_28(float dt);
    /* The pause menu (as RaceMachineTest's), its EXIT both players'
     * (coopExit). */
    virtual void virtual_30();
    /* PC (2026-12-11, ROADMAP 155): player 2 starts beside player 1. */
    virtual int coopSideBySide() const { return 1; }

    /* GT3's onExit for both: in the max speed test, once, outside replays,
     * when a player has moved, both runs end here with their top speeds;
     * else the race is left. */
    void coopExit();

    DynamicsConductorMachineTestCoop dcCoop;    /* RaceBase::dc (RaceMachineTest's dcMachineTest unused) */
    int boardShown;                         /* the result board has its run */
};

/* ======================================================================== */
/* The free run                                                             */
/* ======================================================================== */

/* Entry 1 is player 2's car, input id 0x101 (GT3's: the ghost, the first
 * car's equipments, input id 1). */
class RaceFreeRunCoopInformation : public RaceFreeRunInformation {
public:
    virtual void setupEntry(RaceEntryCar *entry);

    CarEquipments car2;                     /* player 2's car */
};

/* GT3's free run conductor without its ghost: car 1 is player 2's (a car
 * with a controller); each player's car is handed over at its own start
 * (the countdown or the line), as GT3's car 0; the laps are timed as GT3's,
 * without car 0's lap record (the ghost's source) or the ghost car put back
 * to its lap. */
class DynamicsConductorFreeRunCoop : public DynamicsConductorFreeRun {
public:
    virtual void getEachEntrantInfo_(int car, int *tyreFlag, int *transMode, int *driver, int *noController);
    virtual void virtual_12();
    virtual void virtual_16(int car, u32 ms, int frac50, f32 t);
    virtual void virtual_17(int car, int lap, u32 raw, u32 ms, u32 split, int frac50, f32 t);
};

class RaceFreeRunCoop : public RaceSolitaireCoop<RaceFreeRun, RaceSolitaireCoopDisplay<RaceFreeRunDisplay> > {
public:
    typedef RaceSolitaireCoop<RaceFreeRun, RaceSolitaireCoopDisplay<RaceFreeRunDisplay> > Coop;

    explicit RaceFreeRunCoop(const char *course);
    virtual ~RaceFreeRunCoop();
    /* The base's; a run: the result board waits for both players. */
    virtual void virtual_8(int replay);
    virtual const char *virtual_24();       /* "RaceFreeRunCoop" */
    /* The base's; a run: once both players are in (EXIT), the result board
     * with the better best lap. */
    virtual void virtual_28(float dt);
    /* The pause menu (as RaceFreeRun's), its EXIT both players' (coopExit). */
    virtual void virtual_30();

    /* GT3's onExit for both: once, outside replays, when a player is past
     * their first lap, both sessions end here; else the race is left. */
    void coopExit();

    DynamicsConductorFreeRunCoop dcCoop;    /* RaceBase::dc (RaceFreeRun's dcFreeRun unused) */
    int boardShown;
};

/* The co-op solitaire race while one exists (NULL: none) - tests. */
RaceMachineTestCoop *race_machine_test_coop_current(void);
RaceFreeRunCoop *race_free_run_coop_current(void);

#endif /* GAME_RACE_SOLITAIRE_COOP_H */
