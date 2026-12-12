/* game_state.h - PC (2026-11-30, ROADMAP 112, no original; user: "Save state
 * system.  I think doing a full memory copy would be too heavy and take too
 * long to save and load for all use cases.  Instead, should probably invent
 * a game state saver that is actually efficient.  Two types: A save and quit
 * to come back to later typically used mid-race for long races. [...] Quick
 * Save / Resume.  And a mid-race save and rewind, this could be lightweight,
 * and called Race Rewind.  F2 only under a new category +GAME STATE"):
 * between the settings menu's GAME STATE rows (the window and render threads:
 * platform/settings_menu.cpp) and the race, which keeps and puts back its own
 * state on the thread that runs it (game/app/pc_race_state.h).
 *
 * The game publishes a status (a race is driven, how far back its rewind
 * history reaches, the save point, whether this race can be quick saved) and
 * takes the menu's requests at its next race frame, saying what came of each.
 * The quick save is one file, saves\<engine>\quicksave.gt3qs: a header (its
 * description and when it was made) and sections the game fills, each packed
 * with deflate at its highest level (miniz).  RESUME restarts the game (the
 * Esc menu's Restart, main.cpp) with --resume: that run goes straight into
 * the saved race (T000's main, pc_race_resume_run).  No Windows or game
 * headers. */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

struct ID3D11RenderTargetView;                  /* (pointers only: present) */

namespace game_state {

/* ---- the game's status (the race's thread publishes it each frame) ------ */

struct Status {
    bool race;                                  /* a race is driven (not a replay, a demo, a menu) */
    bool rewind;                                /* it can be rewound (history kept, the player still racing) */
    int historyMs;                              /* how far back from the menu's moment the history reaches */
    bool point;                                 /* a save point is kept */
    char pointText[48];                         /* where it is: "LAP 2  1:02.3" */
    bool quickSave;                             /* this race can be quick saved (a GT mode race) */
    char why[48];                               /* else why not (translated where shown) */
};
void publish(const Status &s);
/* The last published status; race false when none came for a while (no race
 * frames: a menu, the game between races). */
Status status();

/* ---- the menu's requests ------------------------------------------------ */

enum Request {
    kNone,
    kRewind,                                    /* arg: seconds back from the menu's moment */
    kSavePoint,                                 /* the menu's moment (else now) kept as the save point */
    kBackToPoint,
    kQuickSave,                                 /* the race into the quick save file */
    kSaveAndQuit                                /* the same, then the game closes */
};
/* The menu (window thread): one request at a time (a new one replaces one not
 * yet taken). */
void request(Request r, int arg);
/* PC (2026-11-30): the hotkeys' SAVE POINT and BACK TO SAVE POINT (window.cpp:
 * RewindSave F8 / RewindLoad F9): the request with arg kFromHotkey - the race
 * shows what came of it on the screen (osd.h) and drives on at once after
 * going back; with no race running, NOT IN A RACE shown and nothing asked. */
constexpr int kFromHotkey = 1;
void hotkey(Request r);
/* The game (the race's thread): the request to do now, if any (one asked more
 * than a second ago is dropped: a race ended before it was taken). */
Request take(int *arg);
/* The game: what came of it (ok, and a short text the menu shows a while). */
void done(Request r, bool ok, const char *text);
/* The menu: the request waiting or being done (kNone: none). */
Request pending();
/* The menu: the outcome of the last request for a few seconds after it
 * (*text: its text, untranslated; kNone: nothing recent). */
Request recent(bool *ok, std::string *text);

/* The settings or Esc menu is shown: the game's input is cut, so the race
 * keeps its rewind history and save point at the moment it opened. */
bool menu_shown();

/* ---- the quick save file ------------------------------------------------ */

struct Section {
    uint32_t tag;                               /* four characters, 'GSTA' ... */
    std::vector<uint8_t> data;                  /* unpacked */
};
/* (the header and its version: platform/quick_save_file.h, the launcher's too) */

struct FileInfo {
    bool exists;
    /* its header is this build's (version, layout); PC (2026-11-30): and it
     * was made with this run's data folder (data_US ...; a version 1 file:
     * not known, any) */
    bool readable;
    std::string description;                    /* "SUNDAY CUP RACE 1, LAP 2 / 5" */
    int64_t savedAt;                            /* time_t */
};

/* saves\<engine>\quicksave.gt3qs (ANSI). */
std::string file_path();
/* The game: writes the file (sections packed; layout: the game's own
 * signature of the state it wrote, which a reader must match).  Written to a
 * temporary file first, then moved over the old one. */
bool write_file(const std::vector<Section> &sections, const char *description, uint32_t layout);
/* The header (cached for a second: the menu asks every frame). */
FileInfo file_info();
/* The game (resume): the sections, unpacked; false when the file is missing,
 * damaged, of another layout or (PC 2026-11-30) of another data folder. */
bool read_file(uint32_t layout, std::vector<Section> *sections, std::string *description);
bool delete_file();
/* The layout the game wrote with, for file_info's readable (the game sets it
 * at start; 0: not known yet, every file readable). */
void set_layout(uint32_t layout);

/* ---- resuming ----------------------------------------------------------- */

/* RESUME (the menu): the game restarts and goes into the saved race (false:
 * not now - a memory card is being written). */
bool resume();
/* main.cpp: this run was started with --resume (before the game threads). */
void set_resume_run();
bool resume_run();
/* SAVE AND QUIT: the window closes once the file is written (the game;
 * false: not now, as resume). */
bool quit_game();
/* PC (2026-11-30, user: "Save and Quit: Needs an exit sequence: A successful
 * save cuts to black with a popup window counting down 3 seconds: "Save
 * Successful. Exiting Game... 3/2/1""): the game, once SAVE AND QUIT's file is
 * written - the menus closed, the picture black, a panel in its middle
 * (SAVE SUCCESSFUL. / EXITING GAME... 3, 2, 1, a second each), then
 * quit_game.  present draws it (pgl_targets' present, over everything). */
void begin_exit();
bool exiting();
void present(ID3D11RenderTargetView *backbuffer);

} // namespace game_state
