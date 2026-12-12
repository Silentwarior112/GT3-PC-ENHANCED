/* pc_tyre_wear.cpp - the tyre wear kept GT3's, and its readout
 * (pc_tyre_wear.h).  No original: new PC code. */
#include "game/app/pc_tyre_wear.h"
#include "game/app/pc_race_cars.h"                      /* PC_RACE_CARS_MAX */
#include "game/car/physics/T302_car_state.h"            /* RaceCarState, DynCarState, DynWheel */
#include "game/car/physics/T327_wear_curve.h"           /* WearCurve */
#include "game/race/core/T129_race_base.h"              /* RaceInfoBlock */
#include "game/race/dynamics/T305_dynamics_conductor.h" /* DynamicsConductor (wear, the clock) */
#include "platform/settings.h"
#include "platform/wear_osd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <unordered_set>

namespace {

/* The races that wear by the sound's volume: saved before 2026-11-28 (the
 * game's thread alone: the organizations' making, car_step's
 * tyre_sound_update - not one of the threaded own steps). */
std::unordered_set<const RaceOrganization *> g_bySound;
/* pc_tyre_wear_by_sound's last organization and its answer, so the cars'
 * calls do not hash; reset with every change. */
const RaceOrganization *g_lastOrg;
int g_lastBySound;

/* The mark of a race that wore GT3's way: the first car slot's spare bytes
 * (RaceInfoSlot.unk_1FD, cleared with the slots by RaceBase::virtual_7 in
 * every block ever written), 'W' then the version: 1 (2026-11-28). */
constexpr u8 kMark = 'W', kVersion = 1;

void forget(const RaceOrganization *org)
{
    g_bySound.erase(org);
    g_lastOrg = NULL;
    g_lastBySound = 0;
}

/* GT3PC_TYRE_WEAR_BY_SOUND=1 (a test switch): every race wears by the
 * sound's volume, as the builds before 2026-11-28 - to set the two side by
 * side (-1: not read yet). */
int g_forced = -1;

bool forced_by_sound()
{
    if (g_forced < 0) {
        const char *e = getenv("GT3PC_TYRE_WEAR_BY_SOUND");
        g_forced = e != NULL && atoi(e) > 0 ? 1 : 0;
        if (g_forced != 0)
            printf("PC: tyre wear: GT3PC_TYRE_WEAR_BY_SOUND: every race wears by the tarmac squeal's volume, as the"
                   " builds before 2026-11-28\n");
    }
    return g_forced != 0;
}

/* The readout's level (-1: not read yet). */
int g_readout = -1;

/* The log's 10 s steps: each car's last one written (-1: none) and the
 * race clock then, ms (a clock that went back: another race). */
constexpr u32 kLogStepMs = 10000;
int g_logStep[PC_RACE_CARS_MAX];
u32 g_logClock[PC_RACE_CARS_MAX];
bool g_logReady;

/* The panel's rates: the shown car's wear half a second of the race ago. */
const RaceCarState *g_rateCar;
u32 g_rateClock;
f32 g_rateWear[4];
int g_rate[4];                              /* a second's wear */

const char *const kWheel[4] = {"FL", "FR", "RL", "RR"};

/* A wear value as a whole number for the texts (the game's printf has no
 * C library floats: T533). */
int whole(f32 v)
{
    if (!(v == v))
        return 0;
    if (v > 2.0e9f)
        return 2000000000;
    if (v < -2.0e9f)
        return -2000000000;
    return (int)(v < 0.0f ? v - 0.5f : v + 0.5f);
}

} // namespace

void pc_tyre_wear_bind(RaceOrganization *org)
{
    forget(org);
}

void pc_tyre_wear_store(RaceInfoBlock *blk, const RaceOrganization *org)
{
    if (g_bySound.count(org) != 0 || forced_by_sound())
        return;                             /* (a race saved before, saved again: as it was) */
    blk->slots[0].unk_1FD[0] = kMark;
    blk->slots[0].unk_1FD[1] = kVersion;
}

void pc_tyre_wear_load(RaceOrganization *org, const RaceInfoBlock *blk)
{
    forget(org);
    if (org == NULL || blk == NULL)
        return;
    if (blk->slots[0].unk_1FD[0] == kMark && blk->slots[0].unk_1FD[1] != 0)
        return;
    g_bySound.insert(org);
    printf("PC: tyre wear: the race was saved before 2026-11-28: where its tyres wear they wear as it ran, by the"
           " tarmac squeal's volume\n");
}

int pc_tyre_wear_by_sound(const RaceCarState *car)
{
    const RaceOrganization *org = car->org;
    if (org != g_lastOrg) {
        g_lastOrg = org;
        g_lastBySound = g_bySound.count(org) != 0 || forced_by_sound() ? 1 : 0;
    }
    return g_lastBySound;
}

int pc_tyre_wear_readout(void)
{
    if (g_readout < 0) {
        const char *e = getenv("GT3PC_TYRE_WEAR");
        int level = e != NULL ? atoi(e) : (settings::debug_tire_wear_values() ? 1 : 0);
        if (level < 0)
            level = 0;
        if (level > 2)
            level = 2;
        g_readout = level;
        if (level != 0)
            printf("PC: tyre wear: the readout is on (%s): the wear values as the game holds them, worn out at the"
                   " rules' twMaxTireWear x 10000; \"by the sound\": what the tarmac squeal's volume would have worn"
                   " (the builds before 2026-11-28)\n", level == 2 ? "every car" : "the players' cars");
    }
    return g_readout;
}

void pc_tyre_wear_step(RaceCarState *car)
{
    const int level = pc_tyre_wear_readout();
    const DynCarState *st = &car->st;
    const int n = st->carIndex;
    if (level == 0 || n >= PC_RACE_CARS_MAX)
        return;
    if (level < 2 && st->driver == DRIVER_COMPUTER)
        return;
    if (!g_logReady) {
        for (int i = 0; i < PC_RACE_CARS_MAX; i++)
            g_logStep[i] = -1;
        g_logReady = true;
    }
    const u32 clock = car->dc->getClockMs();
    if (clock < g_logClock[n])
        g_logStep[n] = -1;                  /* another race */
    g_logClock[n] = clock;
    const int step = (int)(clock / kLogStepMs);
    if (step == g_logStep[n])
        return;
    const WearCurve *wc = &car->dc->wear;
    if (g_logStep[n] < 0) {
        /* the race's first line of the car: what its wear runs on */
        const CarDynamics *p = &car->params;
        char line[512];
        snprintf(line, sizeof(line),
                 "car %d (%s): the curve: new %d (grip x %.3f), good %d (x %.3f), terminal %d (x %.3f), worn out %d"
                 " (x %.3f), pit below x %.3f; slip cap %.2f; the load term %.1f + load x %.4f front, %.1f + load x"
                 " %.4f rear; by %s volume",
                 n, st->driver == DRIVER_COMPUTER ? "computer" : "player", whole(wc->x0), 1.0f - wc->y0,
                 whole(wc->x1), 1.0f - wc->y1, whole(wc->x2), 1.0f - wc->y2, whole(wc->x3), 1.0f - wc->y3,
                 wc->pitGrip, wc->slipCap, p->wearBase[0], p->wearLoad[0], p->wearBase[1], p->wearLoad[1],
                 pc_tyre_wear_by_sound(car) ? "the sound's" : "GT3's own");
        printf("PC: tyre wear: %s\n", line);
    }
    g_logStep[n] = step;
    printf("PC: tyre wear: car %d %d s lap %d: FL %d FR %d RL %d RR %d of %d | by the sound: %d %d %d %d\n", n,
           (int)(clock / 1000), (int)st->lap, whole(st->wheel[0].wear), whole(st->wheel[1].wear),
           whole(st->wheel[2].wear), whole(st->wheel[3].wear), whole(wc->x3), whole(car->wearSound[0]),
           whole(car->wearSound[1]), whole(car->wearSound[2]), whole(car->wearSound[3]));
}

void pc_tyre_wear_show(RaceCarState *car)
{
    if (pc_tyre_wear_readout() == 0)
        return;
    if (car == NULL) {
        wear_osd::set(NULL, 0);
        return;
    }
    const DynCarState *st = &car->st;
    const WearCurve *wc = &car->dc->wear;
    char text[wear_osd::kLines][wear_osd::kLineSize];
    const char *lines[wear_osd::kLines];
    for (int i = 0; i < wear_osd::kLines; i++)
        lines[i] = text[i];
    if (wc->x3 == 0.0f) {
        snprintf(text[0], sizeof(text[0]), "TYRE WEAR: OFF IN THIS RACE");
        wear_osd::set(lines, 1);
        return;
    }
    /* the rates: a second's wear, measured over half a second of the race */
    const u32 clock = car->dc->getClockMs();
    if (car != g_rateCar || clock < g_rateClock) {
        g_rateCar = car;
        g_rateClock = clock;
        for (int i = 0; i < 4; i++) {
            g_rateWear[i] = st->wheel[i].wear;
            g_rate[i] = 0;
        }
    } else if (clock - g_rateClock >= 500) {
        const f32 seconds = (f32)(clock - g_rateClock) * 0.001f;
        for (int i = 0; i < 4; i++) {
            g_rate[i] = whole((st->wheel[i].wear - g_rateWear[i]) / seconds);
            g_rateWear[i] = st->wheel[i].wear;
        }
        g_rateClock = clock;
    }
    snprintf(text[0], sizeof(text[0]), "TYRE WEAR  WORN OUT AT %d  CAR %d  %s", whole(wc->x3), (int)st->carIndex,
             pc_tyre_wear_by_sound(car) ? "BY THE SOUND (A RACE SAVED BEFORE)" : "GT3");
    for (int i = 0; i < 4; i++) {
        const DynWheel *w = &st->wheel[i];
        snprintf(text[1 + i], sizeof(text[1 + i]), "%s %7d %5.1f%%  GRIP %.3f  %+5d/S  BY THE SOUND %7d", kWheel[i],
                 whole(w->wear), w->wear * 100.0f / wc->x3, w->wearGrip, g_rate[i], whole(car->wearSound[i]));
    }
    wear_osd::set(lines, 1 + 4);
}
