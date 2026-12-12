/* pc_param_db.cpp - PC: the database folder from its SQLite databases (see
 * pc_param_db.h). */
#include "libc.h"
#include "game/app/pc_param_db.h"
#include "game/app/pc_data_file.h"
#include "game/app/pc_disc_db.h"        /* PC (2026-12-09, ROADMAP 143): a disc image's databases */
#include "game/app/pc_modscripts.h"     /* PC (2026-12-02, ROADMAP 114): the modscripts switched on */
#include "platform/host_file.h"
#include "platform/language.h"
#include "platform/log.h"
#include "platform/param_db.h"

#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

const char kCommonPath[] = "database/common.sqlite3";

bool data_file_present(const char *path)
{
    return host_file_present(("data/" + std::string(path)).c_str()) != 0;
}

/* The warnings of a database, logged (the first 40). */
void log_warnings(const char *what, const std::vector<std::string> &warnings)
{
    for (size_t i = 0; i < warnings.size() && i < 40; i++)
        printf("PC: %s: %s\n", what, warnings[i].c_str());
    if (warnings.size() > 40)
        printf("PC: %s: %d more warnings\n", what, (int)(warnings.size() - 40));
}

/* The databases' files, built at the first call. */
std::once_flag g_regionOnce, g_commonOnce;
paramdb::RegionImages g_region;
paramdb::CommonFiles g_common;
bool g_haveRegion = false, g_haveCommon = false;
/* PC (2026-12-02): the car database as built when modscripts changed it (the
 * live editor's rows: pc_param_db_region_built) */
std::string g_regionBuilt;

void build_region()
{
    std::string path = language::param_database();
    std::string bytes, error;
    std::vector<std::string> warnings;
    bool changed = false;
    if (path.empty()) {
        /* PC (2026-12-09, ROADMAP 143): no database (a disc image's game) -
         * with modscripts on, the disc's files converted for them
         * (pc_disc_db.h); one they leave as it is: the files read */
        if (pc_modscripts().empty() || !pc_disc_region_db(&bytes, &path))
            return;
        if (!pc_modscripts_apply(&bytes, modscript::Database::Region, path.c_str())) {
            printf("PC: car database: no modscript changes it: %s is read\n", language::car_database(0));
            return;
        }
        changed = true;
        g_haveRegion = paramdb::read_region(bytes.data(), bytes.size(), &g_region, &warnings, &error);
    } else if (!pc_data_file_read(path, &bytes)) {
        error = "it cannot be read";
    } else {
        changed = pc_modscripts_apply(&bytes, modscript::Database::Region, path.c_str());
        g_haveRegion = paramdb::read_region(bytes.data(), bytes.size(), &g_region, &warnings, &error);
    }
    if (g_haveRegion && changed)
        g_regionBuilt = bytes;
    if (!g_haveRegion) {
        if (!data_file_present(language::car_database(0)))
            pclog::fatal("The car database %s: %s.", path.c_str(), error.c_str());
        printf("PC: car database: %s: %s; %s is read\n", path.c_str(), error.c_str(), language::car_database(0));
        return;
    }
    printf("PC: car database from %s: %u + %u + %u bytes%s\n", path.c_str(), (unsigned)g_region.db.size(),
           (unsigned)g_region.str.size(), (unsigned)g_region.ustr.size(),
           warnings.empty() ? "" : " (warnings below)");
    log_warnings("car database", warnings);
}

void build_common()
{
    std::string bytes, error, what = kCommonPath;
    if (!pc_data_file_read(kCommonPath, &bytes)) {
        /* PC (2026-12-09, ROADMAP 143): none (a disc image's game) - with
         * modscripts on, the disc's files converted for them */
        if (pc_modscripts().empty() || !pc_disc_common_db(&bytes, &what))
            return;
        if (!pc_modscripts_apply(&bytes, modscript::Database::Common, what.c_str())) {
            printf("PC: shared database: no modscript changes it: the .db files are read\n");
            return;
        }
    } else {
        pc_modscripts_apply(&bytes, modscript::Database::Common, kCommonPath);
    }
    std::vector<std::string> warnings;
    if (!paramdb::read_common(bytes.data(), bytes.size(), &g_common, &warnings, &error)) {
        if (!data_file_present("database/carcolor.db"))
            pclog::fatal("The shared database %s: %s.", what.c_str(), error.c_str());
        printf("PC: shared database: %s: %s; the .db files are read\n", what.c_str(), error.c_str());
        return;
    }
    g_haveCommon = true;
    printf("PC: colours and race modes from %s%s\n", what.c_str(), warnings.empty() ? "" : " (warnings below)");
    log_warnings("shared database", warnings);
}

/* A copy of images in a 64-byte-aligned game-heap buffer of their size
 * rounded up to 64 (as CarDataBase::readFile's), each at the end of the
 * one before rounded up to 64. */
void *copy_out(const std::vector<uint8_t> &a, const std::vector<uint8_t> *b = nullptr)
{
    const size_t at = b != nullptr ? (a.size() + 0x3F) & ~(size_t)0x3F : a.size();
    const size_t used = at + (b != nullptr ? b->size() : 0);
    const size_t size = (used + 0x3F) & ~(size_t)0x3F;
    u8 *buf = (u8 *)memalign(0x40, size);
    if (buf == NULL)
        return NULL;
    std::memset(buf, 0, size);
    std::memcpy(buf, a.data(), a.size());
    if (b != nullptr)
        std::memcpy(buf + at, b->data(), b->size());
    return buf;
}

/* An extra column's value (pc_param_db_number / _text). */
const paramdb::Value *extra(const char *table, u64 code, const char *column)
{
    std::call_once(g_regionOnce, build_region);
    std::call_once(g_commonOnce, build_common);
    for (const paramdb::Extras *extras : {&g_region.extras, &g_common.extras})
        for (const paramdb::ExtraTable &t : *extras) {
            if (_stricmp(t.name.c_str(), table) != 0)
                continue;
            for (size_t c = 0; c < t.columns.size(); c++) {
                if (_stricmp(t.columns[c].c_str(), column) != 0)
                    continue;
                auto it = t.rows.find(code);
                return it != t.rows.end() ? &it->second[c] : nullptr;
            }
        }
    return nullptr;
}

} // namespace

void *pc_param_db_file(int kind)
{
    std::call_once(g_regionOnce, build_region);
    if (!g_haveRegion)
        return NULL;
    return copy_out(kind == 1 ? g_region.str : kind == 2 ? g_region.ustr : g_region.db);
}

void *pc_common_db_file(int which)
{
    std::call_once(g_commonOnce, build_common);
    if (!g_haveCommon)
        return NULL;
    switch (which) {
    case PC_COMMON_CAR_COLORS: return copy_out(g_common.carColor, &g_common.carColorStrings);
    case PC_COMMON_RACE_MODES: return copy_out(g_common.raceModes);
    case PC_COMMON_RACE_DETAILS: return copy_out(g_common.raceDetails);
    }
    return NULL;
}

void *pc_realtime_db_file(void)
{
    static const char kPath[] = "text/realtime.sqlite3";
    std::string bytes, error, what = kPath;
    if (!pc_data_file_read(kPath, &bytes)) {
        /* PC (2026-12-09, ROADMAP 143): none (a disc image's game) - with
         * modscripts on, the disc's file converted for them */
        if (pc_modscripts().empty() || !pc_disc_texts_db(&bytes, &what))
            return NULL;
        if (!pc_modscripts_apply(&bytes, modscript::Database::Texts, what.c_str())) {
            printf("PC: texts: no modscript changes them: text/realtime.dat is read\n");
            return NULL;
        }
    } else {
        pc_modscripts_apply(&bytes, modscript::Database::Texts, kPath);
    }
    std::vector<uint8_t> image;
    std::vector<std::string> warnings;
    if (!paramdb::read_texts(bytes.data(), bytes.size(), &image, &warnings, &error)) {
        if (!data_file_present("text/realtime.dat"))
            pclog::fatal("The texts' database %s: %s.", what.c_str(), error.c_str());
        printf("PC: texts: %s: %s; text/realtime.dat is read\n", what.c_str(), error.c_str());
        return NULL;
    }
    printf("PC: texts from %s: %u bytes%s\n", what.c_str(), (unsigned)image.size(),
           warnings.empty() ? "" : " (warnings below)");
    log_warnings("texts", warnings);
    return copy_out(image);
}

const void *pc_param_db_region_built(size_t *size)
{
    std::call_once(g_regionOnce, build_region);
    *size = g_regionBuilt.size();
    return g_regionBuilt.empty() ? NULL : g_regionBuilt.data();
}

int pc_param_db_number(const char *table, u64 code, const char *column, double *value)
{
    const paramdb::Value *v = extra(table, code, column);
    if (v == nullptr || (v->kind != paramdb::Value::Integer && v->kind != paramdb::Value::Real))
        return 0;
    *value = v->r;
    return 1;
}

const char *pc_param_db_text(const char *table, u64 code, const char *column)
{
    const paramdb::Value *v = extra(table, code, column);
    return v != nullptr && v->kind == paramdb::Value::Text ? v->s.c_str() : NULL;
}
