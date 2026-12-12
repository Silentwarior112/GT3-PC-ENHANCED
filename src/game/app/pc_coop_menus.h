/* pc_coop_menus.h - PC (2026-11-30, ROADMAP 113 phase 2): the co-op mode's
 * two GT mode menus at once (docs/coop.md "Two menus at once").  No
 * original: new PC code.
 *
 * A co-op session: while player 1 is on the GT mode's pages (GtmodeControl
 * ::runPage, T043) and CO-OP MODE was on when the GT mode was entered from
 * the main menu, player 2 has a GT mode menu of their own: a second
 * GtmodeControl on a game thread of its own (the co-op thread), reading pad
 * 2 alone.  When player 1 leaves the pages (a race, the options, a memory
 * card screen, the main menu), player 2's menu leaves too and waits; it
 * comes back on the page it was on when player 1 is on the pages again.
 * Phase 3 (2026-12-01): every way out of the pages is a request both players
 * choose, and what follows is player 1's (game/app/pc_coop_session.h).
 *
 * Each player's menu state - their MenuStatus, money and running car, the
 * menu drawing state (T261), the menu signal (T248), the car spec (T232),
 * the colour table (T036), the garage list's record (T219), the transition
 * objects (T005), the async loader (T507), gfx_vsync's last count - is in
 * place while their thread runs: the scheduler's dispatch hook (platform/
 * scheduler.h) swaps it at the thread switches; the menu heap stack is per
 * player (T204).  The render thread's object is the compositor: player 1's
 * menu drawn into the render context's first frame buffer, player 2's into
 * the second, and the renderer shows both (gfx_set_split_present) - one
 * above the other, side by side, or one per monitor ([Graphics]
 * SplitScreen; PC 2026-12-08, ROADMAP 136: [Game] CoopMenuSplit, the menus'
 * own, pc_split_menus_frame) - each a 4:3 picture as large as its part of the
 * window allows.  No VRAM of its own: the menus' buffers need all there is. */
#ifndef GAME_APP_PC_COOP_MENUS_H
#define GAME_APP_PC_COOP_MENUS_H

#include "game/game.h"

class GameObject;
namespace gt2k_game {
class MenuStatus;
}
namespace gt2k_menu {
class GtmodeControl;
class PageManager;
struct ButtonData;
}

/* A co-op session runs (player 2's menus beside player 1's). */
int  pc_coop_session(void);

/* GtmodeControl::runRootPage (T043), at its end: player 1 leaves the main
 * menu - CO-OP MODE taken for the GT mode's pages entered from it. */
void pc_coop_root_left(void);
/* GtmodeControl::runPage (T043): its page loop starts (render object set) /
 * ends (before it lets go of it).  Player 1's: the session starts / ends
 * (player 2's menu leaves and is waited for).  Player 2's: nothing. */
void pc_coop_pages_begin(gt2k_menu::GtmodeControl *ctl);
void pc_coop_pages_end(gt2k_menu::GtmodeControl *ctl);
/* runPage's loop, each frame: 1 when this menu must leave now (player 2's,
 * the session ending). */
int  pc_coop_pages_leave(gt2k_menu::GtmodeControl *ctl);
/* GtmodeControl::waitFrame (T043): the debug pause reads pad 2 - off in a
 * session (pad 2 is player 2's). */
int  pc_coop_debug_pause_off(void);

/* render_set_object (T002): a menu thread's object while a session runs is
 * its player's part of the compositor (1: taken). */
int  pc_coop_render_route(GameObject *obj);

/* PC (2026-12-01, phase 3): player p's GT mode menu while a session runs and
 * that menu is on its pages, else NULL (the session's rules read its page:
 * game/app/pc_coop_session.cpp). */
gt2k_menu::GtmodeControl *pc_coop_control(int player);

/* ---- phase 4 (2026-12-01): a co-op race's stages ------------------------------------
 *
 * A co-op race (game/app/pc_coop_race.h) runs on player 1's thread as GT3's
 * races do; its menus before and after the race are both players': each
 * stage of them is a session as the pages' - the compositor, the requests
 * and messages - with player 2's thread running the stage's job in place of
 * their GT mode pages. */

/* CO-OP MODE as player 1 last left the main menu (the GT mode is a co-op
 * one); before the main menu was left in this run (the boot's autoload
 * resuming a championship, the pages after it) the setting itself. */
int  pc_coop_latched(void);
/* A stage, on player 1's thread outside a session: job(0, arg) runs here and
 * job(1, arg) on player 2's thread, each with its player's state in place,
 * both shown.  When player 1's returns, player 2's is told to leave
 * (pc_coop_stage_leave) and waited for; the session ends.  Returns player
 * 1's answer.  (No player 2's thread: player 1's part alone.) */
int  pc_coop_stage(int (*job)(int player, void *arg), void *arg);
/* A stage runs. */
int  pc_coop_stage_on(void);
/* Player 2's job: 1 when it must leave now (player 1's part returned). */
int  pc_coop_stage_leave(void);
/* Player p's menu is there (a session's pages: their GtmodeControl; a
 * stage: their job) - a request needs the other player there. */
int  pc_coop_here(int player);
/* Outside a session (a race's runner on player 1's thread): player p's state
 * put in place on this thread - their money, car, menus' state and pad (the
 * menus attach pad 2 for player 2) - for player 2's own screens after a co-op
 * race, one after player 1's.  Returns the player in place before. */
int  pc_coop_put_player(int player);
/* PC (2026-12-01): a co-op runner (a race's, a championship's, a licence
 * test's: game/app/pc_coop_race.h, pc_coop_license.h) runs - from its start
 * to its end (PcCoopScreens: its scope).  With the split screen on two
 * monitors ([Graphics] SplitScreen; PC 2026-12-08: or the menus' [Game]
 * CoopMenuSplit) the second monitor stays open meanwhile, black under player
 * 1's full-screen screens (pc_coop_frame_screen). */
void pc_coop_screens_begin(void);
void pc_coop_screens_end(void);
struct PcCoopScreens {
    PcCoopScreens() { pc_coop_screens_begin(); }
    ~PcCoopScreens() { pc_coop_screens_end(); }
};
/* The render thread (T002), each frame an object drew: with the split screen
 * on two monitors (PC 2026-12-08, ROADMAP 136: the menus' split, CO-OP > MENU
 * SPLIT SCREEN - these are menu screens), a frame drawn with player 2's state
 * in place outside a session (pc_coop_put_player: their prize screen, their
 * roulette, their record's name entry) shows on the second monitor, the game
 * window black
 * (user, 2026-12-01: "Prize money screen: In two-monitor mode, player 2's
 * result shows on player 1's monitor"); the second monitor kept open while a
 * co-op runner runs.  A split frame (a session's menus) and a race's over both
 * monitors keep their own. */
void pc_coop_frame_screen(void);
/* The MenuStatus of the player whose state is not in place (kept aside: in a
 * session until their thread runs again, between sessions player 2's), NULL
 * before the first session - for the positions in the shared garage it holds
 * (game/app/pc_coop_session.cpp). */
gt2k_game::MenuStatus *pc_coop_held_menu(void);

/* Tests (any thread): each player's menu's current page while a session
 * runs ("" without one), and whether player 2's menu runs. */
void pc_coop_debug_pages(char p1[0x40], char p2[0x40]);
int  pc_coop_debug_player2_running(void);

#endif /* GAME_APP_PC_COOP_MENUS_H */
