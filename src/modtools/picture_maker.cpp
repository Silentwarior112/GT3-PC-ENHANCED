/* picture_maker.cpp - the game as the Tools window's car picture maker
 * (picture_maker.h).  No original: new PC code (2026-12-05, ROADMAP 121).
 * PC (2026-12-06, ROADMAP 126): a Maker each caller (was one for the Add-on
 * cars tab), the functions below taking theirs as `g'. */
#include "modtools/picture_maker.h"

#include "launcher/util.h"
#include "platform/car_addon_files.h"       /* kForcedOnEnv */
#include "platform/car_picture_link.h"      /* kArgW, kLogName (its header alone: the pipes' other end) */
#include "platform/ui_text.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace picture_maker {

class Maker {
public:
    HWND wnd = nullptr;
    UINT msg = 0;
    std::wstring ini, dir, exe;             /* the engine's settings file, its folder (with '\'), its game */
    Options options;
    std::wstring logName;                   /* the game's log (options.log or kLogName) */
    int number = 0;                         /* its work folder's (the makers of this launcher counted) */
    std::wstring work;                      /* the work folder, with '\' ("": not made yet) */
    std::thread thread;
    std::mutex lock;
    std::condition_variable wake;
    bool quit = false;
    std::atomic<bool> quitting{false};      /* (the worker's waits look at it) */
    std::atomic<bool> abort{false};         /* PC (2026-12-06): cancel(): the game ended now */
    /* what waits: the colours asked for last, the pictures to keep, the newest of each slot */
    bool hasColors = false;
    Request colors;
    std::deque<Request> files;
    bool hasSlot[kSlots] = {};
    Request slots[kSlots];
    /* the game (the worker's alone) */
    HANDLE process = nullptr, job = nullptr, toGame = nullptr, fromGame = nullptr;
    uint64_t stamp = 0;
    std::wstring forced;
    std::string buf;                        /* what it wrote, not yet a line */
    /* usable(): the game's file looked at */
    ULONGLONG exeSize = 0;
    FILETIME exeTime = {};
    int exeOk = -1;                         /* -1: not looked at */
};

namespace {

constexpr const wchar_t *kGameExe = L"gt3pc.exe";
constexpr const wchar_t *kWorkPrefix = L"gt3pc_carpics_";
/* The waits: the game's start (a first start builds its caches), a car's
 * model (and the lists: a few hundred cars set up), a picture; and how long
 * the game stays when nothing is asked. */
constexpr DWORD kStartMs = 120000, kCarMs = 60000, kPictureMs = 120000, kIdleMs = 180000;
/* How long a game asked to end is given: one that is to start anew, one of a
 * window that closes or a run stopped. */
constexpr DWORD kStopMs = 3000, kQuitMs = 400;

std::atomic<int> g_makers{0};

void tell_state(Maker *g, State s)
{
    PostMessageW(g->wnd, g->msg + 1, (WPARAM)s, 0);
}

/* ---- the work folder -------------------------------------------------------------------- */

/* The code page can spell the path: the game reads --shared as ANSI
 * (platform/paths.cpp). */
bool ansi_can_spell(const std::wstring &s)
{
    BOOL lossy = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, s.c_str(), (int)s.size(), nullptr, 0, nullptr, &lossy);
    return !lossy;
}

/* %TEMP%\gt3pc_carpics_<process>_<n>\ - by its short name when the code
 * page cannot spell the long one (a user name in another script), else a
 * folder of the engine's (the game's own folder is spelled by the code page,
 * or the game could not run there). */
bool make_work(Maker *g)
{
    if (!g->work.empty())
        return true;
    const std::wstring name = kWorkPrefix + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(g->number);
    wchar_t temp[MAX_PATH + 2] = L"";
    const DWORD n = GetTempPathW(MAX_PATH + 1, temp);
    std::vector<std::wstring> tries;
    if (n > 0 && n <= MAX_PATH) {
        tries.push_back(std::wstring(temp) + name);
        wchar_t shortPath[MAX_PATH + 2];
        const DWORD s = GetShortPathNameW(temp, shortPath, MAX_PATH + 1);
        if (s > 0 && s <= MAX_PATH)
            tries.push_back(util::with_slash(shortPath) + name);
    }
    tries.push_back(g->dir + name);
    for (const std::wstring &t : tries) {
        if (!ansi_can_spell(t) || !util::make_folders(t))
            continue;
        g->work = t + L"\\";
        return true;
    }
    return false;
}

/* The folder and what is in it, gone.  Only a folder this module names
 * (kWorkPrefix); a link in it is removed as a link, never followed. */
void remove_tree(const std::wstring &dir, int depth = 0)
{
    if (depth > 8 || dir.find(kWorkPrefix) == std::wstring::npos)
        return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = fd.cFileName;
            if (name == L"." || name == L"..")
                continue;
            const std::wstring path = dir + L"\\" + name;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                    remove_tree(path, depth + 1);
                else
                    RemoveDirectoryW(path.c_str());
            } else {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY)
                    SetFileAttributesW(path.c_str(), fd.dwFileAttributes & ~FILE_ATTRIBUTE_READONLY);
                DeleteFileW(path.c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

/* ---- the game's process ----------------------------------------------------------------- */

bool game_alive(Maker *g)
{
    return g->process != nullptr && WaitForSingleObject(g->process, 0) == WAIT_TIMEOUT;
}

void close_handles(Maker *g)
{
    for (HANDLE *h : {&g->toGame, &g->fromGame, &g->process, &g->job})
        if (*h != nullptr) {
            CloseHandle(*h);
            *h = nullptr;
        }
    g->buf.clear();
}

/* The game ended: asked to (it ends by itself when its pipe does), then
 * made to.  It holds nothing that an end in the middle would spoil (its
 * settings and its pictures are the work folder's, removed with it), so the
 * window that closes, or a run that is stopped, does not wait for a game
 * that is still starting. */
void stop_game(Maker *g)
{
    if (g->process == nullptr)
        return;
    const bool fast = g->quitting.load() || g->abort.load();
    if (game_alive(g) && g->toGame != nullptr) {
        DWORD done = 0;
        WriteFile(g->toGame, "quit\n", 5, &done, nullptr);
        CloseHandle(g->toGame);
        g->toGame = nullptr;
        if (WaitForSingleObject(g->process, fast ? kQuitMs : kStopMs) == WAIT_TIMEOUT)
            TerminateProcess(g->process, 1);
    } else if (game_alive(g)) {
        TerminateProcess(g->process, 1);
    }
    WaitForSingleObject(g->process, 2000);
    close_handles(g);
    tell_state(g, kStopped);
}

bool send(Maker *g, const std::string &line)
{
    if (g->toGame == nullptr)
        return false;
    const std::string out = line + "\n";
    size_t at = 0;
    while (at < out.size()) {
        DWORD done = 0;
        if (!WriteFile(g->toGame, out.data() + at, (DWORD)(out.size() - at), &done, nullptr) || done == 0)
            return false;
        at += done;
    }
    return true;
}

/* The game's next line; false with why ("" when the maker is closing or
 * stopped): it ended, or said nothing for `ms'. */
bool receive(Maker *g, std::string *line, DWORD ms, std::wstring *why)
{
    const ULONGLONG until = GetTickCount64() + ms;
    for (;;) {
        const size_t nl = g->buf.find('\n');
        if (nl != std::string::npos) {
            *line = g->buf.substr(0, nl);
            g->buf.erase(0, nl + 1);
            if (!line->empty() && line->back() == '\r')
                line->pop_back();
            return true;
        }
        if (g->quitting.load() || g->abort.load()) {
            why->clear();
            return false;
        }
        DWORD avail = 0;
        const bool open = g->fromGame != nullptr && PeekNamedPipe(g->fromGame, nullptr, 0, nullptr, &avail, nullptr);
        if (open && avail != 0) {
            char tmp[4096];
            DWORD got = 0;
            if (ReadFile(g->fromGame, tmp, std::min<DWORD>(avail, sizeof(tmp)), &got, nullptr) && got != 0)
                g->buf.append(tmp, got);
            continue;
        }
        if (!open || !game_alive(g)) {
            /* (what it wrote last is read above before this is seen: the pipe keeps it) */
            if (open && PeekNamedPipe(g->fromGame, nullptr, 0, nullptr, &avail, nullptr) && avail != 0)
                continue;
            *why = trf(L"The game ended without an answer (its notes: %s beside %s).", g->logName.c_str(), kGameExe);
            return false;
        }
        if (GetTickCount64() > until) {
            *why = trf(L"The game did not answer (its notes: %s beside %s).", g->logName.c_str(), kGameExe);
            return false;
        }
        Sleep(10);
    }
}

std::vector<std::string> split(const std::string &s)
{
    std::vector<std::string> out;
    size_t at = 0;
    for (;;) {
        const size_t e = s.find('\t', at);
        out.push_back(s.substr(at, e == std::string::npos ? std::string::npos : e - at));
        if (e == std::string::npos)
            break;
        at = e + 1;
    }
    return out;
}

/* The launcher's environment with `forced' named as the add-on that is on
 * (none: the variable left out), the names in order as Windows keeps them. */
std::wstring environment(const std::wstring &forced)
{
    const std::wstring name = car_addon_files::kForcedOnEnv;
    std::vector<std::wstring> vars;
    if (LPWCH e = GetEnvironmentStringsW()) {
        for (const wchar_t *p = e; *p != L'\0'; p += wcslen(p) + 1) {
            const std::wstring v = p;
            if (v.size() > name.size() && v[name.size()] == L'=' && _wcsnicmp(v.c_str(), name.c_str(), name.size()) == 0)
                continue;
            vars.push_back(v);
        }
        FreeEnvironmentStringsW(e);
    }
    if (!forced.empty()) {
        const std::wstring add = name + L"=" + forced;
        auto at = vars.begin();
        while (at != vars.end() && ((*at)[0] == L'=' || _wcsicmp(at->substr(0, at->find(L'=')).c_str(), name.c_str()) < 0))
            ++at;
        vars.insert(at, add);
    }
    std::wstring block;
    for (const std::wstring &v : vars) {
        block += v;
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

/* gt3pc.exe has the picture maker: its argument's text is in the file (an
 * earlier game would take the command line for a normal start and open its
 * window). */
bool exe_has_maker(const std::wstring &exe)
{
    HANDLE f = CreateFileW(exe.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    const std::string needle = util::narrow(car_picture_link::kArgW);
    std::string hold;                       /* (a chunk's end kept: the text may sit across two) */
    std::vector<char> chunk(1 << 20);
    bool found = false;
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(f, chunk.data(), (DWORD)chunk.size(), &got, nullptr) || got == 0)
            break;
        hold.append(chunk.data(), got);
        if (hold.find(needle) != std::string::npos) {
            found = true;
            break;
        }
        if (hold.size() > needle.size())
            hold.erase(0, hold.size() - needle.size());
    }
    CloseHandle(f);
    return found;
}

bool check_exe(Maker *g, std::wstring *why)
{
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    if (!GetFileAttributesExW(g->exe.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        *why = trf(L"The game (%s) was not found in %s: it draws the pictures.", kGameExe, g->dir.c_str());
        return false;
    }
    const ULONGLONG size = ((ULONGLONG)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    if (g->exeOk < 0 || size != g->exeSize || CompareFileTime(&a.ftLastWriteTime, &g->exeTime) != 0) {
        g->exeSize = size;
        g->exeTime = a.ftLastWriteTime;
        g->exeOk = exe_has_maker(g->exe) ? 1 : 0;
    }
    if (g->exeOk == 0) {
        *why = trf(L"This engine's game (%s) is from before the picture maker: it needs a newer build.", kGameExe);
        return false;
    }
    return true;
}

/* A path for the game's command line, quoted: no '\' before the closing
 * quote (it would escape it). */
std::wstring quoted(std::wstring path)
{
    while (!path.empty() && (path.back() == L'\\' || path.back() == L'/'))
        path.pop_back();
    return L"\"" + path + L"\"";
}

/* Starts the game for a request and waits until it is ready. */
bool start_game(Maker *g, const Request &r, std::wstring *why)
{
    {
        std::lock_guard<std::mutex> hold(g->lock);     /* (usable() reads the same notes on the window's thread) */
        if (!check_exe(g, why))
            return false;
    }
    if (!make_work(g)) {
        *why = tr(L"No work folder could be made for the game (the temporary files' folder).");
        return false;
    }
    SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
    HANDLE gameIn = nullptr, gameOut = nullptr;
    if (!CreatePipe(&gameIn, &g->toGame, &sa, 0) || !CreatePipe(&g->fromGame, &gameOut, &sa, 0)) {
        *why = trf(L"The game could not be started: %s.", util::system_error_text(GetLastError()).c_str());
        for (HANDLE h : {gameIn, gameOut})
            if (h != nullptr)
                CloseHandle(h);
        close_handles(g);
        return false;
    }
    SetHandleInformation(g->toGame, HANDLE_FLAG_INHERIT, 0);    /* (this end stays here) */
    SetHandleInformation(g->fromGame, HANDLE_FLAG_INHERIT, 0);

    /* the game inherits its two pipe ends and nothing else of the launcher's */
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<char> attr(size);
    LPPROC_THREAD_ATTRIBUTE_LIST list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr.data());
    HANDLE inherit[2] = {gameIn, gameOut};
    STARTUPINFOEXW si = {};
    si.StartupInfo.cb = sizeof(si);
    const bool listed = InitializeProcThreadAttributeList(list, 1, 0, &size) &&
                        UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit),
                                                  nullptr, nullptr);
    si.lpAttributeList = listed ? list : nullptr;

    std::wstring cmd = L"\"" + g->exe + L"\" " + car_picture_link::kArgW + L" " +
                       std::to_wstring((unsigned long long)(uintptr_t)gameIn) + L" " +
                       std::to_wstring((unsigned long long)(uintptr_t)gameOut) + L" --shared " + quoted(g->work);
    /* PC (2026-12-06, ROADMAP 126): another data folder, another log */
    if (!g->options.data.empty())
        cmd += L" --data " + quoted(g->options.data);
    if (!g->options.log.empty())
        cmd += std::wstring(L" ") + car_picture_link::kLogArgW + L" " + util::widen(g->options.log);
    std::wstring env = environment(r.addonOff ? r.addon : std::wstring());
    PROCESS_INFORMATION pi = {};
    const BOOL started = CreateProcessW(g->exe.c_str(), &cmd[0], nullptr, nullptr, TRUE,
                                        (listed ? EXTENDED_STARTUPINFO_PRESENT : 0) | CREATE_UNICODE_ENVIRONMENT, &env[0],
                                        g->dir.c_str(), &si.StartupInfo, &pi);
    const DWORD error = GetLastError();
    if (listed)
        DeleteProcThreadAttributeList(list);
    CloseHandle(gameIn);
    CloseHandle(gameOut);
    if (!started) {
        *why = trf(L"The game could not be started: %s.", util::system_error_text(error).c_str());
        close_handles(g);
        return false;
    }
    CloseHandle(pi.hThread);
    g->process = pi.hProcess;
    /* the game ends with the launcher, however the launcher ends */
    g->job = CreateJobObjectW(nullptr, nullptr);
    if (g->job != nullptr) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(g->job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        AssignProcessToJobObject(g->job, g->process);
    }
    g->stamp = r.stamp;
    g->forced = r.addonOff ? r.addon : std::wstring();
    tell_state(g, kStarting);

    std::string line;
    if (!receive(g, &line, kStartMs, why)) {
        stop_game(g);
        return false;
    }
    const std::vector<std::string> f = split(line);
    if (f[0] != "ready") {
        *why = trf(L"The game could not start as the picture maker: %s.",
                   util::widen(f.size() > 1 ? f[1] : line).c_str());
        stop_game(g);
        return false;
    }
    tell_state(g, kReady);
    return true;
}

bool ensure_game(Maker *g, const Request &r, std::wstring *why)
{
    if (game_alive(g) && g->stamp == r.stamp && (!r.addonOff || _wcsicmp(g->forced.c_str(), r.addon.c_str()) == 0))
        return true;
    stop_game(g);
    return start_game(g, r, why);
}

/* ---- the requests ----------------------------------------------------------------------- */

/* PC (2026-12-06, ROADMAP 126): "cars" / "tests" - the game's lists, four
 * fields a car after the count. */
void serve_list(Maker *g, const Request &r, Answer *a)
{
    const char *word = r.kind == kCars ? "cars" : "tests";
    std::string line;
    if (!send(g, word) || !receive(g, &line, kCarMs, &a->why)) {
        stop_game(g);
        return;
    }
    const std::vector<std::string> f = split(line);
    if (f[0] != word || f.size() < 2) {
        a->why = trf(L"The game did not give its list of cars: %s.", util::widen(f.size() > 1 ? f[1] : line).c_str());
        return;
    }
    const int n = atoi(f[1].c_str());
    for (int i = 0; i < n && (size_t)(5 + 4 * i) < f.size(); i++) {
        Listed c;
        /* (a car: its "#<code>" as the game gives it; a test: its name - "@" before it asks for the test's car) */
        c.car = (r.kind == kTests ? "@" : "") + f[(size_t)(2 + 4 * i)];
        c.model = f[(size_t)(3 + 4 * i)];
        c.number = atoi(f[(size_t)(4 + 4 * i)].c_str());
        c.name = util::widen(f[(size_t)(5 + 4 * i)]);
        a->listed.push_back(std::move(c));
    }
    /* PC (2026-12-08, ROADMAP 131): then "addons", their count, each add-on
     * car's "#<code>" (a game before it says none) */
    const size_t tail = (size_t)(2 + 4 * std::max(0, n));
    if (r.kind == kCars && tail + 1 < f.size() && f[tail] == "addons") {
        const int m = atoi(f[tail + 1].c_str());
        for (int i = 0; i < m && tail + 2 + (size_t)i < f.size(); i++)
            for (Listed &c : a->listed)
                if (_stricmp(c.car.c_str(), f[tail + 2 + (size_t)i].c_str()) == 0)
                    c.addon = true;
    }
    a->ok = true;
}

/* PC (2026-12-08, ROADMAP 131): "logos <folder>" - the dealers' cars' name
 * logos into the work folder's logos\; the cars, a label and a model each. */
void serve_logos(Maker *g, Answer *a)
{
    const std::wstring folder = g->work + L"logos\\";
    CreateDirectoryW(folder.c_str(), nullptr);
    std::string line;
    if (!send(g, "logos\t" + util::narrow(folder)) || !receive(g, &line, kCarMs, &a->why)) {
        stop_game(g);
        return;
    }
    const std::vector<std::string> f = split(line);
    if (f[0] != "logos" || f.size() < 2) {
        a->why = trf(L"The game did not give the dealers' logos: %s.", util::widen(f.size() > 1 ? f[1] : line).c_str());
        return;
    }
    const int n = atoi(f[1].c_str());
    for (int i = 0; i < n && (size_t)(3 + 2 * i) < f.size(); i++) {
        Listed c;
        c.car = f[(size_t)(2 + 2 * i)];
        c.model = f[(size_t)(3 + 2 * i)];
        a->listed.push_back(std::move(c));
    }
    a->file = folder;
    a->ok = true;
}

/* PC (2026-12-09, ROADMAP 145): a view as a request's view= has it (the
 * game's parse_views: 13 figures and its colour) */
std::string view_text(const std::vector<View> &views)
{
    std::string out;
    for (size_t i = 0; i < views.size() && i < 2; i++) {
        if (i > 0)
            out += ';';
        for (int k = 0; k < kFigures; k++) {
            char b[32];
            snprintf(b, sizeof(b), "%.6g,", views[i].figure[k]);
            out += b;
        }
        out += views[i].second ? '1' : '0';
    }
    return out;
}

/* PC (2026-12-09, ROADMAP 145): "views <style>" - the style's views (a game
 * before it: "not understood") */
void serve_views(Maker *g, const Request &r, Answer *a)
{
    std::string line;
    if (!send(g, "views\t" + std::to_string(r.style)) || !receive(g, &line, kCarMs, &a->why)) {
        stop_game(g);
        return;
    }
    const std::vector<std::string> f = split(line);
    if (f[0] != "views" || f.size() < 2) {
        a->why = f.size() > 1 && f[1] == "not understood"
                     ? std::wstring(tr(L"This engine's game is older than the picture style window: build or update it."))
                     : trf(L"The game did not give the style's figures: %s.",
                           util::widen(f.size() > 1 ? f[1] : line).c_str());
        return;
    }
    const int n = atoi(f[1].c_str());
    for (int i = 0; i < n && i < 2 && (size_t)(2 + i) < f.size(); i++) {
        View v;
        const char *s = f[(size_t)(2 + i)].c_str();
        int k = 0;
        for (; k <= kFigures + 1; k++) {        /* (the figures, its colour, its turn) */
            char *end = nullptr;
            const double d = strtod(s, &end);
            if (end == s)
                break;
            if (k < kFigures)
                v.figure[k] = d;
            else if (k == kFigures)
                v.second = d != 0.0;
            else
                v.turn = d;
            s = *end == ',' ? end + 1 : end;
        }
        if (k < kFigures) {
            a->views.clear();
            a->why = tr(L"The game did not give the style's figures.");
            return;
        }
        a->views.push_back(v);
    }
    a->ok = !a->views.empty();
    if (!a->ok && a->why.empty())
        a->why = tr(L"The game did not give the style's figures.");
}

/* PC (2026-12-11, ROADMAP 154): a game before the wheels' pictures says
 * "not understood" to "wheels", "no such picture style" (or, the car first,
 * "the request names no car ...") to a wheel's picture */
std::wstring wheel_error(const std::vector<std::string> &f, const std::string &line, const wchar_t *fmt)
{
    const std::string said = f.size() > 1 ? f[1] : line;
    if (said == "not understood" || said == "no such picture style" || said.find("names no car") != std::string::npos)
        return tr(L"This engine's game is older than the wheel pictures: build or update it.");
    return trf(fmt, util::widen(said).c_str());
}

/* PC (2026-12-11, ROADMAP 154): "wheels" - the game's wheels, three fields
 * each after the count: its name, 1 when the game has its menu model, 1 for
 * a wheel add-on's. */
void serve_wheels(Maker *g, Answer *a)
{
    std::string line;
    if (!send(g, "wheels") || !receive(g, &line, kCarMs, &a->why)) {
        stop_game(g);
        return;
    }
    const std::vector<std::string> f = split(line);
    if (f[0] != "wheels" || f.size() < 2) {
        a->why = wheel_error(f, line, N_(L"The game did not give its list of wheels: %s."));
        return;
    }
    const int n = atoi(f[1].c_str());
    for (int i = 0; i < n && (size_t)(4 + 3 * i) < f.size(); i++) {
        Listed c;
        c.model = f[(size_t)(2 + 3 * i)];
        c.number = atoi(f[(size_t)(3 + 3 * i)].c_str());
        c.addon = f[(size_t)(4 + 3 * i)] == "1";
        c.name = util::widen(c.model);
        a->listed.push_back(std::move(c));
    }
    a->ok = true;
}

/* PC (2026-12-11, ROADMAP 154): a wheel's picture - its name, its add-on's
 * menu model file, the size; the game's own figures, lights and colours */
void serve_wheel_picture(Maker *g, const Request &r, const std::wstring &file, Answer *a)
{
    std::string req = "make\tstyle=" + std::to_string(kStyleWheel) + "\twheel=" + r.wheel + "\tw=" +
                      std::to_string(r.width) + "\th=" + std::to_string(r.height);
    if (!r.wheelFile.empty())
        req += "\twheelfile=" + util::narrow(r.wheelFile);
    std::string line;
    if (!send(g, req + "\tout=" + util::narrow(file)) || !receive(g, &line, kPictureMs, &a->why)) {
        stop_game(g);
        return;
    }
    const std::vector<std::string> f = split(line);
    if (f[0] != "done") {
        a->why = wheel_error(f, line, N_(L"The game could not draw the picture: %s."));
        return;
    }
    a->file = file;
    a->ok = true;
}

void serve(Maker *g, const Request &r, Answer *a)
{
    a->kind = r.kind;
    a->slot = r.slot;
    a->serial = r.serial;
    a->width = r.width;
    a->height = r.height;
    if (!ensure_game(g, r, &a->why))
        return;
    std::string line;
    if (r.kind == kCars || r.kind == kTests) {
        serve_list(g, r, a);
        return;
    }
    if (r.kind == kLogos) {                 /* PC (2026-12-08, ROADMAP 131) */
        serve_logos(g, a);
        return;
    }
    if (r.kind == kViews) {                 /* PC (2026-12-09, ROADMAP 145) */
        serve_views(g, r, a);
        return;
    }
    if (r.kind == kWheels) {                /* PC (2026-12-11, ROADMAP 154) */
        serve_wheels(g, a);
        return;
    }
    if (r.kind == kColors) {
        if (!send(g, "car\t" + r.car) || !receive(g, &line, kCarMs, &a->why)) {
            stop_game(g);
            return;
        }
        const std::vector<std::string> f = split(line);
        if (f[0] != "colors" || f.size() < 2) {
            a->why = trf(L"The game has no picture of %s: %s.", util::widen(r.car).c_str(),
                         util::widen(f.size() > 1 ? f[1] : line).c_str());
            return;
        }
        const int n = atoi(f[1].c_str());
        for (int i = 0; i < n && (size_t)(3 + 2 * i) < f.size(); i++) {
            Color c;
            const unsigned long rgb = strtoul(f[(size_t)(2 + 2 * i)].c_str(), nullptr, 16);
            c.rgb = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
            c.name = util::widen(f[(size_t)(3 + 2 * i)]);
            a->colors.push_back(std::move(c));
        }
        a->ok = true;
        return;
    }
    const std::wstring file = g->work + r.name;
    DeleteFileW(file.c_str());
    if (r.style == kStyleWheel) {           /* PC (2026-12-11, ROADMAP 154) */
        serve_wheel_picture(g, r, file, a);
        return;
    }
    char head[256];
    snprintf(head, sizeof(head), "\tstyle=%d\tcolor1=%d\tcolor2=%d\tbg=%02X%02X%02X\talpha=%d\tw=%d\th=%d\tlights=4",
             r.style, r.color1, r.color2, (unsigned)GetRValue(r.background), (unsigned)GetGValue(r.background),
             (unsigned)GetBValue(r.background), r.alpha ? 1 : 0, r.width, r.height);
    /* PC (2026-12-07): each car's front wheels, when chosen (else the style's) */
    std::string wheels;
    if (r.wheels[0] != kWheelsStyle || r.wheels[1] != kWheelsStyle) {
        auto word = [](int w) {
            return w == kWheelsLeft ? "left" : w == kWheelsStraight ? "straight" : w == kWheelsRight ? "right" : "style";
        };
        wheels = std::string("\twheels=") + word(r.wheels[0]) + "," + word(r.wheels[1]);
    }
    /* PC (2026-12-09, ROADMAP 145): the picture style window's figures */
    if (!r.views.empty())
        wheels += "\tview=" + view_text(r.views);
    if (!send(g, "make\tcar=" + r.car + head + wheels + "\tout=" + util::narrow(file)) ||
        !receive(g, &line, kPictureMs, &a->why)) {
        stop_game(g);
        return;
    }
    const std::vector<std::string> f = split(line);
    if (f[0] != "done") {
        a->why = trf(L"The game could not draw the picture: %s.", util::widen(f.size() > 1 ? f[1] : line).c_str());
        return;
    }
    a->file = file;
    a->ok = true;
}

/* The next request to serve (the lock held): the colours first (the
 * pictures wait for them), the files to keep (and the lists), then the
 * slots. */
bool take(Maker *g, Request *r)
{
    if (g->hasColors) {
        *r = g->colors;
        g->hasColors = false;
        return true;
    }
    if (!g->files.empty()) {
        *r = g->files.front();
        g->files.pop_front();
        return true;
    }
    for (int i = 0; i < kSlots; i++)
        if (g->hasSlot[i]) {
            *r = g->slots[i];
            g->hasSlot[i] = false;
            return true;
        }
    return false;
}

void worker(Maker *g)
{
    for (;;) {
        Request r;
        bool stopNow = false;
        {
            std::unique_lock<std::mutex> hold(g->lock);
            ULONGLONG idleSince = GetTickCount64();
            for (;;) {
                if (g->quit)
                    break;
                if (g->abort.load()) {      /* PC (2026-12-06): cancel() */
                    stopNow = true;
                    break;
                }
                if (take(g, &r))
                    break;
                if (g->process == nullptr) {
                    g->wake.wait(hold);
                    continue;
                }
                /* the game waits with it: let go when nothing was asked for long */
                g->wake.wait_for(hold, std::chrono::milliseconds(1000));
                if (!g->quit && !g->abort.load() && GetTickCount64() - idleSince >= kIdleMs) {
                    hold.unlock();
                    stop_game(g);
                    hold.lock();
                    idleSince = GetTickCount64();
                }
            }
            if (g->quit)
                break;
        }
        if (stopNow) {
            stop_game(g);                   /* (quickly: abort is still set) */
            g->abort = false;
            continue;
        }
        Answer *a = new Answer();
        serve(g, r, a);
        if (g->quitting.load() || !PostMessageW(g->wnd, g->msg, 0, (LPARAM)a))
            delete a;
    }
    stop_game(g);
}

} // namespace

Maker *open(HWND wnd, UINT msg, const std::wstring &ini, const Options &options)
{
    Maker *g = new Maker();
    g->wnd = wnd;
    g->msg = msg;
    g->ini = ini;
    g->options = options;
    g->logName = util::widen(options.log.empty() ? std::string(car_picture_link::kLogName) : options.log);
    g->number = ++g_makers;
    const size_t slash = ini.find_last_of(L"\\/");
    g->dir = slash == std::wstring::npos ? std::wstring() : ini.substr(0, slash + 1);
    g->exe = g->dir + kGameExe;
    g->thread = std::thread(worker, g);
    return g;
}

bool usable(Maker *g, std::wstring *why)
{
    if (g == nullptr)
        return false;
    std::lock_guard<std::mutex> hold(g->lock);
    return check_exe(g, why);
}

void ask(Maker *g, const Request &r)
{
    if (g == nullptr)
        return;
    {
        std::lock_guard<std::mutex> hold(g->lock);
        if (r.kind == kColors) {
            g->colors = r;
            g->hasColors = true;
        } else if (r.slot >= 0 && r.slot < kSlots && r.kind == kPicture) {
            g->slots[r.slot] = r;
            g->hasSlot[r.slot] = true;
        } else {
            g->files.push_back(r);
        }
    }
    g->wake.notify_one();
}

void cancel(Maker *g)
{
    if (g == nullptr)
        return;
    {
        std::lock_guard<std::mutex> hold(g->lock);
        g->hasColors = false;
        g->files.clear();
        for (bool &s : g->hasSlot)
            s = false;
        g->abort = true;
    }
    g->wake.notify_one();
}

void close(Maker *g)
{
    if (g == nullptr)
        return;
    {
        std::lock_guard<std::mutex> hold(g->lock);
        g->quit = true;
    }
    g->quitting = true;
    g->wake.notify_one();
    if (g->thread.joinable())
        g->thread.join();
    /* the answers posted and not fetched */
    MSG m;
    while (PeekMessageW(&m, g->wnd, g->msg, g->msg, PM_REMOVE))
        delete reinterpret_cast<Answer *>(m.lParam);
    if (!g->work.empty()) {
        std::wstring dir = g->work;
        dir.pop_back();
        remove_tree(dir);
    }
    delete g;
}

} // namespace picture_maker
