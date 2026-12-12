/* pc_coop.cpp - PC (2026-11-30, ROADMAP 113): the two players' own state of
 * the co-op mode (pc_coop.h, docs/coop.md).  No original: new PC code. */
#include "game/app/pc_coop.h"
#include "game/save/T429_game_status.h"          /* getGameStatus, GameStatus (money, the running car) */
#include "game/menu/gtmode/T036_garage_car.h"    /* GarageCar (its serial number) */
#include "game/save/T422_championship_save.h"    /* ChampionshipSave (active: phase 4's flag) */
#include "game/data/T516_country.h"              /* g_00352FD8, COUNTRY_JP (the yen) */
#include "engine/io/T501_memorycard_manager.h"   /* mc_create_file, mc_get_dir, mc_read_file */
#include "platform/coop.h"

#include <stdio.h>
#include <string.h>

namespace {

/* A player's own state while the other player's is in place (the
 * GameStatus holds the one in place: pc_coop_player). */
struct Own {
    s64 money;
    s32 car;                                    /* the running car's serial number (GarageCar::index), -1 none */
    s32 edit;                                   /* the editable (race) car's, -1 none */
};
Own g_own[2] = {{0, -1, -1}, {0, -1, -1}};
bool g_known;                                   /* a game started or loaded: player 2's state means something */

/* The add-on file (pc_coop.h): 64 bytes, little-endian. */
const char kAddonName[] = "coop2p";
const char kMagic[8] = {'G', 'T', '3', 'C', 'O', 'O', 'P', '2'};
constexpr u32 kVersion = 1;
struct Addon {
    char magic[8];
    u32 version;
    u32 size;                                   /* sizeof(Addon) */
    u32 dataSize;                               /* the save data it was written with: its size */
    u32 reserved0;
    u64 dataHash;                               /* and its hash (FNV-1a, 64 bits) */
    s64 money;                                  /* player 2's */
    s32 car;                                    /* player 2's car's serial number, -1 none */
    /* PC (2026-12-01, phase 4; 0 in the add-ons written before, which are
     * read alike): kFlagChampCoop - the save's suspended championship is a
     * co-op one (its entry 1 player 2: pc_coop_champ_coop) */
    u32 flags;
    u32 reserved[4];
};
static_assert(sizeof(Addon) == 64, "the co-op add-on is 64 bytes");
constexpr u32 kFlagChampCoop = 1;
bool g_champCoop;                               /* (pc_coop_champ_coop) */

u64 hash_of(const void *p, size_t n)
{
    const u8 *b = (const u8 *)p;
    u64 h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < n; i++) {
        h ^= b[i];
        h *= 0x100000001B3ull;
    }
    return h;
}

bool is_game(const gt2k_game::GameStatus *gs)
{
    return gs != NULL && gs == getGameStatus();
}

/* "1,234,567" (the log) */
void commas(char *out, size_t n, s64 v)
{
    char digits[32];
    int len = 0;
    unsigned long long u = v < 0 ? (unsigned long long)(-v) : (unsigned long long)v;
    do {
        digits[len++] = (char)('0' + (int)(u % 10));
        u /= 10;
    } while (u != 0 && len < (int)sizeof(digits));
    size_t at = 0;
    if (v < 0 && at + 1 < n)
        out[at++] = '-';
    for (int i = len - 1; i >= 0 && at + 1 < n; i--) {
        out[at++] = digits[i];
        if (i != 0 && i % 3 == 0 && at + 1 < n)
            out[at++] = ',';
    }
    out[at < n ? at : n - 1] = '\0';
}

/* The serial number of the car at list position `index' (-1: none), and
 * the position of the car with serial number `serial' (-1: not in the
 * garage). */
s32 serial_at(gt2k_game::GameStatus *gs, int index)
{
    if (index < 0 || index >= gs->getCarNum())
        return -1;
    GarageCar *car = gs->getCar(index);
    return car != NULL ? car->index : -1;
}

int index_of(gt2k_game::GameStatus *gs, s32 serial)
{
    if (serial < 0)
        return -1;
    const int n = gs->getCarNum();
    for (int i = 0; i < n; i++) {
        GarageCar *car = gs->getCar(i);
        if (car != NULL && car->index == serial)
            return i;
    }
    return -1;
}

/* Player 2's state, wherever it is now. */
Own p2(void)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (pc_coop_player() == 1 && gs != NULL) {
        Own o = {gs->money, serial_at(gs, gs->runningCarIndex), serial_at(gs, gs->editableCarIndex)};
        return o;
    }
    return g_own[1];
}

void publish()
{
    coop::Player2 p;
    p.known = g_known;
    p.money = p2().money;
    p.yen = g_00352FD8.value == COUNTRY_JP;
    coop::publish_player2(p);
}

/* The fallback (user: "the same money as player 1"): player 2's money is
 * player 1's, no car.  Player 1's state is in place (a load, a new game: the
 * game's thread outside a co-op session's player 2). */
void fallback(gt2k_game::GameStatus *gs, const char *why)
{
    g_known = true;
    g_own[1].money = gs->money;
    g_own[1].car = -1;
    g_own[1].edit = -1;
    g_champCoop = false;
    char m[32];
    commas(m, sizeof(m), g_own[1].money);
    printf("PC: co-op: player 2 %s: player 1's money (%s), no car\n", why, m);
    publish();
    pc_coop_player2_reset();                /* (their menus start afresh: pc_coop_menus.h) */
}

Addon addon_of(const void *data, size_t size)
{
    const Own o = p2();
    Addon a;
    memset(&a, 0, sizeof(a));
    memcpy(a.magic, kMagic, sizeof(kMagic));
    a.version = kVersion;
    a.size = sizeof(Addon);
    a.dataSize = (u32)size;
    a.dataHash = hash_of(data, size);
    a.money = o.money;
    a.car = o.car;
    gt2k_game::GameStatus *gs = getGameStatus();
    if (g_champCoop && gs != NULL && gs->getChampionshipSave()->active != 0)
        a.flags |= kFlagChampCoop;
    return a;
}

/* An add-on's player 2, if it is one written with save data of `size'
 * bytes and hash `hash' (else why not). */
const char *apply(const void *bytes, size_t n, size_t size, u64 hash)
{
    Addon a;
    if (bytes == NULL)
        return "has no add-on";
    if (n < sizeof(Addon))
        return "has a damaged add-on (short)";
    memcpy(&a, bytes, sizeof(a));
    if (memcmp(a.magic, kMagic, sizeof(kMagic)) != 0)
        return "has a damaged add-on (not one)";
    if (a.version != kVersion || a.size != sizeof(Addon))
        return "has an add-on of another version";
    if (a.dataSize != (u32)size || a.dataHash != hash)
        return "has an add-on of other save data (overwritten since)";
    g_known = true;
    g_own[1].money = a.money;
    g_own[1].car = a.car;
    g_own[1].edit = a.car;
    g_champCoop = (a.flags & kFlagChampCoop) != 0;
    pc_coop_player2_reset();
    return NULL;
}

} // namespace

/* ---- the players in place ------------------------------------------------------------ */

void pc_coop_own_leave(int player)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (gs == NULL || player < 0 || player > 1)
        return;
    g_own[player].money = gs->money;
    g_own[player].car = serial_at(gs, gs->runningCarIndex);
    g_own[player].edit = serial_at(gs, gs->editableCarIndex);
}

void pc_coop_own_enter(int player)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (gs == NULL || player < 0 || player > 1)
        return;
    gs->money = g_own[player].money;
    gs->runningCarIndex = index_of(gs, g_own[player].car);
    gs->editableCarIndex = index_of(gs, g_own[player].edit);
}

s64 pc_coop_money(int player)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (player == pc_coop_player() && gs != NULL)
        return gs->money;
    return player == 0 || player == 1 ? g_own[player].money : 0;
}

s32 pc_coop_car(int player)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (player == pc_coop_player() && gs != NULL)
        return serial_at(gs, gs->runningCarIndex);
    return player == 0 || player == 1 ? g_own[player].car : -1;
}

void pc_coop_publish(void)
{
    publish();
}

/* ---- money and cars ---------------------------------------------------------------- */

void pc_coop_earned(gt2k_game::GameStatus *gs, s64 amount, const char *what)
{
    if (!is_game(gs) || amount <= 0)
        return;
    const int other = 1 - pc_coop_player();
    g_own[other].money += amount;
    char a[32], m[32];
    commas(a, sizeof(a), amount);
    commas(m, sizeof(m), g_own[other].money);
    printf("PC: co-op: %s %s earned by player %d: player %d gets it too (now %s)\n", what, a, 2 - other, other + 1, m);
    publish();
}

void pc_coop_car_removed(gt2k_game::GameStatus *gs, const GarageCar *car)
{
    if (!is_game(gs) || car == NULL || car->index < 0)
        return;
    /* (the player in place: removeCar itself; the other's kept serial) */
    const int other = 1 - pc_coop_player();
    if (g_own[other].car == car->index) {
        printf("PC: co-op: player %d's car (serial %d) left the garage: player %d has no car\n", other + 1,
               (int)car->index, other + 1);
        g_own[other].car = -1;
    }
    if (g_own[other].edit == car->index)
        g_own[other].edit = -1;
    publish();
}

void pc_coop_new_game(gt2k_game::GameStatus *gs)
{
    /* (pc_new_game: the game's own status - at boot before getGameStatus
     * has it) */
    if (gs != NULL)
        fallback(gs, "of a new game");
}

s64 pc_coop_p2_money(void)
{
    return pc_coop_money(1);
}

/* ---- the add-on -------------------------------------------------------------------- */

void pc_coop_save_addon(int port, const char *dirName, const void *data, int size)
{
    if (dirName == NULL || data == NULL || size <= 0 || !g_known)
        return;
    char path[0x50];
    snprintf(path, sizeof(path), "/%s/%s", dirName, kAddonName);
    const Addon a = addon_of(data, (size_t)size);
    const int status = mc_create_file(port, path, &a, (int)sizeof(a));
    char m[32];
    commas(m, sizeof(m), a.money);
    if (status != MC_STATUS_OK)
        printf("PC: co-op: player 2's add-on %s could not be written (status %d): the save stands without it\n",
               path, status);
    else
        printf("PC: co-op: player 2's add-on written: %s (money %s, car %d)\n", path, m, (int)a.car);
}

u64 pc_coop_data_hash(const void *data, int size)
{
    return data != NULL && size > 0 ? hash_of(data, (size_t)size) : 0;
}

void pc_coop_load_addon(int port, const char *dirName, int size, u64 hash)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (gs == NULL || size <= 0)
        return;
    const char *why = "has no add-on";
    Addon a;
    if (dirName != NULL) {
        char path[0x50];
        snprintf(path, sizeof(path), "/%s/%s", dirName, kAddonName);
        McDirEntry entry;
        if (mc_get_dir(port, path, &entry, 0, 1) == MC_STATUS_OK && mc_slot_dir_count(port) == 1) {
            if (entry.size != (u32)sizeof(Addon))
                why = "has a damaged add-on (its size)";
            else if (mc_read_file(port, path, &a, 0, (int)sizeof(a)) != MC_STATUS_OK ||
                     mc_slot_read_size(port) != (int)sizeof(a))
                why = "has an add-on that could not be read";
            else
                why = apply(&a, sizeof(a), (size_t)size, hash);
        }
    }
    if (why != NULL) {
        fallback(gs, why);
        return;
    }
    char m[32];
    commas(m, sizeof(m), g_own[1].money);
    printf("PC: co-op: player 2 from the save's add-on: money %s, car %d\n", m, (int)g_own[1].car);
    publish();
}

/* ---- the quick save ---------------------------------------------------------------- */

std::vector<u8> pc_coop_quick_section(const void *data, size_t size)
{
    std::vector<u8> out;
    if (!g_known || data == NULL)
        return out;
    const Addon a = addon_of(data, size);
    out.assign((const u8 *)&a, (const u8 *)&a + sizeof(a));
    return out;
}

void pc_coop_quick_restore(const void *bytes, size_t n, const void *data, size_t size)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (gs == NULL)
        return;
    const char *why = bytes == NULL ? "of a quick save without one" : apply(bytes, n, size, hash_of(data, size));
    if (why != NULL) {
        fallback(gs, why);
        return;
    }
    char m[32];
    commas(m, sizeof(m), g_own[1].money);
    printf("PC: co-op: player 2 from the quick save: money %s, car %d\n", m, (int)g_own[1].car);
    publish();
}

/* ---- phase 4: a co-op championship suspended in the save ---------------------------- */

void pc_coop_set_champ_coop(int on)
{
    g_champCoop = on != 0;
}

int pc_coop_champ_coop(void)
{
    return g_champCoop ? 1 : 0;
}
