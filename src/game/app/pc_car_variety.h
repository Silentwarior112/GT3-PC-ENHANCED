/* pc_car_variety.h - PC (2026-12-03, ROADMAP 117, no original): a race's
 * opponents drawn for the most variety.
 *
 * User: "an option to prioritize car variety in races.  Car colors should
 * always be fully utilized in a race roster, and also the player's car should
 * factor as a taken entry as well.  Only when the maximum variety is met can
 * the game populate with a car that's already been added to the roster.
 * Different cars first, then different colors, then any duplicates are picked
 * minimally.  Any database entries that specify a color (not -1) still work
 * under this mode."
 *
 * [Game] CarVariety=on (settings::car_variety): RaceInformation::assignCars
 * (T124: every race's opponents - the GT mode's races and championships, the
 * arcade's, the 2-player battle's computer cars, co-op, the demos; not the
 * i.LINK battle, whose consoles must all draw the same) leaves the draw to
 * pc_car_variety_assign.  GT3's draw takes random entry cars of the event
 * (each once while unused ones are left) and then gives each a colour of its
 * model (race_pick_random_colors: colours unlike the others' more likely).
 *
 * Here a car is its model (its racing modification record's: the body seen
 * on the track, whose colour list the colours are), a colour a model's
 * colour, and the roster every car of the race outside the draw (the
 * player's; co-op's and the battle's player 2) plus each one drawn.  Each
 * opponent in turn:
 *   1. a model not in the roster, while there is one;
 *   2. then a model with a colour not in the roster (the model with the
 *      fewest cars in the roster first), that colour;
 *   3. then the model / colour in the roster the fewest times.
 * Ties: the model with fewer cars in the roster, then at random (GT3's
 * generator, g_00351DE0); of a model's entry cars the one drawn the fewest
 * times (GT3's "each once"), then at random.  An entry car with a colour of
 * its own (the event's OpponentColorN, not -1) offers that colour alone; a
 * model's colours are the union of its entry cars'.  Locked cars
 * (db_car_is_locked) are left out as GT3 does.  A model without colours in
 * the colour database keeps -1: race_pick_random_colors then (it does
 * nothing to a car with a colour).
 * PC (2026-12-10, user: "Also have it shuffle the opponents once they're
 * picked"): the cars so drawn are then shuffled over the entries (GT3's
 * generator) - drawn in the entries' order, the repeats took the last ones.
 * A championship draws once, for its first race, and keeps its opponents.
 *
 * The log: "PC: car variety: ..." a line per draw. */
#ifndef GAME_APP_PC_CAR_VARIETY_H
#define GAME_APP_PC_CAR_VARIETY_H

#include "types.h"

class RaceInformation;                      /* T124 */
class RaceOrganization;                     /* T125 */
class Random;                               /* T531 */

/* The cars of entries[0..n) of org drawn for variety, from info's event;
 * 1 if done, 0 if GT3's draw is to run (the setting off, the i.LINK battle,
 * an event with no usable entry car). */
int pc_car_variety_assign(RaceInformation *info, RaceOrganization *org, const int *entries, int n, Random *rng);

#endif /* GAME_APP_PC_CAR_VARIETY_H */
