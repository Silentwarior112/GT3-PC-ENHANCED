/* wheel_addons.cpp - PC (2026-12-11, ROADMAP 153): the wheel add-ons'
 * folders read for the game (wheel_addons.h). */
#include "platform/wheel_addons.h"
#include "platform/wheel_addon_files.h"
#include "platform/log.h"
#include "platform/paths.h"

#include <windows.h>

#include <mutex>

namespace wheel_addons {
namespace {

namespace files = wheel_addon_files;

std::once_flag g_once;
std::vector<Wheel> g_wheels;
std::vector<Dealer> g_dealers;
std::string g_script;                       /* the WHEEL rows' modscript text ("": no wheel) */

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

/* "button.png logo.png" of the pictures there, "none" */
std::string pictures_said(const files::Folder &f)
{
    int count = 0;
    const files::Picture *pics = files::pictures_of(f.kind, &count);
    std::string s, missing;
    for (int i = 0; i < count; i++)
        (f.pictures[(size_t)i].empty() ? missing : s) += std::string(" ") + pics[i].shown;
    return (s.empty() ? std::string("none") : s.substr(1)) + (missing.empty() ? "" : " (no" + missing + ")");
}

void load()
{
    /* (the settings' path is the code page's: paths.cpp) */
    const std::wstring ini = widen(paths::engine_ini_path(), CP_ACP);
    const std::vector<files::Folder> all = files::folders(ini);
    /* another engine's add-ons ([Addons] Folder: platform/addon_folders.h) */
    if (!addon_folders::custom(ini).empty()) {
        const std::wstring base = addon_folders::base(ini);
        const DWORD a = GetFileAttributesW(base.c_str());
        pclog::write("wheel add-ons: the add-ons of %s ([Addons] Folder of %s)%s",
                     dealer_addon_files::utf8_of(base).c_str(), paths::kEngineIni,
                     a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) ? " - no such folder: none" : "");
    }
    /* the dealers first (a wheel names its dealer by its index in g_dealers) */
    std::vector<int> dealerAt(all.size(), -1);
    int off = 0, out = 0;
    for (size_t i = 0; i < all.size(); i++) {
        const files::Folder &f = all[i];
        if (f.kind != files::kDealer || !f.on || !files::shown(all, f))
            continue;
        Dealer d;
        d.folder = dealer_addon_files::utf8_of(f.folder);
        d.id = f.id;
        d.name = f.name;
        d.button = f.pictures[files::kDealerButton];
        d.logo = f.pictures[files::kDealerLogo];
        dealerAt[i] = (int)g_dealers.size();
        g_dealers.push_back(std::move(d));
    }
    for (size_t i = 0; i < all.size(); i++) {
        const files::Folder &f = all[i];
        const std::string where =
            std::string(files::kKindShown[f.kind]) + "\\" + dealer_addon_files::utf8_of(f.folder);
        if (!f.on) {
            pclog::write("wheel add-ons: %s: off ([WheelAddons] of %s)", where.c_str(), paths::kEngineIni);
            off++;
            continue;
        }
        for (const std::string &p : f.problems)
            pclog::write("wheel add-ons: %s: %s", where.c_str(), p.c_str());
        for (size_t k = 0; k < f.unused.size() && k < 8; k++)
            pclog::write("wheel add-ons: %s: %s is not read (a model file is named {id} or %s)", where.c_str(),
                         f.unused[k].c_str(), f.id.c_str());
        if (f.kind == files::kDealer) {
            if (dealerAt[i] < 0) {
                if (f.sameAs < 0)
                    pclog::write("wheel add-ons: %s: dealer \"%s\" sells no wheel: not shown", where.c_str(),
                                 f.name.c_str());
                out++;
                continue;
            }
            pclog::write("wheel add-ons: %s: dealer \"%s\" (page %s%s); pictures: %s", where.c_str(), f.name.c_str(),
                         files::kDealerPagePrefix, f.id.c_str(), pictures_said(f).c_str());
            continue;
        }
        if (!files::in_game(f)) {
            out++;
            continue;
        }
        Wheel w;
        w.folder = dealer_addon_files::utf8_of(f.folder);
        w.id = f.id;
        w.picture = f.pictures[files::kWheelPicture];
        std::string sold = "not sold";
        if (files::sold(all, f)) {
            if (f.addonDealer >= 0) {
                w.dealer = dealerAt[(size_t)f.addonDealer];
                sold = "sold by the add-on dealer " + all[(size_t)f.addonDealer].name;
            } else {
                w.gameDealer = f.gameDealer;
                sold = "sold by " + std::string(files::kGameDealers[f.gameDealer].shown) + " (" +
                       files::game_page(f.gameDealer) + ")";
            }
        }
        pclog::write("wheel add-ons: %s: wheel %s, %s; files wheel\\%s (%u bytes), menu\\wheel\\%s (%u bytes); "
                     "pictures: %s",
                     where.c_str(), w.id.c_str(), sold.c_str(), w.id.c_str(), (unsigned)f.modelSize[files::kRace],
                     w.id.c_str(), (unsigned)f.modelSize[files::kMenu], pictures_said(f).c_str());
        g_script += "+ WHEEL " + w.id + "\n    Price = 100\n    Filename = " + w.id + "\n";
        g_wheels.push_back(std::move(w));
    }
    if (!all.empty())
        pclog::write("wheel add-ons: %u wheels, %u dealers on; %d off, %d left out", (unsigned)g_wheels.size(),
                     (unsigned)g_dealers.size(), off, out);
}

void ready()
{
    std::call_once(g_once, load);
}

} // namespace

const std::vector<Wheel> &wheels()
{
    ready();
    return g_wheels;
}

const std::vector<Dealer> &dealers()
{
    ready();
    return g_dealers;
}

bool script(modscript::Script *out)
{
    ready();
    if (g_script.empty())
        return false;
    *out = modscript::parse(g_script, "wheel add-ons");
    return true;
}

int game_dealer_count()
{
    return files::kGameDealerCount;
}

const char *game_dealer_code(int i)
{
    return i >= 0 && i < files::kGameDealerCount ? files::kGameDealers[i].code : "";
}

} // namespace wheel_addons
