/* car_addons.cpp - PC (2026-12-04, ROADMAP 120): the add-on cars' folders
 * (car_addons.h). */
#include "platform/car_addons.h"
#include "platform/car_addon_files.h"
#include "platform/dealer_addons.h"         /* PC (2026-12-07, ROADMAP 128): addon.txt's Tuner */
#include "platform/log.h"
#include "platform/paths.h"

#include <windows.h>

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <mutex>

namespace car_addons {
namespace {

std::once_flag g_once;
std::vector<Addon> g_list;

std::wstring widen(const std::string &s, UINT page)
{
    if (s.empty())
        return std::wstring();
    const int n = MultiByteToWideChar(page, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
    if (n > 0)
        MultiByteToWideChar(page, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

std::string utf8(const std::wstring &w)
{
    if (w.empty())
        return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::string trim(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ')
        a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ')
        b--;
    return s.substr(a, b - a);
}

bool same(const std::string &a, const char *b)
{
    return _stricmp(a.c_str(), b) == 0;
}

bool is_file(const std::wstring &path)
{
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* A text file's text without its byte order mark; false: not there. */
bool read_text(const std::wstring &path, std::string *out)
{
    if (!modscript::read_text(path, out))
        return false;
    if (out->size() >= 3 && memcmp(out->data(), "\xEF\xBB\xBF", 3) == 0)
        out->erase(0, 3);
    return true;
}

/* addon.txt: "Key: value" (or "Key = value") a line; '#' and ';' comments.
 * The keys the game reads: Car, Dealer, LogoPlace (PC 2026-12-07, ROADMAP
 * 128: and Tuner); any other is left (a card's Title, Author ...). */
void read_settings(Addon *a, std::vector<std::string> *problems)
{
    std::string text;
    if (!read_text(a->folder + L"\\" + kSettingsFile, &text))
        return;
    text = car_addon_files::fill_id(text, a->id);       /* PC (2026-12-06, ROADMAP 122): "Car: {id}" */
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
        if (sep == std::string::npos)
            continue;
        const std::string key = trim(line.substr(0, sep)), value = trim(line.substr(sep + 1));
        if (same(key, "Car")) {
            a->car = value;
        } else if (same(key, "Dealer")) {
            a->dealer = value;
        } else if (same(key, "Tuner")) {
            a->tuner = value;               /* PC (2026-12-07, ROADMAP 128) */
        } else if (same(key, "LogoPlace")) {
            int x = 0, y = 0;
            if (sscanf(value.c_str(), "%d %d", &x, &y) == 2 && x >= 0 && x < 640 && y >= 0 && y < 448) {
                a->logoX = x;
                a->logoY = y;
            } else {
                problems->push_back("addon.txt: LogoPlace is two numbers, the logo's left and top on the 640 x 448 "
                                    "screen (\"LogoPlace: 197 28\"): left at the usual place");
            }
        }
    }
}

/* The model files (car_addon_files.h's, complete), and which of the four
 * folders have one - "day menu, the day file for eve night" where the day
 * file stands in (PC 2026-12-06: and of the wheel folders, "... menu
 * wheel_race wheel_menu"). */
void read_models(Addon *a, const std::vector<car_addon_files::Model> &models, std::string *found)
{
    const int kinds = (int)(sizeof(car_addon_files::kModelFolders) / sizeof(car_addon_files::kModelFolders[0]));
    std::string standIns;
    for (int k = 0; k < kinds; k++) {
        bool any = false, standIn = false;
        for (const car_addon_files::Model &m : models) {
            if (m.kind != k)
                continue;
            if (m.standIn) {
                standIn = true;
                continue;
            }
            File f;
            f.full = m.full;
            f.rel = m.rel;
            f.size = m.size;
            a->files.push_back(std::move(f));
            any = true;
        }
        if (any)
            *found += std::string(found->empty() ? "" : " ") + car_addon_files::kModelFolders[k].shown;
        if (standIn)
            standIns += std::string(" ") + car_addon_files::kModelFolders[k].shown;
    }
    if (!standIns.empty())
        *found += ", the day file for" + standIns;
}

/* description.txt and description_<LANG>.txt. */
void read_texts(Addon *a)
{
    std::string text;
    if (read_text(a->folder + L"\\description.txt", &text)) {
        Text t;
        t.utf8 = text;
        a->texts.push_back(std::move(t));
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((a->folder + L"\\description_*.txt").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        const std::wstring file = fd.cFileName;         /* description_<LANG>.txt */
        if (file.size() <= 16)
            continue;
        Text t;
        t.lang = utf8(file.substr(12, file.size() - 16));
        for (char &c : t.lang)
            c = (char)toupper((unsigned char)c);
        if (read_text(a->folder + L"\\" + file, &t.utf8))
            a->texts.push_back(std::move(t));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

/* PC (2026-12-07, ROADMAP 127): its engine sound.  With its own files
 * (car_addon_files.h sounds(), Folder::sound - host_file.cpp lists them as
 * the data folder's sound files of that number): the ENGINE rows its
 * modscript adds - its car's engines - take the number as their SoundNum
 * (T176 CarSound::load reads sound/engine/%05d and sound/<exhaust>/%05d of
 * it), in "+ ENGINE" blocks and in sets of those rows.  *shown: the log
 * line's part ("own, number 60000 for ENGINE en_x_a (was 10012); ..."; the
 * disc's: "SoundNum 10012"). */
void read_sound(Addon *a, const car_addon_files::Folder &folder, std::vector<std::string> *problems, std::string *shown)
{
    std::vector<car_addon_files::Sound> files;
    std::string why;
    std::vector<std::string> unused;
    const bool own = folder.sound != 0 && car_addon_files::sounds(folder.path, folder.id, folder.sound, &files, &why,
                                                                  &unused);
    if (folder.sound == 0)
        car_addon_files::sounds(folder.path, folder.id, 0, &files, &why, &unused);  /* (why it has none) */
    for (const std::string &u : unused) {
        const size_t bad = u.find(" (no ENGN sound bank)");
        if (bad != std::string::npos)
            problems->push_back(u.substr(0, bad) + " is not read: it is no engine sound bank (a file of the discs' "
                                                   "sound folders, \"ENGN\")");
        else
            problems->push_back(u + " is not read: an add-on's sound file is named {id} (or " + a->id + ")");
    }

    /* the ENGINE rows it adds, and their SoundNum */
    std::vector<std::string> rows, was;
    for (const modscript::Statement &st : a->script.statements)
        if (st.op == modscript::Op::Add && same(st.table, "ENGINE")) {
            rows.push_back(st.row);
            std::string v;
            for (const modscript::Cell &c : st.cells)
                if (same(c.column, "SoundNum"))
                    v = c.value;
            if (std::find(was.begin(), was.end(), v.empty() ? "0" : v) == was.end())
                was.push_back(v.empty() ? "0" : v);
        }
    const auto list = [](const std::vector<std::string> &v) {
        std::string s;
        for (const std::string &x : v)
            s += (s.empty() ? "" : " ") + x;
        return s;
    };
    if (!own) {
        if (!why.empty())
            problems->push_back("its own sound is not used: " + why + " - it sounds as its modscript's SoundNum says");
        if (!was.empty())
            *shown = "SoundNum " + list(was);
        return;
    }
    if (rows.empty()) {
        problems->push_back("its sound files are not used: its modscript adds no ENGINE row (a car's sound is its "
                            "engine's SoundNum)");
        *shown = "its files, no ENGINE row of its own";
        return;
    }
    const std::string number = std::to_string(folder.sound);
    for (modscript::Statement &st : a->script.statements) {
        if (!same(st.table, "ENGINE") || st.op == modscript::Op::Remove)
            continue;
        bool its = false;
        for (const std::string &r : rows)
            its = its || same(st.row, r.c_str());
        if (!its)
            continue;
        bool set = false;
        for (modscript::Cell &c : st.cells)
            if (same(c.column, "SoundNum")) {
                c.value = number;
                c.bytes = false;
                set = true;
            }
        if (!set && st.op == modscript::Op::Add) {
            modscript::Cell c;
            c.column = "SoundNum";
            c.value = number;
            c.line = st.line;
            st.cells.push_back(std::move(c));
        }
    }
    *shown = "own, number " + number + " for ENGINE " + list(rows) + " (was " + list(was) + "); files: engine";
    std::string standIns;
    for (int k = 1; k < car_addon_files::kSoundKinds; k++) {
        const car_addon_files::Sound *s = nullptr;
        for (const car_addon_files::Sound &f : files)
            if (f.kind == k)
                s = &f;
        if (s != nullptr && s->from < 0)
            *shown += std::string(" ") + car_addon_files::kSoundFolders[k].shown;
    }
    for (int from = 1; from < car_addon_files::kSoundKinds; from++) {
        std::string these;
        for (const car_addon_files::Sound &f : files)
            if (f.from == from)
                these += std::string(these.empty() ? "" : " ") + car_addon_files::kSoundFolders[f.kind].shown;
        if (!these.empty())
            standIns += ", " + these + ": the " + car_addon_files::kSoundFolders[from].shown + " file";
    }
    *shown += standIns;
}

/* PC (2026-12-07, ROADMAP 128; user: "subtuner is only for the tune shop,
 * is the "brand" of the car separate from the maker"): addon.txt's Tuner -
 * a sub-tuner add-on by its name (platform/dealer_addons.h, its letters and
 * digits, case aside) - makes the brand of the CAR rows the modscript adds
 * that sub-tuner's number (CAR.Brand: the tune shop shows the logo of the
 * ridden car's brand, T036 make_tuner_logo, CarEquipments::getBrandName),
 * in "+ CAR" blocks and in sets of those rows.  *shown: the log line's part
 * ("Amuse, brand 1000 (was 12)").  PC (2026-12-07, ROADMAP 128; user: "the
 * addon.txt override is not able to use an existing sub-tuner like STI or
 * mugen"): else one of the game's own brands by its name (Mugen, Mine's,
 * Nismo, Spoon, Tom's, TRD, a maker: dealer_addons.h game_brand) - a
 * sub-tuner add-on of the name comes first ("the game's mugen, brand 26 (was
 * 13)"). */
void read_tuner(Addon *a, std::vector<std::string> *problems, std::string *shown)
{
    if (a->tuner.empty())
        return;
    const dealer_addons::Tuner *t = dealer_addons::tuner_named(a->tuner);
    int brand = -1;
    std::string named, noLogo;
    if (t != nullptr) {
        brand = t->brand;
        named = t->name;
    } else {
        std::string spelled;
        brand = dealer_addons::game_brand(a->tuner, &spelled, &noLogo);
        named = "the game's " + spelled;
    }
    if (brand < 0) {
        problems->push_back("addon.txt's Tuner \"" + a->tuner + "\" is no sub-tuner add-on switched on (dealer_addons\\"
                            "subtuner\\<folder>, its Name) nor a brand of the game's (mines, mugen, nismo, spoon, "
                            "toms, trd, a maker): the car keeps its modscript's Brand");
        return;
    }
    std::vector<std::string> rows, was;
    for (const modscript::Statement &st : a->script.statements)
        if (st.op == modscript::Op::Add && same(st.table, "CAR")) {
            rows.push_back(st.row);
            std::string v;
            for (const modscript::Cell &c : st.cells)
                if (same(c.column, "Brand"))
                    v = c.value;
            if (std::find(was.begin(), was.end(), v.empty() ? "0" : v) == was.end())
                was.push_back(v.empty() ? "0" : v);
        }
    if (rows.empty()) {
        problems->push_back("addon.txt's Tuner is not used: its modscript adds no CAR row (a car's brand is its CAR "
                            "row's Brand)");
        return;
    }
    if (!noLogo.empty())
        problems->push_back("addon.txt's Tuner \"" + a->tuner + "\" is " + named + ": " + noLogo);
    const std::string number = std::to_string(brand);
    for (modscript::Statement &st : a->script.statements) {
        if (!same(st.table, "CAR") || st.op == modscript::Op::Remove)
            continue;
        bool its = false;
        for (const std::string &r : rows)
            its = its || same(st.row, r.c_str());
        if (!its)
            continue;
        bool set = false;
        for (modscript::Cell &c : st.cells)
            if (same(c.column, "Brand")) {
                c.value = number;
                c.bytes = false;
                set = true;
            }
        if (!set && st.op == modscript::Op::Add) {
            modscript::Cell c;
            c.column = "Brand";
            c.value = number;
            c.line = st.line;
            st.cells.push_back(std::move(c));
        }
    }
    std::string list;
    for (const std::string &w : was)
        list += (list.empty() ? "" : " ") + w;
    *shown = named + ", brand " + number + " (was " + list + ")";
}

void read_addon(const car_addon_files::Folder &folder, const std::vector<car_addon_files::Model> &modelFiles,
                int unnamed)
{
    Addon a;
    a.name = utf8(folder.name);
    a.folder = folder.path;
    a.id = folder.id;
    std::vector<std::string> problems;
    if (unnamed != 0)
        problems.push_back(std::to_string(unnamed) + " model files' names are not in the ANSI code page: left out");
    read_settings(&a, &problems);

    /* the modscript, and the car it adds.  PC (2026-12-06, ROADMAP 122):
     * its "{id}"s the folder's id - its labels this folder's own */
    std::string text;
    bool idUsed = false;
    if (read_text(a.folder + L"\\" + kScriptFile, &text)) {
        a.hasScript = true;
        const std::string filled = car_addon_files::fill_id(text, a.id);
        idUsed = filled != text;
        a.script = modscript::parse(filled, "car add-on " + a.name);
        const modscript::Statement *row = nullptr;
        for (const modscript::Statement &st : a.script.statements)
            if (st.op == modscript::Op::Add && same(st.table, "CAR") &&
                (a.car.empty() ? row == nullptr : same(st.row, a.car.c_str())))
                row = &st;
        if (row != nullptr) {
            a.car = row->row;
            for (const modscript::Cell &c : row->cells)
                if (same(c.column, "ShortName"))
                    a.shortName = c.value;
            if (a.shortName != a.car)
                problems.push_back("CAR " + a.car + ": ShortName is " +
                                   (a.shortName.empty() ? std::string("not given") : "\"" + a.shortName + "\"") +
                                   " - the game's cars have their label there (the garage and the arcade mode "
                                   "name a car's pictures by it)");
        } else if (a.car.empty()) {
            problems.push_back("its modscript adds no CAR row and addon.txt names no Car: the menus get no "
                               "pictures of it");
        }
    } else {
        problems.push_back(std::string("no modscript.txt: nothing adds a car to the databases") +
                           (a.car.empty() ? "" : " (addon.txt's Car has to be there by another modscript)"));
    }

    std::string models;
    read_models(&a, modelFiles, &models);
    std::string sound;
    read_sound(&a, folder, &problems, &sound);
    std::string tuner;
    read_tuner(&a, &problems, &tuner);      /* PC (2026-12-07, ROADMAP 128) */
    std::string pictures;
    const struct {
        const wchar_t *file;
        const char *shown;
        std::wstring *path;
    } pics[] = {{L"logo.png", "logo", &a.logo}, {L"mini.png", "mini", &a.mini}, {L"dealer.png", "dealer", &a.dealerPicture}};
    for (const auto &p : pics)
        if (is_file(a.folder + L"\\" + p.file)) {
            *p.path = a.folder + L"\\" + p.file;
            pictures += std::string(pictures.empty() ? "" : " ") + p.shown;
        }
    read_texts(&a);

    std::string line = "car add-ons: " + a.name + ": car " + (a.car.empty() ? "(none)" : a.car);
    if (idUsed)
        line += " (its modscript's {id}: " + a.id + ")";
    if (a.hasScript)
        line += "; modscript: " + std::to_string(a.script.adds()) + " rows added, " + std::to_string(a.script.removes()) +
                " removed, " + std::to_string(a.script.sets()) + " values";
    line += "; models: " + (models.empty() ? std::string("none") : models);
    if (!sound.empty())
        line += "; sound: " + sound;                    /* (PC 2026-12-07, ROADMAP 127) */
    if (!tuner.empty())
        line += "; tuner: " + tuner;                    /* (PC 2026-12-07, ROADMAP 128) */
    if (!a.dealer.empty())
        line += "; dealer: " + a.dealer;                /* (PC 2026-12-07, ROADMAP 128: as addon.txt names it) */
    line += "; pictures: " + (pictures.empty() ? std::string("none") : pictures);
    line += "; texts: " + std::to_string(a.texts.size());
    pclog::write("%s", line.c_str());
    for (size_t i = 0; i < a.script.problems.size() && i < 20; i++)
        pclog::write("car add-ons: %s: modscript.txt %s", a.name.c_str(), a.script.problems[i].c_str());
    for (const std::string &p : problems)
        pclog::write("car add-ons: %s: %s", a.name.c_str(), p.c_str());
    g_list.push_back(std::move(a));
}

void load()
{
    /* (the settings' path is the code page's: paths.cpp) */
    const std::wstring ini = widen(paths::engine_ini_path(), CP_ACP);
    const std::vector<car_addon_files::Folder> folders = car_addon_files::folders(ini);
    /* PC (2026-12-09): another engine's add-ons ([Addons] Folder: platform/addon_folders.h) */
    if (!addon_folders::custom(ini).empty()) {
        const std::wstring base = addon_folders::base(ini);
        const DWORD a = GetFileAttributesW(base.c_str());
        pclog::write("car add-ons: the add-ons of %s ([Addons] Folder of %s)%s", utf8(base).c_str(), paths::kEngineIni,
                     a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) ? " - no such folder: none"
                                                                                       : "");
    }
    int off = 0, out = 0;
    for (const car_addon_files::Folder &f : folders) {
        if (!f.on) {
            pclog::write("car add-ons: %s: off ([CarAddons] of %s)", utf8(f.name).c_str(), paths::kEngineIni);
            off++;
            continue;
        }
        /* PC (2026-12-06, ROADMAP 122): a folder that adds the car of one
         * before it (car_addon_files.h Folder::sameAs: a copied folder whose
         * labels are written out, not with "{id}") - its rows would be
         * written over the first's, the dealer would sell the car twice */
        if (!f.sameAs.empty()) {
            pclog::write("car add-ons: %s: left out: it adds the car %s, as %s does (a folder is a car of its own "
                         "when its modscript writes the car's labels and model with {id})",
                         utf8(f.name).c_str(), f.car.c_str(), utf8(f.sameAs).c_str());
            out++;
            continue;
        }
        /* A model without its day or its menu file: the whole add-on is
         * left out, as one switched off (car_addon_files.h complete: the
         * game would wait for the missing file for ever; host_file.cpp
         * lists none of its files either).  Its car, if a save has one, is
         * kept hidden as a switched-off add-on's. */
        int unnamed = 0;
        std::vector<car_addon_files::Model> models = car_addon_files::models(f.path, f.id, &unnamed);
        std::string missing;
        std::vector<std::string> unused;
        if (!car_addon_files::complete(&models, &missing, &unused)) {
            pclog::write("car add-ons: %s: left out: no %s (a model needs its day and its menu file; the day file "
                         "is read for a missing eve or night file)%s",
                         utf8(f.name).c_str(), missing.c_str(),
                         unnamed != 0 ? " - some model files' names are not in the ANSI code page" : "");
            out++;
            continue;
        }
        /* PC (2026-12-06): wheel files of no model of the folder's */
        for (const std::string &u : unused)
            pclog::write("car add-ons: %s: %s is not read: a wheel file is its car's own wheel, named as its model "
                         "(the day folder has no such model)",
                         utf8(f.name).c_str(), u.c_str());
        read_addon(f, models, unnamed);
    }
    if (out != 0)
        pclog::write("car add-ons: %u on, %d off, %d left out", (unsigned)g_list.size(), off, out);
    else if (!folders.empty())
        pclog::write("car add-ons: %u on, %d off", (unsigned)g_list.size(), off);
}

/* Windows-1252's 0x80..0x9F (0: none) */
const uint16_t kCp1252[32] = {0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                              0x2039, 0x0152, 0, 0x017D, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013,
                              0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
constexpr UINT kEucJp = 20932;

} // namespace

const std::vector<Addon> &list()
{
    std::call_once(g_once, load);
    return g_list;
}

std::string game_text(const std::string &text, bool japanese, int *lost)
{
    const std::wstring w = widen(text, CP_UTF8);
    std::string out;
    out.reserve(w.size() + 16);
    int none = 0;
    for (size_t i = 0; i < w.size(); i++) {
        const wchar_t c = w[i];
        if (c == L'\r')
            continue;
        if (c == L'\n' || c == L'\t') {
            out += ' ';
            continue;
        }
        if (c < 0x20)
            continue;
        if (c < 0x80) {
            out += (char)c;
            continue;
        }
        if (japanese && !(c >= 0xD800 && c <= 0xDFFF)) {
            char buf[8];
            BOOL used = FALSE;
            const int n = WideCharToMultiByte(kEucJp, 0, &c, 1, buf, sizeof(buf), nullptr, &used);
            if (n > 0 && !used) {
                out.append(buf, (size_t)n);
                continue;
            }
        }
        if (c >= 0xA0 && c <= 0xFF) {
            out += '\x81';
            out += (char)c;
            continue;
        }
        int punct = -1;
        for (int k = 0; k < 32; k++)
            if (kCp1252[k] != 0 && kCp1252[k] == c)
                punct = k;
        if (punct >= 0) {
            out += '\x80';
            out += (char)(0x80 + punct);
            continue;
        }
        if (c >= 0xDC00 && c <= 0xDFFF)
            continue;                           /* (the second half of a character counted at its first) */
        out += '?';
        none++;
    }
    if (lost != nullptr)
        *lost = none;
    return out;
}

/* The folder `name' beside the engine's settings file, with '\' at its end;
 * "" when it is not there. */
static std::wstring engine_folder(const wchar_t *name)
{
    /* (the settings' path is the code page's: paths.cpp) */
    const std::wstring ini = widen(paths::engine_ini_path(), CP_ACP);
    const size_t slash = ini.find_last_of(L"\\/");
    const std::wstring dir = (slash == std::wstring::npos ? std::wstring() : ini.substr(0, slash + 1)) + name;
    const DWORD a = GetFileAttributesW(dir.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) ? dir + L"\\" : std::wstring();
}

/* PC (2026-12-05, ROADMAP 121) */
const std::wstring &thumbs_folder()
{
    static std::once_flag once;
    static std::wstring folder;
    std::call_once(once, [] { folder = engine_folder(kThumbsFolder); });
    return folder;
}

/* PC (2026-12-06, ROADMAP 126) */
const std::wstring &mini_folder()
{
    static std::once_flag once;
    static std::wstring folder;
    std::call_once(once, [] { folder = engine_folder(kMiniFolder); });
    return folder;
}

/* PC (2026-12-08, ROADMAP 131) */
const std::wstring &dealerbg_folder()
{
    static std::once_flag once;
    static std::wstring folder;
    std::call_once(once, [] { folder = engine_folder(kDealerBgFolder); });
    return folder;
}

/* PC (2026-12-11, ROADMAP 154) */
const std::wstring &wheel_thumbs_folder()
{
    static std::once_flag once;
    static std::wstring folder;
    std::call_once(once, [] { folder = engine_folder(kWheelThumbsFolder); });
    return folder;
}

bool file_there(const std::wstring &path)
{
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

} // namespace car_addons
