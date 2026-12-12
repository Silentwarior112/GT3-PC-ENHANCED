/* car_addons.h - PC (2026-12-04, ROADMAP 120; user: "an external car addon
 * system, so the game would just have to load addon car data separately
 * while still using the pmb / mbl files in game data at the same time ...
 * Addon cars come from a discreet folder that contains everything the game
 * needs for that one car"): the add-on cars' folders, read
 * (docs/modding.md "Car add-on folders").
 *
 * An add-on car is a folder of car_addons\ beside the engine's settings
 * (gt3pc_engine.ini: paths.h engine_ini_path - where modscripts\ is), on
 * unless that file's [CarAddons] <folder>=off says otherwise:
 *
 *     car_addons\<folder>\
 *         modscript.txt        the car's rows of the databases (a modscript:
 *                              platform/modscript.h), applied with the
 *                              modscripts switched on, before them
 *         day\<model>          the car's model files, the game's own: the
 *         eve\<model>          race model in the three lights (cars/day, eve,
 *         night\<model>        night) and the menus' model (menu/cars),
 *         menu\<model>         named by the model code (RACINGMODIFY.Model)
 *         wheel_race\<model>   PC (2026-12-06): the car's own wheel, the
 *         wheel_menu\<model>   game's own wheel files (wheel, menu/wheel):
 *                              optional (car_addon_files.h kModelFolders)
 *         sound\engine\{id}    PC (2026-12-07, ROADMAP 127): the car's own
 *         sound\normal0\{id}   engine sound, the game's own sound banks
 *          .. normal3, turbo0  (sound/engine, sound/normal0 .. turbo3: the
 *          .. turbo3\{id}      exhaust by the muffler, without / with a
 *                              turbo): optional; an engine file and one
 *                              exhaust file at least, the nearest exhaust
 *                              file read for a missing one; its ENGINE rows'
 *                              SoundNum becomes a number of its own
 *                              (car_addon_files.h kSoundFolders, sounds())
 *         logo.png             the car's name logo, 320 x 100
 *         mini.png             its small picture of the car lists, 51 x 27
 *         dealer.png           its picture at the dealer, 640 x 448
 *         description.txt      the text the dealer scrolls for it (UTF-8);
 *         description_FR.txt   one of a language (the game's: US BR FR GR
 *                              IT SP JP) when there is one
 *         addon.txt            optional settings, "Key: value" a line:
 *                              Car (the car's label, else the modscript's
 *                              first "+ CAR" row), Dealer (the dealer's page
 *                              that sells it, else the one of its brand;
 *                              "none"; PC 2026-12-07, ROADMAP 128: or a
 *                              dealer by its name - a dealer add-on's, a
 *                              disc dealer's), LogoPlace (x y: the logo's top
 *                              left corner on the dealer's 640 x 448
 *                              screen), Tuner (PC 2026-12-07: a sub-tuner
 *                              add-on's name, else a brand of the game's,
 *                              Mugen, Nismo ... - the car's brand, its tune
 *                              shop logo)
 *
 * Every file is optional: a car without a picture has none where the game
 * shows it, and so on (what is missing is said in the log).  The model files
 * come as a set, though (car_addon_files.h complete: the game waits for
 * ever for a model file that is not there): a model with a file in one of
 * the four folders needs its day and its menu file, or the add-on is left
 * out as a whole; its day file is read where the eve or night file is
 * missing.  An add-on without model files gives its car a model the game
 * has (its RACINGMODIFY row's Model).  The model files (and the sound
 * files, PC 2026-12-07) are read as files of the data folder (platform/host_file.cpp lists them
 * with the mod folders' files), the modscript goes to the databases'
 * builders (game/app/pc_modscripts.cpp) and the live editor's values
 * (platform/param_editor.cpp), the pictures and texts into the menus as they
 * are loaded (game/app/pc_car_addons.h).  The stock files are not changed.
 *
 * The folders and their model files alone are listed by car_addon_files.h
 * (the code in the header: host_file.cpp's only need, and the tools' that
 * compile that file by itself).  Standard C++; no game headers, and none of
 * Windows' here (the game's sources read this). */
#pragma once

#include "platform/modscript.h"

#include <cstdint>
#include <string>
#include <vector>

namespace car_addons {

constexpr const wchar_t *kScriptFile = L"modscript.txt";
constexpr const wchar_t *kSettingsFile = L"addon.txt";

/* A model file of an add-on (car_addon_files.h's Model: that header brings
 * Windows' own, which the game's sources cannot read). */
struct File {
    std::wstring full;              /* its Windows path */
    std::string rel;                /* its path in the data folder ("cars\day\x") */
    uint32_t size = 0;
};

/* The dealer's text in a language. */
struct Text {
    std::string lang;               /* "": description.txt; else the game's language code, upper case ("FR") */
    std::string utf8;
};

struct Addon {
    std::string name;               /* the folder's name (UTF-8) */
    std::wstring folder;            /* its Windows path, no '\' at its end */
    /* PC (2026-12-06, ROADMAP 122): the folder's id, "{id}" in its files
     * (car_addon_files.h); its modscript.txt and addon.txt are read with it */
    std::string id;
    bool hasScript = false;
    modscript::Script script;       /* modscript.txt (named "car add-on <folder>") */
    std::string car;                /* the car's label ("": none known) */
    std::string shortName;          /* its CAR row's ShortName as the modscript gives it ("": not given) */
    std::string dealer;             /* addon.txt Dealer ("": the dealer of the car's brand) */
    /* PC (2026-12-07, ROADMAP 128): addon.txt Tuner - a sub-tuner add-on's
     * name, else a brand of the game's (platform/dealer_addons.h), the brand
     * its CAR rows get ("": theirs) */
    std::string tuner;
    int logoX = -1, logoY = -1;     /* addon.txt LogoPlace (-1: the usual place) */
    std::wstring logo, mini, dealerPicture;     /* logo.png, mini.png, dealer.png ("": not there) */
    std::vector<Text> texts;        /* description.txt, description_<LANG>.txt */
    std::vector<File> files;        /* the model files */
};

/* The add-on cars switched on, in their folders' names' order.  Read once, at
 * the first call (any thread); a line each in the log. */
const std::vector<Addon> &list();

/* A UTF-8 text as the menu layouts hold one: ASCII, a Latin-1 letter after
 * the byte 0x81, Windows-1252's punctuation after 0x80 - or EUC-JP
 * (japanese) - a line break a space, '?' for a character that has no bytes
 * there (*lost counts them, if given). */
std::string game_text(const std::string &utf8, bool japanese, int *lost = nullptr);

/* PC (2026-12-05, ROADMAP 121): the folder of the licence tests' car
 * pictures - car_thumbs\ beside the engine's settings file, a PNG a car
 * model (game/app/pc_car_addons.h "The licence tests' cars") - with '\' at
 * its end; "" when the engine has none.  Looked for once (any thread). */
const std::wstring &thumbs_folder();
constexpr const wchar_t *kThumbsFolder = L"car_thumbs";
/* PC (2026-12-06, ROADMAP 126; user: "I want another texture replacement
 * pack just like car_thumbs, but these are the car_mini ones that the car
 * addon tool makes"): the folder of the cars' small pictures - car_mini\
 * beside the engine's settings file, <model>.png a car model in its first
 * colour (game/app/pc_car_addons.h "The cars' small pictures") - with '\'
 * at its end; "" when the engine has none.  Looked for once (any thread). */
const std::wstring &mini_folder();
constexpr const wchar_t *kMiniFolder = L"car_mini";
/* PC (2026-12-08, ROADMAP 131; user: "another texture replacment to go with
 * the car_mini and car_thumbs: car_dealerbg"): the folder of the dealers'
 * pictures of the cars - car_dealerbg\ beside the engine's settings file,
 * <model>.png a car model's picture on its dealer's page and <model>.txt the
 * place of its logo there (game/app/pc_car_addons.h "The dealers' pictures")
 * - with '\' at its end; "" when the engine has none.  Looked for once (any
 * thread). */
const std::wstring &dealerbg_folder();
constexpr const wchar_t *kDealerBgFolder = L"car_dealerbg";
/* PC (2026-12-11, ROADMAP 154; user: "the same thumbnail replacement
 * framework for the wheels just like car_mini"): the folder of the wheels'
 * pictures - wheel_thumbs\ beside the engine's settings file, <wheel>.png a
 * wheel by its name (its WHEEL row's Filename) as the wheel shop and the
 * garage show it (game/app/pc_wheel_addons.h "The wheels' pictures") - with
 * '\' at its end; "" when the engine has none.  Looked for once (any
 * thread). */
const std::wstring &wheel_thumbs_folder();
constexpr const wchar_t *kWheelThumbsFolder = L"wheel_thumbs";
/* The file is there (a Windows path). */
bool file_there(const std::wstring &path);

} // namespace car_addons
