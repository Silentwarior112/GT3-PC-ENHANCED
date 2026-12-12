/* pc_tyre_wear.h - PC (2026-11-28, ROADMAP 95, no original): the tyre wear
 * kept GT3's, and its readout.
 *
 * What wears a tyre (car_tyre_wear, T296, once a physics step, each loaded
 * wheel off surface 1 of a race whose rules have the tyre wear on):
 *
 *   wear += min(volume, cap) x wearRate x max(0, wearBase + load x wearLoad)
 *           x dt  [x the car's tyre wear multiplier, pc_car_tuning.h]
 *
 * - volume: the tyre's squeal volume of the step (tyre_sound_update, T333):
 *   the surface class's curve over the lateral slip speed and its curve over
 *   the slip ratio, sqrt(c1^2 + c2^2), plus a term in the wheel's speed above
 *   a threshold; on the kerb surfaces a fixed formula of load and speed.  In
 *   GT3 the one value drives the sound and the wear.
 * - cap: DynParams.wearSlipCap / 100 (1).
 * - wearRate: the tyre compound's (CarSpecTyre +0x6B / 100, the tyre of the
 *   wheel's surface).
 * - load: the wheel's vertical load, N; wearBase / wearLoad put it on the
 *   range DynParams.wearLo..wearHi (20..60 x 98 N) per tyre width.
 * - dt: the step, timeScale / 60 s.
 * The wear then lowers the grip through the race's four-point curve
 * (WearCurve, T327 / car_wear_grip, T300: the rules' tw* bytes), which makes
 * the tyre slip - and wear - more.
 *
 * The enhanced engine took Lupo 2's tarmac squeal rows for the sound
 * (ENH_SOUND_TARMAC_SQUEAL, cameras_sound.md S4): the lateral curve x 1.5,
 * the longitudinal one over the slip speed (GT3: the slip ratio) and x 1.5.
 * Lupo 2 has no race with tyre wear; here the louder squeal wore the tyres
 * faster than GT3 does on the PS2 (user, 2026-11-28).  So the wear reads its
 * own value again: the volume of GT3's rows, RaceCarState.wearVolume, made
 * beside the sound's each step (T333).  The squeal heard is Lupo 2's still.
 *
 * A replay runs the cars' physics again from the recorded inputs, the wear
 * with them.  A saved race records that it wore GT3's way - 'W', 1 in the
 * first car slot's spare bytes (RaceInfoSlot.unk_1FD, zero in every block
 * before: RaceBase::virtual_7 clears the slots) - and a race saved before
 * this, without the mark, replays with the wear it ran: the sound's volume.
 * (A file saved by GT3 on the PS2 has no mark either and replays that way:
 * it cannot be told from this port's earlier ones.  A demo file plays in its
 * race's own organization, load_demo_setting: the licence tests' and the
 * time trials', races without tyre wear.)
 *
 * The readout, [Debug] TireWearValues=on in gt3pc.ini or GT3PC_TYRE_WEAR=1
 * (2: every car in the log): a small panel over the race with the shown
 * car's four wear values as the game holds them (DynWheel.wear, the unit of
 * the rules: twMaxTireWear x 10000 is worn out), each one's share of worn
 * out, its grip factor and its rate; and beside them the wear the sound's
 * volume would have given - the builds' before this.  The log gets the same
 * every 10 s of the race ("PC: tyre wear: ...").  GT3PC_TYRE_WEAR_BY_SOUND=1
 * (a test switch) makes every race wear by the sound's volume, as before,
 * to set the two side by side.  The same four floats on
 * the PS2: the car's RaceCarState + 0x1084 + wheel x 0xA4 (st 0xF84, wheel
 * 0x60, wear 0xA0). */
#ifndef GAME_APP_PC_TYRE_WEAR_H
#define GAME_APP_PC_TYRE_WEAR_H

#include "types.h"

class RaceCarState;
class RaceOrganization;
struct RaceInfoBlock;

/* race_organization_create (before setupOrganization): org is a race made
 * new - it wears GT3's way. */
void pc_tyre_wear_bind(RaceOrganization *org);
/* RaceBase::virtual_7: the mark into blk, unless org replays a race saved
 * without it. */
void pc_tyre_wear_store(RaceInfoBlock *blk, const RaceOrganization *org);
/* RaceReplayInformation::setupOrganization: a saved race - without the mark
 * it wears by the sound's volume, as it ran. */
void pc_tyre_wear_load(RaceOrganization *org, const RaceInfoBlock *blk);
/* tyre_sound_update: 1 when car's race wears by the sound's volume. */
int pc_tyre_wear_by_sound(const RaceCarState *car);

/* The readout is on (0 off, 1 the shown car, 2 every car in the log). */
int pc_tyre_wear_readout(void);
/* car_tyre_wear, with the readout on, at its end: the step's log lines. */
void pc_tyre_wear_step(RaceCarState *car);
/* RaceDisplay's frame: car is the one the display shows - its values to the
 * panel (NULL: no race display, the panel goes). */
void pc_tyre_wear_show(RaceCarState *car);

#endif /* GAME_APP_PC_TYRE_WEAR_H */
