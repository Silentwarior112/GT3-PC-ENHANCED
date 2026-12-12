/* wheel_addon_files.h - PC (2026-12-11, ROADMAP 153; user: "another addon
 * system, this is for wheel models. Addon tab is Wheel add-ons, which
 * contains 2 sub-tabs: Wheels and Dealers. Overall, a nearly identical
 * framework to the Car Dealer addon system"): the wheel add-ons' folders,
 * listed with their settings, model files and pictures.  The code is in the
 * header (as dealer_addon_files.h): the game's platform/wheel_addons.cpp and
 * platform/host_file.cpp and the launcher's Mods window (its Wheel add-ons
 * page, src/modtools/wheel_addons_page.cpp) read the folders the same way.
 * docs/modding.md "Wheel add-ons".
 *
 *     wheel_addons\               beside the engine's settings (gt3pc_engine.ini),
 *                                 or in its [Addons] Folder (addon_folders.h)
 *         wheel\<folder>\         an aftermarket wheel of the wheel shop
 *             addon.txt           Dealer: the wheel maker that sells it - one
 *                                 of the shop's nine (Bridgestone, BBS,
 *                                 Dunlop, Falken, Enkei, OZ Racing, RAYS,
 *                                 Speedline, Yokohama) or a dealer add-on's
 *                                 Name (letters and digits, case aside)
 *             wheel_race\{id}     the race wheel: read as data\wheel\<id>
 *             wheel_menu\{id}     the menus' wheel: read as data\menu\wheel\<id>
 *                                 (the files a car add-on's own wheel has,
 *                                 the game's wheel files of those folders)
 *             wheel.png           its picture, shown 52 x 52: its button in
 *                                 the shop and in the garage's wheels
 *         dealer\<folder>\        a wheel maker: a button on the shop's first
 *                                 screen and a page of its wheels
 *             addon.txt           Name (else the folder's name): shown under
 *                                 the makers' buttons and on its page, and
 *                                 what a wheel's Dealer names
 *             button.png          its button, shown 100 x 26
 *             logo.png            its logo while its button is focused, shown
 *                                 480 x 144
 *
 * A wheel's name in the game (its WHEEL row, its model files, the garage's
 * wheel, a car's fitted wheel in a save) is its folder's id: "wheel_" and
 * the folder's name in lower case, each run of other characters than a..z
 * and 0..9 one '_' ("Volk TE37 Bronze": wheel_volk_te37_bronze); "{id}" in
 * a model file's name stands for it.  Renaming a folder makes another wheel
 * (a save's wheel of the old name is kept hidden while its row is missing:
 * T429 pc_hide_missing).  A folder is on unless the settings' [WheelAddons]
 * says "<kind>\<folder>=off" (wheel\Volk TE37=off). */
#pragma once

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "platform/dealer_addon_files.h"     /* norm, same_name, setting, utf8_of, is_file; (car_addon_files.h:
                                                read_text, name_code, fill_id; addon_folders.h) */

namespace wheel_addon_files {

constexpr const wchar_t *kFolder = L"wheel_addons";
constexpr const wchar_t *kIniSection = L"WheelAddons"; /* <kind>\<folder>=off: left out */

enum Kind { kWheel, kDealer, kKinds };
constexpr const wchar_t *kKindFolder[kKinds] = {L"wheel", L"dealer"};
constexpr const char *kKindShown[kKinds] = {"wheel", "dealer"};

/* A picture: its file, the size the game shows it at, the most pixels its
 * texture keeps (the discs' own picture's: menu/<country>/gt_mode610.pmb, the
 * wheel shop; a larger PNG is drawn from its own pixels where the game can,
 * game/app/pc_car_addon_image.h) - dealer_addon_files.h's. */
using Picture = dealer_addon_files::Picture;
constexpr Picture kWheelPictures[] = {{L"wheel.png", "wheel.png", 52, 52, 52, 52}};
constexpr Picture kDealerPictures[] = {{L"button.png", "button.png", 100, 26, 100, 26},
                                       {L"logo.png", "logo.png", 480, 144, 480, 144}};
enum { kWheelPicture = 0 };
enum { kDealerButton = 0, kDealerLogo = 1 };

inline const Picture *pictures_of(int kind, int *count)
{
    if (kind == kWheel) {
        *count = (int)(sizeof(kWheelPictures) / sizeof(kWheelPictures[0]));
        return kWheelPictures;
    }
    *count = (int)(sizeof(kDealerPictures) / sizeof(kDealerPictures[0]));
    return kDealerPictures;
}

/* A wheel's two model files: its folders and the data folder's folders they
 * are read as (car_addon_files.h kModelFolders' wheel_race, wheel_menu). */
constexpr struct {
    const wchar_t *folder;
    const char *shown;
    const char *data;
} kModelFolders[] = {{L"wheel_race", "wheel_race", "wheel"}, {L"wheel_menu", "wheel_menu", "menu\\wheel"}};
enum { kRace = 0, kMenu = 1, kModelKinds = 2 };

/* A wheel's id: "wheel_<name>" (no wheel of the discs has a name so made:
 * theirs are a maker's three letters and a number, bbw004_g, and the car
 * models', ma0094; nor a car add-on's wheel, addon_<name>).  The longest
 * kIdLength: a wheel's name is 63 characters at the most in the game (the
 * garage's GarageWheel, MenuStatus::wheelName, its button "<id>_link"). */
constexpr const char *kIdPrefix = "wheel_";
constexpr size_t kIdLength = 40;
/* A dealer's id (its page "at/ws/ws_addon_<id>", its button "dealer_<id>",
 * its layers "s_dealer_<id>", "m_dealer_<id>"): its name's letters and
 * digits, as dealer_addon_files.h's. */
constexpr size_t kDealerIdLength = 24;
constexpr const char *kDealerPagePrefix = "at/ws/ws_addon_";

/* The wheel shop's makers (gt_mode.mbl: at/ws/ws's buttons, in their order;
 * each a page at/ws/ws_<code>), the names a wheel's Dealer may give them
 * (norm()'s form, '|' between) and their wheels on the discs (the US data's;
 * GT3 Concept's Enkei has 45). */
struct GameDealer {
    const char *code;
    const char *names;
    const char *shown;
    int wheels;
};
constexpr GameDealer kGameDealers[] = {{"bridgestone", "bridgestone", "Bridgestone", 5},
                                       {"bbs", "bbs", "BBS", 14},
                                       {"dunlop", "dunlop", "Dunlop", 9},
                                       {"falken", "falken", "Falken", 2},
                                       {"enkei", "enkei", "Enkei", 44},
                                       {"oz", "oz|ozracing|ozwheels", "OZ Racing", 29},
                                       {"rays", "rays|raysengineering", "RAYS", 18},
                                       {"speedline", "speedline|speedlinecorse", "Speedline", 36},
                                       {"yokohama", "yokohama", "Yokohama", 22}};
constexpr int kGameDealerCount = (int)(sizeof(kGameDealers) / sizeof(kGameDealers[0]));

struct Folder {
    int kind = kWheel;
    std::wstring folder;                    /* the folder's name */
    std::wstring path;                      /* its Windows path, no '\' at its end */
    bool on = true;                         /* not switched off in [WheelAddons] */
    std::string id;                         /* a wheel's name in the game; a dealer's pages' and records' */
    std::string name;                       /* a dealer: addon.txt's Name, else the folder's name (UTF-8);
                                               a wheel: the folder's name */
    bool named = false;                     /* a dealer's name is addon.txt's */
    std::string dealer;                     /* a wheel's addon.txt Dealer, as written */
    std::vector<std::wstring> pictures;     /* pictures_of(kind)'s files ("": not there) */
    /* a wheel's model files (kModelFolders' order: "" not there) */
    std::wstring models[kModelKinds];
    uint32_t modelSize[kModelKinds] = {0, 0};
    std::vector<std::string> unused;        /* files of its model folders not read ("wheel_menu\x") */
    /* where a wheel is sold (resolve in folders()): a dealer add-on (its index
     * in the list), else a maker of the shop (kGameDealers' index), else
     * neither */
    int addonDealer = -1;
    int gameDealer = -1;
    int sameAs = -1;                        /* a dealer: the list's earlier dealer of its name: left out */
    std::vector<std::string> problems;
};

/* ---- names ---------------------------------------------------------------------------- */

/* A wheel's id by its folder's name: "wheel_" and its letters and digits,
 * lower case, each run of other characters one '_'; longer than kIdLength
 * (or `coded': two names of one id) cut and given the name's code (as
 * car_addon_files::id_of). */
inline std::string wheel_id(const std::wstring &name, bool coded = false)
{
    std::string s;
    bool gap = false;
    for (wchar_t c : name) {
        const wchar_t l = (c >= L'A' && c <= L'Z') ? (wchar_t)(c - L'A' + L'a') : c;
        if ((l >= L'a' && l <= L'z') || (l >= L'0' && l <= L'9')) {
            if (gap && !s.empty())
                s += '_';
            s += (char)l;
            gap = false;
        } else {
            gap = true;
        }
    }
    if (s.empty())
        s = "wheel";
    std::string id = std::string(kIdPrefix) + s;
    if (id.size() > kIdLength || coded) {
        if (id.size() > kIdLength - 7)
            id.resize(kIdLength - 7);
        while (!id.empty() && id.back() == '_')
            id.pop_back();
        id += "_" + car_addon_files::name_code(name);
    }
    return id;
}

/* The shop's maker a wheel's Dealer names (by norm()): kGameDealers' index,
 * -1 none. */
inline int game_dealer(const std::string &value)
{
    const std::string n = dealer_addon_files::norm(value);
    if (n.empty())
        return -1;
    for (int i = 0; i < kGameDealerCount; i++) {
        const char *at = kGameDealers[i].names;
        while (*at != '\0') {
            const char *end = strchr(at, '|');
            const size_t len = end != nullptr ? (size_t)(end - at) : strlen(at);
            if (n.size() == len && memcmp(n.data(), at, len) == 0)
                return i;
            if (end == nullptr)
                break;
            at = end + 1;
        }
    }
    return -1;
}

/* The page of a maker of the shop ("at/ws/ws_bbs"). */
inline std::string game_page(int gameDealer)
{
    return std::string("at/ws/ws_") + kGameDealers[gameDealer].code;
}

/* ---- a folder read -------------------------------------------------------------------- */

/* A wheel's model files: the file named "{id}" or its id (any case) in each
 * of its model folders; the folders' other files in f->unused. */
inline void read_models(Folder *f)
{
    const std::wstring wid(f->id.begin(), f->id.end());    /* (an id is a..z, 0..9, '_') */
    for (int k = 0; k < kModelKinds; k++) {
        const std::wstring dir = f->path + L"\\" + kModelFolders[k].folder;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        do {
            if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))
                continue;
            const std::wstring name = fd.cFileName;
            const bool named = _wcsicmp(name.c_str(), L"{id}") == 0 || _wcsicmp(name.c_str(), wid.c_str()) == 0;
            if (!named || !f->models[k].empty()) {
                f->unused.push_back(std::string(kModelFolders[k].shown) + "\\" + dealer_addon_files::utf8_of(name));
                continue;
            }
            f->models[k] = dir + L"\\" + name;
            f->modelSize[k] = fd.nFileSizeHigh ? 0xFFFFFFFFu : fd.nFileSizeLow;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

/* A wheel has both its model files: the game reads each when it shows the
 * wheel (the race's, the menus') and waits for ever for one that is not
 * there (engine/io/file_missing.h) - a wheel without both is left out. */
inline bool complete(const Folder &f)
{
    return f.kind == kWheel && !f.models[kRace].empty() && !f.models[kMenu].empty();
}

/* The folders of one kind, in their names' order. */
inline std::vector<Folder> kind_folders(const std::wstring &dir, int kind, const std::wstring &ini)
{
    std::vector<Folder> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + kKindFolder[kind] + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    do {
        const std::wstring name = fd.cFileName;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name == L"." || name == L".." ||
            (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)))
            continue;
        Folder f;
        f.kind = kind;
        f.folder = name;
        f.path = dir + kKindFolder[kind] + L"\\" + name;
        wchar_t v[16] = L"";
        GetPrivateProfileStringW(kIniSection, (std::wstring(kKindFolder[kind]) + L"\\" + name).c_str(), L"on", v, 16,
                                 ini.c_str());
        f.on = !(_wcsicmp(v, L"off") == 0 || wcscmp(v, L"0") == 0);
        out.push_back(std::move(f));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(),
              [](const Folder &a, const Folder &b) { return _wcsicmp(a.folder.c_str(), b.folder.c_str()) < 0; });
    /* a dealer's id: dealer_addon_files::id_of's (24 characters at the most) */
    auto id_of = [kind](const std::wstring &name, bool coded) {
        return kind == kWheel ? wheel_id(name, coded) : dealer_addon_files::id_of(name, coded);
    };
    for (Folder &f : out) {
        bool shared = false;
        for (const Folder &o : out)
            shared = shared || (&o != &f && id_of(o.folder, false) == id_of(f.folder, false));
        f.id = id_of(f.folder, shared);
    }
    for (Folder &f : out) {
        std::string text, value;
        f.name = dealer_addon_files::utf8_of(f.folder);
        if (car_addon_files::read_text(f.path + L"\\addon.txt", &text)) {
            if (kind == kDealer && dealer_addon_files::setting(text, "Name", &value)) {
                if (!dealer_addon_files::norm(value).empty()) {
                    f.name = value;
                    f.named = true;
                } else if (!value.empty()) {
                    f.problems.push_back("addon.txt's Name \"" + value +
                                         "\" has no letter or digit: the folder's name is used");
                }
            }
            if (kind == kWheel && dealer_addon_files::setting(car_addon_files::fill_id(text, f.id), "Dealer", &value))
                f.dealer = value;
        }
        int count = 0;
        const Picture *pics = pictures_of(kind, &count);
        for (int i = 0; i < count; i++) {
            const std::wstring p = f.path + L"\\" + pics[i].file;
            f.pictures.push_back(dealer_addon_files::is_file(p) ? p : std::wstring());
        }
        if (kind == kWheel)
            read_models(&f);
    }
    return out;
}

/* Every wheel add-on folder beside the settings file `ini' (the engine's,
 * UTF-16): the wheels, then the dealers, each kind in its names' order; on
 * or off; a dealer of a name an earlier dealer (on) has left out (sameAs);
 * each wheel's dealer found - a dealer add-on by its Name or folder's name
 * first, else the shop's maker of that name. */
inline std::vector<Folder> folders(const std::wstring &ini)
{
    const std::wstring dir = addon_folders::base(ini) + kFolder + L"\\";
    std::vector<Folder> out;
    for (int k = 0; k < kKinds; k++) {
        std::vector<Folder> some = kind_folders(dir, k, ini);
        out.insert(out.end(), some.begin(), some.end());
    }
    for (size_t i = 0; i < out.size(); i++) {
        Folder &f = out[i];
        if (f.kind != kDealer || !f.on)
            continue;
        for (size_t k = 0; k < i && f.sameAs < 0; k++)
            if (out[k].kind == kDealer && out[k].on && out[k].sameAs < 0 &&
                dealer_addon_files::same_name(out[k].name, f.name)) {
                f.sameAs = (int)k;
                f.problems.push_back("left out: " + dealer_addon_files::utf8_of(out[k].folder) + " has the name \"" +
                                     out[k].name + "\" too");
            }
    }
    for (Folder &f : out) {
        if (f.kind != kWheel)
            continue;
        for (int k = 0; k < kModelKinds; k++)
            if (f.models[k].empty())
                f.problems.push_back(std::string("no ") + kModelFolders[k].shown +
                                     "\\{id} (the game would wait for ever for its file): left out");
        if (f.dealer.empty()) {
            f.problems.push_back("addon.txt names no Dealer (Bridgestone, BBS, Dunlop, Falken, Enkei, OZ Racing, RAYS, "
                                 "Speedline, Yokohama or a dealer add-on's Name): not sold");
            continue;
        }
        /* (a dealer that is on first: of two of one name, the second takes
         * over while the first is switched off; an off one only for the
         * note) */
        for (int pass = 0; pass < 2 && f.addonDealer < 0; pass++)
            for (size_t k = 0; k < out.size() && f.addonDealer < 0; k++)
                if (out[k].kind == kDealer && out[k].sameAs < 0 && (pass == 1 || out[k].on) &&
                    (dealer_addon_files::same_name(out[k].name, f.dealer) ||
                     dealer_addon_files::same_name(dealer_addon_files::utf8_of(out[k].folder), f.dealer)))
                    f.addonDealer = (int)k;
        if (f.addonDealer >= 0) {
            if (!out[(size_t)f.addonDealer].on)
                f.problems.push_back("its dealer " + out[(size_t)f.addonDealer].name + " is switched off: not sold");
            continue;
        }
        f.gameDealer = game_dealer(f.dealer);
        if (f.gameDealer < 0)
            f.problems.push_back("addon.txt's Dealer \"" + f.dealer + "\" is no maker of the wheel shop (Bridgestone, "
                                 "BBS, Dunlop, Falken, Enkei, OZ Racing, RAYS, Speedline, Yokohama) nor a dealer "
                                 "add-on's Name: not sold");
    }
    return out;
}

/* A wheel is in the game - its WHEEL row and model files, its picture in the
 * garage - when it is on and has both its model files. */
inline bool in_game(const Folder &f)
{
    return f.kind == kWheel && f.on && complete(f);
}

/* ... and sold: its dealer found (a dealer add-on: on, not left out). */
inline bool sold(const std::vector<Folder> &all, const Folder &f)
{
    if (!in_game(f))
        return false;
    if (f.addonDealer >= 0) {
        const Folder &d = all[(size_t)f.addonDealer];
        return d.on && d.sameAs < 0;
    }
    return f.gameDealer >= 0;
}

/* A dealer is shown when it is on, not left out and sells a wheel. */
inline bool shown(const std::vector<Folder> &all, const Folder &f)
{
    if (f.kind != kDealer || !f.on || f.sameAs >= 0)
        return false;
    for (const Folder &w : all)
        if (w.kind == kWheel && w.addonDealer >= 0 && &all[(size_t)w.addonDealer] == &f && sold(all, w))
            return true;
    return false;
}

} // namespace wheel_addon_files
