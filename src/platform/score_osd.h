/* score_osd.h - PC (2026-11-30, ROADMAP 107, no original; user: "Score Keeper
 * overlay ... Must occupy equal area of both player's screens.  Anchored to
 * the left side and centered vertically: Wins: N"): the 2-player battle's
 * scoreboard (game/app/pc_split_battle.h; [Game] SplitScoreboard), in the
 * panels' font (platform/overlay.h).
 *
 * One board over the line between the two screens, half in each: with one
 * screen above the other it sits at the picture's left edge, centred on the
 * line - player 1's "WINS: N" above it, player 2's below.  Side by side the
 * same halves lie left and right of the line, centred down the picture; on
 * two monitors with a back buffer each, player 1's half is at the right edge
 * of its screen and player 2's at the left edge of the other.
 *
 * The game's thread sets it each frame the two screens are drawn; it goes a
 * quarter second after the last call.  No Windows headers: game code can
 * include it. */
#pragma once

struct ID3D11RenderTargetView;

namespace score_osd {

/* side: 0 one screen above the other, 1 side by side, 2 two monitors (pc_
 * aspect.h's pc_split_side); share: where the second screen starts, of the
 * picture's height (side 0) or width; the players' wins; shown: false hides
 * it (the setting off, a menu over the picture). */
void set(int side, float share, int wins1, int wins2, bool shown);

/* The board over the picture (the present, as the other overlays). */
void present(ID3D11RenderTargetView *backbuffer);

} // namespace score_osd
