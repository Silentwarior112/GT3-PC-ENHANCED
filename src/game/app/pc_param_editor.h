/* pc_param_editor.h - PC (2026-11-30, ROADMAP 109, no original; user: "Live
 * ParamDB Editor in-game"): the game's side of the live editor of the car
 * database (platform/param_editor.h).
 *
 * The editor pokes the record tables of the loaded database (CarDataBase
 * g_002EBD88, T481: every CarDataBase copies its pointers, so there is one
 * set of tables).  The game reads them whenever it builds something from
 * them - a car's parts list, a showroom car, a race's entries - so a poked
 * value is the database's from that moment.  What a race already built is
 * built again here: the cars' physics parameters (CarDynamics, from the
 * entries' CarEquipments: SetupCarSpec + CarDynamics_init, as DynamicsConductor
 * ::initialize made them) at the conductor's next update, the cars' state
 * (place, speed, gear, lap) kept - DynamicsConductor::pcRespec, T317.
 *
 * A race's replay is driven by the pad's record over the values of the
 * moment: values changed during a race (or since) make its replay another
 * drive than the race was.
 *
 * The log: "PC: param editor: ...". */
#ifndef GAME_APP_PC_PARAM_EDITOR_H
#define GAME_APP_PC_PARAM_EDITOR_H

#include "types.h"

class DynamicsConductor;

/* game_init, once the car database is loaded: the editor gets the tables
 * (its backend) and the modscripts switched on are applied, before anything
 * is built from the database. */
void pc_param_editor_init(void);
/* DynamicsConductor::initialize, before the cars are built: they take the
 * tables as they are now. */
void pc_param_editor_race_begin(DynamicsConductor *dc);
/* DynamicsConductor::update, before the cars' steps: values poked since the
 * cars were built - the cars' parameters built again (pcRespec); and the
 * player's car noted for the editor's THIS CAR. */
void pc_param_editor_race(DynamicsConductor *dc);

#endif /* GAME_APP_PC_PARAM_EDITOR_H */
