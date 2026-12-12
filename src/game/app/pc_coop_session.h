/* pc_coop_session.h - PC (2026-12-01, ROADMAP 113 phase 3): the co-op
 * session's rules - the two players' requests, the garage - and their
 * messages (docs/coop.md "The session"; the user's spec there verbatim).  No
 * original: new PC code.
 *
 * A request: every way out of the GT mode's pages - a race (a championship
 * too), a race's demo, a licence test, the machine test, a free run, Home's
 * Save and Trade, the main menu (Back on the map) - needs both players (user,
 * 2026-12-01: "Request, like a race").  The first to choose it waits on its
 * page ("YOU ARE WAITING TO ENTER: ...", CANCEL, or Square / Triangle); the
 * other sees "PLAYER n WANTS TO ENTER: ..." and goes on with their menu; when
 * they choose the same, both go.  What follows is player 1's, as player 1's
 * thread runs the GT mode (phase 3: a race is player 1's alone, user: "Player
 * 1's race alone" until the co-op races of phase 4).  Not ready: a race, the
 * machine test or a free run while the other player has no car - "PLAYER n IS
 * NOT READY: NOT IN A CAR.", nothing asked.
 *
 * A request to do: selling a car (user: "both players must agree to sell a
 * car"): "YOU ARE REQUESTING TO SELL <car>." with CANCEL for the seller,
 * "PLAYER n WANTS TO SELL <car>." with ACCEPT / DECLINE for the other, whose
 * page waits for the answer; accepted, the car is sold (its price paid to
 * both: pc_coop.h).  Asked while the other player waits on a request of
 * their own: "PLAYER n IS BUSY.", nothing asked.
 *
 * The garage (Home > Garage) is both players' at once (PC 2026-12-01, user:
 * "Shared garage" - it held one player at a time before, first come first
 * served).  A car the other player is in cannot be got into ("PLAYER n IS IN
 * THIS CAR.").  A car or wheels bought while the other player is in the
 * garage send them back to its list, made again ("PLAYER n BOUGHT A CAR." /
 * "... BOUGHT WHEELS."): the list's places moved.  A sale accepted by a
 * player in the garage closes their garage pages first and opens its list
 * again after the sale ("PLAYER n SOLD <car>."): GT3's list draws the car of
 * each of its places every frame (GarageButton::car), so a list made before
 * the sale drew a car no longer in the garage (a crash), and a sold car's own
 * page got its player into another car.
 *
 * The messages: platform/coop_osd.h, over each player's picture. */
#ifndef GAME_APP_PC_COOP_SESSION_H
#define GAME_APP_PC_COOP_SESSION_H

#include "game/game.h"

namespace gt2k_game {
class GameStatus;
}
namespace gt2k_menu {
class GtmodeControl;
class MenuControl;
class PageManager;
struct ButtonData;
}

/* PageManager::onButton (T211), first: 0 refuses the button (the car the
 * other player is in; the hook made its sound and its note). */
int  pc_coop_button(gt2k_menu::PageManager *pm, gt2k_menu::ButtonData *rec);
/* PageManager::onButton after its popup check - the game's own checks
 * passed (a car that may enter the race) - before the button's action: 0
 * holds the button (a request, a sale asked for, the other's request
 * joined; the hook made its sound). */
int  pc_coop_decide(gt2k_menu::PageManager *pm, gt2k_menu::ButtonData *rec, int index, int effect);
/* PageManager::back with no back page on the base level (the map: the main
 * menu): 0 holds it (asked for, or joined; the hook made its sound). */
int  pc_coop_back_exit(gt2k_menu::PageManager *pm);
/* GtmodeControl::runPage (T043) and, phase 4, the pre-race menu's loop
 * (ShortmenuControl::mainLoop, T111), each frame before the page's update
 * (pm, its pad): 1 holds the page this frame - a message the player answers
 * or waits on (its pad drives it), the player's agreed request run, the
 * other's going. */
int  pc_coop_page_frame(gt2k_menu::PageManager *pm, gt2k_menu::MenuControl *pad);
/* GameStatus::addCar / addWheel / removeCar (T429; the game's own status):
 * the garage's car list (wheels 0) or wheel list (1) changed - a new one at
 * its head (removedAt -1) or the car at `removedAt' taken out.  The other
 * player's selection (MenuStatus::garageIndex / wheelIndex: positions in the
 * shared lists) moves with it, as GT3 moves the running car's position (PC
 * 2026-12-01, user: "Buying a car has both players get into the same car":
 * the first buyer's car 0 had become the second buyer's); an addition sends
 * them back to their garage's list if they are in it. */
void pc_coop_garage_changed(gt2k_game::GameStatus *gs, int wheels, int removedAt);
/* The session starts or ends (pc_coop_menus.cpp): no requests, no messages. */
void pc_coop_session_reset(void);
/* Phase 4: both players chose the race being entered (go_race joined; PC
 * 2026-12-01, phase 5: or the licence test, go_license; PC 2026-12-02: the
 * machine test, the free run): 1 once (the race's runner takes it: a co-op
 * race, licence test, machine test or free run), else 0. */
int  pc_coop_take_race(void);
/* PC (2026-12-02): what a stage's START starts, for its request's messages -
 * a way out of the pages (`what': go_machine_test, go_free_run) and its item
 * (the test's code, the free run's course) as the pages' request names it
 * ("MACHINE TEST: 0-400 M"); NULL: a race (RACE, the default). */
void pc_coop_stage_title(const char *what, const char *item);

#endif /* GAME_APP_PC_COOP_SESSION_H */
