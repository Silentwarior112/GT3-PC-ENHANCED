/* car_picture_run.h - PC (2026-12-05, ROADMAP 121): gt3pc.exe --car-pictures,
 * the game run as the launcher's car picture maker (the Tools window's
 * Add-on cars tab, src/modtools/addon_cars.h; platform/car_picture_link.h;
 * game/app/pc_car_pictures.h).
 *
 *     gt3pc.exe --car-pictures <in> <out> --shared <work folder> [--data ...]
 *
 * The game boots as far as its databases and its renderer (game_boot), then
 * answers the launcher's requests instead of going on to the memory card
 * screen and the menus.  Nothing of it is seen or heard, and nothing of the
 * user's is written:
 *   - its window is never shown (window::create_hidden), and no message box
 *     either: what would have been one is an "error" line for the launcher;
 *   - no sound output is opened (kernel streaming could take the device from
 *     the program the user is listening to), no controller is read;
 *   - its log is gt3pc_carpics.log beside gt3pc.exe: gt3pc.log and
 *     gt3pc.prev.log stay the last game's;
 *   - its settings and memory cards are the work folder's (--shared: paths.h),
 *     which the launcher makes for it - without one the run refuses to start,
 *     so the user's gt3pc.ini is neither read nor written.  What the engine
 *     itself is - gt3pc_engine.ini beside gt3pc.exe: the version or disc, the
 *     mods, the modscripts, the add-on cars - is read as the game reads it.
 *     One add-on switched off there can be asked for all the same: the
 *     environment variable GT3PC_CAR_ADDON_ON=<its folder>
 *     (platform/car_addon_files.h). */
#pragma once

/* Runs it and ends the program; returns only when the command line has no
 * pipes for it (the exit code: started by hand). */
int car_picture_run(int argc, char **argv);
