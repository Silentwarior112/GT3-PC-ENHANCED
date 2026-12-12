/* coop_osd.h - PC (2026-12-01, ROADMAP 113 phase 3, no original): the co-op
 * session's messages over each player's picture (game/app/pc_coop_session.h;
 * docs/coop.md "The session"), in the panels' font (platform/overlay.h):
 *   - a banner along the top of the player's part: the other player's request
 *     ("PLAYER 1 WANTS TO ENTER: SUNDAY CUP 01");
 *   - a box in its middle: a message the player answers - its buttons CANCEL,
 *     or ACCEPT / DECLINE, the chosen one lit;
 *   - a note in its lower third for a few seconds: "PLAYER 2 IS NOT READY: NOT
 *     IN A CAR.", "PLAYER 1 IS IN THIS CAR.", ...
 * The texts come in the interface's language (the game's side formats them);
 * the buttons' names are translated here.  The game's threads set them; the
 * present of a split frame draws them over each player's 4:3 picture (the
 * parts present_split gives).  No Windows headers: game code can include it. */
#pragma once

#include <string>

struct ID3D11RenderTargetView;

namespace coop_osd {

/* The box's buttons */
enum Buttons { BOX_NO_BUTTONS = 0, BOX_CANCEL = 1, BOX_ACCEPT_DECLINE = 2 };

/* Player 0 / 1: the banner ("": none); the box ("": none) with its buttons
 * and the lit one (0 the first: CANCEL, ACCEPT; 1 DECLINE). */
void set_banner(int player, const std::string &text);
void set_box(int player, const std::string &text, Buttons buttons, int chosen);
/* A note for player for a few seconds (another note replaces it). */
void note(int player, const std::string &text);
/* Every message off (the session starts or ends). */
void clear();

/* A player's part of a split frame: the screen (0 the game window, 1 the
 * second screen) and the rectangle of its picture there (back buffer
 * pixels). */
struct Part {
    int screen;
    int x, y, w, h;
};
/* The messages over the parts (the present of a split frame, after its
 * pictures). */
void present(ID3D11RenderTargetView *backbuffer, const Part parts[2]);

/* For the test harnesses: what player shows now ("" none). */
std::string debug_text(int player);

} // namespace coop_osd
