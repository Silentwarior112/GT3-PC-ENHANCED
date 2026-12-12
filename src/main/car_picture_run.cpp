/* car_picture_run.cpp - PC (2026-12-05, ROADMAP 121): the game run as the
 * launcher's car picture maker (car_picture_run.h). */
#include <windows.h>

#include "car_picture_run.h"
#include "pc_static_init.h"
#include "platform/audio.h"
#include "platform/car_picture_link.h"
#include "platform/crash.h"
#include "platform/gpu.h"
#include "platform/heap_arena.h"
#include "platform/log.h"
#include "platform/paths.h"
#include "platform/scheduler.h"
#include "platform/settings.h"
#include "platform/window.h"

#include <stdlib.h>
#include <string.h>
#include <string>

void game_boot(int argc, char **argv);      /* game/app/T007_game_init.h (no game headers beside windows.h) */
void pc_car_pictures_serve(void);           /* game/app/pc_car_pictures.h */

namespace {

/* (src/main/main.cpp: the main thread's priority and stack, what the
 * bootstrap passed to CORE.GT3) */
constexpr int kMainThreadPriority = 1;
constexpr int kMainThreadStack = 16 * 1024 * 1024;
char kArg0[] = "cdrom0:\\CORE.GT3;1";
char *g_gameArgv[] = {kArg0, nullptr};

/* The frames at 100 %: the picture code raises the resolution scale to as
 * much as 400 % of it (pc_car_pictures.cpp scale_for), 5120 x 3840. */
constexpr int kFrameW = 1280, kFrameH = 960;

/* One line: no tab or line end inside a field. */
std::string one_line(const char *text)
{
    std::string s = text != nullptr ? text : "";
    for (char &c : s)
        if (c == '\t' || c == '\r' || c == '\n')
            c = ' ';
    return s;
}

/* pclog::fatal's message, in place of its message box. */
void fatal_to_launcher(const char *message)
{
    car_picture_link::write("error\t" + one_line(message));
}

void picture_thread(void *)
{
    pc_run_static_inits();
    game_boot(1, g_gameArgv);
    pclog::write("car pictures: the game is up: answering the launcher");
    pc_car_pictures_serve();
    pclog::write("car pictures: the launcher is done");
    PostMessageW(window::handle(), WM_CLOSE, 0, 0);
}

int refuse(const char *why)
{
    pclog::write("car pictures: %s", why);
    car_picture_link::write(std::string("error\t") + why);
    pclog::close();
    return 1;
}

} // namespace

/* PC (2026-12-06, ROADMAP 126): the log's name - --log's, a plain
 * "<name>.log" beside the program (the Tools window's two picture makers may
 * run at once), else gt3pc_carpics.log. */
static const char *log_name(int argc, char **argv)
{
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], car_picture_link::kLogArg) != 0)
            continue;
        const char *n = argv[i + 1];
        const size_t len = strlen(n);
        if (len > 4 && len < 64 && _stricmp(n + len - 4, ".log") == 0 && strpbrk(n, "\\/:*?\"<>|") == nullptr)
            return n;
    }
    return car_picture_link::kLogName;
}

int car_picture_run(int argc, char **argv)
{
    char exe[MAX_PATH * 2];
    GetModuleFileNameA(nullptr, exe, sizeof(exe));
    char *slash = strrchr(exe, '\\');
    const char *logName = log_name(argc, argv);
    if (slash != nullptr && (size_t)(slash + 1 - exe) + strlen(logName) < sizeof(exe)) {
        strcpy(slash + 1, logName);
        pclog::open(exe);
    }
    pclog::write("Gran Turismo 3 A-Spec (PC): the car picture maker (%s)", car_picture_link::kArg);
    if (!car_picture_link::open(argc, argv)) {
        pclog::write("car pictures: the command line has no pipes of the launcher's (%s <in> <out>): nothing to do",
                     car_picture_link::kArg);
        pclog::close();
        return 2;
    }
    pclog::set_fatal_hook(fatal_to_launcher);
    crash::install();
    {
        uint32_t heapSize;
        heap_arena(&heapSize);  /* (before the libraries split the address space up) */
    }

    if (!paths::init(argc, argv)) {
        const std::string &e = paths::init_error();
        return refuse(e.empty() ? "the game files were not found (install a version, or add a disc image, in the "
                                  "launcher's Play tab)"
                                : one_line(e.c_str()).c_str());
    }
    /* a work folder of its own, or not at all: the volumes below, the
     * resolution scale of each picture ... are written to the settings file */
    {
        const std::string &ini = paths::ini_path();
        const std::string &dir = paths::game_dir();
        if (ini.size() >= dir.size() && _strnicmp(ini.c_str(), dir.c_str(), dir.size()) == 0 &&
            strchr(ini.c_str() + dir.size(), '\\') == nullptr)
            return refuse("no work folder was named (--shared <folder>): the settings beside the program are the "
                          "user's");
    }

    settings::load();
    for (int v = 0; v < settings::kVolumeCount; v++)
        settings::set_volume((settings::Volume)v, 0);
    settings::set_vsync(0);     /* (nothing is shown: no frame waits for the monitor) */
    /* the pictures' edges: 4 samples a pixel of the frame, which the picture
     * code has several of for each pixel of the picture */
    settings::set_anti_aliasing(settings::AntiAliasing::msaa4);
    audio::set_no_device();

    if (!window::create_hidden(kFrameW, kFrameH))
        pclog::fatal("the picture maker's window could not be created");
    if (!gpu::init(window::handle()))
        pclog::fatal("Direct3D 11 could not start on this PC");
    sched::init();
    audio::init();      /* (the native SPU2 the game's boot talks to; no output) */
    sched::start_main_thread(picture_thread, nullptr, kMainThreadPriority, kMainThreadStack);

    const int code = window::run_message_loop();
    pclog::write("car pictures: closed");
    audio::shutdown();
    pclog::close();
    /* The game threads never end by themselves. */
    ExitProcess((UINT)code);
}
