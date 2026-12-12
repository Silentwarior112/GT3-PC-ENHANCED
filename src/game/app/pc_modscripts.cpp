/* pc_modscripts.cpp - PC: the modscripts applied to the databases (see
 * pc_modscripts.h).  No original. */
#include "libc.h"
#include "game/app/pc_modscripts.h"
#include "game/data/T481_car_data_base.h"       /* g_002EBD88 (getRecord), nameToCode */
#include "game/data/T482_car_equipments.h"      /* CarSaveEquipments, the parts' tables */
#include "platform/car_addons.h"                /* PC (2026-12-04): the add-on cars' modscripts */
#include "platform/paths.h"
#include "platform/wheel_addons.h"              /* PC (2026-12-11): the wheel add-ons' rows */

#include <windows.h>

#include <mutex>

namespace {

std::once_flag g_once;
std::vector<modscript::Script> g_scripts;

void load()
{
    /* (the settings' path is the code page's: paths.cpp) */
    const std::string &ini = paths::engine_ini_path();
    const int n = MultiByteToWideChar(CP_ACP, 0, ini.c_str(), (int)ini.size(), nullptr, 0);
    std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_ACP, 0, ini.c_str(), (int)ini.size(), &w[0], n);
    /* PC (2026-12-04, ROADMAP 120; user: "the car addon system also has to
     * take modscript data from [the cars' folders] separate from the main
     * modscript loader"): the add-on cars' own modscripts
     * (platform/car_addons.h: car_addons\<folder>\modscript.txt, on with
     * their folder), before the scripts of modscripts\ - a value both set
     * is the later one's, so a modscript of the user's tunes an add-on's car
     * as any other.  (An add-on's script is said in the log by
     * platform/car_addons.cpp, with its folder's other files.) */
    for (const car_addons::Addon &a : car_addons::list())
        if (a.hasScript)
            g_scripts.push_back(a.script);
    /* PC (2026-12-11, ROADMAP 153): the wheel add-ons' WHEEL rows
     * (platform/wheel_addons.h; said in the log there, a wheel a line) */
    {
        modscript::Script wheels;
        if (wheel_addons::script(&wheels))
            g_scripts.push_back(std::move(wheels));
    }
    const size_t addons = g_scripts.size();
    {
        std::vector<modscript::Script> on = modscript::load_on(w);
        for (modscript::Script &s : on)
            g_scripts.push_back(std::move(s));
    }
    for (size_t k = addons; k < g_scripts.size(); k++) {
        const modscript::Script &s = g_scripts[k];
        printf("PC: modscript %s: on - %d rows added, %d removed, %d values%s\n", s.name.c_str(), s.adds(), s.removes(),
               s.sets(), s.problems.empty() ? "" : " (lines not understood below)");
        for (size_t i = 0; i < s.problems.size() && i < 20; i++)
            printf("PC: modscript %s: %s\n", s.name.c_str(), s.problems[i].c_str());
    }
}

} // namespace

const std::vector<modscript::Script> &pc_modscripts(void)
{
    std::call_once(g_once, load);
    return g_scripts;
}

bool pc_modscripts_apply(std::string *bytes, modscript::Database which, const char *what)
{
    const std::vector<modscript::Script> &scripts = pc_modscripts();
    if (scripts.empty())
        return false;
    const std::string before = *bytes;
    std::vector<modscript::Applied> report;
    std::string error;
    if (!modscript::apply_bytes(bytes, which, scripts, modscript::Scope::Build, &report, nullptr, &error)) {
        *bytes = before;
        printf("PC: modscripts: %s: %s - none applied to it\n", what, error.c_str());
        return false;
    }
    for (const modscript::Applied &a : report) {
        if (!a.added && !a.replaced && !a.removed && !a.set && !a.joined && !a.prized && !a.notTaken &&
            a.notes.empty())
            continue;
        /* (PC 2026-12-06, ROADMAP 123: "+ EVENT_OPPONENTS race/opponent" lines - the count when there are;
         * PC 2026-12-07, ROADMAP 129: "+ EVENT_PRIZES event/car" lines, the same) */
        char joined[128] = "";
        if (a.joined != 0)
            snprintf(joined, sizeof(joined), ", %d opponents put in races", a.joined);
        if (a.prized != 0)
            snprintf(joined + strlen(joined), sizeof(joined) - strlen(joined), ", %d cars put in prize sets",
                     a.prized);
        printf("PC: modscript %s: %s: %d rows added, %d replaced, %d removed, %d values set%s; %d not taken\n",
               a.script.c_str(), what, a.added, a.replaced, a.removed, a.set, joined, a.notTaken);
        for (const std::string &n : a.notes)
            printf("PC: modscript %s: %s\n", a.script.c_str(), n.c_str());
    }
    return *bytes != before;
}

int pc_car_rows_there(const CarSaveEquipments *car)
{
    /* the car (table 0x1E) and each part fitted: {its code, its table}
     * (CarSaveEquipments' fields; 0 = none) */
    const struct {
        u64 code;
        int table;
    } rows[] = {{car->carCode, 0x1E},       {car->brake, 0x00},         {car->brakeController, 0x01},
                {car->chassis, 0x03},       {car->engine, 0x06},        {car->drivetrain, 0x0D},
                {car->gear, 0x11},          {car->suspension, 0x12},    {car->lsd, 0x15},
                {car->frontTire, 0x1C},     {car->rearTire, 0x1D},      {car->steer, 0x02},
                {car->lightweight, 0x04},   {car->racingModify, 0x05},  {car->portPolish, 0x07},
                {car->engineBalance, 0x08}, {car->displacement, 0x09},  {car->computer, 0x0A},
                {car->naTune, 0x0B},        {car->turbine, 0x0C},       {car->flywheel, 0x0E},
                {car->clutch, 0x0F},        {car->propellerShaft, 0x10}, {car->muffler, 0x14},
                {car->intercooler, 0x13},   {car->ascc, 0x17},          {car->tcsc, 0x16},
                {car->wheel, 0x18}};
    if (car->carCode == 0)
        return 1;                           /* (an empty slot: nothing to miss) */
    for (const auto &r : rows)
        if (r.code != 0 && g_002EBD88.getRecord(r.table, r.code) == NULL)
            return 0;
    return 1;
}

int pc_wheel_row_there(const char *name)
{
    return name == NULL || name[0] == 0 || g_002EBD88.getRecord(0x18, nameToCode(name)) != NULL;
}
