/* race_solitaire_coop.cpp - the co-op mode's solitaire races
 * (race_solitaire_coop.h): the parts every one shares, the machine test and
 * the free run.  No original: new PC code (2026-12-02, ROADMAP 113), on
 * GT3's solitaire races (T139, T142, T148; their conductors T311, T313).  The
 * licence test's own parts: race_license_coop.cpp. */
#include "types.h"
#include "libc.h"                                   /* printf */
#include <stddef.h>

#include "game/race/core/T153_race_course.h"        /* (UnitArena<64>, as the other race classes' files) */
#include "game/race/display/T154_race_display.h"    /* RaceDisplay (ackReplayRecorded, setFinishDisplay) */
#include "game/race/modes/race_solitaire_coop.h"
#include "game/race/modes/T137_race_split_battle.h" /* race_split_screens */
#include "game/race/core/T121_race_entry.h"         /* RaceEntryBase, RaceEntryCar, RaceEntryInformation */
#include "game/race/core/T122_race_event_queue.h"   /* RACE_EVENT_GOAL, _START, _RECORD_FULL */
#include "game/race/core/T125_race_organization.h"  /* RaceOrganization */
#include "game/race/core/T128_race_lap_record.h"    /* RACE_TIME_INVALID */
#include "game/race/core/T129_race_base.h"          /* RACE_LIVE, RACE_REPLAY, RACE_END_* */
#include "game/race/core/T132_race_basic.h"         /* RaceBasic (subDisplay, pauseMenu) */
#include "game/race/pause/T168_pause_base.h"        /* PAUSE_RESULT_* */
#include "game/menu/race_menu/T197_race_menu_page.h"    /* race_menu_begin_draw / _end_draw (the records board) */
#include "game/race/modes/race_modes_internal.h"    /* PAD_SLOT_PLAYER */
#include "game/race/dynamics/T303_race_time_events.h"   /* car_best_lap, dc_post_lap_diff, dc_post_lap_time */
#include "game/car/physics/T302_car_state.h"        /* RaceCarState, car_finish, car_lap_display, CAR_FINISH_* */
#include "game/car/physics/T330_dyn_car_init.h"     /* DynCar_clearFaults */
#include "game/car/physics/T341_gear_mode.h"        /* car_mode_driver, car_mode_computer */
#include "game/camera/T377_camera_target_info.h"    /* CameraTargetInfo::setCar */
#include "game/camera/T383_camera_manager.h"        /* CameraManager */
#include "game/menu/records/T116_race_result_base.h"    /* RaceResultBase (render, player) */
#include "game/save/T415_machine_test_records.h"    /* MACHINE_TEST_MAX_SPEED */
#include "game/save/T429_game_status.h"             /* getGameStatus */
#include "game/save/T428_game_options.h"            /* GameOptions::replaySplit */
#include "engine/gfx/T514_gs_buffer.h"              /* GSBuffer */
#include "game/app/pc_aspect.h"                     /* pc_hud_region (two monitors) */
#include "game/app/pc_debugcam.h"                   /* pc_debugcam_on */
#include "game/app/pc_race_cars.h"                  /* pc_grid_start, pc_grid_beside (ROADMAP 155) */
#include <math.h>                                   /* sqrtf */

namespace {

/* GT3's record mode of a whole buffer (RaceSolitaire's input0, the battle's
 * inputs) */
enum { RECORD_MODE_WHOLE_BUFFER = 0 };

RaceSolitaireCoopCore *g_core;                      /* (RaceSolitaireCoopCore::current) */
RaceMachineTestCoop *g_machineTest;
RaceFreeRunCoop *g_freeRun;
RaceSolitaireCoopDisplayBase *g_drawn;              /* race_split_screens' target: the screens being drawn */

void screen_target(RacePS2Base *, int screen)
{
    g_drawn->setTargetDisplay(screen);
}

/* Both players' cars are in (finished) */
int both_in(const RaceOrganization *org)
{
    for (int p = 0; p < RACE_SOLITAIRE_COOP_PLAYERS; p++)
        if (org->entries->cars[p]->state->st.finished == 0)
            return 0;
    return 1;
}

/* The result board of a co-op run (its result sequence, the base's
 * subDisplay), once both players are in: the better run's car (the board
 * reads RaceResultBase::player's) and its goal event */
void show_board(RaceOrganization *org, RaceResultBase *board, int better, const char *what)
{
    if (better < 0)
        better = 0;                         /* (neither has a run: player 1's, as GT3's) */
    board->player = better;
    org->eventQueue.post(RACE_EVENT_GOAL, better, 0);
    printf("PC: co-op %s: both players in - the result board shows player %d's run\n", what, better + 1);
}

} // namespace

/* ======================================================================== */
/* The parts every co-op solitaire race shares                              */
/* ======================================================================== */

RaceSolitaireCoopCore::RaceSolitaireCoopCore()
{
    g_core = this;
}

RaceSolitaireCoopCore::~RaceSolitaireCoopCore()
{
    if (g_core == this)
        g_core = NULL;
}

RaceSolitaireCoopCore *RaceSolitaireCoopCore::current()
{
    return g_core;
}

void RaceSolitaireCoopDisplayBase::virtual_2(f32 dt)
{
    /* as RaceSplitBattle::updateDisplay: screen i's player, its view's car
     * and camera mount */
    CameraManager *cm = race->virtual_6();
    const int current = cm->current;
    for (int i = 0; i < RACE_SOLITAIRE_COOP_PLAYERS; i++) {
        RaceDisplay *screen = getDisplay(i);
        cm->setCurrentView(i);
        screen->setPlayerCarNumber(i);
        screen->setTargetCarNumber(cm->F_00209F10());
        screen->virtual_9(cm->pcHudMount(i));
    }
    cm->setCurrentView(current);
    RaceSplitDisplayBase::virtual_2(dt);
}

void race_solitaire_coop_attach(RaceInput *p2)
{
    /* as the 2-player battle's second input (RaceSplitBattle's constructor):
     * pad slot 0x15, its record a whole buffer, port 1 */
    p2->attach(PAD_SLOT_PLAYER + 1);
    p2->rec.setMode(RECORD_MODE_WHOLE_BUFFER);
    p2->rec.attachBuffer(RACE_SOLITAIRE_COOP_P2_RECORD);
    p2->port = 1;
}

void race_solitaire_coop_views(RacePS2Base *race, RaceInput *p2)
{
    /* as RaceSplitBattle::virtual_8: view i follows car i and reads player
     * i's pad (none in the background, as GT3's race start leaves view 0) */
    CameraManager *cm = &race->camera;
    if (g_core != NULL && g_core->coopSeeThrough() && race->backgroundMode == 0)
        printf("PC: co-op race (%s): the players' car a view does not follow is drawn see-through (as GT3's "
               "ghost)\n", race->virtual_24());    /* PC (2026-12-11, ROADMAP 155) */
    cm->setViewCount(RACE_SOLITAIRE_COOP_PLAYERS);
    for (int i = 0; i < RACE_SOLITAIRE_COOP_PLAYERS; i++) {
        RaceInput *pad = i == 0 ? race->virtual_25() : p2;
        cm->views[i].input = race->backgroundMode != 0 ? NULL : pad;
        cm->setCurrentView(i);
        cm->views[cm->current].targetInfo.setCar(i, 0);
    }
}

void race_solitaire_coop_frame(RacePS2Base *race, RaceInput *p2)
{
    if (race->replayMode == RACE_LIVE && p2->rec.rec.finished != 0)
        race->org->eventQueue.post(RACE_EVENT_RECORD_FULL, 1, 2);   /* (as player 1's: RaceSolitaire::virtual_28) */
}

void race_solitaire_coop_render(RaceBasic *race, RaceSolitaireCoopDisplayBase *display, GSBuffer &buf)
{
    if (race->renderEnabled == 0)
        return;
    /* as RaceSplitBattle::render: the two screens in a race (or a replay
     * with the replays split), else view 0 */
    int monitorX = 0;
    if (race->replayMode == RACE_LIVE || getGameStatus()->getGameOptions()->replaySplit != 0) {
        RaceSplitScreens screens;
        g_drawn = display;
        race_split_screens(race, buf, screen_target, &screens);
        g_drawn = NULL;
        monitorX = screens.monitorX;
    } else {
        race->camera.setCurrentView(0);
        display->setTargetDisplay(0);
        race->drawView(&buf);
        race->virtual_45(&buf);
    }
    /* the result board and the pause menu over both screens (two monitors:
     * on each) */
    for (int part = 0; part < (monitorX > 0 ? 2 : 1); part++) {
        if (monitorX > 0)
            pc_hud_region(part == 0 ? 0.0f : (f32)monitorX, 0.0f, part == 0 ? (f32)monitorX : (f32)buf.width,
                          (f32)buf.displayHeight());
        if (race->subDisplay != NULL) {
            /* the records board (ResultImplementRecords: the system font at
             * the 640 x 448 screen's places) drawn as the race menus are: the
             * whole frame the draw buffer (the views left the last screen's:
             * the board was drawn shifted into player 2's), the screen in the
             * middle of the window (two monitors: of this one) */
            race_menu_begin_draw(&buf);
            race->subDisplay->render(buf, *race->org);
            race_menu_end_draw();
        }
        if (race->paused != 0)
            race->pauseMenu->virtual_3(&buf, race->org, race->camera.views[0].camera);
        if (monitorX > 0)
            pc_hud_region_end();
    }
    race->virtual_46(&buf);
}

void race_solitaire_coop_overlays(RaceSolitaireCoopDisplayBase *display, GSBuffer *buf)
{
    if (pc_debugcam_on())
        return;                             /* (no HUD under the debug camera, as the battle's) */
    display->drawTarget(*buf);
}

int race_solitaire_coop_apart(const DynamicsConductor *dc)
{
    return g_core != NULL && dc == g_core->coopConductor();
}

int race_solitaire_coop_judged(const DynamicsConductor *dc, int car)
{
    return car == 1 && race_solitaire_coop_apart(dc) && g_core->coopRun();
}

/* PC (2026-12-11, ROADMAP 155): race_solitaire_coop.h */
int race_solitaire_coop_see_through(const DynamicsConductor *dc, const RaceEntryCar *car, const RaceEntryCar *target)
{
    if (car == target || car->number < 0 || car->number >= RACE_SOLITAIRE_COOP_PLAYERS ||
        !race_solitaire_coop_apart(dc) || !g_core->coopSeeThrough())
        return 0;
    if (target != NULL && car->distance > target->distance + RACE_SOLITAIRE_COOP_SEE_APART)
        return RACE_SOLITAIRE_COOP_SEE_IN_ORDER;
    return RACE_SOLITAIRE_COOP_SEE_LAST;
}

/* PC (2026-12-11, ROADMAP 155): race_solitaire_coop.h */
void race_solitaire_coop_start(DynamicsConductor *dc, RaceOrganization *org, int car, f32 pos[3], f32 *yaw)
{
    if (car != 1 || org == NULL || org->entries->count < RACE_SOLITAIRE_COOP_PLAYERS ||
        !race_solitaire_coop_apart(dc) || !g_core->coopRun() || !g_core->coopSideBySide())
        return;
    /* player 1's place: car 0's grid start (GT3's: the same place as car 1's) */
    f32 p1[4], p1Yaw = 0.0f;
    pc_grid_start(dc, org->course, org->entries->cars[0]->order, p1, &p1Yaw);
    const int moved = pc_grid_beside(org->course, p1, p1Yaw, pos, yaw);
    if (moved == 0) {
        printf("PC: co-op race (%s): no clear place beside player 1 at the start: player 2 starts at GT3's place "
               "(player 1's)\n", org->race->virtual_24());
        return;
    }
    /* (across: +(cos, sin) of the heading, DynCar_initialize's axes - the right of the car) */
    const f32 dx = pos[0] - p1[0], dy = pos[1] - p1[1];
    const f32 across = dx * cosf(p1Yaw) + dy * sinf(p1Yaw);
    printf("PC: co-op race (%s): player 2 starts beside player 1, %.1f m to the %s%s\n", org->race->virtual_24(),
           sqrtf(dx * dx + dy * dy), across > 0.0f ? "right" : "left",
           moved == 2 ? " (the right is off the road or a wall there)" : "");
}

int race_solitaire_coop_better(const f32 values[RACE_SOLITAIRE_COOP_PLAYERS], const int with[RACE_SOLITAIRE_COOP_PLAYERS],
                               int lower)
{
    if (with[0] == 0 || with[1] == 0)
        return with[0] != 0 ? 0 : (with[1] != 0 ? 1 : -1);
    if (lower != 0)
        return values[1] < values[0] ? 1 : 0;
    return values[1] > values[0] ? 1 : 0;
}

/* ======================================================================== */
/* The machine test                                                         */
/* ======================================================================== */

void RaceMachineTestCoopInformation::setupEntry(RaceEntryCar *entry)
{
    RaceMachineTestInformation::setupEntry(entry);  /* (the test car, input id 0x100 + n, order 0) */
    if (entry->number == 1)
        (CarEquipments &)entry->info = car2;
}

void DynamicsConductorMachineTestCoop::getEachEntrantInfo_(int car, int *tyreFlag, int *transMode, int *driver,
                                                           int *noController)
{
    DynamicsConductorMachineTest::getEachEntrantInfo_(car, tyreFlag, transMode, driver, noController);
    if (car == 1)
        *noController = 0;                  /* (GT3's ghost has none) */
}

RaceMachineTestCoop::RaceMachineTestCoop(int kind)
    : Coop(kind), boardShown(0)
{
    dc = &dcCoop;
    g_machineTest = this;
}

RaceMachineTestCoop::~RaceMachineTestCoop()
{
    if (g_machineTest == this)
        g_machineTest = NULL;
}

void RaceMachineTestCoop::virtual_8(int replay)
{
    Coop::virtual_8(replay);
    if (replay != RACE_REPLAY) {
        result.player = -1;                 /* (no car's goal starts the board: virtual_28 does, once both are in) */
        boardShown = 0;
    }
}

const char *RaceMachineTestCoop::virtual_24()
{
    return "RaceMachineTestCoop";
}

void RaceMachineTestCoop::virtual_28(float dt)
{
    Coop::virtual_28(dt);
    if (replayMode != RACE_LIVE || backgroundMode != 0 || boardShown != 0 || both_in(org) == 0)
        return;
    /* the better run: the faster line time, the higher top speed */
    const int max = kind == MACHINE_TEST_MAX_SPEED;
    f32 values[RACE_SOLITAIRE_COOP_PLAYERS];
    int with[RACE_SOLITAIRE_COOP_PLAYERS];
    for (int p = 0; p < RACE_SOLITAIRE_COOP_PLAYERS; p++) {
        RaceCarState *c = org->entries->cars[p]->state;
        const u32 time = car_best_lap(c);
        values[p] = max ? c->topSpeed : (f32)time;
        with[p] = max ? c->topSpeed > RACE_SOLITAIRE_COOP_MOVED : time < RACE_TIME_INVALID;
    }
    boardShown = 1;
    show_board(org, &result, race_solitaire_coop_better(values, with, !max), "machine test");
}

void RaceMachineTestCoop::virtual_30()
{
    /* as RaceMachineTest::virtual_30, its EXIT both players' (coopExit) */
    switch (pauseMenu->virtual_2(virtual_25(), org)) {
    case PAUSE_RESULT_TIMEOUT:
        virtual_34(RACE_END_TIMEOUT);
        break;
    case PAUSE_RESULT_EXIT:
        coopExit();
        /* fallthrough */
    case PAUSE_RESULT_CONTINUE:
        setPause(0);
        startSounds();
        break;
    case PAUSE_RESULT_RETRY:
        virtual_34(RACE_END_RETRY);
        break;
    }
    cycleTelemetry();
}

void RaceMachineTestCoop::coopExit()
{
    RaceCarState *cars[RACE_SOLITAIRE_COOP_PLAYERS];
    int moved = 0;
    for (int p = 0; p < RACE_SOLITAIRE_COOP_PLAYERS; p++) {
        cars[p] = org->entries->cars[p]->state;
        if (cars[p]->topSpeed > RACE_SOLITAIRE_COOP_MOVED && cars[p]->st.finished == 0)
            moved = 1;
    }
    if (kind != MACHINE_TEST_MAX_SPEED || exited != 0 || replayMode != RACE_LIVE || moved == 0) {
        virtual_34(RACE_END_EXIT);
        return;
    }
    /* GT3's onExit (RaceMachineTest::onExit) for both: each run not over
     * ends with its top speed; the board once both are in (virtual_28) */
    exited = 1;
    for (int p = 0; p < RACE_SOLITAIRE_COOP_PLAYERS; p++)
        if (cars[p]->st.finished == 0)
            car_finish(cars[p], CAR_FINISH_RACE_END);
    getMainInput()->rec.rec.stop();
    getMainInput()->stopLap();
    p2Input.rec.rec.stop();
    RaceDisplay::ackReplayRecorded();
    for (int p = 0; p < RACE_SOLITAIRE_COOP_PLAYERS; p++)
        coopDisplay.screens[p].setFinishDisplay(false);
    result.shortenDelay();
    printf("PC: co-op machine test: EXIT - both players' max speed runs end here\n");
}

RaceMachineTestCoop *race_machine_test_coop_current(void)
{
    return g_machineTest;
}

/* ======================================================================== */
/* The free run                                                             */
/* ======================================================================== */

void RaceFreeRunCoopInformation::setupEntry(RaceEntryCar *entry)
{
    RaceFreeRunInformation::setupEntry(entry);      /* (the equipments, input id 0x100 / 1, order 0) */
    if (entry->number == 1) {
        RaceEntryInformation *info = &entry->info;
        info->CarEquipments::operator=(car2);
        info->inputId = RACE_SOLITAIRE_COOP_P2_INPUT;
    }
}

void DynamicsConductorFreeRunCoop::getEachEntrantInfo_(int car, int *tyreFlag, int *transMode, int *driver,
                                                       int *noController)
{
    DynamicsConductorFreeRun::getEachEntrantInfo_(car, tyreFlag, transMode, driver, noController);
    if (car == 1)
        *noController = 0;                  /* (GT3's ghost: 2) */
}

void DynamicsConductorFreeRunCoop::virtual_12()
{
    /* GT3's (car 0's countdown) for both players' cars: when it runs out the
     * driver gets the car; the start event once, player 1's */
    for (int i = 0; i < RACE_SOLITAIRE_COOP_PLAYERS && i < carCount; i++) {
        RaceCarState *c = getCar(i);
        if (c->countdown > 0 && --c->countdown == 0) {
            car_mode_driver(c);
            if (i == 0)
                org->eventQueue.post(RACE_EVENT_START, 0, 0);
        }
    }
}

void DynamicsConductorFreeRunCoop::virtual_16(int car, u32 ms, int frac50, f32 t)
{
    /* GT3's start line (DynamicsConductorFreeRun::virtual_16) without the
     * ghost: a player's car the computer drives is handed back to its player
     * (the start event once, player 1's); a car without a controller or a
     * logger run drives itself; the lap starts at ms */
    RaceCarState *c = getCar(car);
    DynCarState *st = &c->st;
    if (car < RACE_SOLITAIRE_COOP_PLAYERS && st->ctrlMode != 0) {
        car_mode_driver(c);
        c->countdown = 0;
        if (car == 0)
            org->eventQueue.post(RACE_EVENT_START, 0, 0);
    }
    if (st->noController != 0 || org->loggerCreating != 0)
        car_mode_computer(c);
    st->lapStartTime = ms;
}

void DynamicsConductorFreeRunCoop::virtual_17(int car, int lap, u32 raw, u32 ms, u32 split, int frac50, f32 t)
{
    /* GT3's lap end (DynamicsConductorFreeRun::virtual_17) without car 0's
     * lap record and ghost: the lap difference and time events, then as the
     * start line */
    RaceCarState *c = getCar(car);
    DynCarState *st = &c->st;
    dc_post_lap_diff(this, car, split);
    dc_post_lap_time(this, car, lap, ms, split, c->st.fault);
    if (st->noController != 0 || org->loggerCreating != 0)
        car_mode_computer(c);
    DynCar_clearFaults(c);
    st->lapStartTime = ms;
}

RaceFreeRunCoop::RaceFreeRunCoop(const char *course)
    : Coop(course), boardShown(0)
{
    dc = &dcCoop;
    g_freeRun = this;
}

RaceFreeRunCoop::~RaceFreeRunCoop()
{
    if (g_freeRun == this)
        g_freeRun = NULL;
}

void RaceFreeRunCoop::virtual_8(int replay)
{
    Coop::virtual_8(replay);
    if (replay != RACE_REPLAY) {
        result.player = -1;                 /* (the board once both are in: virtual_28) */
        boardShown = 0;
    }
}

const char *RaceFreeRunCoop::virtual_24()
{
    return "RaceFreeRunCoop";
}

void RaceFreeRunCoop::virtual_28(float dt)
{
    Coop::virtual_28(dt);
    if (replayMode != RACE_LIVE || backgroundMode != 0 || boardShown != 0 || both_in(org) == 0)
        return;
    /* the better best lap */
    f32 values[RACE_SOLITAIRE_COOP_PLAYERS];
    int with[RACE_SOLITAIRE_COOP_PLAYERS];
    for (int p = 0; p < RACE_SOLITAIRE_COOP_PLAYERS; p++) {
        const u32 best = car_best_lap(org->entries->cars[p]->state);
        values[p] = (f32)best;
        with[p] = best < RACE_TIME_INVALID;
    }
    boardShown = 1;
    show_board(org, &result, race_solitaire_coop_better(values, with, 1), "free run");
}

void RaceFreeRunCoop::virtual_30()
{
    /* as RaceFreeRun::virtual_30, its EXIT both players' (coopExit) */
    switch (pauseMenu->virtual_2(virtual_25(), org)) {
    case PAUSE_RESULT_TIMEOUT:
        virtual_34(RACE_END_TIMEOUT);
        break;
    case PAUSE_RESULT_EXIT:
        coopExit();
        /* fallthrough */
    case PAUSE_RESULT_CONTINUE:
        setPause(0);
        startSounds();
        break;
    case PAUSE_RESULT_RETRY:
        virtual_34(RACE_END_RETRY);
        break;
    }
    cycleTelemetry();
}

void RaceFreeRunCoop::coopExit()
{
    RaceCarState *cars[RACE_SOLITAIRE_COOP_PLAYERS];
    int lapped = 0;
    for (int p = 0; p < RACE_SOLITAIRE_COOP_PLAYERS; p++) {
        cars[p] = org->entries->cars[p]->state;
        if (car_lap_display(cars[p]) >= 2)
            lapped = 1;
    }
    if (exited != 0 || replayMode != RACE_LIVE || lapped == 0) {
        virtual_34(RACE_END_EXIT);
        return;
    }
    /* GT3's onExit (RaceFreeRun::onExit) for both: the sessions end here;
     * the board once both are in (virtual_28) */
    exited = 1;
    for (int p = 0; p < RACE_SOLITAIRE_COOP_PLAYERS; p++)
        if (cars[p]->st.finished == 0)
            car_finish(cars[p], CAR_FINISH_AUTO);
    getMainInput()->rec.rec.stop();
    getMainInput()->stopLap();
    p2Input.rec.rec.stop();
    RaceDisplay::ackReplayRecorded();
    printf("PC: co-op free run: EXIT - both players' sessions end here\n");
}

RaceFreeRunCoop *race_free_run_coop_current(void)
{
    return g_freeRun;
}
