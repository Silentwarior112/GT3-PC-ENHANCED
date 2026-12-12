/* pc_progress.h - PC (2026-11-30, ROADMAP 111, no original; user: "Race
 * Progress Eraser.  F2 menu only.  A new +PROGRESS sub-category inside
 * +GAME.  Inside are more sub-categories for different leagues and modes:
 * Arcade, Time Trial, License, Beginner, Amateur, Professional, Rally,
 * Endurance, etc."): the game's side of the settings menu's GAME > PROGRESS
 * (platform/progress.h) - what the save data (gt2k_game::GameStatus, T429)
 * holds of each mode and league, and its erasing, on the game's thread.
 *
 * The categories and their items:
 *   ARCADE        the single races (ArcadeRecords, T424) of each difficulty
 *                 (E, N, H, P): every course's places and times; afterwards
 *                 the arcade level and the levels' clear flags (the courses
 *                 and cars they open) are worked out again from what is left
 *                 (GameStatus::updateArcadeProgress)
 *   TIME TRIAL    the ten courses' rankings (TimeTrialRecords, T417): back to
 *                 the game's own three preset records, the best place none
 *   LICENSES      each licence's eight tests: medal and ranking (T420)
 *   BEGINNER, AMATEUR, PROFESSIONAL LEAGUE, RALLY EVENTS, ENDURANCE RACES
 *                 each series of the league (product.gcf's events grouped by
 *                 their code less its last two digits: "Gsunday_e_00..",
 *                 "Galtezza_e_05..": a series of races, or a championship and
 *                 its races; its name the one the game's title picture shows
 *                 - a table, the code for one the table has not): every event
 *                 result (EventResults, T425); a suspended championship of
 *                 the series (ChampionshipSave, T422) is given up
 *   FREE RUN      each TIME_ATTACK course's ranking (FreeRunRecords, T416)
 *   MACHINE TEST  the three rankings (MachineTestRecords, T415)
 *   ALL PROGRESS  all of them.
 * After an erase, what was won with the progress erased and is no longer
 * won is given back to win: the single-car prize sets' flags (PrizeSetFlags,
 * T421 - a series', a championship's, a licence's all gold, an arcade
 * difficulty's, the time trial's, a league's, the GT mode's, the completion
 * steps': each checked as PrizeCarList checks it) and the ending movies seen
 * (GameStatus::easyEnding / normalEnding: the league wins that play them).
 * The garage, the money, the day, the statistics and the trophy marks stay.
 * The memory card keeps it when the game is saved.
 *
 * The log: "PC: progress: ...". */
#ifndef GAME_APP_PC_PROGRESS_H
#define GAME_APP_PC_PROGRESS_H

/* The game's thread, each menu frame (ControlBase::waitFrame, T247) and each
 * race step (DynamicsConductor::update, T317): the menu's requests applied,
 * the snapshot published while the menu shows it. */
void pc_progress_frame(void);

/* For the test harnesses: erase now (platform/progress.h's category and
 * item), on the game's thread. */
void pc_progress_erase(int category, int item);

#include <string>

/* An event's name: its series' name and the race's number ("SUNDAY CUP
 * 01"), else the code (the quick save's description, ROADMAP 112) - and the
 * series' name alone ("SUNDAY CUP": a championship, ROADMAP 113). */
std::string pc_progress_event_title(const char *event);
std::string pc_progress_series_title(const char *event);

#endif /* GAME_APP_PC_PROGRESS_H */
