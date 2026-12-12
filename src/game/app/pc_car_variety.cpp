/* pc_car_variety.cpp - PC (2026-12-03, ROADMAP 117, no original): a race's
 * opponents drawn for the most variety (pc_car_variety.h). */
#include "game/app/pc_car_variety.h"
#include "game/race/core/T124_race_information.h"     /* RaceInformation (db), T484 RaceDataBase */
#include "game/race/core/T125_race_organization.h"    /* RaceOrganization (entries) */
#include "game/race/core/T121_race_entry.h"           /* RaceEntryBase, RaceEntryCar (info) */
#include "game/race/modes/T138_race_link_battle.h"    /* RaceLinkBattleInformation (left to GT3's draw) */
#include "game/data/T482_car_equipments.h"       /* CarEquipments, RacingModifyRecord, CARDB_RACING_MODIFY */
#include "game/data/T485_car_color.h"            /* g_00352D98 (a model's colours) */
#include "game/data/T489_car_database.h"         /* db_car_is_locked, db_car_name */
#include "engine/pdistd/T531_random.h"               /* Random::next01 */
#include "game/race/race_cars.h"                        /* PC_RACE_CARS_MAX */
#include "platform/settings.h"                          /* settings::car_variety */
#include <limits.h>
#include <stdio.h>
#include <vector>

namespace {

const u32 kNoColor = (u32)-1;

/* A car of the roster. */
struct Pair {
    u64 model;
    u32 color;
};

/* A model the event's entry cars give: the colours they allow, the entry
 * cars. */
struct Model {
    u64 model;
    std::vector<u32> colors;
    std::vector<int> presets;
};

/* A car's model: its racing modification record's (CarEquipments::
 * getModelCode, without its read of a missing record); 0 if none. */
u64 model_of(CarEquipments *eq)
{
    const RacingModifyRecord *r = (const RacingModifyRecord *)eq->getRecord(CARDB_RACING_MODIFY, eq->racingModify);
    return r != NULL ? r->model : 0;
}

void add_color(std::vector<u32> &colors, u32 c)
{
    for (u32 have : colors)
        if (have == c)
            return;
    colors.push_back(c);
}

/* 0 .. n - 1 from the generator (n > 0). */
int pick(Random *rng, int n)
{
    int k = (int)(rng->next01() * (f32)n);
    if (k < 0)
        k = 0;
    if (k >= n)
        k = n - 1;
    return k;
}

int count_model(const std::vector<Pair> &roster, u64 model)
{
    int n = 0;
    for (const Pair &p : roster)
        n += p.model == model;
    return n;
}

int count_pair(const std::vector<Pair> &roster, u64 model, u32 color)
{
    int n = 0;
    for (const Pair &p : roster)
        n += p.model == model && p.color == color;
    return n;
}

} // namespace

int pc_car_variety_assign(RaceInformation *info, RaceOrganization *org, const int *entries, int n, Random *rng)
{
    if (!settings::car_variety() || info == NULL || org == NULL || org->entries == NULL || entries == NULL ||
        n <= 0 || rng == NULL)
        return 0;
    if (dynamic_cast<RaceLinkBattleInformation *>(info) != NULL)
        return 0;                           /* i.LINK: every console draws the same cars (GT3's draw) */
    RaceDataBase &db = info->db;
    if (db.event == NULL)
        return 0;

    /* the event's entry cars by model (locked ones left out, as GT3) */
    const int cars = db.getNumEntryCars();
    std::vector<Model> models;
    std::vector<int> presetModel(cars > 0 ? cars : 1, -1), presetColor(cars > 0 ? cars : 1, -1),
        uses(cars > 0 ? cars : 1, 0);
    for (int k = 0; k < cars; k++) {
        if (db_car_is_locked(db.getEntryCar(k)) != 0)
            continue;
        CarEquipments probe;
        if (db.setupEntryCar(k, &probe) == 0)
            continue;
        const u64 m = model_of(&probe);
        if (m == 0)
            continue;
        int mi = 0;
        while (mi < (int)models.size() && models[mi].model != m)
            mi++;
        if (mi == (int)models.size()) {
            models.push_back(Model());
            models.back().model = m;
        }
        Model &model = models[mi];
        model.presets.push_back(k);
        presetModel[k] = mi;
        presetColor[k] = db.getEntryColor(k);
        if ((u32)presetColor[k] != kNoColor) {
            add_color(model.colors, (u32)presetColor[k]);   /* the event's own colour */
        } else {
            const int colors = g_00352D98.getNumColors(m);
            for (int j = 0; j < colors; j++) {
                const u32 c = g_00352D98.getColor(m, j);
                if (c != kNoColor)
                    add_color(model.colors, c);
            }
        }
    }
    if (models.empty())
        return 0;                           /* nothing usable: GT3's draw (as it does then) */
    for (Model &model : models) {
        if (model.colors.empty())
            model.colors.push_back(kNoColor);   /* no colours known: race_pick_random_colors's */
    }
    int choices = 0;
    for (const Model &model : models)
        choices += (int)model.colors.size();

    /* the roster: the race's cars outside the draw (the player's...) */
    std::vector<Pair> roster;
    int count = org->entries->count;
    if (count > PC_RACE_CARS_MAX)
        count = PC_RACE_CARS_MAX;
    for (int i = 0; i < count; i++) {
        bool drawn = false;
        for (int j = 0; j < n && !drawn; j++)
            drawn = entries[j] == i;
        RaceEntryCar *e = org->entries->cars[i];
        if (drawn || e == NULL || e->info.carCode == 0)
            continue;
        const u64 m = model_of(&e->info);
        if (m != 0)
            roster.push_back(Pair{m, e->info.colorCode});
    }
    const int before = (int)roster.size();

    /* PC (2026-12-10, user: "Prioritize car variety feature: Also have it
     * shuffle the opponents once they're picked"): the cars are drawn into
     * picks first - the new models, then the new colours, then the repeats,
     * in the entries' order, so the repeats always took the last entries
     * (the back of a race's grid, by the player) - and then shuffled over the
     * entries.  A championship draws its opponents once, for its first race
     * (RaceChampionshipInformation::pickEnemies), and keeps them. */
    struct Pick {
        int k;                              /* the event's entry car */
        u32 color;                          /* the colour for a car without its own */
    };
    std::vector<Pick> picks;
    std::vector<int> slots;                 /* the entries the picks go to */
    int newCars = 0, newColors = 0, repeats = 0;
    std::vector<int> ties;
    for (int j = 0; j < n; j++) {
        const int at = entries[j];
        if (at < 0 || at >= count || org->entries->cars[at] == NULL)
            continue;

        /* the model: (in the roster, the fewest copies of its least used
         * colour, its cars in the roster) the least */
        int bestNew = INT_MAX, bestPair = INT_MAX, bestCount = INT_MAX;
        ties.clear();
        for (int mi = 0; mi < (int)models.size(); mi++) {
            const Model &model = models[mi];
            const int mc = count_model(roster, model.model);
            int least = INT_MAX;
            for (u32 c : model.colors) {
                const int pc = count_pair(roster, model.model, c);
                if (pc < least)
                    least = pc;
            }
            const int isIn = mc > 0 ? 1 : 0;
            if (isIn < bestNew || (isIn == bestNew && (least < bestPair || (least == bestPair && mc < bestCount)))) {
                bestNew = isIn;
                bestPair = least;
                bestCount = mc;
                ties.clear();
            }
            if (isIn == bestNew && least == bestPair && mc == bestCount)
                ties.push_back(mi);
        }
        const Model &model = models[ties[pick(rng, (int)ties.size())]];
        /* its colour: one of those in the roster bestPair times */
        ties.clear();
        for (int ci = 0; ci < (int)model.colors.size(); ci++) {
            if (count_pair(roster, model.model, model.colors[ci]) == bestPair)
                ties.push_back(ci);
        }
        const u32 color = model.colors[ties[pick(rng, (int)ties.size())]];
        /* its entry car: one that allows the colour, drawn the fewest times */
        int leastUses = INT_MAX;
        ties.clear();
        for (int k : model.presets) {
            if ((u32)presetColor[k] != kNoColor && (u32)presetColor[k] != color)
                continue;
            if (uses[k] < leastUses) {
                leastUses = uses[k];
                ties.clear();
            }
            if (uses[k] == leastUses)
                ties.push_back(k);
        }
        const int k = ties[pick(rng, (int)ties.size())];
        uses[k]++;
        if (bestNew == 0)
            newCars++;
        else if (bestPair == 0)
            newColors++;
        else
            repeats++;
        /* (the colour the car will have: the entry car's own, else this one -
         * RaceDataBase::setupEntryCar sets the entry's, then setColorCode
         * below) */
        roster.push_back(Pair{model.model, (u32)presetColor[k] != kNoColor ? (u32)presetColor[k] : color});
        picks.push_back(Pick{k, color});
        slots.push_back(at);
    }
    /* shuffled (Fisher-Yates, GT3's generator) */
    for (int i = (int)picks.size() - 1; i > 0; i--) {
        const int r = pick(rng, i + 1);
        const Pick t = picks[i];
        picks[i] = picks[r];
        picks[r] = t;
    }
    for (size_t s = 0; s < picks.size(); s++) {
        CarEquipments *car = &org->entries->cars[slots[s]]->info;
        db.setupEntryCar(picks[s].k, car);  /* the entry car, its own colour if it has one */
        if (car->colorCode == kNoColor && picks[s].color != kNoColor)
            car->setColorCode((int)picks[s].color);
    }
    printf("PC: car variety: %d opponents from the event's %d cars (%d car / colour choices; %d cars in the race "
           "before them): %d new cars, %d new colours, %d repeats, shuffled over the entries\n",
           n, (int)models.size(), choices, before, newCars, newColors, repeats);
    return 1;
}
