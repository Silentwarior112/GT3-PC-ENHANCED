/* car_addon_files.h - PC (2026-12-04, ROADMAP 120): the add-on cars' folders
 * and their model files, listed (platform/car_addons.h has the whole of an
 * add-on).  Its own header, with the code in it, for platform/host_file.cpp:
 * the tools and test programs that compile that file alone need nothing more
 * than this for it (no modscript, no database). */
#pragma once

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "platform/addon_folders.h"         /* PC (2026-12-09): [Addons] Folder */

namespace car_addon_files {

/* beside the engine's settings (gt3pc_engine.ini), or (PC 2026-12-09) in the
 * folder its [Addons] Folder names (platform/addon_folders.h) */
constexpr const wchar_t *kFolder = L"car_addons";
constexpr const wchar_t *kIniSection = L"CarAddons";   /* <folder>=off: left out */
/* PC (2026-12-05, ROADMAP 121): an environment variable naming one folder
 * that is on whatever [CarAddons] says (folders() below). */
constexpr const wchar_t *kForcedOnEnv = L"GT3PC_CAR_ADDON_ON";

/* An add-on's model folders, and the data folder's folders their files are
 * read as.  PC (2026-12-06; user: "Wheel support for addon cars. The celica
 * addon car now has wheel models, use that layout"): wheel_race\ and
 * wheel_menu\ - its car's own wheel as the discs keep every car's, a file
 * named as its model in wheel\ and menu\wheel\ beside the wheel part of the
 * model files (the same wheel: a disc car's wheel\<model> is its cars\day
 * file's wheel part, menu\wheel\<model> its menu\cars file's).  GT mode's
 * car pages read menu\wheel\<model> for a car on its own wheels (the
 * dealer's car page and buy screen, the garage, the car wash, the wheel
 * shop; a garage car in the arcade: T036 make_car_render, GarageCar::
 * getWheelModelName, T212 Car::setWheel), wheel\<model> with [Debug]
 * MenuRaceModel; a race and the arcade's own cars draw the model file's
 * own wheel part.  Optional both (complete). */
constexpr struct {
    const wchar_t *folder;
    const char *shown;
    const char *data;
} kModelFolders[] = {{L"day", "day", "cars\\day"},
                     {L"eve", "eve", "cars\\eve"},
                     {L"night", "night", "cars\\night"},
                     {L"menu", "menu", "menu\\cars"},
                     {L"wheel_race", "wheel_race", "wheel"},
                     {L"wheel_menu", "wheel_menu", "menu\\wheel"}};
/* kModelFolders' wheel folders (the others: the model files) */
constexpr int kFirstWheelFolder = 4;
inline bool is_wheel_folder(int kind)
{
    return kind >= kFirstWheelFolder;
}

/* PC (2026-12-07, ROADMAP 127; user, queued 2026-12-05: "Engine sound files
 * inside the add-on folder", the folders laid out in the Celica add-on): an
 * add-on car's own engine sound - the game's own sound banks (ENGN), a file
 * a folder as the discs keep every car's: sound\engine\ (the engine) and
 * sound\normal0 .. normal3, sound\turbo0 .. turbo3 (the exhaust: by the
 * muffler's kind, stock .. racing, of a car without / with a turbo: T482
 * CarEquipments::getExhaustSoundKind), each a file named {id}.  A race
 * reads a car's as sound/<folder>/%05d of its ENGINE row's SoundNum (T176
 * CarSound::load), so a folder with its own sound gets a number of its own
 * (kSoundFirst on, in folders()'s order: Folder::sound), its files are read
 * as that number's of the data folder (platform/host_file.cpp), and the
 * ENGINE rows its modscript adds take that number as their SoundNum
 * (platform/car_addons.cpp).  The discs' numbers end at 40003 (GT3), 50000
 * (GT3 Concept); SoundNum is 16 bits. */
constexpr struct {
    const wchar_t *folder;
    const char *shown;
    const char *data;
} kSoundFolders[] = {{L"sound\\engine", "engine", "sound\\engine"},    {L"sound\\normal0", "normal0", "sound\\normal0"},
                     {L"sound\\normal1", "normal1", "sound\\normal1"}, {L"sound\\normal2", "normal2", "sound\\normal2"},
                     {L"sound\\normal3", "normal3", "sound\\normal3"}, {L"sound\\turbo0", "turbo0", "sound\\turbo0"},
                     {L"sound\\turbo1", "turbo1", "sound\\turbo1"},    {L"sound\\turbo2", "turbo2", "sound\\turbo2"},
                     {L"sound\\turbo3", "turbo3", "sound\\turbo3"}};
constexpr int kSoundKinds = (int)(sizeof(kSoundFolders) / sizeof(kSoundFolders[0]));
constexpr int kSoundFirst = 60000, kSoundLast = 65535;

/* PC (2026-12-06, ROADMAP 122; the user: "There are now 2 copies of the
 * celica addon, only difference is the folder name. Invent the system to
 * handle such duplicates, and modify the addons as needed to accomodate" -
 * each folder its own car, the user's choice): a folder's id.  "{id}" in its
 * modscript.txt, its addon.txt and its model files' names stands for it, so
 * an add-on whose labels and model are written with it is a car of its own
 * in every folder it is copied to: `+ CAR {id}`, `+ BRAKE br_{id}_a`,
 * `Model = {id}`, `day\{id}`.  The id is "addon_" and the folder's name in
 * lower case, each run of other characters than a..z and 0..9 one '_'
 * ("Celica 2000 GT-Four '86": addon_celica_2000_gt_four_86); a longer one
 * than kIdLength is cut and given a code of its name, and two folders whose
 * names make the same id (they differ in signs only) both get one
 * (folders()).  Without "{id}" an add-on's labels are what it writes:
 * folders that add the same car are one car, the first of them switched on
 * is read, the others are left out (Folder::sameAs). */
constexpr const char *kIdToken = "{id}";
constexpr const char *kIdPrefix = "addon_";
/* the longest id: a car's label is 57 characters at the most (the menus'
 * record "<label>_price" in 63) and a model's path 0x40 bytes
 * ("menu/cars/<model>", T061 car_get_load_car) */
constexpr size_t kIdLength = 48;

struct Folder {
    std::wstring name;              /* the folder's name */
    std::wstring path;              /* its Windows path, no '\' at its end */
    bool on = true;                 /* not switched off in [CarAddons] */
    /* PC (2026-12-06, ROADMAP 122) */
    std::string id;                 /* "{id}" in its files */
    std::string car;                /* the car it adds: addon.txt's Car, else its modscript's first "+ CAR" row
                                       ("{id}" filled); "" none found */
    std::wstring sameAs;            /* on, but a folder before it that is on adds the same car: left out (its
                                       name); "" no */
    /* PC (2026-12-07, ROADMAP 127) */
    int sound = 0;                  /* its own sound's number (sounds(): its engine file and an exhaust file);
                                       0 none */
};

/* A text's "{id}" (in any case) as `id'. */
inline std::string fill_id(const std::string &text, const std::string &id)
{
    std::string out;
    size_t at = 0;
    for (;;) {
        size_t hit = std::string::npos;
        for (size_t i = at; i + 4 <= text.size(); i++)
            if (text[i] == '{' && _strnicmp(text.c_str() + i, kIdToken, 4) == 0) {
                hit = i;
                break;
            }
        if (hit == std::string::npos) {
            out.append(text, at, std::string::npos);
            return out;
        }
        out.append(text, at, hit - at);
        out += id;
        at = hit + 4;
    }
}

/* The code of a folder's name (its case aside): six hex digits. */
inline std::string name_code(const std::wstring &name)
{
    uint32_t h = 2166136261u;
    for (wchar_t c : name) {
        const wchar_t l = (c >= L'A' && c <= L'Z') ? (wchar_t)(c - L'A' + L'a') : c;
        h = (h ^ (uint32_t)(l & 0xFF)) * 16777619u;
        h = (h ^ (uint32_t)(l >> 8)) * 16777619u;
    }
    char b[8];
    snprintf(b, sizeof(b), "%06x", (unsigned)(h & 0xFFFFFFu));
    return b;
}

/* A folder's id by its name alone (folders() makes two of one id unlike:
 * `coded', the name's code at its end). */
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
        s = "car";
    std::string id = std::string(kIdPrefix) + s;
    if (id.size() > kIdLength || coded) {
        if (id.size() > kIdLength - 7)
            id.resize(kIdLength - 7);
        while (!id.empty() && id.back() == '_')
            id.pop_back();
        id += "_" + name_code(name);
    }
    return id;
}

/* A file's bytes (a UTF-8 text's: its byte order mark left out); false: not
 * there. */
inline bool read_text(const std::wstring &path, std::string *out)
{
    out->clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                           nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    char b[65536];
    DWORD got = 0;
    while (ReadFile(f, b, sizeof(b), &got, nullptr) && got > 0)
        out->append(b, got);
    CloseHandle(f);
    if (out->size() >= 3 && memcmp(out->data(), "\xEF\xBB\xBF", 3) == 0)
        out->erase(0, 3);
    return true;
}

/* The car the folder at `path' adds ("{id}" as `id'): addon.txt's Car, else
 * the first "+ CAR <label>" line of its modscript.txt (as modscript::parse
 * reads one: '+', the table, the row); "" none. */
inline std::string car_of(const std::wstring &path, const std::string &id)
{
    const auto each_line = [](const std::string &text, auto &&fn) {
        size_t at = 0;
        while (at < text.size()) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(at, end - at);
            at = end + 1;
            const size_t a = line.find_first_not_of(" \t\r");
            const size_t b = line.find_last_not_of(" \t\r");
            if (a == std::string::npos)
                continue;
            if (fn(line.substr(a, b - a + 1)))
                return;
        }
    };
    std::string text, car;
    if (read_text(path + L"\\addon.txt", &text))
        each_line(fill_id(text, id), [&](const std::string &l) {
            if (l[0] == '#' || l[0] == ';')
                return false;
            const size_t sep = l.find_first_of(":=");
            if (sep == std::string::npos)
                return false;
            std::string key = l.substr(0, sep), value = l.substr(sep + 1);
            key.erase(key.find_last_not_of(" \t") + 1);
            const size_t v = value.find_first_not_of(" \t");
            value = v == std::string::npos ? std::string() : value.substr(v);
            if (_stricmp(key.c_str(), "Car") == 0)
                car = value;
            return false;
        });
    if (!car.empty() || !read_text(path + L"\\modscript.txt", &text))
        return car;
    each_line(fill_id(text, id), [&](const std::string &l) {
        if (l[0] != '+')
            return false;
        std::vector<std::string> w;
        size_t at = 1;
        while (at < l.size()) {
            const size_t a = l.find_first_not_of(" \t", at);
            if (a == std::string::npos)
                break;
            const size_t b = l.find_first_of(" \t", a);
            w.push_back(l.substr(a, b == std::string::npos ? std::string::npos : b - a));
            at = b == std::string::npos ? l.size() : b;
        }
        if (w.size() == 2 && _stricmp(w[0].c_str(), "CAR") == 0) {
            car = w[1];
            return true;
        }
        return false;
    });
    return car;
}

/* A model file of an add-on. */
struct Model {
    std::wstring full;              /* its Windows path */
    std::string rel;                /* its path in the data folder ("cars\day\x") */
    uint32_t size = 0;
    int kind = 0;                   /* its folder: kModelFolders' index */
    bool standIn = false;           /* the day file, listed where the eve / night file is missing (complete) */
};

inline std::vector<Model> models(const std::wstring &path, const std::string &id, int *unnamed = nullptr);
inline bool complete(std::vector<Model> *models, std::string *missing = nullptr,
                     std::vector<std::string> *unused = nullptr);

/* PC (2026-12-07, ROADMAP 127): a sound file of an add-on, as the data
 * folder's file of its number. */
struct Sound {
    std::wstring full;              /* its Windows path */
    std::string rel;                /* its path in the data folder ("sound\normal0\60000") */
    uint32_t size = 0;
    int kind = 0;                   /* its folder: kSoundFolders' index */
    int from = -1;                  /* -1: the folder's own file; else the kind whose file stands in for it */
};

inline bool sounds(const std::wstring &path, const std::string &id, int number, std::vector<Sound> *out,
                   std::string *why = nullptr, std::vector<std::string> *unused = nullptr);

/* The add-on folders beside the settings file `ini' (the engine's: paths.h
 * engine_ini_path, in UTF-16), in their names' order, each with its id, its
 * car and (PC 2026-12-06, ROADMAP 122) its sameAs: of the folders that are
 * on, have their model files (complete()) and add one car, all but the first
 * - their modscripts would write the one car's rows over and over, each
 * dealer would sell it once more, their model files would be one name. */
inline std::vector<Folder> folders(const std::wstring &ini)
{
    /* PC (2026-12-09): beside [Addons] Folder when the engine names one
     * (platform/addon_folders.h) */
    const std::wstring dir = addon_folders::base(ini) + kFolder + L"\\";
    std::vector<Folder> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    do {
        const std::wstring name = fd.cFileName;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name == L"." || name == L".." ||
            (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)))
            continue;
        Folder f;
        f.name = name;
        f.path = dir + name;
        wchar_t v[16] = L"";
        GetPrivateProfileStringW(kIniSection, name.c_str(), L"on", v, 16, ini.c_str());
        f.on = !(_wcsicmp(v, L"off") == 0 || wcscmp(v, L"0") == 0);
        /* PC (2026-12-05, ROADMAP 121): the launcher's car picture maker
         * (src/main/car_picture_run.h) draws the car of an add-on that is
         * switched off too: the game it starts for that has the folder's
         * name in its environment, and takes it as on */
        if (!f.on) {
            wchar_t asked[MAX_PATH];
            const DWORD n = GetEnvironmentVariableW(kForcedOnEnv, asked, MAX_PATH);
            if (n > 0 && n < MAX_PATH && _wcsicmp(asked, name.c_str()) == 0)
                f.on = true;
        }
        out.push_back(std::move(f));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(),
              [](const Folder &a, const Folder &b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; });
    /* PC (2026-12-06, ROADMAP 122): the ids; names that make one id (they
     * differ in signs or case only: "GT-R" and "GT R") each its name's code */
    for (Folder &f : out)
        f.id = id_of(f.name);
    for (Folder &f : out) {
        bool shared = false;
        for (const Folder &o : out)
            shared = shared || (&o != &f && _stricmp(id_of(o.name).c_str(), id_of(f.name).c_str()) == 0);
        if (shared)
            f.id = id_of(f.name, true);
    }
    for (size_t i = 0; i < out.size(); i++) {
        Folder &f = out[i];
        f.car = car_of(f.path, f.id);
        std::vector<Model> files = models(f.path, f.id, nullptr);
        if (!f.on || f.car.empty() || !complete(&files, nullptr))
            continue;
        for (size_t k = 0; k < i && f.sameAs.empty(); k++) {
            const Folder &o = out[k];
            if (!o.on || !o.sameAs.empty() || _stricmp(o.car.c_str(), f.car.c_str()) != 0)
                continue;
            std::vector<Model> theirs = models(o.path, o.id, nullptr);
            if (complete(&theirs, nullptr))
                f.sameAs = o.name;
        }
    }
    /* PC (2026-12-07, ROADMAP 127): the sound numbers - every folder with a
     * sound of its own, on or off (a number stays its folder's while others
     * are switched), in the names' order */
    int next = kSoundFirst;
    for (Folder &f : out) {
        std::vector<Sound> s;
        if (next <= kSoundLast && sounds(f.path, f.id, 0, &s))
            f.sound = next++;
    }
    return out;
}

/* The model files of the add-on folder `path' (its id `id'): the files
 * directly in its day\, eve\, night\ and menu\ (and, PC 2026-12-06, its
 * wheel_race\ and wheel_menu\), a "{id}" in their names
 * read as the id (PC 2026-12-06, ROADMAP 122).  *unnamed (if given) counts
 * the files left out because the ANSI code page - the game's paths - cannot
 * spell their names. */
inline std::vector<Model> models(const std::wstring &path, const std::string &id, int *unnamed)
{
    std::vector<Model> out;
    if (unnamed != nullptr)
        *unnamed = 0;
    for (int k = 0; k < (int)(sizeof(kModelFolders) / sizeof(kModelFolders[0])); k++) {
        const std::wstring dir = path + L"\\" + kModelFolders[k].folder;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        do {
            if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))
                continue;
            const std::wstring wname = fd.cFileName;
            char name[MAX_PATH * 2];
            BOOL lossy = FALSE;
            const int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wname.c_str(), (int)wname.size(), name,
                                              (int)sizeof(name), nullptr, &lossy);
            if (n <= 0 || lossy) {
                if (unnamed != nullptr)
                    (*unnamed)++;
                continue;
            }
            Model m;
            m.full = dir + L"\\" + wname;
            m.rel = std::string(kModelFolders[k].data) + "\\" + fill_id(std::string(name, (size_t)n), id);
            m.size = fd.nFileSizeHigh ? 0xFFFFFFFFu : fd.nFileSizeLow;
            m.kind = k;
            out.push_back(std::move(m));
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return out;
}

/* An add-on's model files (models()'s), checked and completed.  A model is a
 * file name of the four folders: a race reads cars/day, cars/eve or
 * cars/night/<name> by the course's light, the menus read menu/cars/<name> -
 * and the game waits for ever for a file that is not there
 * (engine/io/file_missing.h: a disc never lacked one).  The list of the
 * models a race knows is the cars/day folder's (T446 car_list_load), so a
 * model without its day file is none.  So:
 *   - a model without its day or its menu file: false, the add-on is left
 *     out as a whole, as one switched off (*missing, if given, names the
 *     file: "menu\zz0001");
 *   - a model without its eve or its night file: its day file is listed in
 *     that place too (a Model added to *models, standIn set) - the car as
 *     the day shows it, in the evening and at night.
 * An add-on without any model file is complete: its car shows a model the
 * game has.
 * PC (2026-12-06): the wheel files (wheel_race\, wheel_menu\) are its
 * models' own wheels - optional, none stands in for another (a car without
 * one shows its model file's wheel: T212 Car::setWheel); a wheel file not
 * named as one of its models is taken out of *models, its name ("wheel_menu
 * \x") in *unused if given (it would be read in place of the data folder's
 * file of that name: another car's wheel, a wheel the shop sells). */
inline bool complete(std::vector<Model> *models, std::string *missing, std::vector<std::string> *unused)
{
    constexpr int kDay = 0, kMenu = 3;      /* (kModelFolders' indices) */
    const int kinds = (int)(sizeof(kModelFolders) / sizeof(kModelFolders[0]));
    const auto name_of = [](const Model &m) { return m.rel.substr(m.rel.find_last_of('\\') + 1); };
    const auto find = [&](const std::string &name, int kind) -> const Model * {
        for (const Model &m : *models)
            if (m.kind == kind && _stricmp(name_of(m).c_str(), name.c_str()) == 0)
                return &m;
        return nullptr;
    };
    if (missing != nullptr)
        missing->clear();
    if (unused != nullptr)
        unused->clear();
    std::vector<Model> added;
    for (size_t i = 0; i < models->size(); i++) {
        if (is_wheel_folder((*models)[i].kind))
            continue;                       /* (PC 2026-12-06: a wheel is no model; below) */
        const std::string name = name_of((*models)[i]);
        bool first = true;                  /* (a name once: at its first file) */
        for (size_t k = 0; k < i && first; k++)
            first = is_wheel_folder((*models)[k].kind) || _stricmp(name_of((*models)[k]).c_str(), name.c_str()) != 0;
        if (!first)
            continue;
        for (const int k : {kDay, kMenu})
            if (find(name, k) == nullptr) {
                if (missing != nullptr)
                    *missing = std::string(kModelFolders[k].shown) + "\\" + name;
                return false;
            }
        const Model *day = find(name, kDay);
        for (int k = 0; k < kinds && !is_wheel_folder(k); k++) {
            if (k == kDay || k == kMenu || find(name, k) != nullptr)
                continue;
            Model s = *day;
            s.rel = std::string(kModelFolders[k].data) + "\\" + name_of(*day);
            s.kind = k;
            s.standIn = true;
            added.push_back(std::move(s));
        }
    }
    /* PC (2026-12-06): a wheel file of no model of its own, out */
    for (size_t i = 0; i < models->size();) {
        const Model &m = (*models)[i];
        if (is_wheel_folder(m.kind) && find(name_of(m), kDay) == nullptr) {
            if (unused != nullptr)
                unused->push_back(std::string(kModelFolders[m.kind].shown) + "\\" + name_of(m));
            models->erase(models->begin() + (std::ptrdiff_t)i);
            continue;
        }
        i++;
    }
    models->insert(models->end(), added.begin(), added.end());
    return true;
}

/* PC (2026-12-07, ROADMAP 127): a file the game takes as a car's sound bank
 * (T468 sound_bank_sizes, T176 CarSound::load): "ENGN", its header's bytes
 * and its samples' within the file. */
inline bool engine_bank(const std::wstring &full, uint32_t size)
{
    if (size < 0x20)
        return false;
    HANDLE f = CreateFileW(full.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                           nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    unsigned char b[0x20];
    DWORD got = 0;
    const bool read = ReadFile(f, b, sizeof(b), &got, nullptr) && got == sizeof(b);
    CloseHandle(f);
    if (!read || memcmp(b, "ENGN", 4) != 0)
        return false;
    int32_t head = 0, samples = 0;
    memcpy(&head, b + 0x08, 4);
    memcpy(&samples, b + 0x10, 4);
    return head >= 0x20 && (uint32_t)head <= size && samples >= 0 && (uint32_t)samples <= size;
}

/* The sound files of the add-on folder `path' (its id `id') into *out, each
 * as the data folder's file of the sound `number' ("sound\engine\60000"):
 * the file named {id} (or the id spelled out) in each of kSoundFolders.  A
 * car's sound is its engine file and the exhaust file of its muffler, so:
 *   - no file in any of them: false, *why "" - the car sounds as its
 *     modscript's SoundNum says (a disc car's sound);
 *   - no engine file, or no exhaust file at all: false, *why says which;
 *   - an exhaust file missing: the nearest one stands in (a Sound with
 *     `from' its kind) - the same family's (normal / turbo) nearest muffler,
 *     else the other family's same muffler, else its nearest - so every
 *     muffler of the car has a sound (a missing file would be silence).
 * A file of another name, or one that is no engine sound bank (ENGN), is
 * not read: its name in *unused ("sound\normal0\x"), with "(no ENGN sound
 * bank)" after a bad one. */
inline bool sounds(const std::wstring &path, const std::string &id, int number, std::vector<Sound> *out,
                   std::string *why, std::vector<std::string> *unused)
{
    out->clear();
    if (why != nullptr)
        why->clear();
    if (unused != nullptr)
        unused->clear();
    const std::wstring wid(id.begin(), id.end());           /* (an id is a..z, 0..9, '_') */
    const auto utf8 = [](const std::wstring &w) {
        char b[MAX_PATH * 3];
        const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), b, (int)sizeof(b), nullptr, nullptr);
        return n > 0 ? std::string(b, (size_t)n) : std::string("?");
    };
    Sound own[kSoundKinds];
    bool have[kSoundKinds] = {};
    int files = 0;
    std::string badEngine;
    for (int k = 0; k < kSoundKinds; k++) {
        const std::wstring dir = path + L"\\" + kSoundFolders[k].folder;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        do {
            if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))
                continue;
            files++;
            const std::wstring wname = fd.cFileName;
            const std::string shown = std::string(kSoundFolders[k].shown) + "\\" + utf8(wname);
            const bool named = _wcsicmp(wname.c_str(), L"{id}") == 0 || _wcsicmp(wname.c_str(), wid.c_str()) == 0;
            const uint32_t size = fd.nFileSizeHigh ? 0xFFFFFFFFu : fd.nFileSizeLow;
            if (!named || have[k]) {
                if (unused != nullptr)
                    unused->push_back("sound\\" + shown);
                continue;
            }
            if (!engine_bank(dir + L"\\" + wname, size)) {
                if (unused != nullptr)
                    unused->push_back("sound\\" + shown + " (no ENGN sound bank)");
                if (k == 0)
                    badEngine = "sound\\" + shown;
                continue;
            }
            have[k] = true;
            own[k].full = dir + L"\\" + wname;
            own[k].size = size;
            own[k].kind = k;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (files == 0)
        return false;
    bool exhaust = false;
    for (int k = 1; k < kSoundKinds; k++)
        exhaust = exhaust || have[k];
    if (!have[0] || !exhaust) {
        if (why != nullptr)
            *why = !have[0] ? (badEngine.empty() ? "no sound\\engine\\{id}" : badEngine + " is no ENGN sound bank")
                            : "no exhaust file (sound\\normal0 .. normal3, sound\\turbo0 .. turbo3\\{id})";
        return false;
    }
    char num[8];
    snprintf(num, sizeof(num), "%05d", number);
    for (int k = 0; k < kSoundKinds; k++) {
        int from = k;
        if (!have[k]) {
            /* exhaust kind k: family k/4 (0 normal, 1 turbo) of kinds 1..8,
             * muffler (k-1)%4 */
            const int fam = (k - 1) / 4, muf = (k - 1) % 4;
            from = -1;
            for (int other = 0; other < 2 && from < 0; other++) {
                const int f = other ? 1 - fam : fam;
                for (int d = other ? 0 : 1; d < 4 && from < 0; d++)
                    for (const int m : {muf - d, muf + d})
                        if (from < 0 && m >= 0 && m < 4 && have[1 + f * 4 + m])
                            from = 1 + f * 4 + m;
            }
        }
        Sound s = own[from];
        s.rel = std::string(kSoundFolders[k].data) + "\\" + num;
        s.kind = k;
        s.from = from == k ? -1 : from;
        out->push_back(std::move(s));
    }
    return true;
}

} // namespace car_addon_files
