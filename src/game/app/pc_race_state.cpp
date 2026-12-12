/* pc_race_state.cpp - PC (2026-11-30, ROADMAP 112): a running race's state
 * kept and put back - Race Rewind and Quick Save / Resume (see
 * pc_race_state.h).  No original. */
#include "libc.h"
#include "game/app/pc_race_state.h"

#include "game/app/T000_main.h"                 /* main_gtmode_race, main_championship */
#include "game/app/pc_course_pick.h"            /* pc_race_laps */
#include "game/app/pc_new_game.h"               /* pc_loaded_game */
#include "game/app/pc_coop.h"                   /* PC (2026-11-30, ROADMAP 113): player 2 (its section CO2P) */
#include "game/app/pc_race_cars.h"              /* PC_REPLAY_DATA_SIZE, pc_race_info_end */
#include "game/car/physics/T302_car_state.h"    /* RaceCarState, car_lap_display */
#include "game/data/T050_country.h"             /* set_country */
#include "game/data/T484_race_database.h"       /* RaceDataBase (the race's laps) */
#include "game/menu/gtmode/T036_garage_car.h"   /* GarageCar */
#include "game/race/core/T121_race_entry.h"     /* RaceEntryBase, RaceEntryCar */
#include "game/race/core/T123_race_setup.h"     /* race_organization_create */
#include "game/race/core/T125_race_organization.h"
#include "game/race/core/T129_race_base.h"      /* RaceBase, RaceInfoBlock */
#include "game/race/core/T132_race_basic.h"     /* RaceBasic (the pause) */
#include "game/race/core/T149_race_replay_information.h"   /* RaceReplayInformation */
#include "game/race/core/T413_race_input.h"     /* RaceInput, g_002DFB58 */
#include "game/race/display/T154_race_display.h"    /* RaceDisplayBase (laid out again after a rewind) */
#include "game/race/dynamics/T305_dynamics_conductor.h"
#include "game/race/dynamics/T318_control_record.h"     /* AutomobileControlRecord::Manager, g_003529B4 */
#include "game/race/modes/T133_race_single_player.h"    /* RaceSinglePlayer (the races kept) */
#include "game/race/modes/T139_race_solitaire.h"        /* RaceSolitaire (the time trial, free run, tests) */
#include "game/race/modes/T140_race_time_trial.h"      /* RaceTimeTrial (its display put back to racing) */
#include "game/race/modes/T144_race_license.h"          /* RaceLicense (its display put back to racing) */
#include "game/race/modes/race_solitaire_coop.h"        /* RaceSolitaireCoopCore (not kept: ROADMAP 113) */
#include "game/race/dynamics/T313_dc_free_run.h"        /* OneLapGhostInfo (the sector records) */
#include "game/race/modes/T151_race_championship.h"     /* RaceChampionshipInformation (suspend) */
#include "game/race/modes/race_pod_rules.h"             /* PodRaceRules, g_podRules */
#include "game/app/pc_clutch.h"                         /* pc_clutch_state_* */
#include "game/app/pc_rev_cut.h"                        /* pc_rev_cut_state_* */
#include "game/app/pc_shift.h"                          /* pc_shift_state_* */
#include "game/save/T429_game_status.h"         /* getGameStatus, GameStatus (serialize / restore) */
#include "platform/game_state.h"
#include "platform/language.h"                  /* language::current (a loaded game's country) */
#include "platform/osd.h"                       /* osd::show (a resumed race says so) */
#include "platform/ui_text.h"                   /* trf, N_ */

#include <algorithm>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "game/app/pc_progress.h"                /* pc_progress_event_title */

namespace {

using AutomobileControlRecord::Manager;
using game_state::Section;

/* The race clock (DynamicsConductor::clock) counts 1/3 ms, 50 a frame. */
const u32 kClockSecond = 3000;
/* A history image each half second of race time; the last minute kept. */
const u32 kHistoryStep = kClockSecond / 2;
const u32 kHistoryKeep = 60 * kClockSecond;
/* An image is kept as its difference to a base image, a new base taken
 * every kBaseEvery images (10 s): the difference stays small in a race whose
 * buffers fill (a time trial's lap records), each base shared by its images
 * and let go with the last of them. */
const int kBaseEvery = 20;
/* An input's sector records (RaceMemPool: 40 OneLapGhostInfo a car) */
const int kSectorRecords = 40;
/* RACE_EVENT_BGM's code of the race music (BGM_RACE, race_organization_
 * internal.h): a resumed race starts it again */
const int kBgmRace = 0x14;
/* The version of the parts (with their sizes: layout_signature). */
const u32 kLayoutVersion = 3;
/* A RaceInfoBlock's bytes as virtual_7 writes it (its size word; the struct
 * is 8 more with the u64s' alignment) */
const size_t kInfoBlockBytes = 0x191C;

/* ---- the parts of a race's state --------------------------------------------- */

enum PartKind : u8 {
    kConductorHead,                             /* DynamicsConductor up to its cars */
    kCar,                                       /* a car's RaceCarState */
    kConductorTail,                             /* the conductor after its cars */
    kOrganization,                              /* RaceOrganization */
    kEntries,                                   /* RaceEntryBase (the order lists' ends) */
    kEntryHead,                                 /* RaceEntryCar up to its information (the list links) */
    kEntryTimes,                                /* its lap times and records */
    kEntryTail,                                 /* from its input on (order, options, points, condition) */
    kRecord,                                    /* an input's control record (Manager and its Recorder) */
    kCamera,                                    /* the race's CameraManager (the view goes back with the race) */
    kPodRules,                                  /* the Pod race's stop-area rules (g_podRules), in a Pod race */
    /* a car's state the PC's own modules keep beside it (each through its
     * module's _state_save / _state_load, as bytes: kExt below) */
    kShiftState,                                /* the realistic gear shift's (game/app/pc_shift.h) */
    kRevCutState,                               /* the realistic rev limiter's (pc_rev_cut.h) */
    kClutchState,                               /* the clutch mode's (pc_clutch.h) */
    /* PC (2026-11-30): the time trial, free run and tests (RaceSolitaire) */
    kBuffer,                                    /* a record's buffer, an input's sector records (in place: the
                                                   lap slots move, a best lap is copied over) */
    kSolitaire,                                 /* RaceSolitaire's own (its pool, the ghost's kept flag, ...) */
    kPartKinds
};
const char *const kPartNames[kPartKinds] = {"conductor head", "car",       "conductor tail", "organization",
                                            "entries",        "entry head", "entry times",   "entry tail",
                                            "record",         "camera",     "pod rules",     "shift",
                                            "rev cut",        "clutch",     "buffer",        "solitaire"};

/* The modules' parts: their size, and a car's state out of / into them. */
struct Ext {
    u8 kind;
    int (*size)(void);
    void (*save)(const RaceCarState *car, void *out);
    void (*load)(const RaceCarState *car, const void *in);
};
const Ext kExts[] = {
    {kShiftState, pc_shift_state_size, pc_shift_state_save, pc_shift_state_load},
    {kRevCutState, pc_rev_cut_state_size, pc_rev_cut_state_save, pc_rev_cut_state_load},
    {kClutchState, pc_clutch_state_size, pc_clutch_state_save, pc_clutch_state_load},
};

struct Part {
    u8 *p;                                      /* where it is in this run (a module's part: the car) */
    u32 size;
    u32 off;                                    /* in the image */
    u8 kind;
    u8 index;                                   /* the car (the entry; a record: its input's car) */
    const Ext *ext = NULL;                      /* a module's part: through it, not a copy */
};

/* A part as the quick save keeps it. */
struct SavedPart {
    u8 kind;
    u8 index;
    u16 pad;
    u32 size;
    u32 off;
    u32 address;                                /* where it was in the run that saved it */
};

/* An object pointers of the race may point into (a resume moves such a
 * pointer from the saved run's object to this run's): the parts' whole
 * objects, the records' buffers. */
struct Region {
    u32 address;
    u32 size;
};

struct Layout {
    std::vector<Part> parts;
    u32 bytes = 0;
    /* the image's words that are pointers the race changes (the order lists'
     * links, a record's position): moved to this run's objects on a resume */
    std::vector<u32> pointers;
    std::vector<Region> regions;

    void region(const void *p, u32 size) { regions.push_back({(u32)(uintptr_t)p, size}); }

    u32 add(void *p, u32 size, u8 kind, int index, const Ext *ext = NULL)
    {
        Part pt;
        pt.p = (u8 *)p;
        pt.size = size;
        pt.off = (bytes + 7) & ~7u;
        pt.kind = kind;
        pt.index = (u8)index;
        pt.ext = ext;
        parts.push_back(pt);
        bytes = pt.off + size;
        return pt.off;
    }
    void pointer(u32 at) { pointers.push_back(at); }
    bool has(const void *p) const
    {
        for (const Part &pt : parts)
            if (pt.p == (const u8 *)p)
                return true;
        return false;
    }
};

/* The image offset of member m of the object at o (in part off). */
#define PART_MEMBER(off, o, m) ((off) + (u32)((const u8 *)&(o)->m - (const u8 *)(o)))

void add_record(Layout *L, Manager *m, int car)
{
    const u32 off = L->add(m, sizeof(Manager), kRecord, car);
    L->pointer(PART_MEMBER(off, m, rec.bits.start));
    L->pointer(PART_MEMBER(off, m, rec.bits.cur));
    L->pointer(PART_MEMBER(off, m, rec.header));
    L->pointer(PART_MEMBER(off, m, base));
    L->pointer(PART_MEMBER(off, m, slot));
    L->region(m, sizeof(Manager));
    L->region(m->base, (u32)g_003529B4);       /* its buffer (NULL: an empty region) */
}

/* The race's parts (its first frame: the entries, the conductor's cars and
 * the inputs are set up by then). */
bool build_layout(RaceBase *race, Layout *L)
{
    *L = Layout();
    RaceOrganization *org = race->org;
    DynamicsConductor *dc = race->dc;
    if (org == NULL || dc == NULL || org->entries == NULL)
        return false;
    RaceEntryBase *e = org->entries;
    const int n = e->count;
    if (n <= 0 || n > PC_RACE_CARS_MAX || e->cars == NULL)
        return false;

    u8 *d = (u8 *)dc;
    L->add(d, (u32)((u8 *)&dc->cars[0] - d), kConductorHead, 0);
    for (int i = 0; i < n; i++)
        L->add(&dc->cars[i], sizeof(RaceCarState), kCar, i);
    for (const Ext &x : kExts)
        for (int i = 0; i < n; i++)
            L->add(&dc->cars[i], (u32)x.size(), x.kind, i, &x);
    u8 *tail = (u8 *)&dc->course;
    L->add(tail, (u32)(d + sizeof(DynamicsConductor) - tail), kConductorTail, 0);
    L->add(org, sizeof(RaceOrganization), kOrganization, 0);
    CameraManager *cm = race->virtual_6();
    if (cm != NULL)
        L->add(cm, sizeof(CameraManager), kCamera, 0);
    if (g_podRules.dc == dc)
        L->add(&g_podRules, sizeof(PodRaceRules), kPodRules, 0);
    L->region(dc, sizeof(DynamicsConductor));
    L->region(org, sizeof(RaceOrganization));
    L->region(e, sizeof(RaceEntryBase));
    L->region(e->cars, (u32)(n * sizeof(RaceEntryCar *)));
    if (cm != NULL)
        L->region(cm, sizeof(CameraManager));
    const u32 eo = L->add(e, sizeof(RaceEntryBase), kEntries, 0);
    L->pointer(PART_MEMBER(eo, e, sortTop));
    L->pointer(PART_MEMBER(eo, e, sortEnd));
    L->pointer(PART_MEMBER(eo, e, rankTop));
    L->pointer(PART_MEMBER(eo, e, rankEnd));
    for (int i = 0; i < n; i++) {
        RaceEntryCar *c = e->cars[i];
        if (c == NULL)
            return false;
        u8 *b = (u8 *)c;
        const u32 ho = L->add(b, (u32)((u8 *)&c->info - b), kEntryHead, i);
        L->pointer(PART_MEMBER(ho, c, sortPrev));
        L->pointer(PART_MEMBER(ho, c, sortNext));
        L->pointer(PART_MEMBER(ho, c, rankPrev));
        L->pointer(PART_MEMBER(ho, c, rankNext));
        L->add(&c->lapTime, (u32)((u8 *)&c->model - (u8 *)&c->lapTime), kEntryTimes, i);
        L->add(&c->input, (u32)(b + sizeof(RaceEntryCar) - (u8 *)&c->input), kEntryTail, i);
        L->region(c, sizeof(RaceEntryCar));
    }
    for (int i = 0; i < n; i++) {
        RaceInput *in = e->cars[i]->input;
        if (in == NULL || in == &g_002DFB58 || L->has(&in->rec))
            continue;
        L->region(in, sizeof(RaceInput));
        add_record(L, &in->rec, i);
        if (in->bestLap != NULL && !L->has(in->bestLap))
            add_record(L, in->bestLap, i);
        if (in->lap != NULL && !L->has(in->lap))
            add_record(L, in->lap, i);
    }
    /* PC (2026-11-30): the time trial, free run and tests write their lap
     * records and sector snapshots into buffers in place (a lap's slots
     * move, a best lap is copied over the ghost's): the buffers whole, and
     * RaceSolitaire's own members (its pool, the ghost's flags) */
    if (RaceSolitaire *rs = dynamic_cast<RaceSolitaire *>(race)) {
        const size_t parts = L->parts.size();
        for (size_t k = 0; k < parts; k++) {
            if (L->parts[k].kind != kRecord)
                continue;
            u8 *buf = ((Manager *)L->parts[k].p)->base;
            if (buf != NULL && !L->has(buf))
                L->add(buf, (u32)g_003529B4, kBuffer, L->parts[k].index);
        }
        for (int i = 0; i < n; i++) {
            RaceInput *in = e->cars[i]->input;
            if (in != NULL && in != &g_002DFB58 && in->snapshots != NULL && !L->has(in->snapshots))
                L->add(in->snapshots, (u32)(kSectorRecords * sizeof(OneLapGhostInfo)), kBuffer, i);
        }
        u8 *o = (u8 *)rs;
        L->add(&rs->firstTransmission, sizeof(rs->firstTransmission), kSolitaire, 0);
        L->add(&rs->showGhost, (u32)((u8 *)&rs->pool - (u8 *)&rs->showGhost), kSolitaire, 1);
        L->add(&rs->pool, sizeof(rs->pool), kSolitaire, 2);
        L->add(&rs->timeStep, (u32)(o + sizeof(RaceSolitaire) - (u8 *)&rs->timeStep), kSolitaire, 3);
    }
    return true;
}

/* What the parts are in this build: a quick save of another is not read. */
u32 layout_signature()
{
    const u32 v[] = {kLayoutVersion,
                     (u32)sizeof(DynamicsConductor),
                     (u32)sizeof(RaceCarState),
                     (u32)sizeof(RaceOrganization),
                     (u32)sizeof(RaceEntryBase),
                     (u32)sizeof(RaceEntryCar),
                     (u32)sizeof(Manager),
                     (u32)sizeof(CameraManager),
                     (u32)sizeof(PodRaceRules),
                     (u32)pc_shift_state_size(),
                     (u32)pc_rev_cut_state_size(),
                     (u32)pc_clutch_state_size(),
                     (u32)sizeof(gt2k_game::GameStatus),
                     (u32)PC_RACE_CARS_MAX};
    u32 h = 2166136261u;
    for (u32 x : v)
        for (int k = 0; k < 4; k++)
            h = (h ^ ((x >> (k * 8)) & 0xFF)) * 16777619u;
    return h;
}

void capture(const Layout &L, u8 *img)
{
    for (const Part &pt : L.parts) {
        if (pt.ext != NULL)
            pt.ext->save((const RaceCarState *)pt.p, img + pt.off);
        else
            memcpy(img + pt.off, pt.p, pt.size);
    }
}

/* The record's partial byte back where its writer keeps it (the buffer may
 * hold the bits written after the image). */
void fix_records(const Layout &L)
{
    for (const Part &pt : L.parts) {
        if (pt.kind != kRecord)
            continue;
        BitStreamBuffer &b = ((Manager *)pt.p)->rec.bits;
        if (b.bits != 0 && b.cur != NULL)
            *b.cur = b.byte;
    }
}

void restore(const Layout &L, const u8 *img)
{
    for (const Part &pt : L.parts) {
        if (pt.ext != NULL)
            pt.ext->load((const RaceCarState *)pt.p, img + pt.off);
        else
            memcpy(pt.p, img + pt.off, pt.size);
    }
    fix_records(L);
}

/* ---- an image as its difference to the start's -------------------------------- */

void put_count(std::vector<u8> *o, u32 v)
{
    while (v >= 0x80) {
        o->push_back((u8)(v | 0x80));
        v >>= 7;
    }
    o->push_back((u8)v);
}

u32 get_count(const u8 **p, const u8 *end)
{
    u32 v = 0;
    for (int s = 0; *p < end && s < 35; s += 7) {
        const u8 b = *(*p)++;
        v |= (u32)(b & 0x7F) << s;
        if ((b & 0x80) == 0)
            break;
    }
    return v;
}

/* img xor base as runs: the equal bytes' count, then the count of the bytes
 * up to four equal ones in a row and those bytes (xor base). */
void encode(const u8 *img, const u8 *base, u32 n, std::vector<u8> *out)
{
    out->clear();
    u32 i = 0;
    while (i < n) {
        const u32 s = i;
        while (i + 8 <= n) {
            u64 a, b;
            memcpy(&a, img + i, 8);
            memcpy(&b, base + i, 8);
            if (a != b)
                break;
            i += 8;
        }
        while (i < n && img[i] == base[i])
            i++;
        if (i == n)
            break;
        u32 j = i, same = 0;
        while (j < n) {
            if (img[j] == base[j]) {
                if (++same == 4) {
                    j -= 3;
                    break;
                }
            } else {
                same = 0;
            }
            j++;
        }
        put_count(out, i - s);
        put_count(out, j - i);
        for (u32 k = i; k < j; k++)
            out->push_back(img[k] ^ base[k]);
        i = j;
    }
}

void decode(const std::vector<u8> &d, const u8 *base, u32 n, u8 *img)
{
    memcpy(img, base, n);
    const u8 *p = d.data(), *end = p + d.size();
    u32 i = 0;
    while (p < end && i < n) {
        i += get_count(&p, end);
        u32 l = get_count(&p, end);
        for (; l != 0 && i < n && p < end; l--, i++)
            img[i] ^= *p++;
    }
}

/* ---- the race being kept -------------------------------------------------------- */

struct Snap {
    u32 clock;
    int lap;                                    /* the player's (car 0's) lap shown */
    std::shared_ptr<const std::vector<u8>> base;    /* the image the delta is of */
    std::vector<u8> delta;                      /* vs base */
    u8 examPhase;                               /* a test's display phase (exam_phase; 0: the test runs) */
};

struct Kept {
    RaceBase *race = NULL;
    bool pending = false;                       /* started: located at its first frame */
    bool live = false;                          /* a live race, its parts located */
    bool unsupported = false;                   /* a live race of a mode not kept (its lap ghosts, its 2 players) */
    Layout L;
    std::vector<u8> s0;                         /* the image at the start */
    std::vector<u8> tmp;                        /* an image being made / put back */
    std::deque<Snap> history;                   /* oldest first */
    u32 lastPush = 0;
    std::shared_ptr<const std::vector<u8>> base;    /* the images' base now */
    int baseAge = 0;                            /* images taken against it */
    bool menuWas = false;
    bool haveMoment = false;                    /* the menu's moment (while it is shown) */
    Snap moment;
    bool havePoint = false;                     /* SAVE POINT's */
    Snap point;
    int rewound = 0;                            /* frames since a rewind (the log) */
};
Kept g;

struct Context {
    int kind = PC_RACE_STATE_OTHER;
    char event[0x40] = {};
    GarageCar *car = NULL;
    RaceChampionshipInformation *champ = NULL;
};
Context g_ctx;

/* What a quick save needs to come back (its META section). */
struct Meta {
    u32 kind;
    char event[0x40];
    int carIndex;                               /* the race car in the garage (-1: the running car) */
    u32 parts;
    u32 bytes;                                  /* the image's */
    u32 entries;
    u32 clock;
    int lap, laps;
};

/* A record's buffer as the quick save keeps it (RECS): the bytes written
 * up to the image's position. */
struct SavedRecord {
    u32 part;                                   /* the Manager's part (index) */
    u32 base;                                   /* its buffer, in the run that saved it */
    u32 size;                                   /* the buffer's size */
    u32 used;                                   /* the bytes that follow (from base) */
};

struct Resume {
    bool active = false;                        /* resuming: the race not yet given back */
    bool orgMade = false;
    bool go = false;
    Meta meta;
    std::vector<SavedPart> parts;
    std::vector<Region> regions;
    std::vector<u8> s0, s1;
    std::vector<SavedRecord> records;
    std::vector<u8> recordBytes;
    std::string description;                    /* the file's (the message) */
    std::vector<u8> block;                      /* the RaceInfoBlock (64-aligned copy: blockAt) */
    u8 *blockAt = NULL;
    RaceReplayInformation *info = NULL;
};
Resume g_resume;

DynamicsConductor *conductor() { return g.race != NULL ? g.race->dc : NULL; }

RaceCarState *player_car()
{
    DynamicsConductor *dc = conductor();
    return dc != NULL && dc->carCount > 0 ? dc->getCar(0) : NULL;
}

bool player_finished()
{
    RaceCarState *c = player_car();
    return c == NULL || c->st.finished != 0;
}

/* The displays that run a test's end: a licence test's (its phases: 0
 * racing, 1 / 2 passed, 3 / 4 failed, 5 / 6 the end), a time trial's (0
 * racing, else its disqualification's sequence, which ends the race).
 * exam_phase: 0 with neither. */
RaceLicenseDisplay *licence_display()
{
    RaceLicense *rl = dynamic_cast<RaceLicense *>(g.race);
    return rl != NULL ? &rl->display : NULL;
}

RaceTimeTrialDisplay *time_trial_display()
{
    RaceTimeTrial *rt = dynamic_cast<RaceTimeTrial *>(g.race);
    return rt != NULL ? &rt->display : NULL;
}

u8 exam_phase()
{
    if (RaceLicenseDisplay *ld = licence_display())
        return ld->getPhase(0);
    if (RaceTimeTrialDisplay *td = time_trial_display())
        return td->phase[0];
    return 0;
}

/* A test failed and its display still running its sequence (the race not
 * yet ended by it): a licence test failed (3 / 4), a time trial's run
 * disqualified (any phase but 0). */
bool exam_failed()
{
    if (RaceLicenseDisplay *ld = licence_display())
        return ld->getPhase(0) == 3 || ld->getPhase(0) == 4;
    if (RaceTimeTrialDisplay *td = time_trial_display())
        return td->phase[0] != 0;
    return false;
}

/* The display back to racing (its message off, its timers and phases 0). */
void exam_reset()
{
    if (RaceLicenseDisplay *ld = licence_display())
        ld->reset();
    else if (RaceTimeTrialDisplay *td = time_trial_display())
        td->reset();
}

/* The race can go back (a rewind, BACK TO SAVE POINT): the player's car has
 * not finished - or it has failed a licence test or been disqualified in a
 * time trial (the test ends its car; its display's sequence not yet over):
 * going back to before the mistake gives the test back (put_back).  The
 * history stops at the finish either way (player_finished). */
bool may_go_back()
{
    return !player_finished() || exam_failed();
}

/* m:ss.s of race clock t */
void clock_text(u32 t, char *out, size_t n)
{
    const u32 tenths = t / (kClockSecond / 10);
    snprintf(out, n, "%u:%02u.%u", tenths / 600, tenths / 10 % 60, tenths % 10);
}

void take_snap(Snap *s)
{
    capture(g.L, g.tmp.data());
    if (!g.base || g.baseAge >= kBaseEvery) {
        g.base = std::make_shared<const std::vector<u8>>(g.tmp);
        g.baseAge = 0;
    } else {
        g.baseAge++;
    }
    s->base = g.base;
    encode(g.tmp.data(), g.base->data(), g.L.bytes, &s->delta);
    DynamicsConductor *dc = conductor();
    s->clock = dc != NULL ? dc->clock : 0;
    RaceCarState *c = player_car();
    s->lap = c != NULL ? car_lap_display(c) : 0;
    s->examPhase = exam_phase();
}

/* Snap s's image into img. */
void snap_image(const Snap &s, u8 *img)
{
    decode(s.delta, s.base->data(), g.L.bytes, img);
}

void drop()
{
    g.unsupported = false;
    g.base.reset();
    g.baseAge = 0;
    if (g.live) {
        size_t bytes = 0;
        const std::vector<u8> *last = NULL;
        for (const Snap &s : g.history) {
            bytes += s.delta.size();
            if (s.base.get() != last)
                bytes += s.base->size();
            last = s.base.get();
        }
        printf("PC: race state: let go: %u history images of %u KB (an image %u KB)\n",
               (unsigned)g.history.size(), (unsigned)(bytes / 1024), g.L.bytes / 1024);
    }
    g.live = false;
    g.pending = false;
    g.history.clear();
    g.haveMoment = false;
    g.havePoint = false;
    std::vector<u8>().swap(g.s0);
    std::vector<u8>().swap(g.tmp);
    g.L = Layout();
}

/* After a race was put back: its pause menu (CONTINUE when ready), and its
 * display laid out again from the race as it is now (a step of 0, as
 * RaceBasic::cycleTelemetry does while paused: it shows the lap time, the
 * speed and the gear of the race put back, not the ones before). */
void pause_race(RaceBase *race)
{
    RaceBasic *rb = dynamic_cast<RaceBasic *>(race);
    if (rb == NULL)
        return;
    if (rb->pauseMenu != NULL && rb->getPaused() == 0) {
        rb->setPause(1);
        rb->stopSounds();
    }
    if (rb->raceDisplay != NULL)
        rb->raceDisplay->virtual_2(0.0f);
}

/* The image of snap s over the race; pause: in its pause menu after (not a
 * hotkey's: the race drives on at once). */
void put_back(const Snap &s, bool pause)
{
    snap_image(s, g.tmp.data());
    restore(g.L, g.tmp.data());
    /* a test put back to before it was failed (a licence test, a time
     * trial's disqualification): its display to racing again (its message
     * hidden), the race music the sequence stopped */
    if (s.examPhase == 0 && exam_phase() != 0) {
        exam_reset();
        g.race->org->eventQueue.post(RACE_EVENT_BGM, kBgmRace, 0);
        printf("PC: race state: the test's display back to racing\n");
    }
    /* the history from s on (the race goes on from it) */
    while (!g.history.empty() && g.history.back().clock > s.clock)
        g.history.pop_back();
    g.lastPush = s.clock;
    /* a rewind made again from this menu goes back from here */
    g.moment = s;
    g.haveMoment = game_state::menu_shown();
    if (pause)
        pause_race(g.race);
    g.rewound = 1;
}

/* Where the menu's requests count from: the moment it opened, else now. */
u32 base_clock()
{
    if (g.haveMoment)
        return g.moment.clock;
    DynamicsConductor *dc = conductor();
    return dc != NULL ? dc->clock : 0;
}

bool rewind(int seconds, std::string *text)
{
    if (g.history.empty() || !may_go_back())
        return false;
    const u32 base = base_clock();
    const u32 back = (u32)std::max(seconds, 0) * kClockSecond;
    const u32 target = base > back ? base - back : 0;
    size_t k = 0;
    for (size_t i = 0; i < g.history.size(); i++)
        if (g.history[i].clock <= target)
            k = i;
    const Snap s = g.history[k];
    char t[16];
    clock_text(s.clock, t, sizeof(t));
    printf("PC: race state: rewound %d s from %u to %u (race clock %s, lap %d)\n", seconds, base, s.clock, t, s.lap);
    put_back(s, true);
    *text = trf("LAP %d  %s", s.lap, t);
    return true;
}

/* ---- the quick save ---------------------------------------------------------------- */

template <class T> void put_pod(std::vector<u8> *v, const T &x)
{
    const u8 *p = (const u8 *)&x;
    v->insert(v->end(), p, p + sizeof(T));
}

Section section(u32 tag) { Section s; s.tag = tag; return s; }
#define TAG(a, b, c, d) ((u32)(a) | (u32)(b) << 8 | (u32)(c) << 16 | (u32)(d) << 24)

/* The race's description for the menu: "SUNDAY CUP RACE 1, LAP 2 / 5". */
std::string description(int lap, int laps)
{
    const std::string title = pc_progress_event_title(g_ctx.event);
    if (laps > 0)
        return trf("%s, LAP %d / %d", title.c_str(), lap, laps);
    return title;
}

bool quick_save(std::string *text)
{
    RaceBase *race = g.race;
    DynamicsConductor *dc = conductor();
    gt2k_game::GameStatus *gs = getGameStatus();
    if (race == NULL || dc == NULL || gs == NULL || g_ctx.kind == PC_RACE_STATE_OTHER)
        return false;

    /* the moment the menu opened (else now) */
    Snap s;
    if (g.haveMoment)
        s = g.moment;
    else
        take_snap(&s);
    std::vector<u8> s1(g.L.bytes);
    snap_image(s, s1.data());

    std::vector<Section> out;
    const int laps = pc_race_laps(race->org, race->org->raceDB->event->numberOfLaps);

    Meta m = {};
    m.kind = (u32)g_ctx.kind;
    snprintf(m.event, sizeof(m.event), "%s", g_ctx.event);
    m.carIndex = -1;
    for (int i = 0; i < gs->getCarNum(); i++)
        if (gs->getCar(i) == g_ctx.car)
            m.carIndex = i;
    m.parts = (u32)g.L.parts.size();
    m.bytes = g.L.bytes;
    m.entries = (u32)race->org->entries->count;
    m.clock = s.clock;
    m.lap = s.lap;
    m.laps = laps;
    Section meta = section(TAG('M', 'E', 'T', 'A'));
    put_pod(&meta.data, m);
    out.push_back(std::move(meta));

    Section parts = section(TAG('P', 'A', 'R', 'T'));
    for (const Part &pt : g.L.parts) {
        SavedPart sp = {pt.kind, pt.index, 0, pt.size, pt.off, (u32)(uintptr_t)pt.p};
        put_pod(&parts.data, sp);
    }
    out.push_back(std::move(parts));

    Section regions = section(TAG('R', 'G', 'N', 'S'));
    for (const Region &r : g.L.regions)
        put_pod(&regions.data, r);
    out.push_back(std::move(regions));

    /* the records' bytes up to the image's position (its partial byte from
     * the image: the buffer's may hold later bits) */
    Section recs = section(TAG('R', 'E', 'C', 'S'));
    Section recb = section(TAG('R', 'E', 'C', 'B'));
    for (size_t i = 0; i < g.L.parts.size(); i++) {
        const Part &pt = g.L.parts[i];
        if (pt.kind != kRecord)
            continue;
        const Manager *mi = (const Manager *)(s1.data() + pt.off);
        const u8 *base = mi->base;
        const u8 *cur = mi->rec.bits.cur;
        const u32 size = (u32)g_003529B4;
        SavedRecord r = {(u32)i, (u32)(uintptr_t)base, size, 0};
        if (base != NULL && cur != NULL && cur >= base && cur < base + size) {
            r.used = (u32)(cur - base) + (mi->rec.bits.bits != 0 ? 1 : 0);
            const size_t at = recb.data.size();
            recb.data.insert(recb.data.end(), base, base + r.used);
            if (mi->rec.bits.bits != 0)
                recb.data[at + r.used - 1] = mi->rec.bits.byte;
        }
        put_pod(&recs.data, r);
    }
    out.push_back(std::move(recs));
    out.push_back(std::move(recb));

    Section i0 = section(TAG('I', 'M', 'G', '0'));
    i0.data = g.s0;
    Section i1 = section(TAG('I', 'M', 'G', '1'));
    i1.data.resize(g.L.bytes);
    for (u32 k = 0; k < g.L.bytes; k++)
        i1.data[k] = s1[k] ^ g.s0[k];               /* (packs far better) */
    out.push_back(std::move(i0));
    out.push_back(std::move(i1));

    /* the race's description block, as a replay's (the cars, their settings,
     * the course, the PC settings it ran with) */
    {
        u8 *raw = (u8 *)memalign(64, PC_REPLAY_DATA_SIZE);
        if (raw == NULL)
            return false;
        memset(raw, 0, PC_REPLAY_DATA_SIZE);
        RaceInfoBlock *blk = (RaceInfoBlock *)raw;
        race->virtual_7(blk);
        const u8 *start = raw;
        const u8 *end = pc_race_info_end(blk);
        if (end < start + kInfoBlockBytes || end > start + PC_REPLAY_DATA_SIZE)
            end = start + sizeof(RaceInfoBlock);
        Section b = section(TAG('R', 'B', 'L', 'K'));
        b.data.assign(start, end);
        free(raw);
        out.push_back(std::move(b));
    }

    /* the game's save data, as the memory card has it (a championship
     * suspended as its "save game" suspends it) */
    {
        if (g_ctx.kind == PC_RACE_STATE_CHAMPIONSHIP && g_ctx.champ != NULL)
            g_ctx.champ->suspend();
        const int size = gs->saveSize();
        u8 *raw = (u8 *)memalign(64, (size + 63) & ~63);
        bool ok = raw != NULL;
        if (ok) {
            memset(raw, 0, (size + 63) & ~63);
            gs->serialize(raw);
        }
        if (g_ctx.kind == PC_RACE_STATE_CHAMPIONSHIP && g_ctx.champ != NULL)
            g_ctx.champ->clearSuspend();
        if (!ok)
            return false;
        Section st = section(TAG('G', 'S', 'T', 'A'));
        st.data.assign(raw, raw + size);
        free(raw);
        /* PC (2026-11-30, ROADMAP 113): player 2 with it, as a save's add-on
         * (game/app/pc_coop.h) */
        Section p2 = section(TAG('C', 'O', '2', 'P'));
        p2.data = pc_coop_quick_section(st.data.data(), st.data.size());
        out.push_back(std::move(st));
        if (!p2.data.empty())
            out.push_back(std::move(p2));
    }

    const std::string desc = description(s.lap, laps);
    if (!game_state::write_file(out, desc.c_str(), layout_signature()))
        return false;
    printf("PC: race state: quick save of %s (%u parts, %u bytes, race clock %u): %s\n", g_ctx.event,
           (unsigned)g.L.parts.size(), g.L.bytes, s.clock, desc.c_str());
    *text = desc;
    return true;
}

/* ---- resuming ---------------------------------------------------------------------- */

const Section *find_section(const std::vector<Section> &v, u32 tag)
{
    for (const Section &s : v)
        if (s.tag == tag)
            return &s;
    return NULL;
}

/* A pointer of the saved run (v) into this run's: within one of the saved
 * run's regions (its whole objects, its records' buffers), to the same place
 * of this run's.  false: in none of them. */
bool translate(u32 v, u32 *out)
{
    const Resume &R = g_resume;
    for (size_t i = 0; i < R.regions.size() && i < g.L.regions.size(); i++) {
        const Region &old = R.regions[i];
        const Region &now = g.L.regions[i];
        if (old.address == 0 || now.address == 0 || v < old.address || v > old.address + old.size)
            continue;
        *out = now.address + (v - old.address);
        return true;
    }
    return false;
}

/* PC (2026-11-30): v points into one of this run's regions (saved: the saved
 * run's). */
bool in_region(u32 v, bool saved)
{
    const std::vector<Region> &rs = saved ? g_resume.regions : g.L.regions;
    for (const Region &r : rs)
        if (r.address != 0 && v >= r.address && v <= r.address + r.size)
            return true;
    return false;
}

/* The saved race over this run's (its first frame): see pc_race_state.h. */
bool resume_merge()
{
    Resume &R = g_resume;
    const Layout &L = g.L;
    if (R.parts.size() != L.parts.size() || R.s0.size() != L.bytes || R.s1.size() != L.bytes) {
        printf("PC: race state: resume: the race has %u parts (%u bytes), the save %u (%u bytes): not resumed\n",
               (unsigned)L.parts.size(), L.bytes, (unsigned)R.parts.size(), (unsigned)R.s0.size());
        return false;
    }
    for (size_t i = 0; i < L.parts.size(); i++) {
        const Part &a = L.parts[i];
        const SavedPart &b = R.parts[i];
        if (a.kind != b.kind || a.index != b.index || a.size != b.size || a.off != b.off) {
            printf("PC: race state: resume: part %u is %s %u (%u bytes), the save's %s %u (%u bytes): not resumed\n",
                   (unsigned)i, kPartNames[a.kind], a.index, a.size, b.kind < kPartKinds ? kPartNames[b.kind] : "?",
                   b.index, b.size);
            return false;
        }
    }

    if (R.regions.size() != L.regions.size()) {
        printf("PC: race state: resume: the race has %u regions, the save %u: not resumed\n",
               (unsigned)L.regions.size(), (unsigned)R.regions.size());
        return false;
    }

    std::vector<u8> f(L.bytes);
    capture(L, f.data());
    std::vector<u8> out(f);
    std::vector<u32> ptrs = L.pointers;
    std::sort(ptrs.begin(), ptrs.end());
    size_t pi = 0;
    int conflicts = 0, moved = 0, lost = 0, found = 0;
    size_t part = 0;
    for (u32 w = 0; w + 4 <= L.bytes; w += 4) {
        while (part + 1 < L.parts.size() && L.parts[part + 1].off <= w)
            part++;
        const Part &pt = L.parts[part];
        u32 s0, s1, fv, v;
        memcpy(&s0, R.s0.data() + w, 4);
        memcpy(&s1, R.s1.data() + w, 4);
        memcpy(&fv, f.data() + w, 4);
        while (pi < ptrs.size() && ptrs[pi] < w)
            pi++;
        /* PC (2026-11-30, the user's crash: a camera pointer written back
         * unmoved): a value the race changed that points into one of the
         * saved run's objects is moved to the same place of this run's,
         * whatever the starts held - a race entered from its event's menu
         * starts with what the race behind the menu left (that menu's
         * cameras, the cars' boxes), which a resumed race, past the menu,
         * does not have, so a start can tell nothing.
         * PC (2026-11-30, a resume crashed in the camera target selector:
         * two camera words, 0x000000FF / 0x00F000FF at the starts, saved as
         * 0x4AB7DC2F - a number in the band of the heap's addresses, inside
         * the saved camera manager's - were "moved"): at a word not known to
         * be a pointer, a value counts as one only when it is 4-aligned and
         * the word held a pointer (or nothing) at a start - this run's into
         * this run's objects, or the saved run's into its own (the menu
         * case above: this run's start has its own camera there). */
        const bool known = pi < ptrs.size() && ptrs[pi] == w;
        const bool pointerish = known || ((s1 & 3) == 0 && (fv == 0 || in_region(fv, false) || in_region(s0, true)));
        if (s1 == s0) {
            v = fv;                             /* the race did not change it: this run's */
        } else if (s1 == 0 && known) {
            v = 0;
        } else if (pointerish && translate(s1, &v)) {
            moved++;
            if (!known && ++found <= 24)
                printf("PC: race state: resume: %s %u +0x%X: a pointer the race changed (%08X -> %08X, start %08X)\n",
                       kPartNames[pt.kind], pt.index, w - pt.off, s1, v, s0);
        } else if (known) {
            v = fv;
            lost++;
            printf("PC: race state: resume: %s %u +0x%X: pointer %08X is in no object kept: this run's %08X\n",
                   kPartNames[pt.kind], pt.index, w - pt.off, s1, fv);
        } else {
            v = s1;                             /* the race's value */
            if (fv != s0 && ++conflicts <= 24)
                printf("PC: race state: resume: %s %u +0x%X: start %08X, saved %08X, this run's start %08X\n",
                       kPartNames[pt.kind], pt.index, w - pt.off, s0, s1, fv);
        }
        memcpy(out.data() + w, &v, 4);
    }

    /* the records' bytes into this run's buffers */
    size_t at = 0;
    for (const SavedRecord &r : R.records) {
        if (r.part >= L.parts.size() || at + r.used > R.recordBytes.size())
            break;
        Manager *now = (Manager *)L.parts[r.part].p;
        if (r.used != 0 && now->base != NULL && r.used <= (u32)g_003529B4)
            memcpy(now->base, R.recordBytes.data() + at, r.used);
        at += r.used;
    }

    restore(L, out.data());
    printf("PC: race state: resumed (%u parts, %u bytes): %d pointers moved (%d found by their values), %d kept, %d "
           "values differing at the start\n", (unsigned)L.parts.size(), L.bytes, moved, found, lost, conflicts);
    /* (in case: a view whose camera is not one of the camera manager's own
     * gets the race's cameras set up afresh, as the race's start does) */
    CameraManager *cm = g.race->virtual_6();
    for (int i = 0; cm != NULL && i < 4; i++) {
        const u8 *c = (const u8 *)cm->views[i].camera;
        if (c != NULL && (c < (const u8 *)cm || c >= (const u8 *)cm + sizeof(CameraManager))) {
            printf("PC: race state: resume: view %d's camera %p is not the camera manager's: the cameras set up "
                   "again\n", i, (const void *)c);
            cm->init(g.race->org, 0);
            cm->update(g.race->org, g.race->dc);
            break;
        }
    }
    /* the start of this run's race is the base of its rewinds and of the
     * next quick save (its pointers are this run's) */
    g.s0 = f;
    return true;
}

/* ---- the frame ---------------------------------------------------------------------- */

void locate(RaceBase *race)
{
    drop();
    g.race = race;
    if (race->replayMode != RACE_LIVE || !build_layout(race, &g.L)) {
        if (g_resume.active && g_resume.orgMade)
            printf("PC: race state: resume: the race is not a live one: not resumed\n");
        return;
    }
    /* the single-player races (a GT mode or arcade race, a championship's,
     * the qualifying, a Pod race) and, PC (2026-11-30, user: "The other
     * modes except 2-player battle need to work"), the time trial, the free
     * run, the licence and machine tests (RaceSolitaire: their buffers in
     * the parts); not the battles (their own race-to-1st state); PC
     * (2026-12-01, ROADMAP 113 phase 5): not the co-op licence test (its
     * second player's input, record and judgement are not in the parts);
     * PC (2026-12-02): nor the co-op machine test and free run (every co-op
     * solitaire race: game/race/modes/race_solitaire_coop.h) */
    if ((dynamic_cast<RaceSinglePlayer *>(race) == NULL && dynamic_cast<RaceSolitaire *>(race) == NULL) ||
        dynamic_cast<RaceSolitaireCoopCore *>(race) != NULL) {
        g.L = Layout();
        g.unsupported = true;
        printf("PC: race state: a live race of a mode it does not keep (%s)\n", race->virtual_24());
        return;
    }
    g.s0.resize(g.L.bytes);
    g.tmp.resize(g.L.bytes);
    capture(g.L, g.s0.data());
    g.live = true;
    g.menuWas = false;

    bool resumed = false;
    if (g_resume.active && g_resume.orgMade) {
        g_resume.active = false;
        resumed = resume_merge();
        game_state::done(game_state::kNone, resumed, NULL);
        osd::show(resumed ? trf("RESUMED: %s", g_resume.description.c_str()).c_str()
                          : tr("THE QUICK SAVE COULD NOT BE RESUMED"));
        if (resumed) {
            /* the music the start of the race played (its event is long gone) */
            race->org->eventQueue.post(RACE_EVENT_BGM, kBgmRace, 0);
            pause_race(race);
        }
    }
    Snap first;
    take_snap(&first);
    g.history.push_back(first);
    g.lastPush = first.clock;
    printf("PC: race state: %s race of %d cars kept: %u parts, %u bytes an image\n", resumed ? "a resumed" : "a",
           race->org->entries->count, (unsigned)g.L.parts.size(), g.L.bytes);
}

void publish(RaceBase *race)
{
    game_state::Status s = {};
    s.race = g.live && g.race == race;
    const bool over = player_finished();
    if (s.race) {
        s.rewind = may_go_back() && !g.history.empty();
        const u32 base = base_clock();
        s.historyMs = !g.history.empty() && base > g.history.front().clock
                          ? (int)((base - g.history.front().clock) / (kClockSecond / 1000))
                          : 0;
        s.point = g.havePoint;
        if (g.havePoint) {
            char t[16];
            clock_text(g.point.clock, t, sizeof(t));
            snprintf(s.pointText, sizeof(s.pointText), "%s", trf("LAP %d  %s", g.point.lap, t).c_str());
        }
        s.quickSave = !over && g_ctx.kind != PC_RACE_STATE_OTHER;
        snprintf(s.why, sizeof(s.why), "%s",
                 over ? N_("THE RACE IS OVER") : g_ctx.kind == PC_RACE_STATE_OTHER ? N_("GT MODE RACES ONLY") : "");
    } else if (g.unsupported && g.race == race) {
        s.race = true;                          /* (a race; nothing it can do) */
        snprintf(s.why, sizeof(s.why), "%s", N_("NOT IN THIS MODE"));
    } else {
        snprintf(s.why, sizeof(s.why), "%s", N_("NOT IN A RACE"));
    }
    game_state::publish(s);
}

void do_request(RaceBase *race)
{
    int arg = 0;
    const game_state::Request r = game_state::take(&arg);
    if (r == game_state::kNone)
        return;
    std::string text;
    bool ok = false;
    if (!g.live || g.race != race) {
        const char *why = g.unsupported && g.race == race ? N_("NOT IN THIS MODE") : N_("NOT IN A RACE");
        game_state::done(r, false, why);
        if ((arg & game_state::kFromHotkey) != 0)
            osd::show(tr(why));
        return;
    }
    switch (r) {
    case game_state::kRewind:
        ok = rewind(arg, &text);
        if (!ok)
            text = !may_go_back() ? N_("THE RACE IS OVER") : N_("NOTHING TO REWIND");
        break;
    case game_state::kSavePoint:
        if (player_finished()) {
            text = N_("THE RACE IS OVER");
            break;
        }
        if (g.haveMoment)
            g.point = g.moment;
        else
            take_snap(&g.point);
        g.havePoint = true;
        ok = true;
        {
            char t[16];
            clock_text(g.point.clock, t, sizeof(t));
            text = trf("LAP %d  %s", g.point.lap, t);
            printf("PC: race state: save point at race clock %u (lap %d)\n", g.point.clock, g.point.lap);
        }
        break;
    case game_state::kBackToPoint:
        if (!g.havePoint) {
            text = N_("NO SAVE POINT");
            break;
        }
        if (!may_go_back()) {
            text = N_("THE RACE IS OVER");
            break;
        }
        printf("PC: race state: back to the save point (race clock %u)\n", g.point.clock);
        put_back(g.point, (arg & game_state::kFromHotkey) == 0);
        ok = true;
        {
            char t[16];
            clock_text(g.point.clock, t, sizeof(t));
            text = trf("LAP %d  %s", g.point.lap, t);
        }
        break;
    case game_state::kQuickSave:
    case game_state::kSaveAndQuit:
        if (player_finished()) {
            text = N_("THE RACE IS OVER");
            break;
        }
        if (g_ctx.kind == PC_RACE_STATE_OTHER) {
            text = N_("GT MODE RACES ONLY");
            break;
        }
        ok = quick_save(&text);
        if (!ok)
            text = N_("COULD NOT BE SAVED");
        /* PC (2026-11-30, user: "A successful save cuts to black with a popup
         * window counting down 3 seconds"): the race paused and silent, then
         * the exit sequence (platform/game_state.h: black, the panel, the
         * window closed after 3 s) */
        if (ok && r == game_state::kSaveAndQuit) {
            pause_race(race);
            game_state::begin_exit();
        }
        break;
    default:
        break;
    }
    game_state::done(r, ok, text.c_str());
    /* a hotkey's (no menu shows it): on the screen */
    if ((arg & game_state::kFromHotkey) != 0 && (r == game_state::kSavePoint || r == game_state::kBackToPoint)) {
        if (ok)
            osd::show(r == game_state::kSavePoint ? trf("SAVE POINT: %s", text.c_str()).c_str()
                                                  : trf("BACK TO SAVE POINT: %s", text.c_str()).c_str());
        else
            osd::show(tr(text.c_str()));
    }
}

} // namespace

/* ---- the hooks ---------------------------------------------------------------------- */

void pc_race_state_init(void)
{
    game_state::set_layout(layout_signature());
}

void pc_race_state_start(RaceBase *race)
{
    g.race = race;
    g.pending = true;
    g.live = false;
}

void pc_race_state_frame(RaceBase *race)
{
    if (race == NULL)
        return;
    if (g.pending && g.race == race) {
        g.pending = false;
        locate(race);
    }
    if (g.live && g.race == race) {
        DynamicsConductor *dc = race->dc;
        const bool menu = game_state::menu_shown();
        if (menu && !g.menuWas) {
            take_snap(&g.moment);               /* the input is cut from now on */
            g.haveMoment = true;
        } else if (!menu) {
            g.haveMoment = false;
        }
        g.menuWas = menu;
        if (!menu && !player_finished() && dc->clock >= g.lastPush + kHistoryStep) {
            Snap s;
            take_snap(&s);
            g.history.push_back(std::move(s));
            g.lastPush = dc->clock;
            while (g.history.size() > 1 && g.history.front().clock + kHistoryKeep < dc->clock)
                g.history.pop_front();
        }
        if (g.rewound != 0 && ++g.rewound > 2)
            g.rewound = 0;
    }
    do_request(race);
    publish(race);
}

void pc_race_state_end(RaceBase *race)
{
    if (g.race != race)
        return;
    drop();
    g.race = NULL;
}

void pc_race_state_context(int kind, const char *event, GarageCar *car, RaceChampionshipInformation *champ)
{
    g_ctx.kind = kind;
    snprintf(g_ctx.event, sizeof(g_ctx.event), "%s", event != NULL ? event : "");
    g_ctx.car = car;
    g_ctx.champ = champ;
}

static int resume_run_now(void)
{
    game_state::set_layout(layout_signature());
    std::vector<Section> secs;
    std::string desc;
    if (!game_state::read_file(layout_signature(), &secs, &desc))
        return 0;
    const Section *meta = find_section(secs, TAG('M', 'E', 'T', 'A'));
    const Section *parts = find_section(secs, TAG('P', 'A', 'R', 'T'));
    const Section *rgns = find_section(secs, TAG('R', 'G', 'N', 'S'));
    const Section *recs = find_section(secs, TAG('R', 'E', 'C', 'S'));
    const Section *recb = find_section(secs, TAG('R', 'E', 'C', 'B'));
    const Section *i0 = find_section(secs, TAG('I', 'M', 'G', '0'));
    const Section *i1 = find_section(secs, TAG('I', 'M', 'G', '1'));
    const Section *blk = find_section(secs, TAG('R', 'B', 'L', 'K'));
    const Section *gst = find_section(secs, TAG('G', 'S', 'T', 'A'));
    if (meta == NULL || parts == NULL || rgns == NULL || recs == NULL || recb == NULL || i0 == NULL || i1 == NULL ||
        blk == NULL || gst == NULL || meta->data.size() != sizeof(Meta) ||
        parts->data.size() % sizeof(SavedPart) != 0 || rgns->data.size() % sizeof(Region) != 0 ||
        recs->data.size() % sizeof(SavedRecord) != 0 || i0->data.size() != i1->data.size() ||
        blk->data.size() < kInfoBlockBytes || blk->data.size() > PC_REPLAY_DATA_SIZE) {
        printf("PC: race state: resume: the quick save is incomplete\n");
        return 0;
    }
    Resume &R = g_resume;
    R = Resume();
    memcpy(&R.meta, meta->data.data(), sizeof(Meta));
    R.meta.event[sizeof(R.meta.event) - 1] = '\0';
    R.parts.resize(parts->data.size() / sizeof(SavedPart));
    memcpy(R.parts.data(), parts->data.data(), parts->data.size());
    R.regions.resize(rgns->data.size() / sizeof(Region));
    if (!R.regions.empty())
        memcpy(R.regions.data(), rgns->data.data(), rgns->data.size());
    R.records.resize(recs->data.size() / sizeof(SavedRecord));
    memcpy(R.records.data(), recs->data.data(), recs->data.size());
    R.recordBytes = recb->data;
    R.description = desc;
    R.s0 = i0->data;
    R.s1.resize(i1->data.size());
    for (size_t k = 0; k < R.s1.size(); k++)
        R.s1[k] = i1->data[k] ^ R.s0[k];
    R.block.assign(blk->data.size() + 64, 0);
    R.blockAt = (u8 *)(((uintptr_t)R.block.data() + 63) & ~(uintptr_t)63);
    memcpy(R.blockAt, blk->data.data(), blk->data.size());
    if (R.meta.kind != PC_RACE_STATE_GTMODE && R.meta.kind != PC_RACE_STATE_CHAMPIONSHIP) {
        printf("PC: race state: resume: a race of kind %u cannot be resumed\n", R.meta.kind);
        return 0;
    }

    /* the game's save data, as a memory card load gives it */
    gt2k_game::GameStatus *gs = getGameStatus();
    std::vector<u8> data(gst->data.size() + 64);
    u8 *at = (u8 *)(((uintptr_t)data.data() + 63) & ~(uintptr_t)63);
    memcpy(at, gst->data.data(), gst->data.size());
    if (gs == NULL || gs->restore(at, NULL, (u32)gst->data.size()) == NULL) {
        printf("PC: race state: resume: the quick save's game data could not be loaded\n");
        return 0;
    }
    /* PC (2026-11-30, ROADMAP 113): player 2 as it was saved with it (a quick
     * save of before: the fallback) */
    {
        const Section *p2 = find_section(secs, TAG('C', 'O', '2', 'P'));
        pc_coop_quick_restore(p2 != NULL ? p2->data.data() : NULL, p2 != NULL ? p2->data.size() : 0,
                              gst->data.data(), gst->data.size());
    }
    set_country(language::current());
    pc_loaded_game(gs);
    /* GO RACE counts the race again (the save has it counted) */
    if (gs->battleNum > 0)
        gs->battleNum--;
    gt2k_game::MenuStatus *ms = gs->getMenuStatus();
    ms->setEvent(R.meta.event);
    if (R.meta.carIndex >= 0 && R.meta.carIndex < gs->getCarNum())
        gs->setRunningCar(gs->getCar(R.meta.carIndex));
    printf("PC: race state: resuming %s (%s): %s\n", R.meta.event,
           R.meta.kind == PC_RACE_STATE_CHAMPIONSHIP ? "a championship race" : "a GT mode race", desc.c_str());

    R.active = true;
    if (R.meta.kind == PC_RACE_STATE_CHAMPIONSHIP)
        main_championship(1);
    else
        main_gtmode_race();
    if (R.info != NULL)
        delete R.info;
    R = Resume();
    return 1;
}

int pc_race_resume_run(void)
{
    const int r = resume_run_now();
    /* PC (2026-11-30): RESUME or the launcher's Play asked for it - a file
     * gone, damaged, of another build or data folder (the log says which):
     * the game starts as usual, saying so */
    if (r == 0)
        osd::show(tr("THE QUICK SAVE COULD NOT BE RESUMED"));
    return r;
}

RaceOrganization *pc_race_resume_organization(void)
{
    Resume &R = g_resume;
    if (!R.active || R.orgMade)
        return NULL;
    R.orgMade = true;
    R.go = true;
    R.info = new RaceReplayInformation((RaceInfoBlock *)R.blockAt);
    RaceOrganization *org = race_organization_create(R.info);
    printf("PC: race state: resume: the organization from the saved race's block (%d cars)\n",
           org != NULL && org->entries != NULL ? org->entries->count : -1);
    return org;
}

int pc_race_resume_go(void)
{
    if (!g_resume.go)
        return 0;
    g_resume.go = false;
    return 1;
}

RaceBase *pc_race_state_race(void)
{
    return g.live ? g.race : NULL;
}
