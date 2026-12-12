/* picture_packs.cpp - the Tools window's Picture packs page (picture_packs.h).
 * No original: new PC code (2026-12-06, ROADMAP 126). */
#include "modtools/picture_packs.h"

#include "launcher/install.h"
#include "launcher/util.h"
#include "modtools/dealer_cars.h"           /* PC (2026-12-08, ROADMAP 131): the dealer pictures' cars */
#include "modtools/dealer_presets.h"
#include "modtools/picture_maker.h"
#include "platform/car_addons.h"            /* kThumbsFolder, kMiniFolder: where the game reads the packs */
#include "platform/modscript.h"             /* read_text */
#include "platform/ui_text.h"

#include <commctrl.h>

#include <algorithm>
#include <map>
#include <set>
#include <vector>

namespace picture_packs {
namespace {

constexpr const wchar_t *kClass = L"GT3LauncherPicturePacks";
constexpr UINT kMsgAnswer = WM_APP + 31;    /* picture_maker's answers; + 1: its state */
/* The game's log for a run (the Add-on cars tab's game has the usual
 * gt3pc_carpics.log: the two may run at once). */
constexpr const char *kRunLog = "gt3pc_carpacks.log";
constexpr const wchar_t *kWorkFile = L"pack.png";

/* Layout, in 96-DPI units.  PC (2026-12-08, ROADMAP 131): the packs' controls
 * a column of kPacksW (the page's width before), the dealer pictures' cars
 * beside it; kHintH 56 before (the hint as wide as the page). */
constexpr int kM = 10, kGap = 8, kHintH = 40, kBtnW = 130, kBtnH = 28, kRowH = 24, kRowGap = 6;
constexpr int kLabelW = 120, kNumW = 56, kComboW = 170, kIndent = 22, kBrowseW = 100, kPacksW = 470, kColumnGap = 16;

enum : int {
    IDC_HINT = 4401, IDC_VERSION, IDC_OUT, IDC_BROWSE, IDC_FORCE, IDC_MAKE, IDC_STOP, IDC_PROGRESS, IDC_STATUS, IDC_LOG,
    /* a pack's controls: + kPerPack for the second */
    IDC_PACK = 4420, IDC_PACKSIZE, IDC_PACKW, IDC_PACKH, kPerPack = 10
};

enum { kThumbs, kMinis, kDealers, kWheels, kPacks };  /* PC (2026-12-08, ROADMAP 131): kDealers; PC
                                                         (2026-12-11, ROADMAP 154): kWheels */

/* The packs: their folders (the game's names), the picture's style, the
 * discs' size of it and the multiple of it first offered, its background.
 * PC (2026-12-08, ROADMAP 131): car_dealerbg - a style, colours, a
 * background each car (style kPerCar: dealer_presets.h). */
constexpr int kPerCar = -1;
const struct {
    const wchar_t *folder;
    const wchar_t *title;
    int style, baseW, baseH, times;
    bool alpha;
    COLORREF background;
} kPack[kPacks] = {
    {car_addons::kThumbsFolder, N_(L"Licence center car pictures (car_thumbs)"), picture_maker::kStyleThumb,
     picture_maker::kThumbW, picture_maker::kThumbH, 6, true, RGB(0, 0, 0)},
    /* (on the grey of the discs' own: every one of them has it) */
    {car_addons::kMiniFolder, N_(L"Small car pictures of the dealers and the arcade mode (car_mini)"),
     picture_maker::kStyleMini, picture_maker::kMiniW, picture_maker::kMiniH, 4, false, RGB(0x7F, 0x7F, 0x7F)},
    /* (twice the discs' own first: a dealer's page of 40 cars keeps all its pictures' fine copies) */
    {car_addons::kDealerBgFolder, N_(L"Dealer pictures (car_dealerbg)"), kPerCar, picture_maker::kDealerW,
     picture_maker::kDealerH, 2, false, RGB(0, 0, 0)},
    /* PC (2026-12-11, ROADMAP 154; user: "the main bulk of wheel thumbnails
     * will live in the Picture packs tab where it gets resolution options,
     * that's it"): a wheel in its tyre on the discs' grey and black disc
     * (the game's own: no background to choose) - four times the discs' own
     * first, as the small car pictures */
    {car_addons::kWheelThumbsFolder, N_(L"Wheel pictures of the wheel shop and the garage (wheel_thumbs)"),
     picture_maker::kStyleWheel, picture_maker::kWheelW, picture_maker::kWheelH, 4, false, RGB(0x26, 0x26, 0x26)},
};
constexpr int kTimesMax = 8;                /* the sizes offered: the discs' own times 1 .. 8, then Custom */

/* A data folder the engine's game can read. */
struct Version {
    std::wstring shown, folder;
};

/* A picture to draw. */
struct Job {
    int pack = 0;
    std::wstring file;                      /* its name in the pack's folder ("ho0064.png") */
    std::string car;                        /* "#<code>" / "@<test>" (picture_maker::Listed) */
    int color = 0;                          /* the model's colour, from 0 */
    std::wstring what;                      /* the car, for the log */
    /* PC (2026-12-08, ROADMAP 131): car_dealerbg's - the model, what it is
     * drawn with (set by hand or not), its .txt; its background by the rule:
     * its colours asked first */
    std::string model;
    dealer_presets::Settings set;
    bool manual = false;
    std::string txt;
    bool haveBackground = false;
    std::string wheel;                      /* PC (2026-12-11, ROADMAP 154): wheel_thumbs' - the wheel's name */
};

/* A run of Make pictures. */
struct Run {
    bool on = false, stopping = false;
    picture_maker::Maker *maker = nullptr;
    picture_maker::State state = picture_maker::kStopped;
    bool readySinceAsk = false;             /* the game was ready since the request waited for was asked */
    uint32_t serial = 0;                    /* the request waited for */
    bool want[kPacks] = {};
    int w[kPacks] = {}, h[kPacks] = {};
    std::wstring out;                       /* the folder the packs' folders go into, with '\' */
    bool force = false;
    bool haveCars = false, haveTests = false;
    std::vector<picture_maker::Listed> cars, tests;
    /* PC (2026-12-08, ROADMAP 131): the cars of the dealers' pages, by their
     * model (a model name two discs give two cars: dealer_presets::known) */
    bool haveLogos = false;
    std::map<std::string, std::string> labels;
    /* PC (2026-12-11, ROADMAP 154): the game's wheels (wheel_thumbs') */
    bool haveWheels = false;
    std::vector<picture_maker::Listed> wheels;
    std::vector<Job> jobs;
    size_t next = 0;
    int made = 0, kept = 0, failed = 0;
    ULONGLONG started = 0;
};

struct Page {
    HWND wnd = nullptr, hint = nullptr, versionLabel = nullptr, version = nullptr, outLabel = nullptr, out = nullptr;
    HWND browse = nullptr, force = nullptr, make = nullptr, stop = nullptr, progress = nullptr, status = nullptr;
    HWND log = nullptr;
    HWND cars = nullptr;                    /* PC (2026-12-08, ROADMAP 131): the dealer pictures' cars (dealer_cars.h) */
    struct Pack {
        HWND check = nullptr, sizeLabel = nullptr, size = nullptr, w = nullptr, by = nullptr, h = nullptr;
        HWND count = nullptr;
    } pack[kPacks];
    HFONT font = nullptr;
    UINT dpi = 96;
    std::wstring ini, dir;                  /* the engine's settings file, its folder (with '\') */
    std::vector<Version> versions;
    picture_maker::Maker *checker = nullptr;    /* (its usable(): is the engine's game one that can draw) */
    std::wstring problem;                   /* why no picture can be made at all ("": they can) */
    bool filling = false;                   /* the controls being filled: their changes not taken */
    uint32_t serial = 0;
    Run run;
};

Page g;

int px(int v) { return MulDiv(v, (int)g.dpi, 96); }

std::wstring text_of(HWND c)
{
    const int n = GetWindowTextLengthW(c);
    std::wstring t((size_t)n + 1, L'\0');
    GetWindowTextW(c, &t[0], n + 1);
    t.resize((size_t)n);
    return t;
}

int edit_number(HWND edit) { return _wtoi(text_of(edit).c_str()); }

void set_number(HWND edit, int v) { SetWindowTextW(edit, std::to_wstring(v).c_str()); }

bool checked(HWND c) { return SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED; }

void set_status(const std::wstring &t) { SetWindowTextW(g.status, t.c_str()); }

/* A line into the page's log. */
void say(const std::wstring &t)
{
    const int len = GetWindowTextLengthW(g.log);
    SendMessageW(g.log, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    const std::wstring line = (len > 0 ? L"\r\n" : L"") + t;
    SendMessageW(g.log, EM_REPLACESEL, FALSE, (LPARAM)line.c_str());
}

/* A PNG's width and height (its IHDR); 0 x 0: no such file, or not a PNG. */
SIZE png_size(const std::wstring &path)
{
    SIZE s = {0, 0};
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return s;
    unsigned char head[24];
    DWORD got = 0;
    if (ReadFile(f, head, sizeof(head), &got, nullptr) && got == sizeof(head) &&
        memcmp(head, "\x89PNG\r\n\x1a\n", 8) == 0 && memcmp(head + 12, "IHDR", 4) == 0) {
        s.cx = (LONG)((head[16] << 24) | (head[17] << 16) | (head[18] << 8) | head[19]);
        s.cy = (LONG)((head[20] << 24) | (head[21] << 16) | (head[22] << 8) | head[23]);
    }
    CloseHandle(f);
    return s;
}

/* The output folder as typed, with '\' ("": none). */
std::wstring out_folder()
{
    std::wstring t = text_of(g.out);
    while (!t.empty() && (t.back() == L' ' || t.back() == L'\t'))
        t.pop_back();
    while (!t.empty() && t.front() == L' ')
        t.erase(t.begin());
    return t.empty() ? t : util::with_slash(t);
}

/* ---- the versions ------------------------------------------------------------------------ */

/* The engine's installed versions (data_US ...) and its disc images'
 * folders (discs\<boot>_<id>), each whole (its marker there); the one its
 * settings play first chosen ([Game] Disc, else [Game] Version). */
void read_versions()
{
    std::wstring keep;
    const int sel = (int)SendMessageW(g.version, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < (int)g.versions.size())
        keep = g.versions[(size_t)sel].folder;
    g.versions.clear();
    for (install::Version v : {install::Version::us, install::Version::eu, install::Version::jp}) {
        const std::wstring name = install::version_folder(v);
        if (install::install_state(g.dir, name) != install::InstallState::ok)
            continue;
        std::wstring release = install::installed_release(g.dir, name);
        if (release.empty())
            release = install::version_name(v);
        g.versions.push_back({release + L"  -  " + name, g.dir + name});
    }
    /* PC (2026-12-08, ROADMAP 131): the data-only extractions too (data_gt3c:
     * not playable, but the game can draw its cars) */
    for (const install::Extraction &e : install::extractions(g.dir))
        g.versions.push_back({trf(L"%s (data only)", (e.release.empty() ? e.data : e.release).c_str()) + L"  -  " + e.data,
                              g.dir + e.data});
    const std::wstring discs = g.dir + install::kDiscsFolder;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((discs + L"\\*").c_str(), &fd);
    std::vector<std::wstring> names;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.')
                names.push_back(fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(names.begin(), names.end(),
              [](const std::wstring &a, const std::wstring &b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    for (const std::wstring &n : names) {
        if (install::install_state(discs, n) != install::InstallState::ok)
            continue;
        const std::wstring release = install::installed_release(discs, n);
        g.versions.push_back({trf(L"%s (disc image)", (release.empty() ? n : release).c_str()) + L"  -  " +
                                  install::kDiscsFolder + L"\\" + n,
                              discs + L"\\" + n});
    }

    int pick = -1;
    for (size_t i = 0; i < g.versions.size() && pick < 0; i++)
        if (!keep.empty() && _wcsicmp(g.versions[i].folder.c_str(), keep.c_str()) == 0)
            pick = (int)i;
    if (pick < 0) {
        wchar_t disc[256] = L"", version[32] = L"";
        GetPrivateProfileStringW(L"Game", L"Disc", L"", disc, 256, g.ini.c_str());
        GetPrivateProfileStringW(L"Game", L"Version", L"", version, 32, g.ini.c_str());
        const std::wstring want[2] = {disc[0] != 0 ? discs + L"\\" + disc : std::wstring(),
                                      version[0] != 0 ? g.dir + install::kDataFolder + L"_" + version : std::wstring()};
        for (const std::wstring &w : want)
            for (size_t i = 0; i < g.versions.size() && pick < 0 && !w.empty(); i++)
                if (_wcsicmp(g.versions[i].folder.c_str(), w.c_str()) == 0)
                    pick = (int)i;
    }
    g.filling = true;
    SendMessageW(g.version, CB_RESETCONTENT, 0, 0);
    for (const Version &v : g.versions)
        SendMessageW(g.version, CB_ADDSTRING, 0, (LPARAM)v.shown.c_str());
    SendMessageW(g.version, CB_SETCURSEL, g.versions.empty() ? (WPARAM)-1 : (WPARAM)std::max(0, pick), 0);
    g.filling = false;
}

/* ---- the controls ------------------------------------------------------------------------ */

/* How many pictures each pack's folder has (in the output folder). */
void refresh_counts()
{
    const std::wstring out = out_folder();
    for (int p = 0; p < kPacks; p++) {
        int n = 0;
        if (!out.empty()) {
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW((out + kPack[p].folder + L"\\*.png").c_str(), &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                        n++;
                } while (FindNextFileW(h, &fd));
                FindClose(h);
            }
        }
        SetWindowTextW(g.pack[p].count, trf(L"%d replacements", n).c_str());
    }
}

void enable_controls()
{
    const bool idle = !g.run.on, can = idle && g.problem.empty() && !g.versions.empty();
    EnableWindow(g.version, idle);
    for (int p = 0; p < kPacks; p++) {
        const bool on = idle && checked(g.pack[p].check);
        EnableWindow(g.pack[p].check, idle);
        EnableWindow(g.pack[p].size, on);
        EnableWindow(g.pack[p].w, on);
        EnableWindow(g.pack[p].h, on);
    }
    EnableWindow(g.out, idle);
    EnableWindow(g.browse, idle);
    EnableWindow(g.force, idle);
    bool any = false;                       /* (PC 2026-12-08, ROADMAP 131: a pack of three) */
    for (int p = 0; p < kPacks; p++)
        any = any || checked(g.pack[p].check);
    EnableWindow(g.make, can && any);
    EnableWindow(g.stop, g.run.on && !g.run.stopping);
}

/* PC (2026-12-08, ROADMAP 131): the version chosen, for the dealer
 * pictures' cars ("": none). */
std::wstring version_folder()
{
    const int v = (int)SendMessageW(g.version, CB_GETCURSEL, 0, 0);
    return v >= 0 && v < (int)g.versions.size() ? g.versions[(size_t)v].folder : std::wstring();
}

/* The size combo's row for a size: its multiple's, else Custom's (the last). */
int size_row(int p, int w, int h)
{
    for (int i = 1; i <= kTimesMax; i++)
        if (w == kPack[p].baseW * i && h == kPack[p].baseH * i)
            return i - 1;
    return kTimesMax;
}

/* The size combo, or a number typed. */
void size_changed(int p, bool fromCombo)
{
    g.filling = true;
    if (fromCombo) {
        const int row = (int)SendMessageW(g.pack[p].size, CB_GETCURSEL, 0, 0);
        if (row >= 0 && row < kTimesMax) {
            set_number(g.pack[p].w, kPack[p].baseW * (row + 1));
            set_number(g.pack[p].h, kPack[p].baseH * (row + 1));
        }
    } else {
        SendMessageW(g.pack[p].size, CB_SETCURSEL,
                     (WPARAM)size_row(p, edit_number(g.pack[p].w), edit_number(g.pack[p].h)), 0);
    }
    g.filling = false;
}

void browse()
{
    const std::wstring start = out_folder().empty() ? g.dir : out_folder();
    const std::wstring d = util::choose_folder(GetAncestor(g.wnd, GA_ROOT), tr(L"Output folder"), tr(L"Choose"), start);
    if (!d.empty()) {
        SetWindowTextW(g.out, d.c_str());
        refresh_counts();
    }
}

/* ---- a run ------------------------------------------------------------------------------- */

void finish(const std::wstring &text)
{
    picture_maker::close(g.run.maker);      /* (the game asked to end; the work folder gone) */
    g.run = Run();
    SendMessageW(g.progress, PBM_SETPOS, 0, 0);
    say(text);
    set_status(text);
    refresh_counts();
    enable_controls();
}

void finish_counts(bool stopped)
{
    const int seconds = (int)((GetTickCount64() - g.run.started) / 1000);
    finish(stopped ? trf(L"Stopped: %d made, %d there already, %d not made (%d s).", g.run.made, g.run.kept,
                         g.run.failed, seconds)
                   : trf(L"Done: %d made, %d there already, %d not made (%d s).", g.run.made, g.run.kept,
                         g.run.failed, seconds));
}

void request(picture_maker::Request q)
{
    q.serial = ++g.serial;
    g.run.serial = q.serial;
    g.run.readySinceAsk = g.run.state == picture_maker::kReady;
    picture_maker::ask(g.run.maker, q);
}

/* The next picture asked for, or the run's end. */
void next_picture()
{
    if (g.run.stopping) {
        finish_counts(true);
        return;
    }
    if (g.run.next >= g.run.jobs.size()) {
        finish_counts(false);
        return;
    }
    const Job &j = g.run.jobs[g.run.next];
    picture_maker::Request q;
    if (kPack[j.pack].style == kPerCar && j.set.byRule && !j.haveBackground) {
        /* PC (2026-12-08, ROADMAP 131): its colours first (the background: the rule's) */
        q.kind = picture_maker::kColors;
        q.car = j.car;
        request(q);
        return;
    }
    q.kind = picture_maker::kPicture;
    q.car = j.car;
    q.wheel = j.wheel;                      /* PC (2026-12-11, ROADMAP 154): (wheel_thumbs': the wheel, no car) */
    q.style = kPack[j.pack].style;
    q.color1 = j.color;
    q.background = kPack[j.pack].background;
    q.alpha = kPack[j.pack].alpha;
    q.width = g.run.w[j.pack];
    q.height = g.run.h[j.pack];
    q.name = kWorkFile;
    if (kPack[j.pack].style == kPerCar) {   /* PC (2026-12-08, ROADMAP 131) */
        q.style = j.set.style;
        q.color1 = j.set.color1;
        q.color2 = j.set.color2;
        q.wheels[0] = j.set.wheels[0];
        q.wheels[1] = j.set.wheels[1];
        q.background = j.set.background;
        q.views = j.set.views;              /* PC (2026-12-09, ROADMAP 146): Custom - the picture style window's */
    }
    request(q);
}

/* PC (2026-12-08, ROADMAP 131): a file's text ("": none). */
std::string file_text(const std::wstring &path)
{
    std::string t;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES || !modscript::read_text(path, &t))
        t.clear();
    return t;
}

/* PC (2026-12-08, ROADMAP 131): a picture's .txt, beside its place first. */
bool write_text(const std::wstring &target, const std::string &text, std::wstring *why)
{
    const std::wstring part = target + L".part";
    HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD put = 0, e = 0;
    if (f == INVALID_HANDLE_VALUE) {
        e = GetLastError();
    } else {
        if (!WriteFile(f, text.data(), (DWORD)text.size(), &put, nullptr) || put != text.size())
            e = GetLastError() != 0 ? GetLastError() : ERROR_WRITE_FAULT;
        CloseHandle(f);
        if (e == 0 && !MoveFileExW(part.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING))
            e = GetLastError();
    }
    if (e == 0)
        return true;
    DeleteFileW(part.c_str());
    *why = trf(L"%s could not be written: %s.", target.c_str(), util::system_error_text(e).c_str());
    return false;
}

/* The pictures to draw, from the game's lists: the licence tests' cars
 * (their models in their first colour, and in the test's colour), then every
 * car's model in its first colour - a file once, the first car that names it
 * draws it; those there at the size asked for left out (unless drawn again). */
void plan()
{
    Run &r = g.run;
    dealer_cars::flush();                   /* PC (2026-12-09, ROADMAP 146): a figure dragged just now - in the ini first */
    for (int p = 0; p < kPacks; p++) {
        if (!r.want[p])
            continue;
        std::map<std::wstring, Job> want;   /* (by the file's name: the order drawn) */
        auto add = [&](const std::string &model, int number, const std::string &car, int color, const std::wstring &what) {
            Job j;
            j.pack = p;
            j.file = util::widen(model) + (number > 1 ? L"." + std::to_wstring(number) : std::wstring()) + L".png";
            j.car = car;
            j.color = color;
            j.what = what;
            want.emplace(j.file, j);
        };
        if (p == kThumbs)
            for (const picture_maker::Listed &t : r.tests) {
                add(t.model, 1, t.car, 0, t.name);
                if (t.number > 1)
                    add(t.model, t.number, t.car, t.number - 1,
                        trf(L"%s, color %d (%s)", t.name.c_str(), t.number, util::widen(t.car.substr(1)).c_str()));
            }
        if (p == kDealers) {
            /* PC (2026-12-08, ROADMAP 131): a model once, its first car, the
             * add-on cars left out (theirs: their dealer.png) - with what the
             * user set ([DealerPictures]), else automatic (dealer_presets.h) */
            std::set<std::string> models;
            for (const picture_maker::Listed &c : r.cars) {
                if (c.addon || c.model.empty() || !models.insert(c.model).second)
                    continue;
                Job j;
                j.pack = p;
                j.file = util::widen(c.model) + L".png";
                j.car = c.car;
                j.what = c.name;
                j.model = c.model;
                j.manual = dealer_presets::manual(g.ini, c.model, &j.set);
                if (!j.manual)
                    j.set = dealer_presets::automatic(c.model, r.labels.count(c.model) ? r.labels[c.model] : std::string(),
                                                      c.number);
                if (c.number > 0 && j.set.color1 >= c.number)
                    j.set.color1 = 0;
                if (c.number > 0 && j.set.color2 >= c.number)
                    j.set.color2 = 0;
                j.txt = dealer_presets::txt_of(c.model, j.set, j.manual, r.w[p], r.h[p]);
                want.emplace(j.file, j);
            }
        } else if (p == kWheels) {
            /* PC (2026-12-11, ROADMAP 154): every wheel whose menu model the
             * game has (the wheel add-ons' too: a wheel add-on without its
             * wheel.png shows wheel_thumbs\'s picture of it) */
            for (const picture_maker::Listed &w : r.wheels) {
                if (w.number == 0 || w.model.empty())
                    continue;
                Job j;
                j.pack = p;
                j.file = util::widen(w.model) + L".png";
                j.wheel = w.model;
                j.what = w.addon ? trf(L"%s, a wheel add-on", w.name.c_str()) : w.name;
                want.emplace(j.file, j);
            }
        } else {
            for (const picture_maker::Listed &c : r.cars)
                add(c.model, 1, c.car, 0, c.name);
        }
        const std::wstring folder = r.out + kPack[p].folder + L"\\";
        int kept = 0, todo = 0;
        for (const auto &it : want) {
            const SIZE s = png_size(folder + it.first);
            /* (a dealer picture: and its .txt says what it is drawn with now) */
            const bool same = p != kDealers ||
                              file_text(folder + util::widen(it.second.model) + L".txt") == it.second.txt;
            if (!r.force && s.cx == r.w[p] && s.cy == r.h[p] && same) {
                kept++;
                continue;
            }
            r.jobs.push_back(it.second);
            todo++;
        }
        r.kept += kept;
        say(trf(L"%s: %d pictures of %d x %d - %d there already, %d to make.", kPack[p].folder, (int)want.size(), r.w[p],
                r.h[p], kept, todo));
        if (todo > 0 && !util::make_folders(r.out + kPack[p].folder)) {
            finish(trf(L"Not made: the folder %s could not be made (%s).", (r.out + kPack[p].folder).c_str(),
                       util::system_error_text(GetLastError()).c_str()));
            return;
        }
    }
    SendMessageW(g.progress, PBM_SETRANGE32, 0, (LPARAM)std::max<size_t>(1, r.jobs.size()));
    SendMessageW(g.progress, PBM_SETPOS, 0, 0);
    next_picture();
}

/* A picture the game wrote, into its pack's folder (beside its place first:
 * a picture is whole or not there). */
bool keep_file(const std::wstring &from, const std::wstring &target, std::wstring *why)
{
    const std::wstring part = target + L".part";
    if (MoveFileExW(from.c_str(), part.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) &&
        MoveFileExW(part.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING))
        return true;
    const DWORD e = GetLastError();
    DeleteFileW(part.c_str());
    DeleteFileW(from.c_str());
    *why = trf(L"%s could not be written: %s.", target.c_str(), util::system_error_text(e).c_str());
    return false;
}

void on_answer(picture_maker::Answer *a)
{
    Run &r = g.run;
    if (!r.on || a->serial != r.serial) {
        delete a;
        return;
    }
    r.serial = 0;
    if (!a->ok && (a->why.empty() || r.stopping)) {     /* (stopped: cancel) */
        delete a;
        finish_counts(true);
        return;
    }
    const picture_maker::Kind kind = a->kind;
    if (kind == picture_maker::kWheels) {
        /* PC (2026-12-11, ROADMAP 154): the game's wheels (none: wheel_thumbs
         * left out - a game older than the wheels' pictures - the cars' packs
         * go on) */
        const std::wstring why = a->why;
        if (a->ok)
            r.wheels = a->listed;
        else
            r.want[kWheels] = false;
        r.haveWheels = true;
        delete a;
        if (!r.want[kThumbs] && !r.want[kMinis] && !r.want[kDealers] && !r.want[kWheels]) {
            finish(trf(L"Not made: %s", why.c_str()));
            return;
        }
        if (!r.want[kWheels])
            say(trf(L"%s: not made - %s", kPack[kWheels].folder, why.c_str()));
    } else if (kind == picture_maker::kLogos) {
        /* PC (2026-12-08, ROADMAP 131): the dealers' cars (none: no label
         * known - the first car of a model name picks its settings) */
        for (const picture_maker::Listed &l : a->listed)
            if (!l.model.empty())
                r.labels.emplace(l.model, l.car);
        if (!a->ok)
            say(trf(L"The dealers' cars were not read: %s", a->why.c_str()));
        r.haveLogos = true;
        delete a;
    } else if (kind == picture_maker::kCars || kind == picture_maker::kTests) {
        if (!a->ok) {
            const std::wstring why = a->why;
            delete a;
            finish(trf(L"Not made: %s", why.c_str()));
            return;
        }
        (kind == picture_maker::kCars ? r.cars : r.tests) = a->listed;
        (kind == picture_maker::kCars ? r.haveCars : r.haveTests) = true;
        delete a;
    }
    if (kind == picture_maker::kCars || kind == picture_maker::kTests || kind == picture_maker::kLogos ||
        kind == picture_maker::kWheels) {
        if (r.haveCars && !r.haveTests) {
            picture_maker::Request q;
            q.kind = picture_maker::kTests;
            request(q);
            return;
        }
        if (r.haveCars && !r.haveLogos) {   /* PC (2026-12-08, ROADMAP 131) */
            picture_maker::Request q;
            q.kind = picture_maker::kLogos;
            request(q);
            return;
        }
        if (!r.haveWheels) {                /* PC (2026-12-11, ROADMAP 154) */
            picture_maker::Request q;
            q.kind = picture_maker::kWheels;
            request(q);
            return;
        }
        /* (PC 2026-12-11, ROADMAP 154: the cars' count when a car pack is
         * made, the wheels' when theirs is) */
        if (r.want[kThumbs])
            say(trf(L"The game has %d cars and %d licence tests.", (int)r.cars.size(), (int)r.tests.size()));
        else if (r.want[kMinis] || r.want[kDealers])
            say(trf(L"The game has %d cars.", (int)r.cars.size()));
        if (r.want[kWheels])
            say(trf(L"The game has %d wheels.", (int)r.wheels.size()));
        plan();
        return;
    }
    if (a->kind == picture_maker::kColors && r.next < r.jobs.size()) {
        /* PC (2026-12-08, ROADMAP 131): a dealer picture's colours - its
         * background by the rule, then the picture */
        Job &j = r.jobs[r.next];
        if (a->ok && j.set.color1 >= 0 && j.set.color1 < (int)a->colors.size()) {
            j.set.background = dealer_presets::background_of(a->colors[(size_t)j.set.color1].rgb);
            j.haveBackground = true;
            delete a;
            next_picture();
            return;
        }
        const std::wstring why = a->ok ? std::wstring(tr(L"the game gave no such color of the car")) : a->why;
        delete a;
        r.failed++;
        say(trf(L"%s\\%s (%s): not made - %s", kPack[j.pack].folder, j.file.c_str(), j.what.c_str(), why.c_str()));
        r.next++;
        SendMessageW(g.progress, PBM_SETPOS, (WPARAM)r.next, 0);
        set_status(trf(L"%d of %d", (int)r.next, (int)r.jobs.size()));
        next_picture();
        return;
    }
    const Job j = r.jobs[r.next];
    const bool started = r.readySinceAsk;
    r.next++;
    std::wstring why = a->why;              /* (the game's; else keep_file's) */
    const std::wstring folder = r.out + kPack[j.pack].folder + L"\\";
    if (a->ok && keep_file(a->file, folder + j.file, &why) &&
        (j.txt.empty() || write_text(folder + util::widen(j.model) + L".txt", j.txt, &why))) {
        r.made++;                           /* (PC 2026-12-08, ROADMAP 131: a dealer picture's .txt beside it) */
    } else {
        r.failed++;
        say(trf(L"%s\\%s (%s): not made - %s", kPack[j.pack].folder, j.file.c_str(), j.what.c_str(), why.c_str()));
        if (!a->ok && !started) {           /* (the game could not start: the rest would not be made either) */
            delete a;
            finish(trf(L"Not made: %s", why.c_str()));
            return;
        }
    }
    delete a;
    SendMessageW(g.progress, PBM_SETPOS, (WPARAM)r.next, 0);
    set_status(trf(L"%d of %d", (int)r.next, (int)r.jobs.size()));
    next_picture();
}

/* Make pictures. */
void start()
{
    if (g.run.on)
        return;
    const int v = (int)SendMessageW(g.version, CB_GETCURSEL, 0, 0);
    if (v < 0 || v >= (int)g.versions.size())
        return;
    Run r;
    for (int p = 0; p < kPacks; p++) {
        r.want[p] = checked(g.pack[p].check);
        r.w[p] = edit_number(g.pack[p].w);
        r.h[p] = edit_number(g.pack[p].h);
        if (r.want[p] && (r.w[p] < picture_maker::kSideMin || r.h[p] < picture_maker::kSideMin ||
                          r.w[p] > picture_maker::kSideMax || r.h[p] > picture_maker::kSideMax)) {
            set_status(trf(L"A picture's width and height are %d to %d pixels.", picture_maker::kSideMin,
                           picture_maker::kSideMax));
            return;
        }
    }
    if (!r.want[kThumbs] && !r.want[kMinis] && !r.want[kDealers] && !r.want[kWheels])
        return;
    r.out = out_folder();
    if (r.out.empty()) {
        set_status(tr(L"Choose the output folder."));
        return;
    }
    wchar_t full[MAX_PATH * 2];
    const DWORD n = GetFullPathNameW(r.out.c_str(), MAX_PATH * 2, full, nullptr);
    if (n > 0 && n < MAX_PATH * 2)
        r.out = util::with_slash(full);
    r.force = checked(g.force);
    picture_maker::Options o;
    o.data = g.versions[(size_t)v].folder;
    o.log = kRunLog;
    r.maker = picture_maker::open(g.wnd, kMsgAnswer, g.ini, o);
    std::wstring why;
    if (!picture_maker::usable(r.maker, &why)) {
        picture_maker::close(r.maker);
        set_status(why);
        return;
    }
    r.on = true;
    r.started = GetTickCount64();
    r.haveTests = !r.want[kThumbs];         /* (the licence tests' cars: car_thumbs' alone) */
    r.haveLogos = !r.want[kDealers];        /* PC (2026-12-08, ROADMAP 131): (the dealers' cars: car_dealerbg's) */
    r.haveWheels = !r.want[kWheels];        /* PC (2026-12-11, ROADMAP 154): (the wheels: wheel_thumbs' alone) */
    /* PC (2026-12-11, ROADMAP 154): the cars asked for when a car pack is made */
    r.haveCars = !r.want[kThumbs] && !r.want[kMinis] && !r.want[kDealers];
    g.run = r;
    say(trf(L"%s, into %s:", g.versions[(size_t)v].shown.c_str(), g.run.out.c_str()));
    set_status(tr(L"Starting the game to draw the pictures (a few seconds)..."));
    enable_controls();
    picture_maker::Request q;
    q.kind = g.run.haveCars ? picture_maker::kWheels : picture_maker::kCars;
    request(q);
}

void stop()
{
    if (!g.run.on || g.run.stopping)
        return;
    g.run.stopping = true;
    set_status(tr(L"Stopping..."));
    enable_controls();
    picture_maker::cancel(g.run.maker);     /* (the picture being drawn comes back not made: finish) */
}

void command(int id, int code)
{
    if (g.filling)
        return;
    switch (id) {
    case IDC_MAKE:
        if (code == BN_CLICKED)
            start();
        return;
    case IDC_STOP:
        if (code == BN_CLICKED)
            stop();
        return;
    case IDC_BROWSE:
        if (code == BN_CLICKED)
            browse();
        return;
    case IDC_OUT:
        if (code == EN_CHANGE)
            refresh_counts();
        return;
    case IDC_VERSION:                       /* PC (2026-12-08, ROADMAP 131): the cars of that version */
        if (code == CBN_SELCHANGE)
            dealer_cars::set_version(version_folder());
        return;
    }
    for (int p = 0; p < kPacks; p++) {
        const int base = id - p * kPerPack;
        if (base == IDC_PACK && code == BN_CLICKED)
            enable_controls();
        else if (base == IDC_PACKSIZE && code == CBN_SELCHANGE)
            size_changed(p, true);
        else if ((base == IDC_PACKW || base == IDC_PACKH) && code == EN_CHANGE)
            size_changed(p, false);
    }
}

/* ---- the window -------------------------------------------------------------------------- */

void make_font()
{
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    HFONT f = nullptr;
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, g.dpi))
        f = CreateFontIndirectW(&ncm.lfMessageFont);
    for (HWND c = GetWindow(g.wnd, GW_CHILD); c != nullptr; c = GetWindow(c, GW_HWNDNEXT))
        SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
    if (g.font != nullptr)
        DeleteObject(g.font);
    g.font = f;
}

int string_w(HWND c, const std::wstring &t)
{
    SIZE s = {};
    HDC dc = GetDC(c);
    HGDIOBJ old = SelectObject(dc, g.font != nullptr ? g.font : GetStockObject(DEFAULT_GUI_FONT));
    GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &s);
    SelectObject(dc, old);
    ReleaseDC(c, dc);
    return (int)s.cx;
}

int text_w(HWND c)
{
    const std::wstring t = text_of(c);
    SIZE s = {};
    HDC dc = GetDC(c);
    HGDIOBJ old = SelectObject(dc, g.font != nullptr ? g.font : GetStockObject(DEFAULT_GUI_FONT));
    GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &s);
    SelectObject(dc, old);
    ReleaseDC(c, dc);
    return (int)s.cx;
}

/* The height of a text wrapped at the width w (a translation's is longer). */
int text_h(HWND c, int w)
{
    const std::wstring t = text_of(c);
    RECT r = {0, 0, std::max(1, w), 0};
    HDC dc = GetDC(c);
    HGDIOBJ old = SelectObject(dc, g.font != nullptr ? g.font : GetStockObject(DEFAULT_GUI_FONT));
    DrawTextW(dc, t.c_str(), (int)t.size(), &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(c, dc);
    return (int)(r.bottom - r.top);
}

/* PC (2026-12-08, ROADMAP 131): the packs' column at its narrowest - as
 * wide as its rows need (a box's words with the pictures' count beside them,
 * a size row with a readable list, the version / output rows' labels with
 * room for their fields), never under kPacksMinW */
constexpr int kPacksMinW = 300, kFieldMinW = 150;

int packs_min()
{
    int label = px(kLabelW), sizeLabel = 0, check = 0;
    for (HWND c : {g.versionLabel, g.outLabel})
        label = std::max(label, text_w(c) + px(8));
    for (int p = 0; p < kPacks; p++) {
        sizeLabel = std::max(sizeLabel, text_w(g.pack[p].sizeLabel) + px(8));
        check = std::max(check, text_w(g.pack[p].check) + px(24));
    }
    const int countW = string_w(g.pack[0].count, trf(L"%d replacements", 8888)) + px(8);
    return std::max({px(kPacksMinW), check + px(6) + countW,
                     px(kIndent) + sizeLabel + px(kComboW) + px(6) + px(2 * kNumW + 18),
                     label + px(kFieldMinW) + px(6) + px(kBrowseW)});
}

void layout()
{
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int W = rc.right, H = rc.bottom, m = px(kM), gap = px(kGap), rowH = px(kRowH), step = px(kRowH + kRowGap);
    auto put = [](HWND c, int x, int y, int w, int h) {
        SetWindowPos(c, nullptr, x, y, std::max(0, w), std::max(0, h), SWP_NOZORDER | SWP_NOACTIVATE);
    };
    /* (the labels' column as wide as its widest text: a translation's is longer) */
    int label = px(kLabelW);
    for (HWND c : {g.versionLabel, g.outLabel})
        label = std::max(label, text_w(c) + px(8));
    int sizeLabel = 0;
    for (int p = 0; p < kPacks; p++)
        sizeLabel = std::max(sizeLabel, text_w(g.pack[p].sizeLabel) + px(8));
    const int hintH = std::max(px(kHintH), text_h(g.hint, W - 2 * m) + px(2));
    put(g.hint, m, m, W - 2 * m, hintH);
    int y = m + hintH + gap;
    /* PC (2026-12-08, ROADMAP 131): the packs' controls a column, the dealer
     * pictures' cars beside it (the rest of the page) */
    const int top = y;
    const int carsMin = g.cars != nullptr ? dealer_cars::min_width() : 0;
    const int packsMin = packs_min();
    const int colW = g.cars != nullptr ? std::max(packsMin, std::min(std::max(px(kPacksW), packsMin),
                                                                     W - 2 * m - px(kColumnGap) - carsMin))
                                       : W - 2 * m;
    const int right = m + colW;
    put(g.versionLabel, m, y + px(4), label, rowH);
    put(g.version, m + label, y, colW - label, px(300));
    y += step + px(4);
    for (int p = 0; p < kPacks; p++) {
        Page::Pack &c = g.pack[p];
        /* (how many pictures the folder has: on the box's row, at the right) */
        const int countW = std::min(colW / 3, string_w(c.count, trf(L"%d replacements", 8888)) + px(8));
        put(c.check, m, y, std::min(text_w(c.check) + px(24), colW - countW - px(6)), rowH);
        put(c.count, right - countW, y + px(4), countW, rowH);
        y += step;
        int x = m + px(kIndent);
        put(c.sizeLabel, x, y + px(4), sizeLabel, rowH);
        x += sizeLabel;
        const int comboW = std::max(px(90), std::min(px(kComboW), right - x - px(2 * kNumW + 18) - px(6)));
        put(c.size, x, y, comboW, px(300));
        x += comboW + px(6);
        put(c.w, x, y, px(kNumW), rowH);
        put(c.by, x + px(kNumW), y + px(4), px(18), rowH);
        put(c.h, x + px(kNumW + 18), y, px(kNumW), rowH);
        y += step + px(4);
    }
    put(g.outLabel, m, y + px(4), label, rowH);
    put(g.out, m + label, y, colW - label - px(kBrowseW) - px(6), rowH);
    put(g.browse, right - px(kBrowseW), y - px(1), px(kBrowseW), rowH + px(2));
    y += step;
    put(g.force, m, y, colW, rowH);
    y += step + px(2);
    put(g.make, m, y, px(kBtnW), px(kBtnH));
    put(g.stop, m + px(kBtnW) + px(8), y, px(kBtnW), px(kBtnH));
    y += px(kBtnH) + gap;
    put(g.progress, m, y, colW, px(16));
    y += px(16) + px(6);
    put(g.status, m, y, colW, px(20));
    y += px(20) + px(4);
    put(g.log, m, y, colW, H - m - y);
    if (g.cars != nullptr) {
        const int cx = right + px(kColumnGap);
        put(g.cars, cx, top, W - m - cx, H - m - top);
    }
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD ex = 0)
{
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g.wnd, (HMENU)(INT_PTR)id,
                           (HINSTANCE)GetWindowLongPtrW(g.wnd, GWLP_HINSTANCE), nullptr);
}

void create_controls()
{
    /* (PC 2026-12-08, ROADMAP 131: car_dealerbg's words added; PC 2026-12-11,
     * ROADMAP 154: the wheels') */
    g.hint = make(WC_STATICW,
                  tr(L"The game's pictures of its cars and wheels, drawn again by the game itself from their models at a "
                     L"resolution of your choice."),
                  SS_LEFT | SS_NOPREFIX, IDC_HINT);
    g.versionLabel = make(WC_STATICW, tr(L"Game version:"), SS_LEFT | SS_NOPREFIX, -1);
    g.version = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_VERSION);
    for (int p = 0; p < kPacks; p++) {
        Page::Pack &c = g.pack[p];
        const int id = p * kPerPack;
        c.check = make(WC_BUTTONW, tr(kPack[p].title), WS_TABSTOP | BS_AUTOCHECKBOX, IDC_PACK + id);
        SendMessageW(c.check, BM_SETCHECK, BST_CHECKED, 0);
        c.sizeLabel = make(WC_STATICW, tr(L"Size (width x height):"), SS_LEFT | SS_NOPREFIX, -1);
        c.size = make(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, IDC_PACKSIZE + id);
        for (int i = 1; i <= kTimesMax; i++) {
            const int w = kPack[p].baseW * i, h = kPack[p].baseH * i;
            const std::wstring t = i == 1 ? trf(L"%d x %d (default)", w, h) : trf(L"%d x %d (%dx)", w, h, i);
            SendMessageW(c.size, CB_ADDSTRING, 0, (LPARAM)t.c_str());
        }
        SendMessageW(c.size, CB_ADDSTRING, 0, (LPARAM)tr(L"Custom"));
        SendMessageW(c.size, CB_SETCURSEL, (WPARAM)(kPack[p].times - 1), 0);
        c.w = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_PACKW + id, WS_EX_CLIENTEDGE);
        c.by = make(WC_STATICW, L"x", SS_CENTER | SS_NOPREFIX, -1);
        c.h = make(WC_EDITW, L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, IDC_PACKH + id, WS_EX_CLIENTEDGE);
        SendMessageW(c.w, EM_SETLIMITTEXT, 4, 0);
        SendMessageW(c.h, EM_SETLIMITTEXT, 4, 0);
        set_number(c.w, kPack[p].baseW * kPack[p].times);
        set_number(c.h, kPack[p].baseH * kPack[p].times);
        c.count = make(WC_STATICW, L"", SS_RIGHT | SS_NOPREFIX | SS_ENDELLIPSIS, -1);
    }
    g.outLabel = make(WC_STATICW, tr(L"Output folder:"), SS_LEFT | SS_NOPREFIX, -1);
    g.out = make(WC_EDITW, g.dir.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, IDC_OUT, WS_EX_CLIENTEDGE);
    g.browse = make(WC_BUTTONW, tr(L"Browse..."), WS_TABSTOP | BS_PUSHBUTTON, IDC_BROWSE);
    g.force = make(WC_BUTTONW, tr(L"Overwrite existing images"), WS_TABSTOP | BS_AUTOCHECKBOX, IDC_FORCE);
    g.make = make(WC_BUTTONW, tr(L"&Make pictures"), WS_TABSTOP | BS_PUSHBUTTON, IDC_MAKE);
    g.stop = make(WC_BUTTONW, tr(L"&Stop"), WS_TABSTOP | BS_PUSHBUTTON, IDC_STOP);
    g.progress = make(PROGRESS_CLASSW, L"", 0, IDC_PROGRESS);
    g.status = make(WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, IDC_STATUS);
    g.log = make(WC_EDITW, L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, IDC_LOG,
                 WS_EX_CLIENTEDGE);
    SendMessageW(g.log, EM_SETLIMITTEXT, 0, 0);     /* (no limit: a run of every car says a line or a few each) */
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE:
        layout();
        return 0;
    case WM_COMMAND:
        command(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == g.log || (HWND)lp == g.out)
            break;                          /* (a read-only edit keeps its own) */
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case kMsgAnswer:
        on_answer(reinterpret_cast<picture_maker::Answer *>(lp));
        return 0;
    case kMsgAnswer + 1:
        g.run.state = (picture_maker::State)wp;
        if (!g.run.on)
            return 0;
        if (g.run.state == picture_maker::kStarting)
            set_status(tr(L"Starting the game to draw the pictures (a few seconds)..."));
        else if (g.run.state == picture_maker::kReady)
            g.run.readySinceAsk = true;
        return 0;
    case WM_DESTROY:
        picture_maker::close(g.run.maker);  /* (a run on: its game ended at once) */
        picture_maker::close(g.checker);
        if (g.font != nullptr)
            DeleteObject(g.font);
        g = Page();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

HWND create(HWND parent, const std::wstring &ini)
{
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = kClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    g = Page();
    g.ini = ini;
    const size_t slash = ini.find_last_of(L"\\/");
    g.dir = slash == std::wstring::npos ? std::wstring() : ini.substr(0, slash + 1);
    g.dpi = GetDpiForWindow(parent);
    g.wnd = CreateWindowExW(WS_EX_CONTROLPARENT, kClass, L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, parent, nullptr,
                            inst, nullptr);
    if (g.wnd == nullptr)
        return nullptr;
    create_controls();
    make_font();
    g.cars = dealer_cars::create(g.wnd, ini);  /* PC (2026-12-08, ROADMAP 131) */
    g.checker = picture_maker::open(g.wnd, kMsgAnswer + 8, ini);   /* (asked nothing: no game) */
    layout();
    refresh();
    return g.wnd;
}

void refresh()
{
    if (g.wnd == nullptr)
        return;
    dealer_cars::refresh();                 /* PC (2026-12-08, ROADMAP 131): (also while a run is on) */
    if (g.run.on)
        return;
    g.problem.clear();
    picture_maker::usable(g.checker, &g.problem);
    read_versions();
    dealer_cars::set_version(version_folder());
    refresh_counts();
    if (!g.problem.empty())
        set_status(g.problem);
    else if (g.versions.empty())
        set_status(trf(L"No installed game version in %s: install one in the launcher's Play tab first.",
                       g.dir.c_str()));
    else
        set_status(L"");
    enable_controls();
}

void dpi_changed(UINT dpi)
{
    if (g.wnd == nullptr)
        return;
    g.dpi = dpi;
    make_font();
    dealer_cars::dpi_changed(dpi);          /* PC (2026-12-08, ROADMAP 131) */
    layout();
}

void show(bool shown)
{
    dealer_cars::show(shown);               /* (its game asked for nothing while the page is hidden) */
}

int min_width()
{
    if (g.wnd == nullptr)
        return 0;
    return 2 * px(kM) + packs_min() + px(kColumnGap) + dealer_cars::min_width();
}

} // namespace picture_packs
