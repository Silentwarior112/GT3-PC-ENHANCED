/* pc_coop.h - PC (2026-11-30, ROADMAP 113): player 2 of the co-op mode
 * (docs/coop.md: the request verbatim, the research and the design).  No
 * original: new PC code.
 *
 * Phase 1: player 2's own state - their money and the car they are in -
 * kept beside the shared game (the garage, the progress) and with each save,
 * in an add-on file of its own beside the save's files: the save's format
 * does not change.
 *
 * The add-on: "coop2p" in the save's folder on the memory card
 * (BASCUS-97102GAMEDATA\coop2p: the card's own copy and delete take it with
 * the save), 64 bytes - a magic, a version, the size and a 64-bit hash of
 * the save data it was written with, player 2's money and car.  Written right
 * after the game's own save succeeded (MemorycardGameFile::save, T108); read
 * right after a game load or the autoload restored the data (T075; not the
 * trade's guest load).  No add-on, a damaged one, or one written with other
 * save data (a PS2 save; a save the PS2 overwrote): the fallback, user: "the
 * same money as player 1" - player 2's money is player 1's at the load, no
 * car.  A new game: the same.
 *
 * Money earned is always both players' (user: "Both players always get
 * money any time money is earned or gained from selling a car"): every race
 * prize, championship prize and car sale player 1 gets, player 2 gets too;
 * spending is player 1's own.  The quick save (ROADMAP 112) keeps player 2
 * as its section "CO2P" (pc_race_state.cpp). */
#ifndef GAME_APP_PC_COOP_H
#define GAME_APP_PC_COOP_H

#include "game/game.h"

#include <vector>

namespace gt2k_game {
class GameStatus;
}
class GarageCar;

/* Money earned by the player in place - a race's prize (T056), the
 * championship's (T060), a car sold (GameStatus::sellCar): player 2 gets it
 * too.  gs: the status it was paid into (only the game's own counts). */
void pc_coop_earned(gt2k_game::GameStatus *gs, s64 amount, const char *what);
/* A car leaves the garage (GameStatus::removeCar): player 2 out of it if it
 * was theirs. */
void pc_coop_car_removed(gt2k_game::GameStatus *gs, const GarageCar *car);
/* A new game (GameStatus::init, the game's own status). */
void pc_coop_new_game(gt2k_game::GameStatus *gs);

/* The add-on, beside the save on memory card `port' (the card id the save
 * used), in its folder `dirName': written after the game's save of `data'
 * (size bytes: the data file) succeeded; read after the game's load of the
 * data file (size bytes, its hash taken BEFORE the restore, which works on
 * the bytes in place: pc_coop_data_hash) restored the game - else the
 * fallback. */
void pc_coop_save_addon(int port, const char *dirName, const void *data, int size);
u64  pc_coop_data_hash(const void *data, int size);
void pc_coop_load_addon(int port, const char *dirName, int size, u64 hash);

/* The quick save's section (ROADMAP 112): player 2 as the add-on's bytes for
 * the save data `data' (its GSTA section); and back after a resume restored
 * that data (bytes NULL or not matching: the fallback). */
std::vector<u8> pc_coop_quick_section(const void *data, size_t size);
void pc_coop_quick_restore(const void *bytes, size_t n, const void *data, size_t size);

/* Player 2's money (the game's unit), for checks and tests. */
s64 pc_coop_p2_money(void);

/* PC (2026-11-30, phase 2: two menus at once, pc_coop_menus.h): the player
 * whose state is in place - in the GameStatus (money, the running car) and
 * the menus' globals: 0 player 1, 1 player 2 (player 2's menu thread, the
 * compositor drawing player 2's menu).  The other player's money and cars
 * are kept here meanwhile.  Money earned goes to the player in place and
 * the other's kept purse alike. */
int  pc_coop_player(void);
/* The swap (pc_coop_menus.cpp): player leaves - their money and cars (by
 * serial number: a car bought or sold meanwhile moves the list) kept here;
 * player comes - theirs into the GameStatus. */
void pc_coop_own_leave(int player);
void pc_coop_own_enter(int player);
/* A player's money and running car (its serial number, -1 none), wherever
 * they are now. */
s64  pc_coop_money(int player);
s32  pc_coop_car(int player);
/* The settings menu's view of player 2 again (after a swap). */
void pc_coop_publish(void);
/* Player 2's state was replaced (a load, a new game): their menus start
 * afresh at the next session (pc_coop_menus.cpp). */
void pc_coop_player2_reset(void);

/* PC (2026-12-01, phase 4): the save's suspended championship (the
 * GameStatus's ChampionshipSave) is a co-op one - its entry 1 player 2's
 * (user, 2026-12-01: "Resume in its own mode"; game/app/pc_coop_race.h).  The
 * co-op championship's SAVE GAME sets it around its save; the add-on keeps it
 * (its flags: an add-on written before reads 0), a load reads it back, the
 * fallback clears it. */
void pc_coop_set_champ_coop(int on);
int  pc_coop_champ_coop(void);

#endif /* GAME_APP_PC_COOP_H */
