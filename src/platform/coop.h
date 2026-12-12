/* coop.h - PC (2026-11-30, ROADMAP 113, no original; user: "Simulation Mode
 * Co-op Mode: A Local 2-Player, Split-screen Co-operative game mode for the
 * game's career mode" - the request, the research and the design:
 * docs/coop.md): between the settings menu's SPLIT SCREEN > CO-OP rows (the
 * window and render threads: platform/settings_menu.cpp) and the game's
 * thread, which keeps player 2's own state with the save data
 * (game/app/pc_coop.h).  The game publishes what the menu shows.  No Windows
 * or game headers. */
#pragma once

#include <stdint.h>

namespace coop {

/* Player 2's state as the menu shows it. */
struct Player2 {
    bool known;                                 /* a game is started or loaded (else nothing to show) */
    int64_t money;                              /* in the game's unit: yen in the Japanese game */
    bool yen;                                   /* that unit: YEN, else CR. */
};
/* The game (its thread): after every change. */
void publish_player2(const Player2 &p);
/* The menu (any thread): the last published. */
Player2 player2();

/* PC (2026-11-30, phase 2: two menus at once): the player whose menu state
 * is in place - 0 player 1, 1 player 2 - set by the game's swap
 * (game/app/pc_coop_menus.cpp; one game thread runs at a time), read by the
 * engine's shared parts (engine/io/T508: a load cancelled only by the
 * player who asked for it). */
int  player();
void set_player(int p);

} // namespace coop
