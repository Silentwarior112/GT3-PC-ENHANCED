/* dealer_addons.h - PC (2026-12-07, ROADMAP 128): the dealer add-ons the
 * game shows - the regions, makers (dealers) and sub-tuners of the folder
 * dealer_addons\ beside the engine's settings (platform/dealer_addon_files.h
 * has the folders and their files), read once and said in the log.  The
 * menus put them in as their files are loaded (game/app/pc_dealer_addons.h);
 * an add-on car names its dealer by its Dealer and its sub-tuner by its
 * Tuner (platform/car_addons.cpp: the car's Brand).  docs/modding.md
 * "Dealer add-ons".  Standard C++, no Windows headers (the game's sources
 * read this). */
#pragma once

#include "platform/car_addons.h"            /* car_addons::Text */

#include <string>
#include <vector>

namespace dealer_addons {

struct Region {
    std::string folder;                     /* the folder's name (UTF-8) */
    std::string id;                         /* its pages' names: "cd/cd_region_<id>" */
    std::string name;
    std::wstring flag, label;               /* flag.png, name.png ("": not there) */
};

struct Dealer {
    std::string folder, id, name;           /* its pages: "cd/cd_dealer_<id>" (and "_car") */
    std::string stockRegion;                /* the game's region's code ("itl"), else "" */
    int region = -1;                        /* else the add-on region: regions()'s index */
    std::wstring emblem, logo, backdrop;    /* emblem.png, logo.png, backdrop.png ("": not there) */
    std::vector<car_addons::Text> texts;    /* description.txt, description_<LANG>.txt */
};

struct Tuner {
    std::string folder, id, name;
    std::string brandName;                  /* the brand's name: getBrandName's, the tune shop's logo item */
    int brand = 0;                          /* the cars' Brand */
    std::wstring logo;                      /* logo.png ("": not there) */
};

/* Those switched on (a maker: in a region there is, PC dealer_addon_files.h
 * placed), in their folders' order.  Read at the first call of any (any
 * thread). */
const std::vector<Region> &regions();
const std::vector<Dealer> &dealers();
const std::vector<Tuner> &tuners();

/* By name, as an add-on car's Dealer / Tuner gives it (letters and digits,
 * case and accents aside); nullptr: none. */
const Dealer *dealer_named(const std::string &name);
const Tuner *tuner_named(const std::string &name);
/* By brand number (CAR.Brand); nullptr: none. */
const Tuner *tuner_of_brand(int brand);

/* PC (2026-12-07, ROADMAP 128; user: "the addon.txt override is not able to
 * use an existing sub-tuner like STI or mugen"): one of the game's own brands
 * by name, as a car's Tuner gives it when no sub-tuner add-on has the name
 * (dealer_addon_files.h kGameBrands: the makers and mines, mugen, nismo,
 * spoon, toms, trd): its number (CAR.Brand), -1 none; *spelled the game's
 * name of it ("toms"), *noLogo "" or why the tune shop shows no logo of it. */
int game_brand(const std::string &name, std::string *spelled, std::string *noLogo);

/* A name as names are matched (dealer_addon_files.h norm). */
std::string norm(const std::string &utf8);

} // namespace dealer_addons
