/* db_source.cpp - where the modscript tool reads databases (db_source.h).
 * No original: new PC code (2026-12-02, ROADMAP 114). */
#include "modtools/db_source.h"

#include "launcher/databases.h"
#include "launcher/disc_files.h"
#include "launcher/disc_list.h"
#include "launcher/gameconf.h"
#include "launcher/mod_card.h"
#include "launcher/mod_manager.h"
#include "launcher/util.h"
#include "platform/ui_text.h"

#include <windows.h>

#include <atomic>
#include <cstdio>

namespace db_source {
namespace {

std::wstring parent(const std::wstring &path)
{
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

std::wstring leaf(const std::wstring &path)
{
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool is_file(const std::wstring &p)
{
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool read_file(const std::wstring &path, std::string *out)
{
    out->clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size = {};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart < (512ll << 20);
    if (ok && size.QuadPart > 0) {
        out->resize((size_t)size.QuadPart);
        DWORD got = 0;
        ok = ReadFile(f, &(*out)[0], (DWORD)size.QuadPart, &got, nullptr) && got == (DWORD)size.QuadPart;
    }
    CloseHandle(f);
    return ok;
}

bool write_file(const std::wstring &path, const void *data, size_t size)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    DWORD put = 0;
    const bool ok = size == 0 || (WriteFile(f, data, (DWORD)size, &put, nullptr) && put == (DWORD)size);
    CloseHandle(f);
    return ok;
}

/* An install marker's value of `key' ("source D:\x.iso" -> "D:\x.iso"; UTF-8). */
std::wstring marker_value(const std::wstring &data, const char *key)
{
    std::string text;
    if (!read_file(data + L"\\gt3pc_install.txt", &text))
        return std::wstring();
    const std::string k = std::string(key) + " ";
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.compare(0, k.size(), k) == 0)
            return util::widen(line.substr(k.size()));
        at = end + 1;
    }
    return std::wstring();
}

void remove_tree(const std::wstring &folder)
{
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring n = fd.cFileName;
            if (n == L"." || n == L"..")
                continue;
            const std::wstring p = folder + L"\\" + n;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                remove_tree(p);
            else
                DeleteFileW(p.c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(folder.c_str());
}

/* The files of a source's folder `sub' ("database"): {name, path} (a disc's:
 * read from the image, so the path is empty). */
struct Old {
    std::wstring name, path;
    const disc_files::File *inDisc = nullptr;
};

std::vector<Old> old_files(const Source &s, const std::wstring &sub,
                           std::shared_ptr<const disc_files::Disc> *disc)
{
    std::vector<Old> out;
    if (s.disc) {
        *disc = disc_files::of(s.folder);
        if (*disc == nullptr)
            return out;
        for (const disc_files::File *f : (*disc)->folder(util::narrow(sub))) {
            Old o;
            o.name = leaf(util::widen(f->rel));
            o.inDisc = f;
            out.push_back(o);
        }
        return out;
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((s.folder + L"\\" + sub + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            out.push_back({fd.cFileName, s.folder + L"\\" + sub + L"\\" + fd.cFileName, nullptr});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

std::atomic<int> g_temp{0};

} // namespace

std::vector<Source> list(const std::wstring &ini)
{
    std::vector<Source> out;
    const std::wstring engine = parent(ini);
    /* the installed versions: data folders with their install marker */
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((engine + L"\\data_*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring data = engine + L"\\" + fd.cFileName;
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !is_file(data + L"\\gt3pc_install.txt"))
                continue;
            const std::wstring from = leaf(marker_value(data, "source"));
            Source s;
            s.name = trf(L"Installed version: %s", fd.cFileName) + (from.empty() ? L"" : L" - " + from);
            s.folder = data;
            out.push_back(s);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    /* the disc images of the Disc sub-tab (those with a data folder) */
    for (const disc_list::Disc &d : disc_list::load(ini)) {
        if (d.folder.empty() || !is_file(engine + L"\\discs\\" + d.folder + L"\\gt3pc_install.txt"))
            continue;
        Source s;
        s.name = trf(L"Disc image: %s", leaf(d.path).c_str());
        s.folder = engine + L"\\discs\\" + d.folder;
        s.disc = true;
        out.push_back(s);
    }
    /* the mod folders */
    for (const mod_manager::Mod &m : mod_manager::load(ini)) {
        Source s;
        s.name = trf(L"Mod folder: %s", mod_card::read_info(m.folder).title.c_str());
        s.folder = mod_card::full_path(m.folder);
        out.push_back(s);
    }
    return out;
}

Source folder(const std::wstring &path)
{
    Source s;
    s.folder = mod_card::full_path(path);
    s.name = trf(L"Folder: %s", s.folder.c_str());
    return s;
}

std::vector<std::string> regions(const Source &s)
{
    std::vector<std::string> out;
    std::shared_ptr<const disc_files::Disc> disc;
    const std::vector<Old> files = old_files(s, L"database", &disc);
    for (const char *r : {"paramdb_eu", "paramdb_us", "paramdb"}) {
        const std::wstring w = util::widen(r);
        bool has = false;
        for (const Old &o : files)
            has = has || _wcsicmp(o.name.c_str(), (w + L".sqlite3").c_str()) == 0 ||
                  _wcsicmp(o.name.c_str(), (w + L".db").c_str()) == 0;
        if (has)
            out.push_back(r);
    }
    return out;
}

bool read(const Source &s, const std::string &relIn, std::string *bytes, std::wstring *why)
{
    why->clear();
    std::wstring rel = util::widen(relIn);
    for (wchar_t &c : rel)
        if (c == L'/')
            c = L'\\';
    if (!s.disc && is_file(s.folder + L"\\" + rel)) {
        if (read_file(s.folder + L"\\" + rel, bytes))
            return true;
        *why = trf(L"%s cannot be read", (s.folder + L"\\" + rel).c_str());
        return false;
    }
    /* made from the older files of its folder, as the launcher makes it */
    const std::wstring sub = parent(rel), stem = leaf(rel).substr(0, leaf(rel).size() - 8);   /* (".sqlite3") */
    /* the file it is made of: paramdb<r>.db, <config>.gcf, carcolor.db (common), realtime.dat */
    const std::wstring made = _wcsicmp(stem.c_str(), L"common") == 0 ? L"carcolor.db"
                              : _wcsicmp(sub.c_str(), L"gameconf") == 0 ? stem + L".gcf"
                              : _wcsicmp(sub.c_str(), L"text") == 0 ? stem + L".dat"
                                                                     : stem + L".db";
    std::shared_ptr<const disc_files::Disc> disc;
    const std::vector<Old> files = old_files(s, sub, &disc);
    bool any = false;
    for (const Old &o : files)
        any = any || _wcsicmp(o.name.c_str(), made.c_str()) == 0;
    if (!any)
        return false;                       /* (neither: the source does not have it) */
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring top = std::wstring(tmp) + L"gt3launcher_modtool_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
                             std::to_wstring(++g_temp);
    bool ok = util::make_folders(top + L"\\" + sub);
    for (size_t i = 0; ok && i < files.size(); i++) {
        std::string data;
        if (files[i].inDisc != nullptr) {
            std::vector<uint8_t> b;
            ok = disc->whole(*files[i].inDisc, &b);
            data.assign(b.begin(), b.end());
        } else {
            ok = read_file(files[i].path, &data);
        }
        ok = ok && write_file(top + L"\\" + sub + L"\\" + files[i].name, data.data(), data.size());
    }
    std::wstring message;
    if (ok) {
        if (_wcsicmp(sub.c_str(), L"gameconf") == 0)
            gameconf::convert(top, &message);
        else
            databases::convert(top, &message);
        ok = read_file(top + L"\\" + rel, bytes);
        if (!ok)
            *why = message;
    } else {
        *why = trf(L"the files of %s could not be read", sub.c_str());
    }
    remove_tree(top);
    return ok;
}

} // namespace db_source
