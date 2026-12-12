/* progress.h - PC (2026-11-30, ROADMAP 111, no original; user: "Race
 * Progress Eraser.  F2 menu only.  A new +PROGRESS sub-category inside
 * +GAME.  Inside are more sub-categories for different leagues and modes:
 * Arcade, Time Trial, License, Beginner, Amateur, Professional, Rally,
 * Endurance, etc."): between the settings menu's GAME > PROGRESS (the window
 * and render threads: platform/settings_menu.cpp) and the game's thread,
 * which owns the save data (game/app/pc_progress.h).
 *
 * The game publishes a snapshot - each category's items (an arcade
 * difficulty, a time trial course, a licence, a league's series, ...) with
 * their names and how far they are, and each category's whole - and takes
 * the menu's requests (erase item i of category c, or the whole category),
 * applying them on its own thread at its next menu or race frame; the menu
 * reads the snapshot and shows a request as pending until the game has
 * applied it and published the result.  No Windows or game headers. */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace progress {

/* The categories (the menu's sub-categories, in its order). */
enum Category {
    kArcade,                                    /* the arcade's single races, by difficulty */
    kTimeTrial,                                 /* the time trial rankings, by course */
    kLicenses,                                  /* the licence tests, by licence */
    kBeginner, kAmateur, kProfessional,         /* the GT mode's leagues, by series */
    kRally, kEndurance,                         /* its rally events and endurance races */
    kFreeRun,                                   /* the free run rankings, by course */
    kMachineTest,                               /* the machine test rankings, by test */
    kEverything,                                /* all of the above (no items) */
    kCategories
};
/* A request's item: the category's every item. */
constexpr int kWhole = -1;
/* The items of a category the menu has rows for (the ones past them are
 * erased with the whole). */
constexpr int kMaxItems = 48;

/* What an item's numbers mean (the menu's text of it). */
enum Kind : uint8_t {
    kNone,                                      /* not known (no snapshot) */
    kWins,                                      /* a of b won */
    kPlace,                                     /* best place a (0: won; 8 and up: none) */
    kChampionship,                              /* its result a (as kPlace); b != 0: one is suspended */
    kRecords,                                   /* a records */
    kTests,                                     /* a of b tests with a medal, c of them gold */
    kPassed,                                    /* a of b passed */
    kFirsts,                                    /* a of b in first place */
    kRanking,                                   /* your best place in its ranking a (-1 none) */
    kPercent                                    /* a tenths of a percent complete */
};

struct Item {
    char name[64];                              /* UTF-8; "" for a row with a label of its own */
    uint8_t kind;
    int a, b, c;
};

/* ---- the game's side (its thread) ---------------------------------------- */

struct Snapshot {
    int count[kCategories];                     /* the items of each category */
    Item whole[kCategories];                    /* each category as one */
    Item items[kCategories][kMaxItems];
};
void publish(const Snapshot &snapshot);
/* The menu showed a progress row in the last half second. */
bool wanted();
/* The next request (false: none); finish once it has been applied (and the
 * snapshot published after it). */
bool take(int *category, int *item);
void finish(int category, int item);

/* ---- the menu's side (any thread) ------------------------------------------ */

/* A progress row is drawn (the game refreshes the snapshot while they are). */
void touch();
int  count(int category);                       /* 0 until the game has published */
/* Item i's name (kWhole: none) into out. */
void name(int category, int item, char *out, size_t n);
/* The text of item i's state (kWhole: the category's), in the interface's
 * language ("-": nothing). */
void state_text(int category, int item, char *out, size_t n);
void request(int category, int item);
/* Asked and not yet applied (the whole: any of the category's). */
bool pending(int category, int item);

/* For the test harnesses: the item as published (false: none). */
bool test_item(int category, int item, Item *out);

} // namespace progress
