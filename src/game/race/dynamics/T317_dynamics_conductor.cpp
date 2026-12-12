/* T317 - DynamicsConductor (0x001F2A10..0x001F4330): the base constructor,
 * the per-race set-up of the cars (initialize = slot 22, which names itself
 * "DynamicsConductor::initialize()"), the start rules (slots 23..25: the
 * start type, argument and speed of each car), the frame step of all the
 * cars (update) and small accessors of the course (the checkpoints, the
 * finish line), the rules, the enemy lines (+0xBBA8) and the collision
 * boxes (+0xBBB4).  CarBox's constructor (T376) is emitted here too.  The
 * class is declared in T305_dynamics_conductor.h. */
/* Retail T317's .rodata (0x0033DB28): <new>'s "bad_alloc" (nothing
 * references it: DATA_START), initialize's literal, then the type names
 * "14RaceCameraBase", "t9UnitArena1Ui64" (reverse definition order: the
 * original saw the race course, then RaceCameraBase). */
#include <new>                              /* (unused: "bad_alloc") */
#define GAME_T153_EMITS_TYPEINFO            /* UnitArena<64>'s type name */
#include "game/race/core/T153_race_course.h"          /* (seen: UnitArena<64>) */
#include "game/camera/T383_race_camera_base.h"     /* (seen: RaceCameraBase) */
#include "game/race/dynamics/control_record_internal.h"
#include "game/race/dynamics/T305_dynamics_conductor.h"
#include "game/app/pc_course_scale.h"       /* PC: the course scale's lap remap */
#include "game/app/pc_course_pick.h"        /* PC: pc_race_laps */
#include "game/app/pc_race_cars.h"          /* PC: pc_grid_start (the grid past the course's places) */
#include "game/app/pc_split_battle.h"       /* PC (2026-11-30): pc_split_side_start (the 2-player battle's start) */
#include "game/app/pc_param_editor.h"       /* PC (2026-11-30): the live ParamDB editor's pokes (pcRespec) */
#include "game/app/pc_progress.h"           /* PC (2026-11-30): the progress eraser's frame (a race's) */
#include "game/car/physics/T343_gear_select.h"      /* PC (2026-11-30): car_set_gear (pcRespec) */
#include "game/app/pc_car_tuning.h"         /* PC: pc_car_tuning (its race cache filled before the threads) */
#include "game/race/dynamics/pc_physics_threads.h"  /* PC: the cars' own steps on worker threads */
#include "game/race/dynamics/pc_replay_sync.h"      /* PC: [Debug] ReplaySync */
#include "game/race/modes/race_solitaire_coop.h"    /* PC (2026-12-11): race_solitaire_coop_start (the co-op machine test) */
// DATA_START 0x0033DB28

// FUNC 0x001F2A10 DynamicsConductor::DynamicsConductor
/* The base constructor of every conductor (the eight subclass constructors
 * call it).  egcs stores the vptr first, then builds the members: the eight
 * cars (RaceCarState(): the CarCondition of st, 0x001D9B10, then
 * gearWhineOn / unk_16D1 = 0), lines (CourseLines(): data = NULL), the eight
 * boxes of boxes (CarBox::CarBox, 0x001F42E0), then the body. */
DynamicsConductor::DynamicsConductor()
{
    /* implicit: CarCondition, CarBox (the members' constructors) */
    memset(&rules, 0, sizeof(RaceRuleOptions));     /* 0x40 */
    replaySpeed = 1.0f;
}

// FUNC 0x001F2AE8 DynamicsConductor::setFinishTimer
/* Only in the demo (mode 2): the timer runs `seconds' (60 frames each)
 * plus one frame.  From the end of a lap (slot 17) of car 0. */
void DynamicsConductor::setFinishTimer(int seconds)
{
    if (mode == DC_MODE_DEMO)
        finishTimer = seconds * 60 + 1;
}

// FUNC 0x001F2B18 DynamicsConductor::tickFinishTimer
/* Counts the timer down (once a frame, update); when it reaches 0, posts
 * event 1 to the race. */
void DynamicsConductor::tickFinishTimer()
{
    if (finishTimer != 0) {
        finishTimer = finishTimer - 1;
        if (finishTimer == 0)
            org->eventQueue.post(RACE_EVENT_END, 0, 0);
    }
}

// FUNC 0x001F2B68 DynamicsConductor::getCar
RaceCarState *DynamicsConductor::getCar(int i)
{
    return &cars[i];
}

// FUNC 0x001F2B80 DynamicsConductor::getStartingFormat
/* Slot 8: 1 when the rules give no launch speed (a standing start).  The
 * rules are read through RaceRuleOptions' inline accessors here and in
 * getRuleStartArg / getRuleStartSpeed: retail keeps &rules (this + 0xE340)
 * in a register and reads +0 / +0x3A from it. */
int DynamicsConductor::getStartingFormat()
{
    return rules.getLaunchSpeed() == 0;
}

// FUNC 0x001F2B98 DynamicsConductor::getCountDown
int DynamicsConductor::getCountDown()
{
    return org->countDown;
}

// FUNC 0x001F2BA8 DynamicsConductor::getLapLength
/* The course length: the runway's lapLength (RaceCourse::getLapLength). */
f32 DynamicsConductor::getLapLength()
{
    return course->getLapLength();
}

// FUNC 0x001F2BD0 DynamicsConductor::getGateCount
/* Slot 32, the checkpoints of a lap: the runway's markers of key 0 plus
 * one (the line), at most 4. */
int DynamicsConductor::getGateCount()
{
    /* PC (2026-11-07): a line mode of the course mode forcer: its lines
     * (game/app/pc_course_pick.h), as the machine test's */
    const int lines = pc_race_mode_lines(org);
    if (lines > 0)
        return lines;
    int count = runway_marker_count(course->data->runway, 0) + 1;

    return (count < 5) ? count : 4;
}

// FUNC 0x001F2C10 DynamicsConductor::getGatePosition
/* Slot 33: the course position of checkpoint `gate' (the runway's marker
 * value of key 0); -1 past getGateCount() - 2 (the last one is the line).
 * PC (2026-11-07): a line mode's lines before its finish line. */
f32 DynamicsConductor::getGatePosition(int gate)
{
    const int lines = pc_race_mode_lines(org);
    if (lines > 0)
        return gate < lines - 1 ? pc_race_mode_line(org, gate, getLapLength()) : -1.0f;
    if (getGateCount() - 2 < gate)
        return -1.0f;
    return runway_marker_value(course->data->runway, gate, 0);
}

// FUNC 0x001F2C90 DynamicsConductor::virtual_30
/* Slot 30: the finish line's course position (the runway's unk_1C; 0:
 * none).  PC (2026-11-07): a line mode's last line. */
f32 DynamicsConductor::virtual_30()
{
    const int lines = pc_race_mode_lines(org);
    if (lines > 0)
        return pc_race_mode_line(org, lines - 1, getLapLength());
    return course->data->runway->unk_1C;
}

// FUNC 0x001F2CB0 DynamicsConductor::hasFinishLine
/* 1 when the course has a separate finish line (slot 30 != 0); the lap
 * counter (countLap, T307) asks. */
int DynamicsConductor::hasFinishLine()
{
    return virtual_30() != 0.0f;
}

// FUNC 0x001F2CF8 DynamicsConductor::linePointWorld
/* No callers.  The point of enemy line `kind' (lines_select) at course
 * distance dist as a world position: pos = (x, height, -y), the course axes
 * being (x, z, -y); the pit lane (line 4) through line_point_at_linear.
 * Returns what the line query returns, -1 without the line: retail keeps
 * $v0 live at the epilogue (the -1 of the test is the result there; a void
 * function would let reorg fill the first branch's slot from below). */
int DynamicsConductor::linePointWorld(int kind, int hint, f32 *pos, f32 dist)
{
    CourseLines *cl = &lines;
    int line = lines_select(cl, kind);
    int ok;

    if (line == -1)
        return -1;
    if (line != LINE_PIT_LANE)
        ok = line_point_at(cl, line, hint, dist, &pos[0], &pos[2], &pos[1]);
    else
        ok = line_point_at_linear(cl, LINE_PIT_LANE, hint, &pos[0], &pos[2], &pos[1], dist);
    pos[2] = -pos[2];
    return ok;
}

// FUNC 0x001F2DB0 DynamicsConductor::racingLinePoint
/* The point `dist' m along the racing line (clamped to +-(lap length -
 * 20)): its sector, x, y, height and heading.  Returns 0 when there is no
 * racing line, else 1 (dist >= 0) or -1.  DynCar_initialize's start types
 * 1..5 (dist = startArg). */
int DynamicsConductor::racingLinePoint(int *sector, f32 *x, f32 *y, f32 *height, f32 *angle, int dist)
{
    f32 limit = getLapLength() - 20.0f;
    f32 d = (f32)dist;

    if (d < -limit)
        d = -limit;
    if (limit < d)
        d = limit;
    if (lines_get_point(&lines, LINE_RACING, sector, x, y, height, angle, 0, d) != 0)
        return (dist < 0) ? -1 : 1;
    return 0;
}

// FUNC 0x001F2E98 DynamicsConductor::hasPitLane
/* The course has a pit lane (lines 3 and 4). */
int DynamicsConductor::hasPitLane()
{
    return lines.hasPitLane();
}

// FUNC 0x001F2EA8 DynamicsConductor::pitSlotNode
/* The pit lane node of pit slot `slot' (DynCar_initialize). */
int DynamicsConductor::pitSlotNode(int slot)
{
    return pit_slot_node(&lines, slot);
}

// FUNC 0x001F2EC8 DynamicsConductor::pitGateDistance
/* The course distance of pit lane node i (i < 0 from the end): a pit
 * gate's position. */
f32 DynamicsConductor::pitGateDistance(int i)
{
    return pit_node_dist_wrapped(&lines, i);
}

// FUNC 0x001F2EE8 DynamicsConductor::pitBoxDistance
/* The course distance of pit lane node i: a pit box's position. */
f32 DynamicsConductor::pitBoxDistance(int i)
{
    return pit_node_dist(&lines, i);
}

// FUNC 0x001F2F08 DynamicsConductor::pitNodeAngle
/* The heading of pit lane node i, rad. */
f32 DynamicsConductor::pitNodeAngle(int i)
{
    return pit_node_angle(&lines, i);
}

// FUNC 0x001F2F28 DynamicsConductor::updateCourseKind
void DynamicsConductor::updateCourseKind()
{
    RaceOrganization *o = org;

    courseKind = o->raceDB->getCourseKind(o->courseCode);
}

// FUNC 0x001F2F68 DynamicsConductor::getCourseKind
int DynamicsConductor::getCourseKind()
{
    if (courseKind == COURSE_KIND_NONE)
        return 0;
    return courseKind;
}

// FUNC 0x001F2F90 DynamicsConductor::isDirtCourse
/* A dirt course. */
int DynamicsConductor::isDirtCourse()
{
    return getCourseKind() == COURSE_KIND_DIRT;
}

// FUNC 0x001F2FB8 DynamicsConductor::isCourseKind1
int DynamicsConductor::isCourseKind1()
{
    return getCourseKind() == COURSE_KIND_1;
}

// FUNC 0x001F2FE0 DynamicsConductor::virtual_20
/* Slot 20, the race-wide set-up (initialize calls it with 1 first): the
 * surface and sound tables, the slow car boost (slot 10) and the tyre wear
 * (slot 9, not on a dirt course) from the rules, the input tuning, the
 * clock and the checkpoint table, replaySpeed = 1. */
void DynamicsConductor::virtual_20(int a)
{
    int boost, tyreWear;

    surface_tables_init(0);
    sl_active_suspension_init();            /* Lupo 2: the SLs' active suspension's table (L2 0x001F0CAC) */
    CourseEnv_initSurfaceSmoke(course);
    tyre_sound_init();
    brake_heat_setup();
    boost = SetSlowCarBoostParameters(&rules);
    tyreWear = SetTireWearParameters(&rules);
    dc_setup_slow_car_boost(this, boost);
    if (isDirtCourse() != 0)
        tyreWear = 0;
    wear.setup(&rules, tyreWear, a);                            /* a: not read */
    input_tuning_init(a);                                       /* not read */
    clearGateTimes();
    replaySpeed = 1.0f;
}

// FUNC 0x001F30D8 DynamicsConductor::virtual_21
/* Slot 21, the second half of the set-up (initialize calls it with 1
 * last; a is not read): the order and the ranks (slots 1, 2), the pair
 * tables, the gaps, the pair states, the collision boxes, the race result. */
void DynamicsConductor::virtual_21(int a)
{
    virtual_1();
    virtual_2();
    dc_clear_slip(this);
    dc_clear_near(this);
    clearGapTable();
    updateGapTable();
    pairs.reset();
    conductor_store_car_boxes(this);
    boxes_init(&boxes, this, course);
    org->result.reset();
}

// FUNC 0x001F3188 DynamicsConductor::getEntrantInfoRace
/* Slot 23 of Battle2P, BattleMP, FreePractice, SinglePlayer.  A car with an
 * enabled input is the pad's (DRIVER_AUTO in mode 3, the computer's in the
 * demo); a car without one the computer's.  Only the pad's car gets the
 * entry's tyre flag and transmission (both read before the first store:
 * retail loads transmission ahead of the *tyreFlag store, which int fields
 * and int pointers keep in order otherwise; RaceEntryCar's transmission may
 * have had another type, see getEntrantInfoTrial). */
void DynamicsConductor::getEntrantInfoRace(int car, int *tyreFlag, int *transMode, int *driver,
                                   int *noController)
{
    RaceEntryCar *e = org->entries->cars[car];

    if (e->input->enabled != 0) {
        *driver = DRIVER_PAD;
        if (mode == DC_MODE_3)
            *driver = DRIVER_AUTO;
        else if (mode == DC_MODE_DEMO)
            *driver = DRIVER_COMPUTER;
    } else {
        *driver = DRIVER_COMPUTER;
    }
    if (*driver == DRIVER_PAD) {
        int tyre = e->tyre;
        int trans = e->transmission;
        *tyreFlag = tyre;
        *transMode = trans;
    } else {
        *tyreFlag = 0;
        *transMode = 0;
    }
    *noController = 0;
}

// FUNC 0x001F3218 DynamicsConductor::getEntrantInfoTrial
/* Slot 23 of MachineTest, License, FreeRun, TimeTrial: the entry's tyre flag
 * and transmission; a car without an enabled input, and every car in modes
 * 2 / 3, is DRIVER_AUTO; car 1 (the ghost) has no controller.
 * 95.3%: enabled is read before the *transMode store (retail stores it in
 * the branch's delay slot).  Left: retail also loads transmission ahead of
 * the *tyreFlag store, which an int field cannot pass (a bool
 * transmission in a shadow T121 made getEntrantInfoRace exact without its
 * locals but did not move this load; locals and store orders: 75.8..89.1%),
 * and enabled gets $v0 instead of $v1. */
void DynamicsConductor::getEntrantInfoTrial(int car, int *tyreFlag, int *transMode, int *driver,
                                   int *noController)
{
    RaceEntryCar *e = org->entries->cars[car];
    int enabled;

    *tyreFlag = e->tyre;
    enabled = e->input->enabled;
    *transMode = e->transmission;
    if (enabled == 0) {
        *driver = DRIVER_AUTO;
    } else {
        *driver = DRIVER_PAD;
        if (mode == DC_MODE_3)
            *driver = DRIVER_AUTO;
        else if (mode == DC_MODE_DEMO)
            *driver = DRIVER_AUTO;
    }
    *noController = 0;
    if (car == 1)
        *noController = car;
}

// FUNC 0x001F3298 DynamicsConductor::getEachEntrantInfo_
/* Slot 23, the set-up of car `car' (initialize): *tyreFlag goes to
 * SetupCarSpec, the others to DynCar_initialize.  The base: a computer car
 * without a controller, with the entry's tyre flag. */
void DynamicsConductor::getEachEntrantInfo_(int car, int *tyreFlag, int *transMode, int *driver,
                                            int *noController)
{
    *tyreFlag = org->entries->cars[car]->tyre;
    *transMode = 0;
    *driver = DRIVER_COMPUTER;
    *noController = 1;
}

// FUNC 0x001F32D0 DynamicsConductor::getRuleStartArg
int DynamicsConductor::getRuleStartArg()
{
    return rules.getLaunchPoint();
}

// FUNC 0x001F32E0 DynamicsConductor::getRuleStartSpeed
int DynamicsConductor::getRuleStartSpeed()
{
    return rules.getLaunchSpeed();
}

// FUNC 0x001F32F0 DynamicsConductor::startAtLaunchPoint
/* Start type 1 at the rules' launch point, if it is not 0 (License slot
 * 24; speedKmh is not read). */
int DynamicsConductor::startAtLaunchPoint(int car, int *startType, int *startArg, int *speedKmh)
{
    int point = getRuleStartArg();

    if (point != 0) {
        *startType = START_AT_POINT;
        /* PC: a point of the lap, on a scaled course where it went (game/app/
         * pc_course_scale.h) */
        *startArg = point > 0 ? (int)pc_course_lap_distance(lines.course->data, (f32)point) : point;
        return 1;
    }
    return 0;
}

// FUNC 0x001F3340 DynamicsConductor::startWithLaunchSpeed
/* The rules' launch speed, if any (the start type is left). */
int DynamicsConductor::startWithLaunchSpeed(int car, int *startType, int *startArg, int *speedKmh)
{
    int speed = getRuleStartSpeed();

    if (speed > 0) {
        *speedKmh = speed;
        return 1;
    }
    return 0;
}

// FUNC 0x001F3378 DynamicsConductor::getSpecialStart
/* Slot 24, the start of car `car' (initialize: startType / startArg /
 * speedKmh of DynCar_initialize, all 0 before the call). */
int DynamicsConductor::getSpecialStart(int car, int *startType, int *startArg, int *speedKmh)
{
    return startWithLaunchSpeed(car, startType, startArg, speedKmh);
}

// FUNC 0x001F3398 DynamicsConductor::rollingStart
/* Start type 2: a negative launch point together with a launch speed. */
int DynamicsConductor::rollingStart(int car, int *startType, int *startArg, int *speedKmh)
{
    if (getRuleStartArg() < 0 && getRuleStartSpeed() > 0) {
        *startType = START_ROLLING;
        *startArg = getRuleStartArg();
        *speedKmh = getRuleStartSpeed();
        return 1;
    }
    return 0;
}

// FUNC 0x001F3420 DynamicsConductor::courseStart
/* Start type 3 from the course drive parameters (record 0 of the course
 * kind): startArg x -10 m and startSpeed x 5 km/h, when both are set. */
int DynamicsConductor::courseStart(int car, int *startType, int *startArg, int *speedKmh)
{
    CourseDriveParam *p = getDriveParam(this, getCourseKind(), 0);
    int point = p->startArg * -10;
    int speed = p->startSpeed * 5;

    if (point < 0 && speed > 0) {
        *startType = START_COURSE;
        *startArg = point;
        *speedKmh = speed;
        return 1;
    }
    return 0;
}

// FUNC 0x001F34B8 DynamicsConductor::virtual_25
/* Slot 25: start type 2 or 3 if they apply, else type 4: 5 m before the
 * last tight corner entry (radius <= 350 m) of the racing line within 400 m
 * before the line (200 m / 300 m on a dirt course). */
void DynamicsConductor::virtual_25(int car, int *startType, int *startArg, int *speedKmh)
{
    f32 before, maxRadius;

    if (rollingStart(car, startType, startArg, speedKmh) != 0)
        return;
    if (courseStart(car, startType, startArg, speedKmh) != 0)
        return;
    *startType = START_CORNER;
    before = 400.0f;
    maxRadius = 350.0f;
    switch (getCourseKind()) {              /* kinds 0 and 1 named: retail's case tree */
    case 0:                                 /* tests 1, < 2, 2 (as getDriveParam's) */
    case COURSE_KIND_1:
        break;
    case COURSE_KIND_DIRT:
        before = 300.0f;
        maxRadius = 200.0f;
        break;
    }
    {
        /* PC: the same stretch of a scaled course (game/app/pc_course_scale.h) */
        const f32 k = pc_course_lap_ratio(lines.course->data);
        before *= k;
        maxRadius *= k;
    }
    *startArg = (int)lines_corner_entry_before(&lines, -before, maxRadius) - 5;
}

// FUNC 0x001F35B8 DynamicsConductor::attach
/* RaceBase::virtual_8: the organization and the rules of its race; in a
 * race preview or the background race there is no time limit and no lap
 * count. */
void DynamicsConductor::attach(RaceOrganization *o)
{
    org = o;
    rules.setFromRace(o->raceDB);
    rules.laps = (u8)pc_race_laps(o, rules.laps);  /* PC: the lap forcer's / randomizer's laps (game/app/pc_course_pick.h) */
    rules.timeLimit = (u16)pc_race_minutes(o, rules.timeLimit);    /* PC: the race time forcer's minutes */
    if (o->racePreviewMode != 0 || o->backgroundMode != 0) {
        rules.laps = 0;
        rules.timeLimit = 0;
    }
}

// FUNC 0x001F3620 DynamicsConductor::SetTireWearParameters
/* Slot 9: 0, no tyre wear. */
int DynamicsConductor::SetTireWearParameters(RaceRuleOptions *o)
{
    return 0;
}

// FUNC 0x001F3628 DynamicsConductor::initialize
/* Slot 22 (RaceBase::virtual_9, with the race's replayMode).  The course,
 * the course kind, the pair states, the enemy lines, the race (slot 20),
 * then every car: car_init, slot 23, its CarSpec, its grid record (by the
 * entry's order; the heading is always record 0's), slot 24,
 * DynCar_initialize, the gearbox flag, the trip, the display values; then
 * slot 21.
 * 80.1%: retail keeps the grid quadword in $v0 and takes its lanes from
 * the register (mtc1; pcpyud + mtc1; dsra32 + mtc1) into pos at sp+0x20,
 * so its frame has no slot for it and every local below spec sits 0x10
 * lower.  egcs puts this union (and a union with a 16-aligned struct, or
 * {u128, f32}) in memory; *(f32 *)&q, which would take the ADDRESSOF path,
 * is an internal compiler error in both 991111b and 991111-01.  pos / rot
 * are arrays in memory as in retail (x, y, z at sp+0x20, the heading at
 * +0x38; with scalars egcs used $f20..$f23). */
void DynamicsConductor::initialize(int newMode)
{
    RaceOrganization *o = org;
    int i;

    mode = newMode;
    course = o->course;
    updateCourseKind();
    pc_param_editor_race_begin(this);       /* PC (2026-11-30): the cars take the car database as it is now */
    finishTimer = 0;
    pairs.setOwner(this);
    lines_init(&lines, course);
    /* PC (2026-11-07): the course mode forcer's lines on this course, logged */
    pc_race_mode_course(o, course->data->runway->unk_1C, getLapLength());
    virtual_20(1);
    int pcLapZero = 0;                      /* PC (2026-12-03): made places moved to lap 0, below */
    pc_grid_begin();                        /* PC (2026-12-04): this race's grid (pc_grid_start) */
    for (i = 0; i < carCount; i++) {
        RaceEntryCar *e = o->entries->cars[i];
        CarEquipments *equip = &e->info;
        f32 pos[4];                         /* the start position */
        f32 rot[4];                         /* [2]: the heading */
        CarSpec spec;
        int tyreFlag, transMode, driver, noController;
        int startType, startArg, speedKmh;
        union {
            u128 q;
            f32  f[4];
        } grid;                             /* the grid record: x, y (up), z (lq) */
        RaceCarState *car;

        car_init(getCar(i), this, o);
        getEachEntrantInfo_(i, &tyreFlag, &transMode, &driver, &noController);
        SetupCarSpec(&spec, equip, tyreFlag, getCourseKind(), 0,
                     "DynamicsConductor::initialize()");
        /* PC: the grid record of the entry's place, or past the course's
         * places one made along the racing line (game/app/pc_race_cars.h);
         * retail read the record (grid.q = getGridPosition(e->order): x,
         * -z, y) and record 0's heading */
        (void)grid;
        /* PC (2026-12-04, user: "Mid-field bridge: One car gets mis-placed
         * on the bridge above instead of the road undeath it"): a made
         * place's road (its runway sector) for DynCar_initialize's query,
         * which without one (retail's -1) puts the car on the highest road
         * there - Mid-Field's bridge over the straight a 99-car grid reaches;
         * -1 for the course's own places, as retail */
        int pcSector = -1;
        const int pcBehind = pc_grid_start(this, o->course, e->order, pos, &rot[2], &pcSector);
        /* PC (2026-11-30, user: "place both players at the same position
         * side-by-side.  Player 1 gets placed beside player 2"): the 2-player
         * battle's START SIDE BY SIDE (game/app/pc_split_battle.h; nothing
         * for another race or car) */
        const f32 pcGridX = pos[0], pcGridY = pos[1];
        pc_split_side_start(this, o, i, pos, &rot[2]);
        /* PC (2026-12-11, ROADMAP 155, user: "Machine test: Player 2 should
         * be offset side by side"): the co-op machine test's player 2 beside
         * player 1 (GT3: both at grid place 0; game/race/modes/
         * race_solitaire_coop.h) */
        race_solitaire_coop_start(this, o, i, pos, &rot[2]);
        if (pos[0] != pcGridX || pos[1] != pcGridY)
            pcSector = -1;                  /* (moved: the query as before) */
        startType = START_GRID;
        startArg = 0;
        speedKmh = 0;
        getSpecialStart(i, &startType, &startArg, &speedKmh);
        DynCar_initialize(getCar(i), &spec, pcSector, driver, transMode, noController, i, startType,
                          pos[0], pos[1], pos[2], rot[2], startArg, speedKmh, &e->condition);
        car = getCar(i);
        /* PC (2026-12-03): a grid place made behind the line (pc_grid_start)
         * before the lap's last checkpoint - DynCar_initialize's lap 1 there
         * (a place inside the lap: retail's grids are all past that
         * checkpoint) counted the start line's first crossing as a finished
         * lap, and the back of a 99-car grid finished a lap early; lap 0 and
         * gate 0, as DynCar_initialize's start behind the line.  Both starts
         * at the grid place: START_GRID and the rolling start's
         * START_GRID_ROLLING (user, 2026-12-03: "isn't working for
         * endurances" - their start has no countdown, and the player's car,
         * last on the grid, has that start) */
        if (pcBehind && (startType == START_GRID || startType == START_GRID_ROLLING) && car->st.lap != 0) {
            car->st.gate = 0;
            car->st.lap = 0;
            pcLapZero++;
        }
        car->gearWhineOn = (equip->getGearPart() != 0x13);  /* not the normal gearbox */
        /* Lupo 2: the Dualnote's and the electric box's whine too (L2
         * 0x001F15C0..0x001F15EC) */
        if (car->hybrid || gearbox_is_electric(&car->params.gear))
            car->gearWhineOn = 1;
        car->unk_16D1 = 1;
        getCar(i)->st.trip = 0;
        car_save_prev(getCar(i));
        car_view_update(getCar(i));
    }
    if (pcLapZero != 0)
        printf("PC: grid: %d made place(s) before the lap's last checkpoint start on lap 0 (behind the line)\n",
               pcLapZero);
    virtual_21(1);
    pc_replay_sync_begin(this);             /* PC: the race kept, its replay checked */
}

/* PC (2026-11-30, ROADMAP 109, no original; user: "The values that users can
 * edit are live pokes, meaning changing the value is effective instantly"):
 * the live ParamDB editor poked the car database (game/app/pc_param_editor.h)
 * after this race's cars were built from it: each car's CarDynamics is built
 * again as initialize / DynCar_initialize built it - the entry's CarEquipments
 * through SetupCarSpec (its parts' records as they are now, the player's
 * settings as they were), the entry's driving aids, the race's surface grips,
 * CarDynamics_init with the car's driver and condition - over the car as it
 * runs: its place, speeds, lap, wear and control are not touched.  What the
 * state holds of the old parameters follows them: a gear the new gearbox does
 * not have becomes its top gear, the steering lock's limits, the differentials'
 * and the centre's lock states when their kinds changed, and the computer
 * driver's parameters when the drive class did (its downforce share always).
 * From update, before the cars' steps (the game's thread; the worker threads
 * of GT3PC_PHYSICS_THREADS are idle then). */
void DynamicsConductor::pcRespec()
{
    RaceOrganization *o = org;
    int i;

    if (o == NULL || o->entries == NULL)
        return;
    for (i = 0; i < carCount; i++) {
        RaceEntryCar *e = o->entries->cars[i];
        RaceCarState *car = getCar(i);
        CarDynamics *p = &car->params;
        DynCarState *st = &car->st;
        CarSpec spec;
        int tyreFlag, transMode, driver, noController;
        int oldClass, oldDrive, oldDiff[2];
        f32 oldLock;
        int k;

        if (e == NULL)
            continue;
        oldClass = p->driveClass;
        oldDrive = p->gear.driveType;
        oldDiff[0] = p->gear.diffType[0];
        oldDiff[1] = p->gear.diffType[1];
        oldLock = p->steerLock;
        getEachEntrantInfo_(i, &tyreFlag, &transMode, &driver, &noController);
        SetupCarSpec(&spec, &e->info, tyreFlag, getCourseKind(), 0, "DynamicsConductor::pcRespec()");
        if (e->assistAsm == 0)
            spec.ascFlags = 0;
        if (e->assistTcs == 0)
            spec.tcsThrottle = 0;
        /* on a cleared block, as initialize's car_init leaves it: GT3 takes
         * a tyre's grip at rest (TyreData.grip, T284) from the block's
         * weights before it has set them - 0 at a race's start, and so here
         * (over the car's own old weights it came out some percent lower:
         * not the car a race's start gives) */
        memset((void *)p, 0, sizeof(CarDynamics));
        pc_surface_build_begin(o);
        CarDynamics_init(p, &spec, st->driver, NULL, &rules, &st->condition);
        pc_surface_build_end();
        if (p->driveClass != oldClass) {
            ai_load_params(&car->ai, p->driveClass, getCourseKind());
            if (st->driver != 0)
                ai_apply_rules(&car->ai, p->driveClass);
        }
        ai_set_downforce(&car->ai, p);
        if (st->gear > p->gear.gearCount)
            car_set_gear(st, p->gear.gearCount);
        if (p->steerLock != oldLock) {
            st->steerMin = -p->steerLock;
            st->steerMax = p->steerLock;
        }
        for (k = 0; k < 2; k++)
            if (p->gear.diffType[k] != oldDiff[k])
                st->lsdLocked[k] = (u32)(p->gear.diffType[k] - 3) < 2;
        if (p->gear.driveType != oldDrive)
            st->centreLocked = (u32)(p->gear.driveType - 4) < 3;
    }
    printf("PC: param editor: the race's %d cars built again from the car database\n", carCount);
}

// FUNC 0x001F3918 DynamicsConductor::collideAllCars
/* Slot 11 (processCollision_) of Battle2P, BattleMP, FreePractice,
 * SinglePlayer: every car against the walls and the other cars. */
void DynamicsConductor::collideAllCars()
{
    conductor_store_car_boxes(this);
    boxes_step(&boxes);
    conductor_load_car_boxes(this);
}

// FUNC 0x001F3950 DynamicsConductor::collideWalls
/* Slot 11 of the base (first 0) and update in a replay (first 1): each car
 * from `first' on alone against the walls. */
void DynamicsConductor::collideWalls(int first)
{
    int i;

    conductor_store_car_boxes(this);
    for (i = first; i < carCount; i++)
        boxes_step_car(&boxes, i);
    conductor_load_car_boxes(this);
}

/* PC (no original): update's slow car boost chain (case 0) multiplies each
 * car's factor into the next car's along the race order, so the cars far
 * from the reference compound one step per car between them: with up to
 * PC_RACE_CARS_MAX cars (game/race/race_cars.h) a leader 31 places ahead
 * could run at (1 - slowGain)^31.  In a race of more than DC_GT3_RACE_CARS
 * cars each car's factor is held to what one step gives, 1 - slowGain ..
 * 1 + boostGain (its time scale with it, as slot 3 sets it: factor x
 * boost.scale), and the held factor goes on down the chain.  Races of 6
 * cars or fewer: the factor as slot 3 returned it. */
static f32 boost_chain_bound(DynamicsConductor *dc, DynCarState *st, f32 factor)
{
    SlowCarBoost *b = &dc->boost;
    f32 lo = 1.0f - b->slowGain;
    f32 hi = b->boostGain + 1.0f;

    if (dc->carCount <= DC_GT3_RACE_CARS)
        return factor;
    if (factor < lo)
        factor = lo;
    else if (hi < factor)
        factor = hi;
    else
        return factor;
    st->timeScale = pc_rubberband_hold(factor * b->scale);  /* PC (2026-12-10, ROADMAP 152): held */
    return factor;
}

/* PC (no original): one car's own steps at the start of update's frame,
 * update's first twelve per-car loops in their order (the job of
 * pc_physics_run, game/race/dynamics/pc_physics_threads.h). */
static void dc_car_own_steps(void *ctx, int i)
{
    RaceCarState *car = ((DynamicsConductor *)ctx)->getCar(i);

    car_save_prev(car);
    hybrid_flow_reset(car);
    pod_emotion_step(car);
    car_pre_step(car);
    car_input_update(car);
    pod_parking_step(car);
    car_wheel_steer_angles(car);
    car_tyre_slip_ratios(car);
    car_assists(car);
    car_drivetrain_step(car);
    car_brake_heat(car);
    car_crash_sound_clear(car);
}

/* PC (no original): with GT3PC_PHYSICS_THREADS, cars first .. n - 1's own
 * steps on the worker threads (pc_physics_threads.h); 1 when they ran
 * there, 0 for the serial loops.  The steps write only their own car (the
 * other cars' and the race's data they read is written later in the
 * frame), so the cars' order does not change a bit; the exceptions are
 * shared here:
 * - the two first-use caches the steps write - pc_car_tuning's race lookup
 *   (car_wheel_grip, ai_corner_speed, engine_output ...: one race, so it
 *   stays) and the CVT rates (gearbox_cvt_torque) - are filled first, on
 *   this thread, with the values their first use would give;
 * - a car's RaceInput (car_input_update: the pad read, its recorder, in
 *   the free run the player's lap record): the serial loops when more than
 *   one car has an enabled input (two players, a ghost), or a car is of
 *   another race (never). */
static int dc_own_steps_threaded(DynamicsConductor *dc, int first, int n)
{
    int i, inputs = 0;

    if (n - first < 2 || pc_physics_threads() == 0)
        return 0;
    for (i = first; i < n; i++) {
        RaceCarState *car = dc->getCar(i);

        if (car->org != dc->org)
            return 0;
        if (car->input->enabled != 0 && ++inputs > 1)
            return 0;
    }
    pc_car_tuning(dc->getCar(first), PC_TUNE_GRIP);    /* (the result is not needed) */
    gearbox_cvt_rates_init();
    pc_physics_run(dc_car_own_steps, dc, first, n);
    return 1;
}

// FUNC 0x001F39D8 DynamicsConductor::update
/* One frame of the dynamics (RaceBase::virtual_29, ghost_restart).  In a
 * replay (replay != 0) car 0 is not stepped and the slots of the live race
 * are skipped.  With mode != 0 the cars step only when one of their step
 * counters (interpBias) runs out: each loses replaySpeed a frame and gains
 * 1 when it goes below 0 (slow motion).  After the per-car passes, slot 3
 * (the slow car boost) is applied to pairs of cars as slot 31 chooses,
 * around the leading car that is not a computer car (car 0 if there is
 * none): 0 outwards from it along the race order, each result the scale of
 * the next pair; 1 it with every other car; 2 each car with its neighbour
 * towards it.  The finish timer and the pair states run every frame.  The
 * outer loop runs once.
 * 96.9%: the step test sits after the slow-motion loop only, the mode-0
 * path goes straight on (retail emits no step = 1: a step flag set in
 * both arms gave 89.7..93.7%, an inline helper `mode == 0 || step()' the
 * right blocks but other registers); first is set in two statements (as
 * one store-flag loop.c hoists it to the prologue); t is loaded, then
 * reduced (retail loads interpBias into $f20); the case-2 / case-0 ranks
 * are block locals.  Left: retail keeps lastRef in $fp, this + 0x8000 in
 * $s2 and DRIVER_COMPUTER in $s5, and tests lastRef == -1 with beql where
 * egcs if-converts (nor / movz); tried lastRef < 0 (97.3%, not retail's
 * compare), ref == -1, if / continue / order[i] forms of the search.
 * PC: in slow motion (replaySpeed < 1: the data logger's) one clock, car 0's
 * counter: when it runs out every car steps and every counter gains 1, so
 * the cars keep their offsets (each one's display fraction).  Retail stepped
 * all the cars when any one's counter ran out: counters half a step apart
 * (the cars restored to their own sector snapshots by a seek: user report,
 * slow motion chosen after a sector's replay had ended) ran out in turns,
 * every frame stepped - no slow motion, the cars drawn at jumping fractions.
 * At the full speed retail's loop as it was. */
void DynamicsConductor::update(int replay)
{
    int pass;

    /* PC (2026-11-30, ROADMAP 109): values the live ParamDB editor poked
     * since the cars were built - their parameters built again (pcRespec) */
    pc_param_editor_race(this);
    /* PC (2026-11-30, ROADMAP 111): the progress eraser's requests in a race
     * too (game/app/pc_progress.h) */
    pc_progress_frame();
    for (pass = 0; pass < 1; pass++) {
        int step;
        int i, n, first;
        int lastRef, ref;
        f32 scale;

        if (mode != DC_MODE_RACE) {
            step = 0;
            if (replaySpeed < 1.0f && carCount > 0) {
                /* PC: car 0's counter the clock (above) */
                step = getCar(0)->interpBias - replaySpeed < 0.0f;
                for (i = 0; i < carCount; i++) {
                    f32 t = getCar(i)->interpBias - replaySpeed;

                    if (step != 0)
                        t += 1.0f;
                    getCar(i)->interpBias = t;
                }
            } else {
            for (i = 0; i < carCount; i++) {
                f32 t = getCar(i)->interpBias;

                t -= replaySpeed;
                if (t < 0.0f) {
                    step = 1;
                    t += 1.0f;
                }
                getCar(i)->interpBias = t;
            }
            }
            if (step == 0)
                goto done;
        }
        n = carCount;
        first = 0;
        if (replay != 0)
            first = 1;
        /* PC: on worker threads with GT3PC_PHYSICS_THREADS (the same steps
         * per car, dc_car_own_steps / dc_own_steps_threaded above) */
        if (dc_own_steps_threaded(this, first, n) == 0) {
        for (i = first; i < n; i++)
            car_save_prev(getCar(i));
        for (i = first; i < n; i++)
            hybrid_flow_reset(getCar(i));       /* Lupo 2 (L2 0x001F18A4) */
        for (i = first; i < n; i++)
            pod_emotion_step(getCar(i));        /* Lupo 2 (L2 0x001F18DC) */
        for (i = first; i < n; i++)
            car_pre_step(getCar(i));
        for (i = first; i < n; i++)
            car_input_update(getCar(i));
        for (i = first; i < n; i++)
            pod_parking_step(getCar(i));        /* Lupo 2 (L2 0x001F1984) */
        for (i = first; i < n; i++)
            car_wheel_steer_angles(getCar(i));
        for (i = first; i < n; i++)
            car_tyre_slip_ratios(getCar(i));
        for (i = first; i < n; i++)
            car_assists(getCar(i));
        for (i = first; i < n; i++)
            car_drivetrain_step(getCar(i));
        for (i = first; i < n; i++)
            car_brake_heat(getCar(i));
        for (i = first; i < n; i++)
            car_crash_sound_clear(getCar(i));
        }
        if (replay == 0)
            processCollision_();
        else
            collideWalls(1);
        if (replay == 0)
            dc_car_pairs(this);
        for (i = first; i < n; i++)
            car_wing_step(getCar(i));           /* Lupo 2 (L2 0x001F1B5C) */
        for (i = first; i < n; i++)
            car_step(getCar(i));
        for (i = first; i < n; i++)
            car_tyre_wear(getCar(i));
        for (i = first; i < n; i++)
            car_tyre_check(getCar(i));
        for (i = first; i < n; i++)
            car_wheel_shake(getCar(i));
        if (replay == 0)
            virtual_12();
        for (i = first; i < n; i++)
            updateCar(getOrder(i));
        if (replay == 0) {
            ReportTimeDifference();
            virtual_13();
            updateGapTable();
            virtual_2();
        }

        /* the first and the last car in race order that is not a
         * computer car */
        lastRef = -1;
        ref = -1;
        for (i = 0; i < carCount; i++) {
            int c = order[i];
            if (getCar(c)->st.driver != DRIVER_COMPUTER) {
                lastRef = c;
                if (ref == -1)
                    ref = c;
            }
        }
        if (lastRef == -1)
            ref = 0;

        switch (getSlowCarBoostType_()) {
        case 1:
            for (i = 0; i < carCount; i++) {
                if (i == ref)
                    continue;
                virtual_3(&getCar(ref)->st, &getCar(i)->st, 1.0f);
            }
            break;
        case 2: {
            int rank = getCar(ref)->st.rank;

            for (i = 0; i < rank - 1; i++)
                virtual_3(&getCar(order[i + 1])->st, &getCar(order[i])->st, 1.0f);
            for (i = rank; i < carCount; i++)
                virtual_3(&getCar(order[i - 1])->st, &getCar(order[i])->st, 1.0f);
            break;
        }
        case 0: {
            int pos;                        /* the reference car's place, 0-based */

            /* PC: each result held by boost_chain_bound in races of more
             * than 6 cars (above; unchanged up to 6) */
            scale = 1.0f;
            pos = getCar(ref)->st.rank - 1;
            for (i = pos; i > 0; i--)
                scale = boost_chain_bound(this, &getCar(order[i - 1])->st,
                                          virtual_3(&getCar(order[i])->st, &getCar(order[i - 1])->st, scale));
            scale = 1.0f;
            for (i = pos; i < carCount - 1; i++)
                scale = boost_chain_bound(this, &getCar(order[i + 1])->st,
                                          virtual_3(&getCar(order[i])->st, &getCar(order[i + 1])->st, scale));
            break;
        }
        }

        for (i = first; i < n; i++)
            pad_vibration_send(getCar(i));
        if (replay == 0)
            pc_replay_sync_frame(this);         /* PC */
    done:
        tickFinishTimer();
        pairs.update();
    }
}

// FUNC 0x001F42D8 DynamicsConductor::virtual_26
void DynamicsConductor::virtual_26()
{
}

// FUNC 0x001F42E0 CarBox::CarBox
/* Declared in T376: the members v[8] (BoxVertex) and e[8] (BoxEdge) have
 * empty inline constructors, which egcs builds in two element loops (7 down
 * to -1) with nothing in them.  Defined after DynamicsConductor's
 * constructor, so that it is not inlined there (i4). */
CarBox::CarBox()
{
}
