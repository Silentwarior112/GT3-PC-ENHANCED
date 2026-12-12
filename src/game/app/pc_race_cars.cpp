/* pc_race_cars.cpp - races of more cars (pc_race_cars.h).  No original:
 * new PC code. */
#include "game/app/pc_race_cars.h"
#include "game/race/core/T153_race_course.h"            /* RaceCourse */
#include "game/course/T179_course_data.h"               /* CourseData (its runway) */
#include "game/course/T457_runway.h"                    /* Runway, RunwayGrid */
#include "game/race/dynamics/T305_dynamics_conductor.h" /* racingLinePoint, getLapLength */
#include "game/race/race_cars.h"                        /* PC_RACE_CARS_MAX */
#include "game/race/core/T129_race_base.h"              /* RaceInfoBlock, RaceInfoSlot */
#include "game/race/core/T124_race_information.h"       /* RaceInformation (its event: pc_event_cars) */
#include "game/car/physics/T302_car_state.h"            /* RaceCarState (pc_car_runaway) */
#include "game/race/dynamics/pc_physics_threads.h"      /* pc_physics_threads (logged) */
#include "game/car/physics/T347_ground_surface.h"       /* ground_is_off_course (a made grid place) */
#include "game/car/physics/T167_rigid_body.h"           /* WallSeg, WALL_SOFT (a made grid place) */
#include "platform/settings.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* PC (2026-12-03): the settings' caps are the arrays' (game/race/race_cars.h) */
static_assert(settings::kRaceCarsMax == PC_RACE_CARS_STANDARD, "PC: custom's most cars, a race's standard most");
static_assert(settings::kRaceCarsExtendedMax == PC_RACE_CARS_MAX, "PC: extended's most cars, the arrays' size");

namespace {

/* A made grid place (pc_grid_start), worked out for a race's cars at once
 * (PC 2026-12-04: a place with no clear place across the road is moved
 * along the line, clear of the other cars' places - every place known). */
struct MadePlace {
    enum Kind : u8 {
        NONE,                                           /* not made: an existing place (no line there) */
        CLEAR,                                          /* at its row, across the road as clear */
        MOVED,                                          /* moved along the line to a clear place */
        ON_LINE,                                        /* no clear place: on the line at its row */
    };
    Kind kind;
    f32 x, y, h, yaw;                                   /* the car's place (the dynamics' axes) */
    f32 dist;                                           /* along the racing line (m) */
    f32 rowDist;                                        /* its row's distance (m) */
    f32 lat, own;                                       /* across the line; the grid's */
    int sector;                                         /* the line's road there */
};

/* The grid as the racing line sees it, for the course last asked about:
 * each record's distance along the line (m; negative: behind the start
 * line) and its offset across it (m, along (cos yaw, sin yaw)), the rows'
 * spacing (between a place and the one two behind it). */
struct GridModel {
    const void *key = nullptr;                          /* the runway's grid records */
    f32 lap = 0.0f;
    int count = 0;
    bool line = false;                                  /* the racing line placed them */
    f32 d[16];
    f32 lat[16];
    f32 rowGap = 0.0f;
    /* the places logged (PC 2026-12-04: each place's own flag - the cars
     * are placed in their entry order, not their places', so a high-water
     * mark of the places skipped most of them) */
    bool logged[PC_RACE_CARS_MAX] = {};
    /* PC (2026-12-04): the made places of a race of madeCars cars */
    int madeCars = 0;
    MadePlace made[PC_RACE_CARS_MAX] = {};
};
GridModel g_grid;

constexpr f32 kPi = 3.14159265f;

/* A made place's footprint against the walls: from the car's front, the
 * longest and widest of the game's cars with a little room.  (A grid
 * place is the car's front: DynCar_initialize puts the body lenFront
 * behind it, start types 0 and 8.)  PC (2026-12-04): against the other
 * cars too - its centre and half length (place_near_car). */
constexpr f32 kCarLength = 5.4f, kCarHalfWidth = 1.2f, kCarFrontRoom = 0.4f;
constexpr f32 kCarHalfLength = (kCarLength + kCarFrontRoom) / 2.0f;
constexpr f32 kCarCentreBack = (kCarLength - kCarFrontRoom) / 2.0f;

/* PC (2026-12-04, user: "fix it by moving such a car a few metres along the
 * line until it is clear"): how far a made place with no clear place
 * across the road there is moved along the line, a metre at a time: behind
 * or ahead up to kMoveMost m, then on behind up to kMoveFar m (a road one
 * car wide, rows of two closer than two cars' length: Cote d'Azur's back
 * of the grid with 99 cars - each car a little further back than the one
 * before it) */
constexpr int kMoveMost = 12, kMoveFar = 200;

/* The racing line `dist' m from the start line: x, y, ground height,
 * heading (PC 2026-12-04: and the runway sector of its road, unless NULL);
 * false without a racing line. */
bool line_at(DynamicsConductor *dc, int dist, f32 *x, f32 *y, f32 *h, f32 *yaw, int *roadSector = NULL)
{
    int sector = -1;
    const bool on = dc->racingLinePoint(&sector, x, y, h, yaw, dist) != 0;
    if (roadSector != NULL)
        *roadSector = sector;
    return on;
}

/* (place_on_road's walls) */
struct PlaceWalls {
    f32 x, y;                                           /* the racing line there */
    f32 fx, fy, sx, sy;                                 /* forward, across */
    f32 acrossMin, acrossMax;                           /* the strip, from the line */
    bool hit;
};

/* The wall segment w -> its next against the strip: its ends in the line's
 * frame, clipped to the rectangle axis by axis.  (A RunwayPointFunc; the box
 * plane's (x, y) is the wall's (x, -z), as T376's.) */
void place_wall_cb(const WallSeg *w, void *ctx)
{
    PlaceWalls *p = static_cast<PlaceWalls *>(ctx);
    if (p->hit || (w->flags & WALL_SOFT))
        return;
    const WallSeg *n = w + 1;
    if (w->link < 0)
        n += w->link;
    const f32 ax = w->x - p->x, ay = -w->z - p->y, bx = n->x - p->x, by = -n->z - p->y;
    const f32 from[2] = {ax * p->fx + ay * p->fy, ax * p->sx + ay * p->sy};
    const f32 to[2] = {bx * p->fx + by * p->fy, bx * p->sx + by * p->sy};
    const f32 lo[2] = {-kCarLength, p->acrossMin}, hi[2] = {kCarFrontRoom, p->acrossMax};
    f32 t0 = 0.0f, t1 = 1.0f;
    for (int k = 0; k < 2; k++) {
        const f32 d = to[k] - from[k];
        if (d == 0.0f) {
            if (from[k] < lo[k] || hi[k] < from[k])
                return;
            continue;
        }
        f32 a = (lo[k] - from[k]) / d, b = (hi[k] - from[k]) / d;
        if (b < a) {
            const f32 s = a;
            a = b;
            b = s;
        }
        if (t0 < a)
            t0 = a;
        if (b < t1)
            t1 = b;
        if (t1 < t0)
            return;
    }
    p->hit = true;
}

/* A car's place, its front `lat' m across the racing line's point x, y
 * (heading a, the line's height h), on the course's road: its footprint - the
 * front, 4 m back, 1 m to each side 2 m back - on the runway and on none of
 * its off-course surfaces (grass, sand, gravel: ground_is_off_course), and no
 * solid wall across the car or between it and the line.  The runway runs on
 * under some walls and past them: a car in a wall is pushed out of it at once
 * and its first frames depend on what it was left with; a car past one is
 * clear of it but outside the course, and the line never is.  The walls of
 * the sector of the line there and its neighbours, as a car's own
 * collisions.  PC (2026-12-04): `sector' the line's road there (-1: none
 * known) - the runway query takes the highest road at a point of the
 * sectors it may look at, every sector without one: under a bridge the
 * bridge, its surfaces and walls; with it, that road and its neighbours. */
bool place_on_road(RaceCourse *course, f32 x, f32 y, f32 lat, f32 h, f32 a, int sector)
{
    static const f32 probe[4][2] = {{0.0f, 0.0f}, {-4.0f, 0.0f}, {-2.0f, -1.0f}, {-2.0f, 1.0f}};
    const f32 fx = -sinf(a), fy = cosf(a);              /* forward */
    const f32 sx = cosf(a), sy = sinf(a);               /* across */
    for (const f32 *p : probe) {
        const f32 across = lat + p[1];
        RunwayContact c;
        memset(&c, 0, sizeof(c));
        c.x = x + fx * p[0] + sx * across;
        c.y = h + 1.0f;
        c.z = -(y + fy * p[0] + sy * across);
        c.sector = sector;
        course->getContact(&c);
        if (c.offRoad != 0 || ground_is_off_course(&c))
            return false;
    }
    RunwayContact line;
    memset(&line, 0, sizeof(line));
    line.x = x;
    line.y = h + 1.0f;
    line.z = -y;
    line.sector = sector;
    course->getContact(&line);
    /* the car and the strip between it and the line (PC 2026-12-04: was a
     * car's half width past the line too - beside a line by a wall, as a
     * bend's inside, no place across the road was clear) */
    const f32 carMin = lat - kCarHalfWidth, carMax = lat + kCarHalfWidth;
    PlaceWalls walls = {x, y, fx, fy, sx, sy, carMin < 0.0f ? carMin : 0.0f, carMax > 0.0f ? carMax : 0.0f, false};
    const f32 reach = kCarLength + kCarHalfWidth + fabsf(lat);
    course->forEachPoint(place_wall_cb, &walls, line.sector, x - reach, -y - reach, x + reach, -y + reach);
    return !walls.hit;
}

/* The grid of `course' against the racing line (once per course). */
void model_grid(DynamicsConductor *dc, const Runway *rw)
{
    const f32 lap = dc->getLapLength();
    if (g_grid.key == rw->grid && g_grid.lap == lap)
        return;
    g_grid = GridModel();
    g_grid.key = rw->grid;
    g_grid.lap = lap;
    int n = *(const int *)rw->unk_28;                   /* the grid's record count */
    g_grid.count = n < 0 ? 0 : n > 16 ? 16 : n;
    if (g_grid.count == 0)
        return;
    f32 x, y, h, yaw;
    if (!line_at(dc, 0, &x, &y, &h, &yaw))
        return;                                         /* no racing line */
    const int lo = -(int)(lap - 30.0f < 800.0f ? lap - 30.0f : 800.0f), hi = 60;
    for (int i = 0; i < g_grid.count; i++) {
        const f32 gx = rw->grid[i].x, gy = -rw->grid[i].z;
        f32 best = 3.4e38f;
        int bd = 0;
        for (int d = lo; d <= hi; d += 2)
            if (line_at(dc, d, &x, &y, &h, &yaw)) {
                const f32 e = (gx - x) * (gx - x) + (gy - y) * (gy - y);
                if (e < best) {
                    best = e;
                    bd = d;
                }
            }
        for (int d = bd - 2; d <= bd + 2; d++)
            if (line_at(dc, d, &x, &y, &h, &yaw)) {
                const f32 e = (gx - x) * (gx - x) + (gy - y) * (gy - y);
                if (e < best) {
                    best = e;
                    bd = d;
                }
            }
        line_at(dc, bd, &x, &y, &h, &yaw);
        /* forward (-sin, cos), across (cos, sin): DynCar_initialize's axes */
        const f32 along = (gx - x) * -sinf(yaw) + (gy - y) * cosf(yaw);
        g_grid.d[i] = (f32)bd + along;
        g_grid.lat[i] = (gx - x) * cosf(yaw) + (gy - y) * sinf(yaw);
    }
    /* the places from the front back (a course may list them out of order:
     * a user's log had its 3rd place behind its 4th) */
    for (int i = 1; i < g_grid.count; i++)
        for (int k = i; k > 0 && g_grid.d[k] > g_grid.d[k - 1]; k--) {
            const f32 d = g_grid.d[k], lat = g_grid.lat[k];
            g_grid.d[k] = g_grid.d[k - 1];
            g_grid.lat[k] = g_grid.lat[k - 1];
            g_grid.d[k - 1] = d;
            g_grid.lat[k - 1] = lat;
        }
    f32 gap = 16.0f;
    if (g_grid.count >= 3) {
        f32 sum = 0.0f;
        for (int i = 0; i + 2 < g_grid.count; i++)
            sum += g_grid.d[i] - g_grid.d[i + 2];
        gap = sum / (f32)(g_grid.count - 2);
    } else if (g_grid.count == 2) {
        gap = 2.0f * (g_grid.d[0] - g_grid.d[1]);
    }
    if (!(gap >= 4.0f && gap <= 60.0f))
        gap = 16.0f;
    g_grid.rowGap = gap;
    g_grid.line = true;
    printf("PC: grid: %d places on the course; the racing line puts them (front to back) at", g_grid.count);
    for (int i = 0; i < g_grid.count; i++)
        printf(" %.1f m (%+.1f m across)%s", g_grid.d[i], g_grid.lat[i], i + 1 < g_grid.count ? "," : "");
    printf("; rows %.1f m apart\n", gap);
}

/* The racing line `dist' m from the start line (between its metre points):
 * as line_at. */
bool line_point(DynamicsConductor *dc, f32 dist, f32 *x, f32 *y, f32 *h, f32 *a, int *road)
{
    const int di = (int)floorf(dist + 0.5f);
    const f32 frac = dist - (f32)di;
    if (!line_at(dc, di, x, y, h, a, road))
        return false;
    *x -= frac * sinf(*a);
    *y += frac * cosf(*a);
    return true;
}

/* A car at x, y (heading a) against the other cars' places (n of them: x,
 * y, heading): true when its footprint (place_on_road's: from the front
 * kCarLength back, kCarHalfWidth to each side, kCarFrontRoom ahead) and one
 * of theirs overlap - no axis of the two (each one's forward and across)
 * parts them; in a bend two places a row apart along the lap may stand
 * side by side or on each other. */
bool place_near_car(f32 x, f32 y, f32 a, const f32 (*cars)[3], int n)
{
    const f32 cx = x + kCarCentreBack * sinf(a), cy = y - kCarCentreBack * cosf(a);  /* its centre */
    for (int i = 0; i < n; i++) {
        const f32 b = cars[i][2];
        const f32 dx = cars[i][0] + kCarCentreBack * sinf(b) - cx, dy = cars[i][1] - kCarCentreBack * cosf(b) - cy;
        if (dx * dx + dy * dy > 4.0f * (kCarHalfLength * kCarHalfLength + kCarHalfWidth * kCarHalfWidth))
            continue;
        const f32 axes[4][2] = {{-sinf(a), cosf(a)}, {cosf(a), sinf(a)}, {-sinf(b), cosf(b)}, {cosf(b), sinf(b)}};
        bool parted = false;
        for (const f32 *u : axes) {
            /* each footprint's reach along u: its half length on its forward
             * axis, its half width on its across axis */
            const f32 reach = kCarHalfLength * (fabsf(axes[0][0] * u[0] + axes[0][1] * u[1]) +
                                                fabsf(axes[2][0] * u[0] + axes[2][1] * u[1])) +
                              kCarHalfWidth * (fabsf(axes[1][0] * u[0] + axes[1][1] * u[1]) +
                                               fabsf(axes[3][0] * u[0] + axes[3][1] * u[1]));
            if (fabsf(dx * u[0] + dy * u[1]) >= reach) {
                parted = true;
                break;
            }
        }
        if (!parted)
            return true;
    }
    return false;
}

/* A made place at the line's point x, y (heading a, height h, road
 * sector): the grid's offset across the line (own), nearer the line while
 * that would put the car off the road, in a wall or past one (the line may
 * run by an edge behind the grid), then a little past it - the first clear
 * one (place_on_road; and, with cars, away from their places).  *lat its
 * offset; false: none. */
bool place_across(RaceCourse *course, f32 x, f32 y, f32 h, f32 a, int road, f32 own, f32 *lat,
                  const f32 (*cars)[3] = NULL, int n = 0)
{
    static const f32 kShares[] = {1.0f, 0.75f, 0.5f, 0.25f, 0.0f, -0.25f, -0.5f};
    for (f32 share : kShares) {
        const f32 l = own * share;
        if (n > 0 && place_near_car(x + l * cosf(a), y + l * sinf(a), a, cars, n))
            continue;
        if (place_on_road(course, x, y, l, h, a, road)) {
            *lat = l;
            return true;
        }
    }
    return false;
}

/* The made places of a race of `cars' cars on the course of g_grid (its
 * line: model_grid), from grid place `first' (the course's own before it,
 * rw's records), front to back: each at its row (the grid's last two places
 * a row gap apart, by turns, behind the grid) across the road as clear
 * (place_across) and away from the places before it (PC 2026-12-04: a place
 * pulled to the line could stand on the other side's car - Cote d'Azur's
 * rows are 9.5 m apart, its sides 4 m).  PC (2026-12-04, user: "fix it by
 * moving such a car a few metres along the line until it is clear"): one
 * with no such place there (the line close by a wall: Tokyo R246, Cote
 * d'Azur, Seattle, Route 5 with 99 cars) is moved along the line a metre at
 * a time, behind then ahead, up to kMoveMost m, then on behind up to
 * kMoveFar m, to the first one that is still behind the place before it
 * (the grid's order); none: on the line at its row, as before. */
void model_made(DynamicsConductor *dc, RaceCourse *course, const Runway *rw, int first, int cars)
{
    cars = cars > PC_RACE_CARS_MAX ? PC_RACE_CARS_MAX : cars;
    if (g_grid.madeCars == cars)
        return;
    g_grid.madeCars = cars;
    memset(g_grid.made, 0, sizeof(g_grid.made));
    if (!g_grid.line)
        return;
    f32 placed[PC_RACE_CARS_MAX][3];                    /* the places before this one: x, y, heading */
    int n = 0;
    for (int i = 0; i < first && i < cars; i++) {       /* the course's own (record 0's heading, as retail) */
        placed[n][0] = rw->grid[i].x;
        placed[n][1] = -rw->grid[i].z;
        placed[n][2] = course->getGridAngle(0);
        n++;
    }
    /* the place before's distance along the line: a moved place stays
     * behind it (the grid's order) */
    f32 before = g_grid.count > 0 ? g_grid.d[g_grid.count - 1] : 0.0f;
    for (int k = first; k < cars; k++) {
        MadePlace &m = g_grid.made[k];
        const int e = k - g_grid.count;                 /* the made places' index */
        const int j = g_grid.count >= 2 ? g_grid.count - 2 + (e % 2) : 0;
        const int row = g_grid.count >= 2 ? e / 2 + 1 : e + 1;
        m.rowDist = g_grid.d[j] - (f32)row * g_grid.rowGap;
        m.dist = m.rowDist;
        m.own = g_grid.count >= 2 ? g_grid.lat[j] : 0.0f;
        m.sector = -1;
        f32 x, y, h, a;
        if (!(m.dist > -(g_grid.lap - 30.0f)) || !line_point(dc, m.dist, &x, &y, &h, &a, &m.sector))
            continue;                                   /* NONE: past the lap / no line */
        f32 lat = 0.0f;
        /* (its row behind the place before it: that one was not moved back
         * level with it or past it) */
        m.kind = m.rowDist < before && place_across(course, x, y, h, a, m.sector, m.own, &lat, placed, n)
                     ? MadePlace::CLEAR
                     : MadePlace::ON_LINE;
        for (int step = 1; step <= kMoveFar && m.kind == MadePlace::ON_LINE; step++)
            for (int sign = -1; sign <= (step <= kMoveMost ? 1 : -1) && m.kind == MadePlace::ON_LINE; sign += 2) {
                const f32 dist = m.rowDist + (f32)(sign * step);
                f32 mx, my, mh, ma, ml;
                int road = -1;
                if (!(dist < before) || !(dist > -(g_grid.lap - 30.0f)) ||
                    !line_point(dc, dist, &mx, &my, &mh, &ma, &road) ||
                    !place_across(course, mx, my, mh, ma, road, m.own, &ml, placed, n))
                    continue;
                m.kind = MadePlace::MOVED;
                m.dist = dist;
                m.sector = road;
                x = mx;
                y = my;
                h = mh;
                a = ma;
                lat = ml;
            }
        m.lat = lat;
        m.x = x + lat * cosf(a);
        m.y = y + lat * sinf(a);
        m.h = h;
        m.yaw = a;
        placed[n][0] = m.x;
        placed[n][1] = m.y;
        placed[n][2] = m.yaw;
        n++;
        before = m.dist;
    }
}

} // namespace

/* The block's own bytes (retail's size word) and its inline slots. */
constexpr int kInfoSize = 0x191C;
constexpr int kInfoSlots = 8;
static_assert(sizeof(RaceInfoSlot) == 0x280, "RaceInfoSlot");
static_assert(offsetof(RaceInfoBlock, slots) + kInfoSlots * sizeof(RaceInfoSlot) + 4 == kInfoSize, "the block");

int pc_race_info_size(int cars)
{
    cars = cars > PC_RACE_CARS_MAX ? PC_RACE_CARS_MAX : cars;
    return kInfoSize + (cars > kInfoSlots ? (cars - kInfoSlots) * (int)sizeof(RaceInfoSlot) : 0);
}

RaceInfoSlot *pc_race_info_slot(RaceInfoBlock *blk, int i)
{
    if (i < kInfoSlots)
        return &blk->slots[i];
    return (RaceInfoSlot *)((u8 *)blk + kInfoSize + (i - kInfoSlots) * (int)sizeof(RaceInfoSlot));
}

int pc_race_info_cars(const RaceInfoBlock *blk)
{
    const int n = blk->carCount;
    return n < 0 ? 0 : n > PC_RACE_CARS_MAX ? PC_RACE_CARS_MAX : n;
}

u8 *pc_race_info_end(const RaceInfoBlock *blk)
{
    /* by the cars, not the size word: Manager::save appends the records at
     * the size word and adds them to it */
    return (u8 *)blk + pc_race_info_size(pc_race_info_cars(blk));
}

void pc_car_runaway(const RaceCarState *car, const char *what, f32 value)
{
    /* once a car a race (its organization), a few lines at most a run */
    static const RaceCarState *logged[PC_RACE_CARS_MAX * 2];
    static const void *loggedOrg[PC_RACE_CARS_MAX * 2];
    static int lines;
    for (int i = 0; i < PC_RACE_CARS_MAX * 2; i++)
        if (logged[i] == car && loggedOrg[i] == car->org)
            return;
    if (lines >= 64)
        return;
    for (int i = 0; i < PC_RACE_CARS_MAX * 2; i++)
        if (logged[i] == NULL || loggedOrg[i] != car->org) {
            logged[i] = car;
            loggedOrg[i] = car->org;
            break;
        }
    lines++;
    const DynCarState *st = &car->st;
    printf("PC: car %d's physics ran away: %s %g (driver %d, control %d, rank %d, lap %d at %.1f m; "
           "at %.1f %.1f %.1f, speed %.1f m/s; wheels' speed %.1f %.1f %.1f %.1f m/s on surfaces %d %d %d %d, "
           "loads %.0f %.0f %.0f %.0f N; gear %d, rpm %d; physics threads %d)\n",
           st->carIndex, what, value, st->driver, st->ctrlMode, st->rank, st->lap, st->lapDistance,
           st->pos[0], st->pos[1], st->pos[2], st->speedX, st->wheel[0].spin, st->wheel[1].spin,
           st->wheel[2].spin, st->wheel[3].spin, st->wheel[0].surface, st->wheel[1].surface,
           st->wheel[2].surface, st->wheel[3].surface, st->wheel[0].load, st->wheel[1].load,
           st->wheel[2].load, st->wheel[3].load, st->gear, (int)st->rpm, pc_physics_threads());
}

int pc_race_cars(int own)
{
    /* PC (2026-11-29, user: "Cars in a race: Need Original > Custom, and
     * anywhere from 2 - 32"): original - every race its own; custom - the
     * races with opponents (2 cars of their own or more: PC 2026-12-03, an
     * event's own past 6 too, pc_event_cars) take the setting's cars, 2 ..
     * 32 (6 .. 32 before, and no mode).  PC (2026-12-03, user: "Original,
     * Custom, Custom (Extended) Under extended, it raises the cap from 32 to
     * 99"): extended as custom, 2 .. 99 (settings::race_cars holds the
     * number to the mode's cap) */
    if (settings::race_cars_mode() == settings::RaceCarsMode::original || own < 2)
        return own;
    int n = settings::race_cars();
    n = n > PC_RACE_CARS_MAX ? PC_RACE_CARS_MAX : n < 2 ? 2 : n;
    /* a race the game runs with fewer than 6 (the rally 2, the wet courses
     * 4: its event's entry count, RaceInformation::setRaceCode, or its
     * course kind's, RaceSinglePlayerInformation::setCourseCode): that count
     * is its limit - the setting's cars up to it, past it with the override
     * alone (as before; a setting below the limit is new with 2 .. 5) */
    if (own < 6 && n > own && !settings::race_cars_override())
        return own;
    return n;
}

int pc_event_cars(RaceInformation *info, int classCount)
{
    /* GT3's races with opponents run 6 at most (the classes' count, capped
     * by the event's: RaceInformation::setRaceCode); a count below 6 is a
     * cap that stays (the event's own, or the arcade course kind's) */
    enum { GT3_RACE_CARS = 6 };
    if (classCount != GT3_RACE_CARS || info == NULL || info->db.event == NULL)
        return classCount;
    const int event = info->db.getEntries();
    if (event <= GT3_RACE_CARS)
        return classCount;
    /* PC (2026-12-03): up to PC_RACE_CARS_STANDARD (32), up to
     * PC_RACE_CARS_MAX (99) with the extended mode (was PC_RACE_CARS_MAX, 32) */
    const bool extended = settings::race_cars_mode() == settings::RaceCarsMode::extended;
    const int most = extended ? PC_RACE_CARS_MAX : PC_RACE_CARS_STANDARD;
    const int n = event > most ? most : event;
    printf("PC: race cars: %d, the event's own (EVENT.NumEntries %d; GT3's races at most %d%s)\n", n, event,
           (int)GT3_RACE_CARS, event > most ? (extended ? "; 99 at most" : "; 32 at most - 99 with the extended mode")
                                            : "");
    return n;
}

/* PC (2026-12-04): pc_race_cars.h */
void pc_grid_begin(void)
{
    g_grid = GridModel();
}

/* PC (2026-11-30): pc_race_cars.h */
int pc_grid_beside(RaceCourse *course, const f32 other[3], f32 otherYaw, f32 pos[3], f32 *yaw)
{
    /* forward (-sin, cos), across (cos, sin): DynCar_initialize's axes */
    const f32 sx = cosf(otherYaw), sy = sinf(otherYaw);
    const f32 own = (pos[0] - other[0]) * sx + (pos[1] - other[1]) * sy;    /* the car's lane, from the other's */
    const f32 side = own < 0.0f ? -1.0f : 1.0f;
    const f32 wide = fabsf(own) < PC_GRID_BESIDE_MIN ? PC_GRID_BESIDE_MIN : fabsf(own);
    /* its own lane (a car's width from the other at least), then nearer the
     * other, then the other side: the first place that is on the road with
     * no wall in it or between the two (place_on_road, from the other's
     * place: that one is the course's own) */
    const f32 tries[4] = {side * wide, side * PC_GRID_BESIDE_MIN, -side * wide, -side * PC_GRID_BESIDE_MIN};
    for (int i = 0; i < 4; i++) {
        if (i > 0 && tries[i] == tries[i - 1])
            continue;
        if (!place_on_road(course, other[0], other[1], tries[i], other[2], otherYaw, -1))
            continue;
        pos[0] = other[0] + tries[i] * sx;
        pos[1] = other[1] + tries[i] * sy;
        pos[2] = other[2];
        *yaw = otherYaw;
        return i == 0 ? 1 : 2;
    }
    return 0;
}

int pc_grid_start(DynamicsConductor *dc, RaceCourse *course, int order, f32 pos[3], f32 *yaw, int *sector)
{
    const Runway *rw = course->data->runway;
    const int n = *(const int *)rw->unk_28;
    if (sector != NULL)
        *sector = -1;                                   /* (the course's places: retail's query, no hint) */
    if (order < n || n <= 0) {
        /* the course's own place (retail: every heading record 0's) */
        const RunwayGrid &g = rw->grid[order < n ? order : 0];
        pos[0] = g.x;
        pos[1] = -g.z;
        pos[2] = g.y;
        *yaw = course->getGridAngle(0);
        return 0;
    }
    model_grid(dc, rw);
    /* PC (2026-12-04): the race's made places at once (model_made: a place
     * moved along the line keeps clear of the others) */
    model_made(dc, course, rw, n, order < dc->carCount ? dc->carCount : order + 1);
    const MadePlace *m = order < PC_RACE_CARS_MAX ? &g_grid.made[order] : NULL;
    if (m != NULL && m->kind != MadePlace::NONE) {
        pos[0] = m->x;
        pos[1] = m->y;
        pos[2] = m->h;
        *yaw = m->yaw;
        /* PC (2026-12-04, user: "Mid-field bridge: One car gets mis-placed
         * on the bridge above instead of the road undeath it"): the car is
         * put on the line's road (DynCar_place's query, its sector hint), not
         * on the highest road there - a bridge over it */
        if (sector != NULL)
            *sector = m->sector;
        if (!g_grid.logged[order]) {
            g_grid.logged[order] = true;
            if (m->kind == MadePlace::ON_LINE)
                printf("PC: grid: place %d made %.1f m along the racing line, on it: no clear place across the road "
                       "there, %d m behind or ahead or %d m behind\n", order + 1, m->dist, kMoveMost, kMoveFar);
            else if (m->kind == MadePlace::MOVED)
                printf("PC: grid: place %d made %.1f m along the racing line (moved %+.1f m from its row's %.1f m: no "
                       "clear place across the road there), %+.1f m across (the grid's %+.1f m)\n", order + 1, m->dist,
                       m->dist - m->rowDist, m->rowDist, m->lat, m->own);
            else if (m->lat != m->own)
                printf("PC: grid: place %d made %.1f m along the racing line, %+.1f m across (the grid's %+.1f m: off "
                       "the road, in a wall or past one, or by a car ahead there)\n", order + 1, m->dist, m->lat,
                       m->own);
            else if (order + 1 == PC_RACE_CARS_MAX || order + 1 == settings::race_cars())
                printf("PC: grid: place %d made %.1f m along the racing line, %+.1f m across\n", order + 1, m->dist,
                       m->lat);
        }
        /* PC (2026-12-03): behind the line - lap 0 (pc_race_cars.h) */
        return m->dist < 0.0f ? 1 : 0;
    }
    /* no racing line, or past the lap: an existing place */
    const RunwayGrid &g = rw->grid[order % n];
    pos[0] = g.x;
    pos[1] = -g.z;
    pos[2] = g.y;
    *yaw = course->getGridAngle(0);
    if (order < PC_RACE_CARS_MAX && !g_grid.logged[order]) {
        g_grid.logged[order] = true;
        printf("PC: grid: place %d at the course's place %d (no racing line for it)\n", order + 1, order % n + 1);
    }
    return 0;
}
