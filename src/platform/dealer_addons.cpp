/* dealer_addons.cpp - PC (2026-12-07, ROADMAP 128): the dealer add-ons'
 * folders read for the game (dealer_addons.h). */
#include "platform/dealer_addons.h"
#include "platform/dealer_addon_files.h"
#include "platform/log.h"
#include "platform/paths.h"

#include <windows.h>

#include <mutex>

namespace dealer_addons {
namespace {

namespace files = dealer_addon_files;

std::once_flag g_once;
std::vector<Region> g_regions;
std::vector<Dealer> g_dealers;
std::vector<Tuner> g_tuners;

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

/* "flag name" of the pictures there, "none" */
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
    /* PC (2026-12-09): another engine's add-ons ([Addons] Folder: platform/addon_folders.h) */
    if (!addon_folders::custom(ini).empty()) {
        const std::wstring base = addon_folders::base(ini);
        const DWORD a = GetFileAttributesW(base.c_str());
        pclog::write("dealer add-ons: the add-ons of %s ([Addons] Folder of %s)%s", files::utf8_of(base).c_str(),
                     paths::kEngineIni,
                     a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) ? " - no such folder: none" : "");
    }
    std::vector<int> regionAt(all.size(), -1);  /* a region folder's index in g_regions */
    int off = 0, out = 0;
    for (size_t i = 0; i < all.size(); i++) {
        const files::Folder &f = all[i];
        const std::string where = std::string(files::kKindShown[f.kind]) + "\\" + files::utf8_of(f.folder);
        if (!f.on) {
            pclog::write("dealer add-ons: %s: off ([DealerAddons] of %s)", where.c_str(), paths::kEngineIni);
            off++;
            continue;
        }
        for (const std::string &p : f.problems)
            pclog::write("dealer add-ons: %s: %s", where.c_str(), p.c_str());
        if (f.sameAs >= 0) {
            out++;
            continue;
        }
        if (f.kind == files::kRegion) {
            Region r;
            r.folder = files::utf8_of(f.folder);
            r.id = f.id;
            r.name = f.name;
            r.flag = f.pictures[files::kRegionFlag];
            r.label = f.pictures[files::kRegionName];
            regionAt[i] = (int)g_regions.size();
            pclog::write("dealer add-ons: %s: region \"%s\" (page cd/cd_region_%s); pictures: %s", where.c_str(),
                         r.name.c_str(), r.id.c_str(), pictures_said(f).c_str());
            g_regions.push_back(std::move(r));
        } else if (f.kind == files::kMaker) {
            if (!files::placed(all, f)) {
                out++;
                continue;
            }
            Dealer d;
            d.folder = files::utf8_of(f.folder);
            d.id = f.id;
            d.name = f.name;
            d.stockRegion = f.stockRegion;
            d.region = f.addonRegion >= 0 ? regionAt[(size_t)f.addonRegion] : -1;
            d.emblem = f.pictures[files::kMakerEmblem];
            d.logo = f.pictures[files::kMakerLogo];
            d.backdrop = f.pictures[files::kMakerBackdrop];
            for (const files::Text &t : f.texts) {
                car_addons::Text c;
                c.lang = t.lang;
                c.utf8 = t.utf8;
                d.texts.push_back(std::move(c));
            }
            const std::string region =
                d.region >= 0 ? "the add-on region " + g_regions[(size_t)d.region].name : "cd/cd_" + d.stockRegion;
            pclog::write("dealer add-ons: %s: dealer \"%s\" in %s (page cd/cd_dealer_%s); pictures: %s; texts: %u",
                         where.c_str(), d.name.c_str(), region.c_str(), d.id.c_str(), pictures_said(f).c_str(),
                         (unsigned)d.texts.size());
            g_dealers.push_back(std::move(d));
        } else {
            Tuner t;
            t.folder = files::utf8_of(f.folder);
            t.id = f.id;
            t.name = f.name;
            t.brandName = "subtuner_" + f.id;
            t.brand = f.brand;
            t.logo = f.pictures[files::kSubtunerLogo];
            pclog::write("dealer add-ons: %s: sub-tuner \"%s\" (brand %d); pictures: %s", where.c_str(), t.name.c_str(),
                         t.brand, pictures_said(f).c_str());
            g_tuners.push_back(std::move(t));
        }
    }
    if (!all.empty())
        pclog::write("dealer add-ons: %u regions, %u dealers, %u sub-tuners on; %d off, %d left out",
                     (unsigned)g_regions.size(), (unsigned)g_dealers.size(), (unsigned)g_tuners.size(), off, out);
}

void ready()
{
    std::call_once(g_once, load);
}

} // namespace

const std::vector<Region> &regions()
{
    ready();
    return g_regions;
}

const std::vector<Dealer> &dealers()
{
    ready();
    return g_dealers;
}

const std::vector<Tuner> &tuners()
{
    ready();
    return g_tuners;
}

const Dealer *dealer_named(const std::string &name)
{
    ready();
    for (const Dealer &d : g_dealers)
        if (files::same_name(d.name, name) || files::same_name(d.folder, name))
            return &d;
    return nullptr;
}

const Tuner *tuner_named(const std::string &name)
{
    ready();
    for (const Tuner &t : g_tuners)
        if (files::same_name(t.name, name) || files::same_name(t.folder, name))
            return &t;
    return nullptr;
}

const Tuner *tuner_of_brand(int brand)
{
    ready();
    for (const Tuner &t : g_tuners)
        if (t.brand == brand)
            return &t;
    return nullptr;
}

int game_brand(const std::string &name, std::string *spelled, std::string *noLogo)
{
    const int i = files::game_brand(name);
    if (i >= 0) {
        *spelled = files::kGameBrands[i].name;
        *noLogo = files::kGameBrands[i].noLogo != nullptr ? files::kGameBrands[i].noLogo : "";
    }
    return i;
}

std::string norm(const std::string &utf8)
{
    return files::norm(utf8);
}

} // namespace dealer_addons
