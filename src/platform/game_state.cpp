/* game_state.cpp - PC (2026-11-30, ROADMAP 112): the save state system's
 * status, requests and quick save file (game_state.h).  No original: new PC
 * code. */
#include "platform/game_state.h"
#include "platform/log.h"
#include "platform/osd.h"                       /* the hotkeys' NOT IN A RACE */
#include "platform/overlay.h"                   /* SAVE AND QUIT's exit panel */
#include "platform/paths.h"
#include "platform/quick_save_file.h"           /* PC (2026-11-30): the header, the launcher's too */
#include "platform/settings_menu.h"
#include "platform/system_menu.h"
#include "platform/ui_text.h"

#include <windows.h>

/* miniz as libchdr builds it (cmake/chd.cmake: its unity.c's switches, the
 * deflate asked for) */
#define MINIZ_NO_ARCHIVE_APIS
#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#include "miniz.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>

namespace game_state {
namespace {

std::mutex g_lock;
Status g_status;
ULONGLONG g_statusAt;                           /* when it was published (0: never) */

Request g_request = kNone;                      /* waiting for the game */
int g_requestArg;
ULONGLONG g_requestAt;                          /* when it was asked */
Request g_doing = kNone;                        /* taken, not done */
Request g_recent = kNone;                       /* the last one done */
bool g_recentOk;
std::string g_recentText;
ULONGLONG g_recentAt;

bool g_resumeRun;
uint32_t g_layout;

FileInfo g_info;
ULONGLONG g_infoAt;

/* How long a status stays good without a new one (the race's frames publish
 * it 60 times a second; a pause menu frame publishes too). */
constexpr ULONGLONG kStatusMs = 500;
/* How long the menu shows a request's outcome. */
constexpr ULONGLONG kRecentMs = 3000;
/* How long a request waits for a race frame to take it. */
constexpr ULONGLONG kRequestMs = 1000;

/* The file: the header (platform/quick_save_file.h), then each section (tag,
 * unpacked size, packed size, the packed bytes). */
using quick_save_file::Header;

/* PC (2026-11-30): this run's data folder's name ("data_US", a disc's
 * "SCUS_971.02_5F3A9C10"): a quick save resumes only in the one it was made
 * with (the launcher's Play asks for that version's only) */
std::string data_name()
{
    std::string d = paths::data_folder();
    while (!d.empty() && (d.back() == '\\' || d.back() == '/'))
        d.pop_back();
    const size_t slash = d.find_last_of("\\/");
    return slash == std::string::npos ? d : d.substr(slash + 1);
}

bool read_all(const std::string &path, std::vector<uint8_t> *out)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (f == nullptr)
        return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    bool ok = n >= 0;
    if (ok) {
        out->resize((size_t)n);
        ok = n == 0 || fread(out->data(), 1, (size_t)n, f) == (size_t)n;
    }
    fclose(f);
    return ok;
}

} // namespace

/* ---- the status ------------------------------------------------------------ */

void publish(const Status &s)
{
    std::lock_guard<std::mutex> l(g_lock);
    g_status = s;
    g_statusAt = GetTickCount64();
}

Status status()
{
    std::lock_guard<std::mutex> l(g_lock);
    if (g_statusAt == 0 || GetTickCount64() - g_statusAt > kStatusMs) {
        Status none = {};
        return none;
    }
    return g_status;
}

/* ---- the requests ---------------------------------------------------------- */

void request(Request r, int arg)
{
    std::lock_guard<std::mutex> l(g_lock);
    g_request = r;
    g_requestArg = arg;
    g_requestAt = GetTickCount64();
    g_recent = kNone;
}

void hotkey(Request r)
{
    if (!status().race) {
        osd::show(tr("NOT IN A RACE"));
        return;
    }
    request(r, kFromHotkey);
}

Request take(int *arg)
{
    std::lock_guard<std::mutex> l(g_lock);
    const Request r = g_request;
    if (r == kNone)
        return kNone;
    g_request = kNone;
    if (GetTickCount64() - g_requestAt > kRequestMs)
        return kNone;                           /* (a race that ended before taking it) */
    g_doing = r;
    *arg = g_requestArg;
    return r;
}

void done(Request r, bool ok, const char *text)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (g_doing == r)
        g_doing = kNone;
    g_recent = r;
    g_recentOk = ok;
    g_recentText = text != nullptr ? text : "";
    g_recentAt = GetTickCount64();
    g_infoAt = 0;                               /* the file may have changed */
}

Request pending()
{
    std::lock_guard<std::mutex> l(g_lock);
    return g_request != kNone ? g_request : g_doing;
}

Request recent(bool *ok, std::string *text)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (g_recent == kNone || GetTickCount64() - g_recentAt > kRecentMs)
        return kNone;
    *ok = g_recentOk;
    *text = g_recentText;
    return g_recent;
}

bool menu_shown()
{
    return settings_menu::shown() || system_menu::shown();
}

/* ---- the file -------------------------------------------------------------- */

std::string file_path()
{
    return paths::saves_dir() + quick_save_file::kName;
}

bool write_file(const std::vector<Section> &sections, const char *description, uint32_t layout)
{
    Header h = {};
    memcpy(h.magic, quick_save_file::kMagic, sizeof(h.magic));
    h.version = quick_save_file::kVersion;
    h.layout = layout;
    h.savedAt = (int64_t)time(nullptr);
    snprintf(h.description, sizeof(h.description), "%s", description != nullptr ? description : "");
    h.sections = (uint32_t)sections.size();
    snprintf(h.data, sizeof(h.data), "%s", data_name().c_str());   /* PC (2026-11-30): version 2 */

    std::vector<uint8_t> out(sizeof(Header));
    memcpy(out.data(), &h, sizeof(Header));
    size_t raw = 0;
    for (const Section &s : sections) {
        mz_ulong packed = mz_compressBound((mz_ulong)s.data.size());
        std::vector<uint8_t> buf(packed);
        const int r = mz_compress2(buf.data(), &packed, s.data.empty() ? (const unsigned char *)"" : s.data.data(),
                                   (mz_ulong)s.data.size(), MZ_UBER_COMPRESSION);
        if (r != MZ_OK) {
            pclog::write("game state: the quick save's section %.4s could not be packed (%d)", (const char *)&s.tag, r);
            return false;
        }
        const uint32_t words[3] = {s.tag, (uint32_t)s.data.size(), (uint32_t)packed};
        const size_t at = out.size();
        out.resize(at + sizeof(words) + packed);
        memcpy(out.data() + at, words, sizeof(words));
        memcpy(out.data() + at + sizeof(words), buf.data(), packed);
        raw += s.data.size();
    }

    /* saves\ and saves\<engine>\ (none yet: no memory card was written) */
    const std::string dir = paths::saves_dir();
    for (size_t i = dir.find('\\', 3); i != std::string::npos; i = dir.find('\\', i + 1))
        CreateDirectoryA(dir.substr(0, i).c_str(), nullptr);
    const std::string path = file_path();
    const std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (f == nullptr) {
        pclog::write("game state: %s could not be written", tmp.c_str());
        return false;
    }
    const bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    if (fclose(f) != 0 || !ok || !MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileA(tmp.c_str());
        pclog::write("game state: %s could not be written", path.c_str());
        return false;
    }
    pclog::write("game state: quick save written: %s (%u bytes, %u unpacked): %s (%s)", path.c_str(),
                 (unsigned)out.size(), (unsigned)raw, h.description, h.data);
    std::lock_guard<std::mutex> l(g_lock);
    g_infoAt = 0;
    return true;
}

FileInfo file_info()
{
    std::lock_guard<std::mutex> l(g_lock);
    const ULONGLONG now = GetTickCount64();
    if (g_infoAt != 0 && now - g_infoAt < 1000)
        return g_info;
    g_infoAt = now;
    g_info = FileInfo();
    FILE *f = fopen(file_path().c_str(), "rb");
    if (f == nullptr)
        return g_info;
    g_info.exists = true;
    /* (PC 2026-11-30: version 1's header, or 2's with the data folder: a
     * file of another version, unknown, is not readable) */
    uint8_t head[sizeof(Header)];
    const size_t got = fread(head, 1, sizeof(head), f);
    Header h;
    if (quick_save_file::parse(head, got, &h, nullptr)) {
        g_info.description = h.description;
        g_info.savedAt = h.savedAt;
        g_info.readable =
            (g_layout == 0 || h.layout == g_layout) && quick_save_file::same_data(h.data, data_name().c_str());
    }
    fclose(f);
    return g_info;
}

bool read_file(uint32_t layout, std::vector<Section> *sections, std::string *description)
{
    std::vector<uint8_t> file;
    Header h;
    size_t at = 0;
    const std::string path = file_path();
    if (!read_all(path, &file)) {
        pclog::write("game state: no quick save to resume (%s)", path.c_str());
        return false;
    }
    if (!quick_save_file::parse(file.data(), file.size(), &h, &at) || h.layout != layout) {
        pclog::write("game state: the quick save is of another version (file %u / %08X, this game %u / %08X)", h.version,
                     h.layout, quick_save_file::kVersion, layout);
        return false;
    }
    /* PC (2026-11-30): made with another data folder (another version of the
     * game: US, EU, a disc) - its races, cars and texts may differ */
    if (!quick_save_file::same_data(h.data, data_name().c_str())) {
        pclog::write("game state: the quick save was made with %s, this run's data is %s", h.data, data_name().c_str());
        return false;
    }
    *description = h.description;
    sections->clear();
    for (uint32_t i = 0; i < h.sections; i++) {
        uint32_t words[3];
        if (at + sizeof(words) > file.size())
            return false;
        memcpy(words, file.data() + at, sizeof(words));
        at += sizeof(words);
        if (at + words[2] > file.size())
            return false;
        Section s;
        s.tag = words[0];
        s.data.resize(words[1]);
        mz_ulong n = words[1];
        if (words[1] != 0 &&
            (mz_uncompress(s.data.data(), &n, file.data() + at, words[2]) != MZ_OK || n != words[1])) {
            pclog::write("game state: the quick save's section %.4s is damaged", (const char *)&s.tag);
            return false;
        }
        at += words[2];
        sections->push_back(std::move(s));
    }
    return true;
}

bool delete_file()
{
    const bool ok = DeleteFileA(file_path().c_str()) != 0;
    if (ok)
        pclog::write("game state: quick save deleted");
    std::lock_guard<std::mutex> l(g_lock);
    g_infoAt = 0;
    return ok;
}

void set_layout(uint32_t layout)
{
    std::lock_guard<std::mutex> l(g_lock);
    g_layout = layout;
    g_infoAt = 0;
}

/* ---- resuming -------------------------------------------------------------- */

bool resume()
{
    return system_menu::restart_to_resume();
}

void set_resume_run()
{
    g_resumeRun = true;
}

bool resume_run()
{
    return g_resumeRun;
}

bool quit_game()
{
    return system_menu::exit_game();
}

/* ---- SAVE AND QUIT's exit ------------------------------------------------- */

namespace {
std::atomic<ULONGLONG> g_exitAt{0};             /* when it began (0: none) */
std::atomic<bool> g_exitQuit{false};            /* the window asked to close */
constexpr ULONGLONG kExitMs = 3000;
} // namespace

void begin_exit()
{
    settings_menu::hide();
    system_menu::hide();
    pclog::write("game state: saved; the game exits in 3 seconds");
    g_exitAt = GetTickCount64();
}

bool exiting()
{
    return g_exitAt.load() != 0;
}

void present(ID3D11RenderTargetView *bb)
{
    using overlay::rgba;
    const ULONGLONG at = g_exitAt.load();
    if (at == 0)
        return;
    const ULONGLONG gone = GetTickCount64() - at;
    if (gone >= kExitMs && !g_exitQuit.load())
        g_exitQuit = quit_game();               /* (false while a memory card is written: the next frame) */
    if (bb == nullptr || !overlay::begin())
        return;
    int bw, bh;
    overlay::size(&bw, &bh);
    overlay::rect(0.0f, 0.0f, (float)bw, (float)bh, rgba(0, 0, 0, 255));
    const int left = (int)((kExitMs - std::min(gone, kExitMs - 1)) + 999) / 1000;
    const std::string line1 = tr("SAVE SUCCESSFUL.");
    const std::string line2 = trf("EXITING GAME... %d", std::max(1, std::min(3, left)));
    /* (the short message's text size, osd.cpp: twice the panels'; a line is
     * 7 of it high) */
    const int unit = std::max(1, bh / 540), s = unit * 2;
    const float lineH = 7.0f * s, pad = 10.0f * unit, gap = 3.0f * s;
    const float tw = std::max(overlay::text_width(line1.c_str(), s), overlay::text_width(line2.c_str(), s));
    const float w = tw + 2.0f * pad, h = 2.0f * lineH + gap + 2.0f * pad;
    const float x = ((float)bw - w) * 0.5f, y = ((float)bh - h) * 0.5f;
    overlay::rect(x, y, w, h, rgba(24, 24, 28, 255));
    overlay::rect(x, y, w, 2.0f * unit, rgba(255, 200, 80, 255));
    overlay::text(x + pad, y + pad, s, line1.c_str(), rgba(255, 200, 80, 255));
    overlay::text(x + pad, y + pad + lineH + gap, s, line2.c_str(), rgba(235, 235, 235, 255));
    overlay::end(bb);
}

} // namespace game_state
