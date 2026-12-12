/* pc_param_editor.cpp - PC (2026-11-30, ROADMAP 109): the game's side of the
 * live ParamDB editor (see pc_param_editor.h).  No original. */
#include "game/app/pc_param_editor.h"

#include "game/data/T481_car_data_base.h"               /* g_002EBD88, DataBlock */
#include "game/data/T483_car_information.h"             /* CarInformation (a GarageCar's base) */
#include "game/menu/gtmode/T036_garage_car.h"           /* GarageCar */
#include "game/race/core/T121_race_entry.h"             /* RaceEntryBase, RaceEntryCar */
#include "game/race/core/T125_race_organization.h"      /* RaceOrganization */
#include "game/race/dynamics/T305_dynamics_conductor.h" /* DynamicsConductor */
#include "game/save/T429_game_status.h"                 /* getGameStatus, MenuStatus::raceCar */
#include "game/app/pc_param_db.h"                    /* PC (2026-12-02): pc_param_db_region_built */
#include "platform/param_editor.h"

#include "libc.h"                                       /* printf */

#include <atomic>
#include <chrono>

namespace {

/* The pokes' count (the editor's thread adds, the game's reads) and the
 * count the running race's cars were built at (the game's thread). */
std::atomic<unsigned> g_pokes{0};
unsigned g_built = 0;

/* The running race's first car - the player's - and when its conductor last
 * stepped (ms of the steady clock; 0: never). */
std::atomic<u64> g_raceCar{0};
std::atomic<long long> g_raceSeen{0};
enum { RACE_SEEN_MS = 500 };

long long now_ms()
{
    return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

/* The editor's backend. */
uint8_t *backend_table(int index, int *rows, int *rowSize)
{
    *rows = 0;
    *rowSize = 0;
    if (g_002EBD88.db == NULL || index < 0 || (u32)index >= g_002EBD88.getNumOfFile())
        return nullptr;
    DataBlock *b = g_002EBD88.getDataBlock(index);
    if (b == NULL)
        return nullptr;
    *rows = b->numElements;
    *rowSize = b->elementSize;
    return (uint8_t *)b->getElement(0);
}

/* The car the player is in: the running race's (its conductor stepped within
 * RACE_SEEN_MS), else the car the menus hold for the race modes (MenuStatus::
 * raceCar[0]: the garage's car, the arcade's chosen one), else the last
 * race's. */
bool backend_this_car(uint64_t *code)
{
    const long long seen = g_raceSeen.load();
    const u64 race = g_raceCar.load();
    if (race != 0 && seen != 0 && now_ms() - seen < RACE_SEEN_MS) {
        *code = race;
        return true;
    }
    gt2k_game::GameStatus *gs = getGameStatus();
    GarageCar *car = gs != NULL ? gs->getMenuStatus()->raceCar[0] : NULL;
    if (car != NULL && car->carCode != 0) {
        *code = car->carCode;
        return true;
    }
    *code = race;
    return race != 0;
}

void backend_changed()
{
    g_pokes.fetch_add(1);
}

const param_editor::Backend g_backend = {backend_table, backend_this_car, backend_changed, pc_param_db_region_built};

} // namespace

void pc_param_editor_init(void)
{
    param_editor::set_backend(&g_backend);
    param_editor::apply_modscripts();
}

void pc_param_editor_race_begin(DynamicsConductor *dc)
{
    (void)dc;
    g_built = g_pokes.load();
}

void pc_param_editor_race(DynamicsConductor *dc)
{
    RaceOrganization *org = dc->org;

    if (org != NULL && org->entries != NULL && dc->carCount > 0 && org->entries->cars[0] != NULL) {
        g_raceCar.store(org->entries->cars[0]->info.carCode);
        g_raceSeen.store(now_ms());
    }
    const unsigned pokes = g_pokes.load();
    if (pokes == g_built)
        return;
    g_built = pokes;
    dc->pcRespec();
}
