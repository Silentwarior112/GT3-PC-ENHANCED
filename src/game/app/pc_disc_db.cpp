/* pc_disc_db.cpp - PC (2026-12-09, ROADMAP 143): a disc image's databases
 * made of its files, for the modscripts (see pc_disc_db.h).  No original. */
#include "libc.h"
#include "game/app/pc_disc_db.h"
#include "platform/gcf_tables.h"
#include "platform/host_file.h"
#include "platform/language.h"
#include "platform/param_db.h"

#include <windows.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

/* A file of the data folder (or the disc image's volume: host_file) whole;
 * false when it is not there or cannot be read. */
bool read_data(const std::string &rel, std::vector<uint8_t> *out)
{
    out->clear();
    const std::string path = "data/" + rel;
    if (!host_file_present(path.c_str()))
        return false;
    const int fd = host_file_open(path.c_str());
    if (fd < 0)
        return false;
    const int64_t n = host_file_size(fd);
    bool ok = n > 0 && n < (int64_t)1 << 30;
    if (ok) {
        out->resize((size_t)n);
        ok = host_file_read_at(fd, 0, out->data(), (uint32_t)n) == (int)n;
    }
    host_file_close(fd);
    if (!ok)
        out->clear();
    return ok;
}

std::string utf8(const std::wstring &w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

/* `write' (a converter: (UTF-8 path, error) -> ok) run on a file of the temp
 * folder, gt3pc_disc_<process id>_<name>.sqlite3, whose bytes then go into
 * *out; the file deleted either way. */
template <class Write>
bool convert(const wchar_t *name, Write write, std::string *out, std::string *error)
{
    wchar_t tmp[MAX_PATH + 1] = L"";
    const DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
    if (n == 0 || n > MAX_PATH) {
        *error = "the temp folder is not known";
        return false;
    }
    const std::wstring path = std::wstring(tmp) + L"gt3pc_disc_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
                              name + L".sqlite3";
    DeleteFileW(path.c_str());
    bool ok = write(utf8(path), error);
    if (ok) {
        ok = false;
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        LARGE_INTEGER size;
        if (h != INVALID_HANDLE_VALUE && GetFileSizeEx(h, &size) && size.QuadPart > 0 &&
            size.QuadPart < (LONGLONG)1 << 30) {
            out->resize((size_t)size.QuadPart);
            DWORD got = 0;
            ok = ReadFile(h, &(*out)[0], (DWORD)size.QuadPart, &got, nullptr) && got == (DWORD)size.QuadPart;
        }
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        if (!ok) {
            out->clear();
            *error = "the converted database cannot be read back from " + utf8(path);
        }
    }
    DeleteFileW(path.c_str());
    return ok;
}

/* "database/paramdb_us.db" -> "database/", "_us" (the label files'
 * region: "_us", "_eu", "" the Japanese) */
void split_region(const std::string &dbRel, std::string *dir, std::string *region)
{
    const size_t slash = dbRel.find_last_of('/');
    *dir = slash == std::string::npos ? std::string() : dbRel.substr(0, slash + 1);
    const std::string name = dbRel.substr(dir->size());
    region->clear();
    if (name.size() >= 10 && _strnicmp(name.c_str(), "paramdb", 7) == 0 &&
        _stricmp(name.c_str() + name.size() - 3, ".db") == 0)
        *region = name.substr(7, name.size() - 10);
}

/* (printf: pdistd's format engine (libc.h), whose %l is 64 bits - %u) */
void say(const std::string &what, DWORD t0, const std::vector<std::string> *notes = nullptr)
{
    printf("PC: disc: %s converted for the modscripts (%u ms)%s%s\n", what.c_str(),
           (unsigned)(GetTickCount() - t0), notes != nullptr && !notes->empty() ? "; " : "",
           notes != nullptr && !notes->empty() ? (*notes)[0].c_str() : "");
}

void fail(const std::string &what, const std::string &why)
{
    printf("PC: disc: %s cannot be converted for the modscripts (%s): no modscript changes it; the disc's file is "
           "read\n", what.c_str(), why.c_str());
}

} // namespace

bool pc_disc_region_db(std::string *out, std::string *what)
{
    const DWORD t0 = GetTickCount();
    const std::string dbRel = language::car_database(0);
    *what = dbRel + " (converted)";
    std::string dir, region;
    split_region(dbRel, &dir, &region);
    paramdb::RegionFiles f;
    if (!read_data(dbRel, &f.db) || !read_data(language::car_database(1), &f.str) ||
        !read_data(language::car_database(2), &f.ustr)) {
        fail(dbRel, std::string("its files cannot be read: ") + language::car_database(1) + ", " +
                        language::car_database(2));
        return false;
    }
    read_data(dir + ".id_db_idx" + region + ".db", &f.idIdx);     /* (the labels: else #<code>) */
    read_data(dir + ".id_db_str" + region + ".db", &f.idStr);
    std::string error;
    std::vector<std::string> notes;
    if (!convert(L"paramdb",
                 [&](const std::string &path, std::string *e) { return paramdb::write_region(f, path, e, &notes); },
                 out, &error)) {
        fail(dbRel, error);
        return false;
    }
    say(dbRel + (f.idIdx.empty() ? " (no label files: codes)" : ""), t0, &notes);
    return true;
}

bool pc_disc_common_db(std::string *out, std::string *what)
{
    const DWORD t0 = GetTickCount();
    std::string dir, region;
    split_region(language::car_database(0), &dir, &region);
    *what = dir + "carcolor.db, racemode.db, racedetail.db (converted)";
    paramdb::CommonFiles f;
    if (!read_data(dir + "carcolor.db", &f.carColor) || !read_data(dir + "carcolor.sdb", &f.carColorStrings) ||
        !read_data(dir + "racemode.db", &f.raceModes) || !read_data(dir + "racedetail.db", &f.raceDetails)) {
        fail(dir + "carcolor.db ...", "its files cannot be read");
        return false;
    }
    /* the cars by the labels of every region's label files there (the
     * install's: launcher/databases.cpp) */
    std::vector<std::pair<uint64_t, std::string>> labels;
    for (const char *r : {"", "_us", "_eu"}) {
        std::vector<uint8_t> idx, str;
        if (read_data(dir + ".id_db_idx" + r + ".db", &idx) && read_data(dir + ".id_db_str" + r + ".db", &str))
            paramdb::add_labels(idx, str, &labels);
    }
    paramdb::name_race_rows(&f, &labels);
    std::string error;
    std::vector<std::string> notes;
    if (!convert(L"common",
                 [&](const std::string &path, std::string *e) {
                     return paramdb::write_common(f, labels, path, e, &notes);
                 },
                 out, &error)) {
        fail(dir + "carcolor.db ...", error);
        return false;
    }
    say(dir + "carcolor.db, carcolor.sdb, racemode.db, racedetail.db", t0, &notes);
    return true;
}

bool pc_disc_texts_db(std::string *out, std::string *what)
{
    static const char kDat[] = "text/realtime.dat";
    const DWORD t0 = GetTickCount();
    *what = std::string(kDat) + " (converted)";
    std::vector<uint8_t> file;
    if (!read_data(kDat, &file)) {
        fail(kDat, "it cannot be read");
        return false;
    }
    std::string error;
    if (!convert(L"realtime", [&](const std::string &path, std::string *e) { return paramdb::write_texts(file, path, e); },
                 out, &error)) {
        fail(kDat, error);
        return false;
    }
    say(kDat, t0);
    return true;
}

bool pc_disc_product_db(const char *gcfPath, std::string *out, std::string *what)
{
    const DWORD t0 = GetTickCount();
    *what = std::string(gcfPath) + " (converted)";
    std::vector<uint8_t> gcf;
    if (!read_data(gcfPath, &gcf)) {
        fail(gcfPath, "it cannot be read");
        return false;
    }
    gcftables::Config config;
    std::string error;
    std::vector<std::string> warnings;
    if (!gcftables::read_gcf(gcf.data(), gcf.size(), &config, &error, &warnings)) {
        fail(gcfPath, error);
        return false;
    }
    /* (a section no table holds: the loader takes it from the .gcf, which
     * stays - pc_product_config.cpp) */
    if (!convert(L"product",
                 [&](const std::string &path, std::string *e) { return gcftables::write_database(config, path, e); },
                 out, &error)) {
        fail(gcfPath, error);
        return false;
    }
    say(gcfPath, t0);
    return true;
}
