/* pc_race_state.h - PC (2026-11-30, ROADMAP 112, no original; user: "Save
 * state system.  I think doing a full memory copy would be too heavy and take
 * too long to save and load for all use cases.  Instead, should probably
 * invent a game state saver that is actually efficient.  Two types: A save
 * and quit to come back to later typically used mid-race for long races.
 * This could be a full memory copy and just maximally compressed I guess
 * this one can be called Quick Save / Resume.  And a mid-race save and
 * rewind, this could be lightweight, and called Race Rewind.  F2 only under
 * a new category +GAME STATE"): the state of a running race, kept and put
 * back - the game's side of the settings menu's GAME STATE (platform/
 * game_state.h).
 *
 * What a race's state is.  A copy of the process's memory cannot come back
 * in another run of the game (its threads' stacks, the Direct3D objects, the
 * sound, the addresses the next run has), and even within a run most of it
 * is not the race's.  A race is what a replay re-simulates: the physics
 * conductor (DynamicsConductor, T305: every car's RaceCarState - the
 * dynamics, the computer driver, the tyres, the lap counting - and the race
 * rules' tables, the collision boxes, the race clock), the organization
 * (RaceOrganization, T125: the start, the time limit, the event queue, the
 * records), the entries' lists and lap times (RaceEntryBase / RaceEntryCar,
 * T121: not their models or sounds) and the player's input record (the
 * replay's control record, T318: its recorder and the bytes it wrote).
 * Those parts, located once when the race starts (Part), are copied into
 * one image of about 25 KB a car; a replay of the race is the proof of it:
 * a race rewound or resumed and then replayed comes out the same, as the
 * game re-simulates it from its records.
 *
 * Race Rewind: in memory.  The image at the start, then every half second
 * of race time an image as the difference to it (bytes xor the start's,
 * runs of zero bytes counted), the last 60 s of race time kept; while the
 * settings menu is shown (the player's input is cut) none are added and the
 * moment it opened is kept: a rewind goes back N seconds from it, SAVE
 * POINT keeps that moment, BACK TO SAVE POINT returns to it.  A rewind puts
 * the image back over the parts, drops the history after it and pauses the
 * race (its pause menu: CONTINUE when ready); the replay's record goes back
 * with its recorder, so a replay shows the race as it went on after.  Not
 * once the player's car has finished.
 *
 * Quick Save / Resume: a GT mode race or championship race (they run from
 * the game's save data: the career, the event, the car).  The file holds the
 * game's save data as the memory card has it (a championship suspended as
 * its "save game" suspends it), the race's description block (what a replay
 * rebuilds the race from: the cars, their settings, the course and the PC
 * settings it ran with, RaceBase::virtual_7), the parts' images at the start
 * and now, and the record's bytes.  RESUME starts the game again
 * (--resume): it loads that save data and enters the event as the menus do
 * (main_gtmode_race / main_championship), the organization built from the
 * block (as a replay's: the same cars, grid and settings), past the event's
 * menu straight to GO RACE; at the race's first frame the parts get the
 * saved race back: each word the race changed (now's image differs from the
 * start's) takes the saved value - its pointers moved to this run's objects
 * (the entries' list links, the record's position) - and each word it did
 * not change keeps this run's (the pointers the race set up).  The race
 * then waits in its pause menu; its end is the event's as always (the
 * result, the prize, the replay).  The file stays until replaced or deleted.
 *
 * The log: "PC: race state: ...". */
#ifndef GAME_APP_PC_RACE_STATE_H
#define GAME_APP_PC_RACE_STATE_H

class RaceBase;
class RaceOrganization;
class GarageCar;
class RaceChampionshipInformation;

/* game_init: the layout of a race's state told to the menu (platform/
 * game_state.h: a quick save of another is not offered to resume). */
void pc_race_state_init(void);
/* RaceBase::virtual_8's end: the race (re)starts - its state is located and
 * kept from its first frame. */
void pc_race_state_start(RaceBase *race);
/* RaceBase::update's start: every frame of a race, also while it is paused
 * (the render thread; the requests of the menu are done here). */
void pc_race_state_frame(RaceBase *race);
/* RacePS2Base::virtual_35: the race ends (its state is let go). */
void pc_race_state_end(RaceBase *race);

/* The race being run is one a quick save can resume: run_gtmode_race (kind
 * 1) and run_championship (kind 2, with its information, which suspends the
 * championship into the save data) around their GO RACE; 0 after. */
enum { PC_RACE_STATE_OTHER = 0, PC_RACE_STATE_GTMODE = 1, PC_RACE_STATE_CHAMPIONSHIP = 2 };
void pc_race_state_context(int kind, const char *event, GarageCar *car, RaceChampionshipInformation *champ);

/* Resuming (T000's main, a run started with --resume): the quick save's
 * game data loaded and its race entered; 0 when there is none to resume
 * (the run then starts as usual; PC 2026-11-30: THE QUICK SAVE COULD NOT BE
 * RESUMED shown - the settings menu's RESUME or the launcher's Play asked). */
int pc_race_resume_run(void);
/* run_gtmode_race / run_championship while resuming: the organization of
 * the saved race (built from its block; NULL: not resuming, build it as
 * usual). */
RaceOrganization *pc_race_resume_organization(void);
/* The same, at the event menu: 1 once - GO RACE without the menu. */
int pc_race_resume_go(void);

/* For the test harnesses: the live race whose state is kept (NULL: none). */
RaceBase *pc_race_state_race(void);

#endif /* GAME_APP_PC_RACE_STATE_H */
