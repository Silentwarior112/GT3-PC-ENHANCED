/* pc_progress.cpp - PC (2026-11-30, ROADMAP 111): the progress eraser's game
 * side (see pc_progress.h).  No original. */
#include "libc.h"
#include "game/app/pc_progress.h"

#include "game/data/T435_product_config.h"     /* product_config: the events, courses, prize sets */
#include "game/data/T481_car_data_base.h"      /* nameToCode */
#include "game/data/T484_race_database.h"      /* RaceDataBase (a race's course, a course's name) */
#include "game/save/T419_prize_cars.h"         /* race_league, prize_set_classify, PrizeReason */
#include "game/save/T429_game_status.h"        /* getGameStatus and its records */
#include "platform/param_db.h"                 /* paramdb::game_text (a course's name as UTF-8) */
#include "platform/progress.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

using gt2k_game::GameStatus;

const u32 kTimeNone = 0x157529FF;               /* RACE_TIME_INVALID: an empty ranking place */
const char kArcadeList[] = "SINGLE_RACE";       /* the arcade single races' courses (ArcadeRecords) */
const char kFreeRunList[] = "TIME_ATTACK";      /* the free run's courses (FreeRunRecords) */
enum { kArcadeLevels = 4, kTimeTrialCourses = 10, kLicences = LICENSE_COUNT, kTests = LICENSE_TESTS };

/* ---- the series ------------------------------------------------------------ */

/* The names of GT3's series as their title pictures show them (the USA
 * version's menu/US/gt_mode502..506.pmb), by their codes less the race
 * number; the same name in each league that has the series. */
const struct {
    const char *base;
    const char *name;
} kSeriesNames[] = {
    {"G_4wd", "4WD CHALLENGE"},
    {"G_80sports", "80'S SPORTS CAR CUP"},
    {"Galtezza", "ALTEZZA RACE"},
    {"Gbeetle", "BEETLE CUP"},
    {"Gboxer", "BOXER SPIRIT"},
    {"Gbritish", "BRITISH GT CAR CUP"},
    {"Gclio", "CLIO TROPHY"},
    {"Gclubman", "CLUBMAN CUP"},
    {"Gdeu_touring", "DEUTSCHE TOURENWAGEN CHALLENGE"},
    {"Gdream", "DREAM CAR CHAMPIONSHIP"},
    {"Gelise", "ELISE TROPHY"},
    {"Geurope", "EUROPEAN CHAMPIONSHIP"},
    {"Gevolution", "EVOLUTION MEETING"},
    {"Gf1", "FORMULA GT"},
    {"Gff", "FF CHALLENGE"},
    {"Gfr", "FR CHALLENGE"},
    {"Ggtallstar", "GRAN TURISMO ALL STARS"},
    {"Ggtr", "RACE OF RED EMBLEM"},
    {"Ggtworld", "GRAN TURISMO WORLD CHAMPIONSHIP"},
    {"Gitaly", "ITALIAN AVANT GARDE"},
    {"Gjapan", "JAPANESE CHAMPIONSHIP"},
    {"Gjgtc", "ALL JAPAN GT CHAMPIONSHIP"},
    {"Gkcar", "LIGHTWEIGHT K CUP"},
    {"Gmercedes", "LEGEND OF SILVER ARROW"},
    {"Gmr", "MR CHALLENGE"},
    {"Gna", "RACE OF NA SPORTS"},
    {"Gpolyphony", "POLYPHONY DIGITAL CUP"},
    {"Gspider", "SPIDER & ROADSTER"},
    {"Gstar", "STARS & STRIPES GRAND CHAMPIONSHIP"},
    {"Gsunday", "SUNDAY CUP"},
    {"Gtt", "TOURIST TROPHY"},
    {"Gturbo", "RACE OF TURBO SPORTS"},
    {"Gtuscan", "TUSCAN CHALLENGE"},
    {"Gtype_r", "TYPE R MEETING"},
    {"Gusa", "AMERICAN CHAMPIONSHIP"},
    {"Gvitz", "VITZ RACE"},
    {"Gwind", "LIKE THE WIND"},
    {"Droute5wet", "SUPER SPECIAL ROUTE 5 WET"},
    {"Dr_route5wet", "SUPER SPECIAL ROUTE 5 WET II"},
    {"Dsmokymt", "SMOKEY MOUNTAIN RALLY"},
    {"Dr_smokymt", "SMOKEY MOUNTAIN RALLY II"},
    {"Dswiss", "SWISS ALPS"},
    {"Dr_swiss", "SWISS ALPS II"},
    {"Dtahiticircuit", "TAHITI CHALLENGE OF RALLY"},
    {"Dr_tahiticircuit", "TAHITI CHALLENGE OF RALLY II"},
    {"Dtahitimaze", "TAHITI MAZE"},
    {"Dr_tahitimaze", "TAHITI MAZE II"},
    {"Eakasaka", "TOKYO R246"},
    {"Egrandvalley300", "GRAND VALLEY 300 KM"},
    {"Elaguna200", "LAGUNA SECA 200 MILES"},
    {"Emonaco", "MISTRAL 78 LAPS"},
    {"Eroadster", "ROADSTER ENDURANCE"},
    {"Erome2h", "ROME 2 HOUR ENDURANCE"},
    {"Eroute11", "SPECIAL STAGE ROUTE 11"},
    {"Eseattle100", "SEATTLE 100 MILES"},
    {"Essw150", "SUPER SPEEDWAY 150 MILES"},
    {"Etrialmt2h", "TRIAL MOUNTAIN 2 HOUR ENDURANCE"},
};

/* A series: the events whose codes start with key - its code less the last
 * two digits ("Gsunday_e_00": races 01 .. of a series; "Galtezza_e_05":
 * championship 0500 and its races). */
struct Series {
    std::string key;
    std::string name;
    int category;                               /* progress::kBeginner .. kEndurance */
    bool championship;                          /* the key's group is not 00: its "..00" code is its result */
    std::vector<std::string> events;
};

int league_category(const char *event)
{
    switch (race_league(event)) {
    case 1: return progress::kBeginner;
    case 2: return progress::kAmateur;
    case 3: return progress::kProfessional;
    case 4: return progress::kRally;
    case 5: return progress::kEndurance;
    }
    return -1;
}

/* An event code "<base>_<4 digits>": base's length, else 0. */
size_t event_base(const char *event)
{
    const size_t len = strlen(event);
    if (len < 6 || event[len - 5] != '_')
        return 0;
    for (size_t k = len - 4; k < len; k++)
        if (event[k] < '0' || event[k] > '9')
            return 0;
    return len - 5;
}

std::string series_name(const std::string &base)
{
    /* the base less its league ("_e" / "_n" / "_h") */
    std::string b = base;
    if (b.size() > 2 && b[b.size() - 2] == '_' && (b.back() == 'e' || b.back() == 'n' || b.back() == 'h'))
        b.resize(b.size() - 2);
    for (const auto &s : kSeriesNames)
        if (_stricmp(s.base, b.c_str()) == 0)
            return s.name;
    /* one the table has not (a mod's): its code, readable */
    std::string out = b.size() > 1 ? b.substr(1) : b;
    for (char &ch : out)
        ch = ch == '_' ? ' ' : (char)toupper((unsigned char)ch);
    while (!out.empty() && out[0] == ' ')
        out.erase(out.begin());
    return out.empty() ? b : out;
}

} // namespace

/* PC (2026-11-30, ROADMAP 112): an event's name for the quick save's
 * description (game/app/pc_race_state.cpp): its series' name and the race's
 * number ("SUNDAY CUP 01"), else the code. */
std::string pc_progress_event_title(const char *event)
{
    const size_t b = event != NULL ? event_base(event) : 0;
    if (b == 0)
        return event != NULL ? event : "";
    const std::string name = series_name(std::string(event, b));
    const int number = atoi(event + strlen(event) - 2);
    if (number <= 0)
        return name;
    char out[96];
    snprintf(out, sizeof(out), "%s %02d", name.c_str(), number);
    return out;
}

/* PC (2026-12-01, ROADMAP 113): an event's series name alone ("SUNDAY CUP"),
 * for a championship (game/app/pc_coop_session.cpp), else the code. */
std::string pc_progress_series_title(const char *event)
{
    const size_t b = event != NULL ? event_base(event) : 0;
    if (b == 0)
        return event != NULL ? event : "";
    return series_name(std::string(event, b));
}

namespace {

/* Every series of the GT mode's events (product.gcf), each category's by
 * name. */
std::vector<Series> all_series()
{
    std::vector<Series> out;
    std::map<std::string, size_t> at;
    ProductConfig *pc = product_config();
    const int n = pc != NULL ? pc->eventCount() : 0;
    for (int i = 0; i < n; i++) {
        const char *e = pc->eventName(i);
        if (e == NULL)
            continue;
        const size_t base = event_base(e);
        const int category = base != 0 ? league_category(e) : -1;
        if (category < 0)
            continue;
        const std::string key(e, strlen(e) - 2);
        auto it = at.find(key);
        if (it == at.end()) {
            Series s;
            s.key = key;
            s.name = series_name(std::string(e, base));
            s.category = category;
            s.championship = !(key[key.size() - 2] == '0' && key[key.size() - 1] == '0');
            it = at.emplace(key, out.size()).first;
            out.push_back(s);
        }
        out[it->second].events.push_back(e);
    }
    std::stable_sort(out.begin(), out.end(), [](const Series &a, const Series &b) {
        return a.category != b.category ? a.category < b.category : a.name < b.name;
    });
    return out;
}

/* The series of a category, in the menu's order. */
std::vector<const Series *> category_series(const std::vector<Series> &all, int category)
{
    std::vector<const Series *> out;
    for (const Series &s : all)
        if (s.category == category)
            out.push_back(&s);
    return out;
}

/* ---- the snapshot ------------------------------------------------------------ */

void set_item(progress::Item *it, const std::string &name, int kind, int a, int b = 0, int c = 0)
{
    snprintf(it->name, sizeof(it->name), "%s", name.c_str());
    it->kind = (u8)kind;
    it->a = a;
    it->b = b;
    it->c = c;
}

/* A course's name as the game shows it (UTF-8, upper case), else its label. */
std::string course_name(u64 code, const char *label)
{
    RaceDataBase db;
    const char *s = code != 0 ? db.getCourseName(code) : NULL;
    std::string out = s != NULL ? paramdb::game_text(s, true) : std::string();
    if (out.empty() || out == "-")
        out = label != NULL ? label : "?";
    for (char &ch : out)
        if (ch >= 'a' && ch <= 'z')
            ch = (char)(ch - 'a' + 'A');
    return out;
}

bool championship_suspended(const Series &s)
{
    ChampionshipSave *cs = getGameStatus()->getChampionshipSave();
    return cs->active != 0 && strncmp(cs->getGlobalRaceCode(), s.key.c_str(), s.key.size()) == 0;
}

void build(progress::Snapshot *snap)
{
    GameStatus *gs = getGameStatus();
    ProductConfig *pc = product_config();
    memset(snap, 0, sizeof(*snap));

    /* the arcade: each difficulty's courses won */
    {
        ArcadeRecords *ar = gs->getArcadeRecords();
        const int courses = pc->courseCount(kArcadeList);
        int won = 0;
        for (int d = 0; d < kArcadeLevels; d++) {
            int w = 0;
            for (int c = 0; c < courses; c++)
                w += ar->at(d, c)->getPlace() == 0 ? 1 : 0;
            set_item(&snap->items[progress::kArcade][d], "", progress::kWins, w, courses);
            won += w;
        }
        snap->count[progress::kArcade] = kArcadeLevels;
        set_item(&snap->whole[progress::kArcade], "", progress::kWins, won, kArcadeLevels * courses);
    }
    /* the time trial: each course's best place */
    {
        TimeTrialRecords *tt = gs->getTimeTrialRecords();
        for (int c = 0; c < kTimeTrialCourses; c++) {
            TimeTrialCourse *course = &tt->courses[c];
            int best = course->getBestPlace() < 8 ? course->getBestPlace() : 99;
            for (int i = 0; i < 12; i++)
                if (course->times[i] != kTimeNone && course->isPlayerRecord(i)) {
                    best = std::min(best, i);
                    break;
                }
            RaceDataBase db;
            const u64 code = db.select(nameToCode(g_002E10F8[c])) != 0 ? db.event->course : 0;
            set_item(&snap->items[progress::kTimeTrial][c], course_name(code, g_002E10F8[c]), progress::kRanking,
                     best < 99 ? best : -1);
        }
        snap->count[progress::kTimeTrial] = kTimeTrialCourses;
        set_item(&snap->whole[progress::kTimeTrial], "", progress::kFirsts, tt->countFirstPlaces(), tt->numCourses());
    }
    /* the licences: each one's tests with a medal */
    {
        LicenseRecords *lr = gs->getLicenseRecords();
        int passed = 0;
        for (int l = 0; l < kLicences; l++) {
            int medals = 0, gold = 0;
            for (int t = 0; t < kTests; t++) {
                const int m = lr->getMedal(l, t);
                medals += m != LICENSE_MEDAL_NONE ? 1 : 0;
                gold += m == LICENSE_MEDAL_GOLD ? 1 : 0;
            }
            set_item(&snap->items[progress::kLicenses][l], "", progress::kTests, medals, kTests, gold);
            passed += lr->isPassed(l, 0) != 0 ? 1 : 0;
        }
        snap->count[progress::kLicenses] = kLicences;
        set_item(&snap->whole[progress::kLicenses], "", progress::kPassed, passed, kLicences);
    }
    /* the leagues: each series' wins or its championship's place */
    {
        const std::vector<Series> all = all_series();
        EventResults *ev = gs->getEventResults();
        for (int cat = progress::kBeginner; cat <= progress::kEndurance; cat++) {
            const std::vector<const Series *> list = category_series(all, cat);
            int won = 0, counted = 0, n = 0;
            for (const Series *s : list) {
                progress::Item *it = n < progress::kMaxItems ? &snap->items[cat][n] : NULL;
                if (s->championship) {
                    const int place = ev->getPlace((s->key + "00").c_str());
                    if (it != NULL)
                        set_item(it, s->name, progress::kChampionship, place, championship_suspended(*s) ? 1 : 0);
                    won += place == 0 ? 1 : 0;
                    counted++;
                } else {
                    int w = 0;
                    for (const std::string &e : s->events)
                        w += ev->getPlace(e.c_str()) == 0 ? 1 : 0;
                    if (it != NULL) {
                        if (s->events.size() == 1)
                            set_item(it, s->name, progress::kPlace, ev->getPlace(s->events[0].c_str()));
                        else
                            set_item(it, s->name, progress::kWins, w, (int)s->events.size());
                    }
                    won += w;
                    counted += (int)s->events.size();
                }
                n++;
            }
            snap->count[cat] = n;
            set_item(&snap->whole[cat], "", progress::kWins, won, counted);
        }
    }
    /* the free run: each course's records */
    {
        FreeRunRecords *fr = gs->getFreeRunRecords();
        const int courses = pc->courseCount(kFreeRunList);
        int total = 0, n = 0;
        for (int c = 0; c < courses; c++) {
            const char *label = pc->courseName(c, kFreeRunList);
            if (label == NULL)
                continue;
            FreeRunTable *t = fr->table(label);
            int records = 0;
            for (int i = 0; i < 12; i++)
                records += t->time[i] != kTimeNone ? 1 : 0;
            if (n < progress::kMaxItems)
                set_item(&snap->items[progress::kFreeRun][n], course_name(nameToCode(label), label), progress::kRecords,
                         records);
            total += records;
            n++;
        }
        snap->count[progress::kFreeRun] = n;
        set_item(&snap->whole[progress::kFreeRun], "", progress::kRecords, total);
    }
    /* the machine tests: each ranking's records */
    {
        MachineTestRecords *mt = gs->getMachineTestRecords();
        int total = 0;
        for (int k = 0; k < MACHINE_TEST_KINDS; k++) {
            MachineTestTable *t = mt->table(k);
            int records = 0;
            for (int i = 0; i < 12; i++)
                records += (k == MACHINE_TEST_MAX_SPEED ? t->time[i] != 0 : t->time[i] != kTimeNone) ? 1 : 0;
            set_item(&snap->items[progress::kMachineTest][k], "", progress::kRecords, records);
            total += records;
        }
        snap->count[progress::kMachineTest] = MACHINE_TEST_KINDS;
        set_item(&snap->whole[progress::kMachineTest], "", progress::kRecords, total);
    }
    /* everything: the game's completion (its garage page's: tenths, 99.9 at
     * most unless it is all) */
    {
        const f32 ratio = gs->getCompletionRatio();
        int tenths = ratio == 1.0f ? 1000 : (int)(ratio * 1000.0f);
        if (ratio != 1.0f && tenths >= 1000)
            tenths = 999;
        set_item(&snap->whole[progress::kEverything], "", progress::kPercent, tenths);
    }
}

void publish()
{
    static progress::Snapshot snap;             /* (big: not on the game thread's stack) */
    build(&snap);
    progress::publish(snap);
}

/* ---- erasing ------------------------------------------------------------------ */

/* What an erase took, for the prize sets and the other wins to check again. */
struct Scope {
    std::vector<std::string> series;            /* the series' keys */
    bool category[progress::kCategories] = {};  /* a league / the rally / the endurance races */
    bool arcade[kArcadeLevels] = {};
    bool timeTrial = false;
    bool licence[kLicences] = {};
    bool completion = false;                    /* something GameStatus::getCompletionRatio counts */
};

void erase_arcade(int d, Scope *sc)
{
    GameStatus *gs = getGameStatus();
    ArcadeRecords *ar = gs->getArcadeRecords();
    const int courses = product_config()->courseCount(kArcadeList);
    for (int c = 0; c < courses; c++)
        ar->at(d, c)->clear();
    sc->arcade[d] = true;
    sc->completion = true;
    static const char *const kLevels[kArcadeLevels] = {"easy", "normal", "hard", "professional"};
    printf("PC: progress: the arcade's %s races erased (%d courses)\n", kLevels[d], courses);
}

/* Time trial course c back to the game's own three records (as
 * TimeTrialRecords::reset makes them: the race's three times, the preset
 * names 3c .. 3c + 2), its best place none. */
void erase_time_trial(int c, Scope *sc)
{
    TimeTrialCourse *course = &getGameStatus()->getTimeTrialRecords()->courses[c];
    course->clearAll();
    course->best.clear();
    RaceDataBase db;
    if (db.select(nameToCode(g_002E10F8[c])) != 0) {
        char preset[2] = {(char)(-1 - 3 * c), 0};
        for (int k = 0; k < 3; k++) {
            const RaceTime &t = db.event->time[k];
            const int place = course->insertTime((u32)(t.min * 60000 + t.sec * 1000 + t.ms));
            if (place >= 0)
                course->insertName(preset, place);
            preset[0]--;
        }
    }
    sc->timeTrial = true;
    sc->completion = true;
    printf("PC: progress: the time trial %s erased\n", g_002E10F8[c]);
}

void erase_licence(int l, Scope *sc)
{
    LicenseRecords *lr = getGameStatus()->getLicenseRecords();
    for (int t = 0; t < kTests; t++)
        lr->tests[l][t].clear();
    sc->licence[l] = true;
    sc->completion = true;
    static const char *const kNames[kLicences] = {"B", "A", "IB", "IA", "S", "R"};
    printf("PC: progress: licence %s erased\n", kNames[l]);
}

void erase_series(const Series &s, Scope *sc)
{
    GameStatus *gs = getGameStatus();
    EventResults *ev = gs->getEventResults();
    for (const std::string &e : s.events)
        ev->find(e.c_str())->clear();
    if (championship_suspended(s)) {
        printf("PC: progress: the suspended championship %s given up\n", gs->getChampionshipSave()->getGlobalRaceCode());
        gs->getChampionshipSave()->clear();
    }
    sc->series.push_back(s.key);
    sc->category[s.category] = true;
    sc->completion = true;
    printf("PC: progress: series %s (%s, %d events) erased\n", s.key.c_str(), s.name.c_str(), (int)s.events.size());
}

void erase_free_run(int i)
{
    ProductConfig *pc = product_config();
    const char *label = pc->courseName(i, kFreeRunList);
    if (label == NULL)
        return;
    getGameStatus()->getFreeRunRecords()->table(label)->clear();
    printf("PC: progress: the free run ranking of %s erased\n", label);
}

void erase_machine_test(int k)
{
    MachineTestTable *t = getGameStatus()->getMachineTestRecords()->table(k);
    if (k == MACHINE_TEST_MAX_SPEED)
        t->clearZero();
    else
        t->clear();
    printf("PC: progress: machine test ranking %d erased\n", k);
}

void erase_items(int category, int item, Scope *sc)
{
    switch (category) {
    case progress::kArcade:
        for (int d = 0; d < kArcadeLevels; d++)
            if (item == progress::kWhole || item == d)
                erase_arcade(d, sc);
        break;
    case progress::kTimeTrial:
        for (int c = 0; c < kTimeTrialCourses; c++)
            if (item == progress::kWhole || item == c)
                erase_time_trial(c, sc);
        break;
    case progress::kLicenses:
        for (int l = 0; l < kLicences; l++)
            if (item == progress::kWhole || item == l)
                erase_licence(l, sc);
        break;
    case progress::kBeginner:
    case progress::kAmateur:
    case progress::kProfessional:
    case progress::kRally:
    case progress::kEndurance: {
        const std::vector<Series> all = all_series();
        const std::vector<const Series *> list = category_series(all, category);
        for (int i = 0; i < (int)list.size(); i++)
            if (item == progress::kWhole || item == i)
                erase_series(*list[(size_t)i], sc);
        break;
    }
    case progress::kFreeRun: {
        const int courses = product_config()->courseCount(kFreeRunList);
        for (int i = 0; i < courses; i++)
            if (item == progress::kWhole || item == i)
                erase_free_run(i);
        break;
    }
    case progress::kMachineTest:
        for (int k = 0; k < MACHINE_TEST_KINDS; k++)
            if (item == progress::kWhole || item == k)
                erase_machine_test(k);
        break;
    case progress::kEverything:
        for (int c = 0; c < progress::kEverything; c++)
            erase_items(c, progress::kWhole, sc);
        break;
    }
}

/* Every race of series `set' less its last two digits ("..01" .. "..09"
 * that the database has) won: prize_check_race's test. */
bool series_won(const char *set)
{
    const size_t len = strlen(set);
    if (len < 3)
        return false;
    const std::string series(set, len - 2);
    EventResults *ev = getGameStatus()->getEventResults();
    for (int i = 1; i < 10; i++) {
        char member[0x40];
        snprintf(member, sizeof(member), "%s%02d", series.c_str(), i);
        RaceDataBase db;
        if (db.select(nameToCode(member)) == 0)
            break;
        if (ev->getPlace(member) != 0)
            return false;
    }
    return true;
}

/* Whether what won prize set `set' (its reason) is still won, as PrizeCarList
 * checks it (T419); and whether the erase could have touched it. */
bool prize_still_won(const char *set, s8 reason)
{
    GameStatus *gs = getGameStatus();
    EventResults *ev = gs->getEventResults();
    switch (reason) {
    case PRIZE_REASON_SOLO_RACE_CLEAR: return series_won(set);
    case PRIZE_REASON_CHAMPIONSHIP_WIN:
    case PRIZE_REASON_ENDURO_WIN: return ev->getPlace(set) == 0;
    case PRIZE_REASON_LICENSE_B_ALL_GOLD:
    case PRIZE_REASON_LICENSE_A_ALL_GOLD:
    case PRIZE_REASON_LICENSE_IB_ALL_GOLD:
    case PRIZE_REASON_LICENSE_IA_ALL_GOLD:
    case PRIZE_REASON_LICENSE_S_ALL_GOLD:
    case PRIZE_REASON_LICENSE_D_ALL_GOLD:
        return gs->getLicenseRecords()->isAllGold(reason - PRIZE_REASON_LICENSE_B_ALL_GOLD) != 0;
    case PRIZE_REASON_ARCADE_EASY_COMPLETE: return gs->getArcadeRecords()->allWonEasy() != 0;
    case PRIZE_REASON_ARCADE_NORMAL_COMPLETE: return gs->getArcadeRecords()->allWonNormal() != 0;
    case PRIZE_REASON_ARCADE_HARD_COMPLETE: return gs->getArcadeRecords()->allWonHard() != 0;
    case PRIZE_REASON_ARCADE_PRO_COMPLETE: return gs->getArcadeRecords()->allWonProfessional() != 0;
    case PRIZE_REASON_ARCADE_COMPULSOLY_COMPLETE: return gs->getTimeTrialRecords()->allFirstPlaces() != 0;
    case PRIZE_REASON_GTMODE_BEGINNER_COMPLETE: return ev->beginnerLeagueWon() != 0;
    case PRIZE_REASON_GTMODE_AMA_COMPLETE: return ev->amateurLeagueWon() != 0;
    case PRIZE_REASON_GTMODE_PRO_COMPLETE: return ev->professionalLeagueWon() != 0;
    case PRIZE_REASON_GTMODE_DIRT_COMPLETE: return ev->dirtEventsWon() != 0;
    case PRIZE_REASON_GTMODE_ENDURO_COMPLETE: return ev->enduranceEventsWon() != 0;
    case PRIZE_REASON_GTMODE_COMPLETE: return ev->allWon() != 0;
    case PRIZE_REASON_ACHIEVE_50: return gs->getCompletionRatio() >= 0.5f;
    case PRIZE_REASON_ACHIEVE_75: return gs->getCompletionRatio() >= 0.75f;
    case PRIZE_REASON_ACHIEVE_100: return gs->getCompletionRatio() >= 1.0f;
    }
    return true;
}

bool prize_in_scope(const Scope &sc, const char *set, s8 reason)
{
    switch (reason) {
    case PRIZE_REASON_SOLO_RACE_CLEAR:
    case PRIZE_REASON_CHAMPIONSHIP_WIN:
    case PRIZE_REASON_ENDURO_WIN:
        for (const std::string &key : sc.series)
            if (strncmp(set, key.c_str(), key.size()) == 0)
                return true;
        return false;
    case PRIZE_REASON_LICENSE_B_ALL_GOLD:
    case PRIZE_REASON_LICENSE_A_ALL_GOLD:
    case PRIZE_REASON_LICENSE_IB_ALL_GOLD:
    case PRIZE_REASON_LICENSE_IA_ALL_GOLD:
    case PRIZE_REASON_LICENSE_S_ALL_GOLD:
    case PRIZE_REASON_LICENSE_D_ALL_GOLD:
        return sc.licence[reason - PRIZE_REASON_LICENSE_B_ALL_GOLD];
    case PRIZE_REASON_ARCADE_EASY_COMPLETE:
    case PRIZE_REASON_ARCADE_NORMAL_COMPLETE:
    case PRIZE_REASON_ARCADE_HARD_COMPLETE:
    case PRIZE_REASON_ARCADE_PRO_COMPLETE:
        return sc.arcade[reason - PRIZE_REASON_ARCADE_EASY_COMPLETE];
    case PRIZE_REASON_ARCADE_COMPULSOLY_COMPLETE: return sc.timeTrial;
    case PRIZE_REASON_GTMODE_BEGINNER_COMPLETE: return sc.category[progress::kBeginner];
    case PRIZE_REASON_GTMODE_AMA_COMPLETE: return sc.category[progress::kAmateur];
    case PRIZE_REASON_GTMODE_PRO_COMPLETE: return sc.category[progress::kProfessional];
    case PRIZE_REASON_GTMODE_DIRT_COMPLETE: return sc.category[progress::kRally];
    case PRIZE_REASON_GTMODE_ENDURO_COMPLETE: return sc.category[progress::kEndurance];
    case PRIZE_REASON_GTMODE_COMPLETE:
        for (int c = progress::kBeginner; c <= progress::kEndurance; c++)
            if (sc.category[c])
                return true;
        return false;
    case PRIZE_REASON_ACHIEVE_50:
    case PRIZE_REASON_ACHIEVE_75:
    case PRIZE_REASON_ACHIEVE_100: return sc.completion;
    }
    return false;
}

/* What the erased progress had won and is no longer won given back to win. */
void after_erase(const Scope &sc)
{
    GameStatus *gs = getGameStatus();
    /* the prize sets (single-car ones: the only ones flagged) */
    ProductConfig *pc = product_config();
    PrizeSetFlags *flags = gs->getPrizeSetFlags();
    const int sets = pc->prizeSetCount();
    for (int i = 0; i < sets; i++) {
        const char *set = pc->prizeSetName(i);
        if (set == NULL || flags->isSet(set) == 0)
            continue;
        s8 reason = PRIZE_REASON_UNKNOWN;
        PrizeCategory category = PRIZE_CATEGORY_COUNT;
        prize_set_classify(set, &reason, &category);
        if (!prize_in_scope(sc, set, reason) || prize_still_won(set, reason))
            continue;
        flags->pcUnset(set);
        printf("PC: progress: prize set %s (%s) can be won again\n", set, prize_reason_name(reason));
    }
    /* the arcade's level and clear flags, from the records left */
    bool arcade = false;
    for (bool a : sc.arcade)
        arcade = arcade || a;
    if (arcade) {
        const int before = gs->arcadeLevel;
        gs->arcadeLevel = 0;
        for (int &f : gs->arcadeClear)
            f = 0;
        gs->updateArcadeProgress();
        printf("PC: progress: the arcade level %d -> %d\n", before, gs->arcadeLevel);
    }
    /* the ending movies: seen again when the league wins that play them are
     * won again (F_0013F508, T061) */
    EventResults *ev = gs->getEventResults();
    if (sc.category[progress::kBeginner] && gs->easyEnding != 0 && ev->beginnerLeagueWon() == 0) {
        gs->easyEnding = 0;
        printf("PC: progress: the short ending plays again at the next beginner league win\n");
    }
    if ((sc.category[progress::kAmateur] || sc.category[progress::kProfessional]) && gs->normalEnding != 0 &&
        ev->amateurLeagueWon() == 0 && ev->professionalLeagueWon() == 0) {
        gs->normalEnding = 0;
        printf("PC: progress: the long ending plays again at the next amateur / professional league win\n");
    }
}

int g_framesSince;
bool g_published;
bool g_dirty;                                   /* erased since the last snapshot */

} // namespace

void pc_progress_erase(int category, int item)
{
    if (category < 0 || category >= progress::kCategories || getGameStatus() == NULL || product_config() == NULL)
        return;
    Scope sc;
    erase_items(category, item, &sc);
    after_erase(sc);
    g_dirty = true;
}

void pc_progress_frame(void)
{
    if (getGameStatus() == NULL || product_config() == NULL)
        return;
    int category, item;
    if (progress::take(&category, &item)) {
        pc_progress_erase(category, item);
        publish();
        g_published = true;
        g_dirty = false;
        g_framesSince = 0;
        progress::finish(category, item);
        return;
    }
    if (!g_published || g_dirty || (progress::wanted() && ++g_framesSince >= 20)) {
        publish();
        g_published = true;
        g_dirty = false;
        g_framesSince = 0;
    }
}
