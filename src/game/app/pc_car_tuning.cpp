/* pc_car_tuning.cpp - the car multipliers (pc_car_tuning.h).  No original:
 * new PC code. */
#include "game/app/pc_car_tuning.h"
#include "game/car/physics/T302_car_state.h"            /* RaceCarState, DynCarState (DRIVER_COMPUTER) */
#include "game/race/core/T124_race_information.h"       /* RaceInformation */
#include "game/race/core/T129_race_base.h"              /* RaceInfoBlock */
#include "game/race/core/T149_race_replay_information.h"    /* RaceReplayInformation */
#include "game/race/modes/T135_race_arcade_demo.h"      /* RaceArcadeDemoInformation */
#include "game/race/dynamics/T304_slow_car_boost.h"     /* PC (2026-12-12, ROADMAP 157): SlowCarBoost */
#include "platform/settings.h"
#include "game/app/pc_challenge.h"              /* PC (2026-11-14): Car Decay's power */

#include <stdio.h>
#include <string.h>

#include <unordered_map>

namespace {

/* A race's car multipliers, percent: [what][0 the players', 1 the
 * enemies']. */
struct Tuning {
    u16 pct[3][2];
};

/* A race's surface values, the raw values in hundredths, -1
 * (settings::kSurfaceOwn) the game's own: [surface code][0 grip, 1
 * resistance]. */
struct SurfaceTuning {
    s16 raw[16][2];
};

/* PC (2026-12-10, ROADMAP 152): a race's car modifiers past the multipliers -
 * the rubberbanding and the downforce offsets (hundredths, the players' and
 * the enemies').  PC (2026-12-12, ROADMAP 157): rubberMode (rubberOn before:
 * 0 none, 1 the boost, slow and time scale percents of rubber) - kRubberOff
 * none, kRubberDefault the race's own (rubber 0), kRubberCustom the EVENT
 * values of rubber in place of the race's (settings::rubberband_value), and
 * kRubberPercent a version 1 record's percents (100 the race's own). */
struct Mods {
    u8 rubberMode;
    u8 pad;
    u16 rubber[3];                              /* settings::Rubberband order */
    s16 downforce[2];
};
constexpr u8 kRubberOff = 0, kRubberDefault = 1, kRubberCustom = 2, kRubberPercent = 3;

/* A race's both (the car part all 100, the surface part all own, when not
 * set). */
struct RaceTuning {
    Tuning car;
    SurfaceTuning surf;
    /* PC (2026-11-14): the challenge Car Decay's power for the players' cars,
     * hundredths of a percent, in place of car.pct[PC_TUNE_POWER][0] (100
     * then); 0 none */
    u16 powerC;
    Mods mods;                                  /* PC (2026-12-10, ROADMAP 152) */
};

/* The races with any multiplier not 100 (bound by race_organization_create
 * for every organization: it sets or clears the entry). */
std::unordered_map<const RaceOrganization *, RaceTuning> g_tunings;

/* pc_car_tuning's last organization and its entry (NULL: none), so the
 * physics' per-wheel calls do not hash; reset with every change. */
const RaceOrganization *g_lastOrg;
const RaceTuning *g_lastTuning;

/* The race whose cars are being built (pc_surface_build_begin; NULL:
 * none) and its entry. */
const RaceTuning *g_building;

/* A RaceInfoBlock's in its spare bytes (unk_080, after the course scale's
 * 10 bytes and the laps' / time's 8 each), each part when set: "TUNE" then
 * the six car percents (u16: tyre wear, power, grip; players', enemies'
 * each); "SRAW" then the 16 codes' grip and resistance raw values (s16
 * pairs, hundredths, -1 own).  (The first build's "SURF" percents are not
 * read.) */
constexpr u32 kTuneTag = 0x454E5554;                    /* "TUNE" */
/* PC (2026-11-14): "TUNC", TUNE with Car Decay's power: the players' power
 * (pct[PC_TUNE_POWER][0]) in hundredths of a percent */
constexpr u32 kTuneDecayTag = 0x434E5554;
constexpr int kTuneAt = 0x20;
constexpr u32 kSurfTag = 0x57415253;                    /* "SRAW" */
constexpr int kSurfAt = 0x30;
static_assert(kTuneAt + 4 + sizeof(Tuning) <= kSurfAt, "the car part");
static_assert(kSurfAt + 4 + sizeof(SurfaceTuning) <= sizeof(((RaceInfoBlock *)0)->unk_080), "the spare bytes");
/* PC (2026-12-10, ROADMAP 152): the Mods, when not the defaults, in the first
 * car slot's spare bytes (RaceInfoSlot.unk_1FD, cleared with the slots by
 * RaceBase::virtual_7; unk_080 is full - [0], [1] the tyre wear's, [2] .. [9]
 * the 2-player battle's) from kModsAt: 'M', the version, the Mods.  A block
 * without it: the defaults (the event's rubberbanding, no offsets).  PC
 * (2026-12-12, ROADMAP 157): version 2, rubberMode; a version 1 block's
 * rubberOn 1 with a percent not 100: kRubberPercent. */
constexpr u8 kModsMark = 'M', kModsVersion1 = 1, kModsVersion = 2;
constexpr int kModsAt = 0x10;
static_assert(kModsAt + 2 + sizeof(Mods) <= sizeof(((RaceInfoSlot *)0)->unk_1FD), "RaceInfoSlot.unk_1FD's size");

/* The rubberbanding's bounds, scaled: a car slowed to a tenth of its pace at
 * most, sped up to twice (the enhanced engine's x 1.3 cap,
 * ENH_PHYSICS_CATCHUP_CAP, is off here) - a car's time scale stays well
 * above 0 (car_time_scale divides by it). */
constexpr f32 kBoostGainMax = 1.0f, kSlowGainMax = 0.9f, kTimeScaleMin = 0.1f, kTimeScaleMax = 2.0f;
/* PC (2026-12-12, ROADMAP 157): a version 1 record's percents, at most (152's
 * settings) */
constexpr int kRubberPercentMax = 500;
/* PC (2026-12-12, ROADMAP 157): custom's distances for a race without its own
 * (the discs' commonest: Threshold1 40 m, Threshold2 10 x 10 m) */
constexpr f32 kRampStart = 40.0f, kRampEnd = 100.0f;

void set_mods_default(Mods *m)
{
    memset(m, 0, sizeof(*m));
    m->rubberMode = kRubberDefault;
}

bool mods_default(const Mods &m)
{
    return m.rubberMode == kRubberDefault && m.downforce[0] == 0 && m.downforce[1] == 0;
}

void forget(const RaceOrganization *org)
{
    g_tunings.erase(org);
    g_lastOrg = NULL;
    g_lastTuning = NULL;
    g_building = NULL;
}

void set_100(RaceTuning *t)
{
    for (int w = 0; w < 3; w++)
        for (int e = 0; e < 2; e++)
            t->car.pct[w][e] = 100;
    for (int c = 0; c < 16; c++)
        for (int k = 0; k < 2; k++)
            t->surf.raw[c][k] = settings::kSurfaceOwn;
    t->powerC = 0;
    set_mods_default(&t->mods);                 /* PC (2026-12-10, ROADMAP 152) */
}

bool all_100(const Tuning &t)
{
    for (int w = 0; w < 3; w++)
        for (int e = 0; e < 2; e++)
            if (t.pct[w][e] != 100)
                return false;
    return true;
}

bool all_own(const SurfaceTuning &t)
{
    for (int c = 0; c < 16; c++)
        for (int k = 0; k < 2; k++)
            if (t.raw[c][k] != settings::kSurfaceOwn)
                return false;
    return true;
}

/* "1.25", or "own" */
void raw_text(char *out, size_t n, int raw)
{
    if (raw == settings::kSurfaceOwn)
        snprintf(out, n, "own");
    else
        snprintf(out, n, "%.2f", raw / 100.0);
}

void log_tuning(const char *what, const RaceTuning &rt)
{
    const Tuning &t = rt.car;
    if (!all_100(t))
        printf("PC: car multipliers (%s): tyre wear %u%% / %u%%, power %u%% / %u%%, grip %u%% / %u%% (players / "
               "enemies)\n", what, t.pct[0][0], t.pct[0][1], t.pct[1][0], t.pct[1][1], t.pct[2][0], t.pct[2][1]);
    if (rt.powerC != 0)                         /* PC (2026-11-14) */
        printf("PC: car multipliers (%s): Car Decay: the players' power %u.%02u%%\n", what, rt.powerC / 100u,
               rt.powerC % 100u);
    if (!mods_default(rt.mods)) {               /* PC (2026-12-10, ROADMAP 152) */
        const Mods &m = rt.mods;
        if (m.rubberMode == kRubberOff)
            printf("PC: car modifiers (%s): rubberbanding off", what);
        else if (m.rubberMode == kRubberCustom)     /* PC (2026-12-12, ROADMAP 157) */
            printf("PC: car modifiers (%s): rubberbanding custom - boost %u, slow %u, time scale %u (the EVENT "
                   "values in place of the race's)", what, m.rubber[0], m.rubber[1], m.rubber[2]);
        else if (m.rubberMode == kRubberPercent)
            printf("PC: car modifiers (%s): rubberbanding boost %u%%, slow %u%%, time scale %u%% (a saved race's "
                   "percents, ROADMAP 152)", what, m.rubber[0], m.rubber[1], m.rubber[2]);
        else
            printf("PC: car modifiers (%s): rubberbanding default", what);
        /* (the offsets as hundredths: the game's printf reads %f its own way) */
        printf("; downforce offsets %d / %d hundredths (players / enemies)\n", m.downforce[0], m.downforce[1]);
    }
    if (all_own(rt.surf))
        return;
    char line[640];
    size_t at = 0;
    line[0] = '\0';
    for (int c = 0; c < 16 && at < sizeof(line); c++) {
        if (rt.surf.raw[c][0] == settings::kSurfaceOwn && rt.surf.raw[c][1] == settings::kSurfaceOwn)
            continue;
        const char *key = "?";
        for (int s = 0; s < settings::kSurfaces; s++)
            if (settings::surface_code(s) == c)
                key = settings::surface_key(s);
        char grip[16], resist[16];
        raw_text(grip, sizeof(grip), rt.surf.raw[c][0]);
        raw_text(resist, sizeof(resist), rt.surf.raw[c][1]);
        at += (size_t)snprintf(line + at, sizeof(line) - at, "%s%s %s / %s", at != 0 ? ", " : "", key, grip, resist);
    }
    printf("PC: surfaces (%s): %s (grip / resistance)\n", what, line);
}

} // namespace

void pc_car_tuning_bind(RaceOrganization *org, RaceInformation *info)
{
    forget(org);
    if (org == NULL || info == NULL)
        return;
    if (dynamic_cast<RaceReplayInformation *>(info) != NULL || dynamic_cast<RaceArcadeDemoInformation *>(info) != NULL)
        return;                                         /* (a saved race's: pc_car_tuning_load) */
    RaceTuning t;
    set_100(&t);
    for (int w = 0; w < 3; w++)
        for (int e = 0; e < 2; e++)
            t.car.pct[w][e] = (u16)settings::car_tune((settings::CarTune)w, e != 0);
    for (int s = 0; s < settings::kSurfaces; s++)
        for (int k = 0; k < 2; k++)
            t.surf.raw[settings::surface_code(s)][k] = (s16)settings::surface_tune(s, (settings::SurfaceTune)k);
    /* PC (2026-11-14): the challenge Car Decay in a GT mode race (game/app/
     * pc_challenge.h): the players' power by the day, in place of
     * PowerPlayer */
    const int decay = pc_challenge_race_power();
    if (decay != 0) {
        t.car.pct[PC_TUNE_POWER][0] = 100;
        t.powerC = (u16)(decay < 10000 ? decay : 0);
    }
    /* PC (2026-12-10, ROADMAP 152): the rubberbanding, the downforce offsets.
     * PC (2026-12-12, ROADMAP 157): off / default / custom and its values */
    const settings::RubberbandMode rm = settings::rubberband();
    t.mods.rubberMode = rm == settings::RubberbandMode::off      ? kRubberOff
                        : rm == settings::RubberbandMode::custom ? kRubberCustom
                                                                 : kRubberDefault;
    if (t.mods.rubberMode == kRubberCustom)
        for (int r = 0; r < settings::kRubberbands; r++)
            t.mods.rubber[r] = (u16)settings::rubberband_value((settings::Rubberband)r);
    for (int e = 0; e < 2; e++)
        t.mods.downforce[e] = (s16)settings::downforce_offset(e != 0);
    if (all_100(t.car) && all_own(t.surf) && t.powerC == 0 && mods_default(t.mods))
        return;
    g_tunings[org] = t;
    log_tuning("the settings'", t);
}

void pc_car_tuning_store(RaceInfoBlock *blk, const RaceOrganization *org)
{
    auto it = g_tunings.find(org);
    if (it == g_tunings.end())
        return;
    if (it->second.powerC != 0) {
        /* PC (2026-11-14): with Car Decay's power, "TUNC" */
        Tuning c = it->second.car;
        c.pct[PC_TUNE_POWER][0] = it->second.powerC;
        memcpy(blk->unk_080 + kTuneAt, &kTuneDecayTag, 4);
        memcpy(blk->unk_080 + kTuneAt + 4, &c, sizeof(Tuning));
    } else if (!all_100(it->second.car)) {
        memcpy(blk->unk_080 + kTuneAt, &kTuneTag, 4);
        memcpy(blk->unk_080 + kTuneAt + 4, &it->second.car, sizeof(Tuning));
    }
    if (!all_own(it->second.surf)) {
        memcpy(blk->unk_080 + kSurfAt, &kSurfTag, 4);
        memcpy(blk->unk_080 + kSurfAt + 4, &it->second.surf, sizeof(SurfaceTuning));
    }
    if (!mods_default(it->second.mods)) {       /* PC (2026-12-10, ROADMAP 152) */
        u8 *m = &blk->slots[0].unk_1FD[kModsAt];
        m[0] = kModsMark;
        m[1] = kModsVersion;
        memcpy(m + 2, &it->second.mods, sizeof(Mods));
    }
}

void pc_car_tuning_load(RaceOrganization *org, const RaceInfoBlock *blk)
{
    forget(org);
    RaceTuning t;
    set_100(&t);
    u32 tag;
    memcpy(&tag, blk->unk_080 + kTuneAt, 4);
    if (tag == kTuneTag || tag == kTuneDecayTag) {
        memcpy(&t.car, blk->unk_080 + kTuneAt + 4, sizeof(Tuning));
        if (tag == kTuneDecayTag) {
            /* PC (2026-11-14): Car Decay's power, hundredths */
            const u16 c = t.car.pct[PC_TUNE_POWER][0];
            t.powerC = c >= 1 && c < 10000 ? c : 0;
            t.car.pct[PC_TUNE_POWER][0] = 100;
        }
        for (int w = 0; w < 3; w++)
            for (int e = 0; e < 2; e++) {
                const int lo = settings::car_tune_min((settings::CarTune)w);
                if (t.car.pct[w][e] < lo || t.car.pct[w][e] > settings::kCarTuneMax)
                    t.car.pct[w][e] = 100;              /* (not a value the settings give) */
            }
    }
    memcpy(&tag, blk->unk_080 + kSurfAt, 4);
    if (tag == kSurfTag) {
        memcpy(&t.surf, blk->unk_080 + kSurfAt + 4, sizeof(SurfaceTuning));
        for (int c = 0; c < 16; c++)
            for (int k = 0; k < 2; k++) {
                const int lo = settings::surface_tune_min((settings::SurfaceTune)k);
                const int hi = settings::surface_tune_max((settings::SurfaceTune)k);
                if (t.surf.raw[c][k] < lo || t.surf.raw[c][k] > hi)
                    t.surf.raw[c][k] = settings::kSurfaceOwn;   /* (own, or not a value the settings give) */
            }
    }
    {
        /* PC (2026-12-10, ROADMAP 152): the rubberbanding, the downforce
         * offsets (a value the settings do not give: the default).  PC
         * (2026-12-12, ROADMAP 157): version 2 (rubberMode); version 1, the
         * percents (rubberOn 0 off; 1 with every percent 100 the default,
         * else kRubberPercent) */
        const u8 *m = &blk->slots[0].unk_1FD[kModsAt];
        if (m[0] == kModsMark && (m[1] == kModsVersion || m[1] == kModsVersion1)) {
            memcpy(&t.mods, m + 2, sizeof(Mods));
            if (m[1] == kModsVersion1) {
                bool own = true;
                for (int r = 0; r < settings::kRubberbands; r++) {
                    if (t.mods.rubber[r] > kRubberPercentMax)
                        t.mods.rubber[r] = 100;
                    own = own && t.mods.rubber[r] == 100;
                }
                t.mods.rubberMode = t.mods.rubberMode == 0 ? kRubberOff : own ? kRubberDefault : kRubberPercent;
            } else if (t.mods.rubberMode == kRubberCustom) {
                for (int r = 0; r < settings::kRubberbands; r++) {
                    const settings::Rubberband rb = (settings::Rubberband)r;
                    if (t.mods.rubber[r] < settings::rubberband_min(rb) || t.mods.rubber[r] > settings::rubberband_max(rb))
                        t.mods.rubber[r] = (u16)settings::rubberband_default(rb);
                }
            } else if (t.mods.rubberMode == kRubberPercent) {
                for (int r = 0; r < settings::kRubberbands; r++)
                    if (t.mods.rubber[r] > kRubberPercentMax)
                        t.mods.rubber[r] = 100;
            } else if (t.mods.rubberMode != kRubberOff) {
                t.mods.rubberMode = kRubberDefault;
            }
            if (t.mods.rubberMode == kRubberOff || t.mods.rubberMode == kRubberDefault)
                for (int r = 0; r < settings::kRubberbands; r++)
                    t.mods.rubber[r] = 0;
            for (int e = 0; e < 2; e++)
                if (t.mods.downforce[e] < -settings::kDownforceOffsetMax ||
                    t.mods.downforce[e] > settings::kDownforceOffsetMax)
                    t.mods.downforce[e] = 0;
            t.mods.pad = 0;
        }
    }
    if (all_100(t.car) && all_own(t.surf) && t.powerC == 0 && mods_default(t.mods))
        return;
    g_tunings[org] = t;
    log_tuning("the saved race's", t);
}

/* car's race's multipliers (NULL: none). */
static const RaceTuning *race_tuning(const RaceCarState *car)
{
    const RaceOrganization *org = car->org;
    if (org != g_lastOrg) {
        auto it = g_tunings.find(org);
        g_lastOrg = org;
        g_lastTuning = it != g_tunings.end() ? &it->second : NULL;
    }
    return g_lastTuning;
}

f32 pc_car_tuning(const RaceCarState *car, PcCarTune what)
{
    const RaceTuning *t = race_tuning(car);
    if (t == NULL)
        return 1.0f;
    const int enemy = car->st.driver == DRIVER_COMPUTER ? 1 : 0;
    if (what == PC_TUNE_POWER && enemy == 0 && t->powerC != 0)
        return (f32)t->powerC * 0.0001f;        /* PC (2026-11-14): Car Decay */
    return (f32)t->car.pct[what][enemy] * 0.01f;
}

void pc_surface_build_begin(const RaceOrganization *org)
{
    auto it = g_tunings.find(org);
    g_building = it != g_tunings.end() ? &it->second : NULL;
}

void pc_surface_build_end(void)
{
    g_building = NULL;
}

int pc_surface_grip_raw(int code)
{
    if (g_building == NULL || code < 0 || code >= 16)
        return settings::kSurfaceOwn;
    return g_building->surf.raw[code][0];
}

f32 pc_surface_resistance(const RaceCarState *car, int code, f32 own)
{
    const RaceTuning *t = race_tuning(car);
    if (t == NULL || code < 0 || code >= 16 || t->surf.raw[code][1] == settings::kSurfaceOwn)
        return own;
    return (f32)t->surf.raw[code][1] * 0.01f;
}

/* PC (2026-12-10, ROADMAP 152) */
int pc_downforce_offset(int driver)
{
    if (g_building == NULL)
        return 0;
    return g_building->mods.downforce[driver == DRIVER_COMPUTER ? 1 : 0];
}

/* pc_rubberband_hold's: the race being set up (one conductor at a time) had
 * its values changed */
static bool g_rubberHold = false;

void pc_rubberband_apply(const RaceOrganization *org, SlowCarBoost *b)
{
    g_rubberHold = false;
    auto it = g_tunings.find(org);
    if (it == g_tunings.end())
        return;
    const Mods &m = it->second.mods;
    const f32 boost0 = b->boostGain, slow0 = b->slowGain, scale0 = b->scale;
    const char *ramps = "";
    bool rampSet = false;
    if (m.rubberMode == kRubberOff) {
        b->boostGain = 0.0f;
        b->slowGain = 0.0f;
        b->scale = 1.0f;
    } else if (m.rubberMode == kRubberCustom) {
        /* PC (2026-12-12, ROADMAP 157): the EVENT values as dc_setup_slow_car_boost
         * reads the race's (x 0.01; the settings keep them within the bounds);
         * a part with a gain and none of the race's own distances takes the
         * discs' commonest */
        b->boostGain = (f32)m.rubber[0] * 0.01f;
        b->slowGain = (f32)m.rubber[1] * 0.01f;
        b->scale = (f32)m.rubber[2] * 0.01f;
        const bool boostRamp = b->boostGain != 0.0f && b->boostEnd <= 0.0f;
        const bool slowRamp = b->slowGain != 0.0f && b->slowEnd <= 0.0f;
        if (boostRamp) {
            b->boostStart = kRampStart;
            b->boostEnd = kRampEnd;
        }
        if (slowRamp) {
            b->slowStart = kRampStart;
            b->slowEnd = kRampEnd;
        }
        rampSet = boostRamp || slowRamp;
        ramps = boostRamp && slowRamp ? "; the race has no distances of its own: from 40 m, full at 100 m"
                : boostRamp           ? "; the race has no boost distances of its own: from 40 m, full at 100 m"
                : slowRamp            ? "; the race has no slow distances of its own: from 40 m, full at 100 m"
                                      : "";
    } else if (m.rubberMode == kRubberPercent) {
        /* (a version 1 record, ROADMAP 152's: a percent of 100 leaves its
         * value as it is, bit for bit) */
        if (m.rubber[0] != 100) {
            const f32 g = boost0 * ((f32)m.rubber[0] * 0.01f);
            b->boostGain = g < kBoostGainMax ? g : kBoostGainMax;
        }
        if (m.rubber[1] != 100) {
            const f32 g = slow0 * ((f32)m.rubber[1] * 0.01f);
            b->slowGain = g < kSlowGainMax ? g : kSlowGainMax;
        }
        if (m.rubber[2] != 100) {
            const f32 s = 1.0f + (scale0 - 1.0f) * ((f32)m.rubber[2] * 0.01f);
            b->scale = s < kTimeScaleMin ? kTimeScaleMin : s > kTimeScaleMax ? kTimeScaleMax : s;
        }
    }
    if (!rampSet && b->boostGain == boost0 && b->slowGain == slow0 && b->scale == scale0)
        return;
    g_rubberHold = m.rubberMode != kRubberOff;
    /* (thousandths: the game's printf reads %f its own way) */
    printf("PC: rubberbanding: the cars behind sped up by %d / 1000 at most (the event's %d), the cars ahead slowed "
           "by %d / 1000 at most (%d), time scale %d / 1000 (%d)%s\n", (int)(b->boostGain * 1000.0f + 0.5f),
           (int)(boost0 * 1000.0f + 0.5f), (int)(b->slowGain * 1000.0f + 0.5f), (int)(slow0 * 1000.0f + 0.5f),
           (int)(b->scale * 1000.0f + 0.5f), (int)(scale0 * 1000.0f + 0.5f), ramps);
}

f32 pc_rubberband_hold(f32 timeScale)
{
    if (!g_rubberHold)
        return timeScale;
    return timeScale < kTimeScaleMin ? kTimeScaleMin : timeScale > kTimeScaleMax ? kTimeScaleMax : timeScale;
}
