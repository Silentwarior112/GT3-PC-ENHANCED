/* dealer_addon_files.h - PC (2026-12-07, ROADMAP 128; user: "Next the
 * external dealership addon system. I've laid out the desired folder
 * structure at dealer_addons. ... 1. addon regions in the initial screen of
 * the dealerhip menu ... 2. Add a dealer to a region ... 3. Add addon cars to
 * the addon dealers: Addon cars normally key off a maker value, there should
 * be something in addon.txt that keys off a name instead, case-insensitive";
 * "subtuner is only for the tune shop, is the "brand" of the car separate
 * from the maker. I think it just needs the one logo image"): the dealer
 * add-ons' folders, listed with their settings, pictures and texts.  The
 * code is in the header (as car_addon_files.h): the game's
 * platform/dealer_addons.cpp and the launcher's Tools window (its Dealer
 * add-ons page, src/modtools/dealer_addons_page.cpp) read the folders the
 * same way.  docs/modding.md "Dealer add-ons".
 *
 *     dealer_addons\              beside the engine's settings (gt3pc_engine.ini)
 *         region\<folder>\        a region of the dealers' first screen
 *             addon.txt           Name (else the folder's name): what a
 *                                 dealer's Region names
 *             flag.png            its flag, shown 40 x 32 (the discs' 80 x 64)
 *             name.png            its name, shown 56 x 32 (the discs' 112 x
 *                                 64): white letters, the game tints them as
 *                                 the discs' (beige, orange while focused)
 *         maker\<folder>\         a dealer of a region (the game's own or an
 *                                 add-on region)
 *             addon.txt           Name (else the folder's name): shown on the
 *                                 region's page and in its line of makers,
 *                                 and what an add-on car's Dealer names;
 *                                 Region: the region it is in
 *             emblem.png          its button on the region's page, 51 x 27
 *             logo.png            its logo there, shown 475 x 190 (the
 *                                 discs' 500 x 199)
 *             backdrop.png        the picture behind it, 640 x 448
 *             description.txt     the text the region's page scrolls for it
 *             description_<LANG>.txt  (UTF-8; a language's, as the cars')
 *         subtuner\<folder>\      a tuner's brand of the tune shop
 *             addon.txt           Name (else the folder's name): what an
 *                                 add-on car's Tuner names
 *             logo.png            its logo in the tune shop, shown 300 x 100
 *                                 (the discs' 320 x 100)
 *
 * A folder is on unless the settings' [DealerAddons] says
 * "<kind>\<folder>=off" (region\Netherlands=off).  Names are matched by
 * their letters and digits alone, case and accents aside (norm():
 * "Tommy Kaira", "TOMMY-KAIRA" and "tommykaira" are one name). */
#pragma once

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "platform/car_addon_files.h"       /* read_text, name_code, fill_id */

namespace dealer_addon_files {

/* beside the engine's settings (gt3pc_engine.ini), or (PC 2026-12-09) in the
 * folder its [Addons] Folder names (platform/addon_folders.h) */
constexpr const wchar_t *kFolder = L"dealer_addons";
constexpr const wchar_t *kIniSection = L"DealerAddons"; /* <kind>\<folder>=off: left out */

enum Kind { kRegion, kMaker, kSubtuner, kKinds };
constexpr const wchar_t *kKindFolder[kKinds] = {L"region", L"maker", L"subtuner"};
constexpr const char *kKindShown[kKinds] = {"region", "maker", "subtuner"};

/* A picture of an add-on: its file, the size the game shows it at, and the
 * most pixels its texture keeps (the discs' own picture's; a larger PNG is
 * drawn from its own pixels where the game can: game/app/pc_car_addon_image.h). */
struct Picture {
    const wchar_t *file;
    const char *shown;
    int showW, showH;
    int texW, texH;
};
constexpr Picture kRegionPictures[] = {{L"flag.png", "flag", 40, 32, 80, 64}, {L"name.png", "name", 56, 32, 112, 64}};
constexpr Picture kMakerPictures[] = {{L"emblem.png", "emblem", 51, 27, 51, 27},
                                      {L"logo.png", "logo", 475, 190, 500, 200},
                                      {L"backdrop.png", "backdrop", 640, 448, 640, 448}};
constexpr Picture kSubtunerPictures[] = {{L"logo.png", "logo", 300, 100, 320, 100}};
enum { kRegionFlag = 0, kRegionName = 1 };
enum { kMakerEmblem = 0, kMakerLogo = 1, kMakerBackdrop = 2 };
enum { kSubtunerLogo = 0 };

inline const Picture *pictures_of(int kind, int *count)
{
    switch (kind) {
    case kRegion:
        *count = (int)(sizeof(kRegionPictures) / sizeof(kRegionPictures[0]));
        return kRegionPictures;
    case kMaker:
        *count = (int)(sizeof(kMakerPictures) / sizeof(kMakerPictures[0]));
        return kMakerPictures;
    default:
        *count = (int)(sizeof(kSubtunerPictures) / sizeof(kSubtunerPictures[0]));
        return kSubtunerPictures;
    }
}

/* A sub-tuner's brand number (CAR.Brand of the cars that name it): the
 * game's brand names end at 52 (T486; the GT3 Concept data's cars go a few
 * past), CAR.Brand is 16 bits. */
constexpr int kBrandFirst = 1000;
/* An id's longest: the pages' names hold 63 characters, the longest made of
 * one "cd/cd_dealer_<id>_car". */
constexpr size_t kIdLength = 24;

/* The game's regions: their pages' code ("cd/cd_<code>") and the names a
 * dealer's Region may give them (norm()'s form). */
struct StockRegion {
    const char *code;
    const char *names;                      /* '|' between */
    const char *shown;
};
constexpr StockRegion kStockRegions[] = {
    {"jpn", "jpn|japan|jp|nippon", "Japan"},
    {"usa", "usa|us|unitedstates|unitedstatesofamerica|america", "USA"},
    {"ger", "ger|germany|de|deutschland", "Germany"},
    {"frc", "frc|fra|france|fr", "France"},
    {"itl", "itl|ita|italy|it|italia", "Italy"},
    {"eng", "eng|uk|unitedkingdom|england|britain|greatbritain|gb", "UK"},
    {"bel", "bel|belgium|be", "Belgium"},
    {"aus", "aus|australia|au", "Australia"}};
constexpr int kStockRegionCount = (int)(sizeof(kStockRegions) / sizeof(kStockRegions[0]));

/* PC (2026-12-07, ROADMAP 128; user: "the addon.txt override is not able to
 * use an existing sub-tuner like STI or mugen"): the game's own brands, which
 * a car add-on's Tuner may name when no sub-tuner add-on has the name - T486's
 * g_002EFFD8 (game/data/T486_maker_names.cpp; CarEquipments::getBrandName,
 * indexed by CAR.Brand): the makers and the tuners mines, mugen, nismo,
 * spoon, toms, trd.  The tune shop's logo of a brand is the item of its name
 * in its page's layer "hidden" (T036 make_tuner_logo); the discs' (their
 * gt_mode201.pmb, US, EU and JP data, read 2026-12-07) have every tuner's but
 * trd's (no car of the discs has brand 46: the TRD Celica's is toyota's) and
 * none of polyphony; the US and JP ones none of infiniti, lexus, mercury,
 * plymoth, rover, vector, venturi either.  GT3 has no STI brand: its Impreza
 * STi cars' is subaru's.
 * noLogo: what the log says of a brand without a logo (nullptr: it has one). */
struct GameBrand {
    const char *name;                       /* as the game spells it (its logo item's name) */
    const char *noLogo;
};
constexpr const char *kNoLogoUsJp = "the US and JP discs' tune shop has no logo of it (the EU disc's has)";
constexpr const char *kNoLogoAny = "no disc's tune shop has a logo of it (a sub-tuner add-on of that name gives one)";
constexpr GameBrand kGameBrands[] = {
    {"acura", nullptr},       {"alfaromeo", nullptr},   {"astonmartin", nullptr}, {"audi", nullptr},
    {"bmw", nullptr},         {"chevrolet", nullptr},   {"chrysler", nullptr},    {"citroen", nullptr},
    {"daihatsu", nullptr},    {"dodge", nullptr},       {"fiat", nullptr},        {"ford", nullptr},
    {"gillet", nullptr},      {"honda", nullptr},       {"infiniti", kNoLogoUsJp}, {"jaguar", nullptr},
    {"lancia", nullptr},      {"lexus", kNoLogoUsJp},   {"lister", nullptr},      {"lotus", nullptr},
    {"mazda", nullptr},       {"mercedes", nullptr},    {"mercury", kNoLogoUsJp}, {"mg_mini", nullptr},
    {"mines", nullptr},       {"mitsubishi", nullptr},  {"mugen", nullptr},       {"nismo", nullptr},
    {"nissan", nullptr},      {"opel", nullptr},        {"pagani", nullptr},      {"panoz", nullptr},
    {"peugeot", nullptr},     {"plymoth", kNoLogoUsJp}, {"polyphony", kNoLogoAny}, {"renault", nullptr},
    {"rover", kNoLogoUsJp},   {"ruf", nullptr},         {"shelby", nullptr},      {"spoon", nullptr},
    {"subaru", nullptr},      {"suzuki", nullptr},      {"tickford", nullptr},    {"tommykaira", nullptr},
    {"toms", nullptr},        {"toyota", nullptr},      {"trd", kNoLogoAny},      {"tvr", nullptr},
    {"vauxhall", nullptr},    {"vector", kNoLogoUsJp},  {"venturi", kNoLogoUsJp}, {"volkswagen", nullptr}};
constexpr int kGameBrandCount = (int)(sizeof(kGameBrands) / sizeof(kGameBrands[0]));
static_assert(kGameBrandCount == 52, "T486 g_002EFFD8 has 52 names");

/* A dealer's text in a language. */
struct Text {
    std::string lang;                       /* "": description.txt; else the language's code, upper case ("FR") */
    std::string utf8;
};

struct Folder {
    int kind = kRegion;
    std::wstring folder;                    /* the folder's name */
    std::wstring path;                      /* its Windows path, no '\' at its end */
    bool on = true;                         /* not switched off in [DealerAddons] */
    std::string id;                         /* a..z, 0..9, '_': its pages' and records' names */
    std::string name;                       /* addon.txt's Name, else the folder's name (UTF-8) */
    bool named = false;                     /* the name is addon.txt's */
    std::string region;                     /* a maker's addon.txt Region, as written */
    std::vector<std::wstring> pictures;     /* pictures_of(kind)'s files ("": not there) */
    std::vector<Text> texts;                /* a maker's description.txt, description_<LANG>.txt */
    int brand = 0;                          /* a sub-tuner's brand number */
    /* where a maker is (resolve()): a game region's code, else an add-on
     * region (its index in the list), else neither */
    std::string stockRegion;
    int addonRegion = -1;
    int sameAs = -1;                        /* the list's earlier folder of its kind and name: left out */
    std::vector<std::string> problems;
};

/* ---- names ---------------------------------------------------------------------------- */

inline std::string utf8_of(const std::wstring &w)
{
    if (w.empty())
        return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

/* A name as names are matched: its letters and digits, lower case, a Latin
 * letter with an accent its plain letter ("Citroën": "citroen"). */
inline std::string norm(const std::string &utf8)
{
    /* U+00C0 .. U+00FF: the plain letter (0: none) */
    static const char kLatin1[] = "aaaaaaaceeeeiiiidnooooo\0ouuuuyts" "aaaaaaaceeeeiiiidnooooo\0ouuuuyty";
    std::string out;
    for (size_t i = 0; i < utf8.size();) {
        const unsigned char c = (unsigned char)utf8[i];
        uint32_t cp = c;
        size_t len = 1;
        if (c >= 0xC0 && c < 0xE0 && i + 1 < utf8.size()) {
            cp = ((c & 0x1Fu) << 6) | ((unsigned char)utf8[i + 1] & 0x3Fu);
            len = 2;
        } else if (c >= 0xE0 && c < 0xF0) {
            cp = 0xFFFF;
            len = 3;
        } else if (c >= 0xF0) {
            cp = 0xFFFF;
            len = 4;
        }
        i += len;
        if (cp >= 'A' && cp <= 'Z')
            out += (char)(cp - 'A' + 'a');
        else if ((cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9'))
            out += (char)cp;
        else if (cp == 0xDF)
            out += "ss";
        else if (cp == 0xC6 || cp == 0xE6)
            out += "ae";
        else if (cp >= 0xC0 && cp <= 0xFF && kLatin1[cp - 0xC0] != '\0')
            out += kLatin1[cp - 0xC0];
    }
    return out;
}

inline bool same_name(const std::string &a, const std::string &b)
{
    const std::string na = norm(a);
    return !na.empty() && na == norm(b);
}

/* The game's region a dealer's Region names: its code ("jpn"); nullptr none. */
inline const StockRegion *stock_region(const std::string &value)
{
    const std::string n = norm(value);
    if (n.empty())
        return nullptr;
    for (const StockRegion &r : kStockRegions) {
        const char *at = r.names;
        while (*at != '\0') {
            const char *end = strchr(at, '|');
            const size_t len = end != nullptr ? (size_t)(end - at) : strlen(at);
            if (n.size() == len && memcmp(n.data(), at, len) == 0)
                return &r;
            if (end == nullptr)
                break;
            at = end + 1;
        }
    }
    return nullptr;
}

/* PC (2026-12-07, ROADMAP 128): the game's brand a car's Tuner names
 * (kGameBrands, by norm(): "Mugen", "MUGEN", "Mine's", "Tom's", "Alfa Romeo";
 * a few names the list shortens, as a Dealer's: "Mercedes-Benz", "Plymouth");
 * its index, the brand's number (CAR.Brand); -1: none. */
inline int game_brand(const std::string &value)
{
    static const char *const kShort[][2] = {{"mercedesbenz", "mercedes"}, {"polyphonydigital", "polyphony"},
                                            {"vw", "volkswagen"},         {"mg", "mgmini"},
                                            {"mini", "mgmini"},           {"plymouth", "plymoth"}};
    std::string n = norm(value);
    for (const auto &s : kShort)
        if (n == s[0])
            n = s[1];
    if (n.empty())
        return -1;
    for (int i = 0; i < kGameBrandCount; i++)
        if (norm(kGameBrands[i].name) == n)
            return i;
    return -1;
}

/* A folder's id by its name ("Lamborghini Automobili": lamborghini_automobili;
 * `coded': the name's code at its end, for two names of one id). */
inline std::string id_of(const std::wstring &name, bool coded = false)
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
        s = "addon";
    if (s.size() > kIdLength || coded) {
        if (s.size() > kIdLength - 7)
            s.resize(kIdLength - 7);
        while (!s.empty() && s.back() == '_')
            s.pop_back();
        s += "_" + car_addon_files::name_code(name);
    }
    return s;
}

/* ---- a folder read -------------------------------------------------------------------- */

inline std::string trim(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ')
        a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ')
        b--;
    return s.substr(a, b - a);
}

/* The value of `key' in the "Key: value" (or "Key = value") lines of a text
 * ('#' and ';' comments; the last line of the key); false: none. */
inline bool setting(const std::string &text, const char *key, std::string *value)
{
    bool found = false;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = trim(text.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line[0] == '#' || line[0] == ';')
            continue;
        const size_t sep = line.find_first_of(":=");
        if (sep == std::string::npos || _stricmp(trim(line.substr(0, sep)).c_str(), key) != 0)
            continue;
        *value = trim(line.substr(sep + 1));
        found = true;
    }
    return found;
}

/* A car add-on's addon.txt setting (its "{id}" filled): its Dealer, its
 * Tuner ("": none).  For the launcher's page. */
inline std::string car_setting(const std::wstring &carFolder, const std::string &carId, const char *key)
{
    std::string text, value;
    if (car_addon_files::read_text(carFolder + L"\\addon.txt", &text))
        setting(car_addon_files::fill_id(text, carId), key, &value);
    return value;
}

inline bool is_file(const std::wstring &path)
{
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* description.txt and description_<LANG>.txt of a folder. */
inline void read_texts(Folder *f)
{
    std::string text;
    if (car_addon_files::read_text(f->path + L"\\description.txt", &text)) {
        Text t;
        t.utf8 = text;
        f->texts.push_back(std::move(t));
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((f->path + L"\\description_*.txt").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        const std::wstring file = fd.cFileName;         /* description_<LANG>.txt */
        if (file.size() <= 16)
            continue;
        Text t;
        t.lang = utf8_of(file.substr(12, file.size() - 16));
        for (char &c : t.lang)
            c = (char)toupper((unsigned char)c);
        if (car_addon_files::read_text(f->path + L"\\" + file, &t.utf8))
            f->texts.push_back(std::move(t));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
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
    for (Folder &f : out)
        f.id = id_of(f.folder);
    for (Folder &f : out) {
        bool shared = false;
        for (const Folder &o : out)
            shared = shared || (&o != &f && id_of(o.folder) == id_of(f.folder));
        if (shared)
            f.id = id_of(f.folder, true);
    }
    for (Folder &f : out) {
        std::string text, value;
        if (car_addon_files::read_text(f.path + L"\\addon.txt", &text)) {
            if (setting(text, "Name", &value) && !norm(value).empty()) {
                f.name = value;
                f.named = true;
            } else if (!value.empty()) {
                f.problems.push_back("addon.txt's Name \"" + value + "\" has no letter or digit: the folder's name is used");
            }
            if (kind == kMaker && setting(text, "Region", &value))
                f.region = value;
        }
        if (f.name.empty())
            f.name = utf8_of(f.folder);
        int count = 0;
        const Picture *pics = pictures_of(kind, &count);
        for (int i = 0; i < count; i++) {
            const std::wstring p = f.path + L"\\" + pics[i].file;
            f.pictures.push_back(is_file(p) ? p : std::wstring());
        }
        if (kind == kMaker)
            read_texts(&f);
    }
    return out;
}

/* Every dealer add-on folder beside the settings file `ini' (the engine's,
 * UTF-16): the regions, then the makers, then the sub-tuners, each kind in
 * its names' order; on or off; each maker's region found (resolve) and
 * each sub-tuner's brand number given (in the names' order, on or off: a
 * number stays its folder's while others are switched). */
inline std::vector<Folder> folders(const std::wstring &ini)
{
    /* PC (2026-12-09): beside [Addons] Folder when the engine names one
     * (platform/addon_folders.h, through car_addon_files.h) */
    const std::wstring dir = addon_folders::base(ini) + kFolder + L"\\";
    std::vector<Folder> out;
    for (int k = 0; k < kKinds; k++) {
        std::vector<Folder> some = kind_folders(dir, k, ini);
        out.insert(out.end(), some.begin(), some.end());
    }
    int brand = kBrandFirst;
    for (Folder &f : out)
        if (f.kind == kSubtuner)
            f.brand = brand++;
    /* a name twice in a kind: the second (of those on) left out */
    for (size_t i = 0; i < out.size(); i++) {
        Folder &f = out[i];
        if (!f.on)
            continue;
        for (size_t k = 0; k < i && f.sameAs < 0; k++)
            if (out[k].kind == f.kind && out[k].on && out[k].sameAs < 0 && same_name(out[k].name, f.name)) {
                f.sameAs = (int)k;
                f.problems.push_back("left out: " + utf8_of(out[k].folder) + " has the name \"" + out[k].name +
                                     "\" too");
            }
    }
    /* the makers' regions: a game region, else an add-on region by its name */
    for (Folder &f : out) {
        if (f.kind != kMaker)
            continue;
        if (f.region.empty()) {
            f.problems.push_back("addon.txt names no Region (Japan, USA, Germany, France, Italy, UK, Belgium, "
                                 "Australia or an add-on region's Name): not shown");
            continue;
        }
        for (size_t k = 0; k < out.size() && f.addonRegion < 0; k++)
            if (out[k].kind == kRegion && out[k].sameAs < 0 && same_name(out[k].name, f.region))
                f.addonRegion = (int)k;
        if (f.addonRegion >= 0) {
            if (!out[(size_t)f.addonRegion].on)
                f.problems.push_back("its region " + out[(size_t)f.addonRegion].name + " is switched off: not shown");
            continue;
        }
        if (const StockRegion *r = stock_region(f.region)) {
            f.stockRegion = r->code;
            continue;
        }
        f.problems.push_back("addon.txt's Region \"" + f.region + "\" is no region (Japan, USA, Germany, France, "
                             "Italy, UK, Belgium, Australia or an add-on region's Name): not shown");
    }
    return out;
}

/* A maker is shown (if any add-on car names it): on, not left out, its
 * region found and on. */
inline bool placed(const std::vector<Folder> &all, const Folder &f)
{
    if (f.kind != kMaker || !f.on || f.sameAs >= 0)
        return false;
    if (!f.stockRegion.empty())
        return true;
    return f.addonRegion >= 0 && all[(size_t)f.addonRegion].on && all[(size_t)f.addonRegion].sameAs < 0;
}

} // namespace dealer_addon_files
