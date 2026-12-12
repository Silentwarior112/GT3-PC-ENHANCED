/* pc_coop_menus.cpp - PC (2026-11-30, ROADMAP 113 phase 2): the co-op mode's
 * two GT mode menus at once (pc_coop_menus.h, docs/coop.md).  No original:
 * new PC code. */
#include "game/app/pc_coop_menus.h"
#include "game/app/pc_coop.h"
#include "game/app/pc_coop_session.h"               /* pc_coop_session_reset (phase 3) */
#include "game/app/T002_render_thread.h"           /* GameObject, pc_render_set_object_raw */
#include "game/app/T005_transition_entry.h"        /* pc_transition_objects */
#include "game/app/pc_aspect.h"                     /* pc_aspect_split_menus, pc_split_* */
#include "game/menu/gtmode/T043_gtmode_control.h"  /* GtmodeControl */
#include "game/menu/gtmode/T036_garage.h"           /* pc_garage_color_table */
#include "game/menu/gtmode/T219_garage_button_list.h"   /* pc_garage_list_button */
#include "game/menu/gtmode/T232_menu_car_spec.h"    /* MenuCarSpec, menu_car_spec_create */
#include "game/menu/framework/T204_menu_heap.h"     /* menu_heap_push / pop */
#include "game/menu/framework/T211_page_manager.h"  /* PageManager */
#include "game/menu/framework/T248_menu_signal.h"   /* pc_menu_signal_word */
#include "game/menu/framework/T261_menu_draw_state.h"   /* the drawing state, menu_draw_reset */
#include "game/menu/race_menu/pc_race_list.h"       /* pc_race_list_state (phase 4) */
#include "game/menu/race_menu/shortmenu_internal.h" /* g_003514F0 (phase 4) */
#include "game/save/T429_game_status.h"            /* getGameStatus, GameStatus::menu (MenuStatus) */
#include "engine/gfx/T512_render_context.h"         /* g_002F4230 (its two frame buffers) */
#include "engine/gfx/T514_gs_buffer.h"              /* GSBuffer */
#include "engine/pgl/G001_flare.h"                  /* gfx_vsync, g_gfx, gs_set_clear_color, gs_clear_buffers,
                                                       gfx_set_split_present */
#include "engine/pdistd/T532_heap.h"                /* memalign, free */
#include "eekernel.h"                               /* CreateThread, StartThread, SleepThread, WakeupThread */
#include "platform/coop.h"                          /* coop::player / set_player */
#include "platform/frame_pacing.h"                  /* pacing::want_split_screen (pc_coop_frame_screen) */
#include "platform/scheduler.h"                     /* sched::set_dispatch_hook, current_thread */
#include "platform/settings.h"

#include <new>
#include <stdio.h>
#include <string.h>
#include <vector>

class AsyncLoader;
extern AsyncLoader *g_00352FA8;                     /* T507: the menus' loader (each player's own) */
extern MenuCarSpec *menu_car_spec_instance;        /* T232 (page_layout_internal.h) */

namespace {

/* gtmode_main's heap for a GtmodeControl (gtmode_main_internal.h) */
constexpr int kHeapAlign = 0x40;
constexpr int kHeapSize = 0x1000000;
constexpr int kPlayer2Priority = 9;                 /* the main thread's (T002 MAIN_THREAD_PRIO) */
constexpr int kPlayer2Stack = 0x400000;
constexpr int kTags = 256;                          /* the scheduler's thread ids */

/* ---- each player's menu state ------------------------------------------------------- */

/* A part of the menus' state in place for the player whose thread runs: its
 * address and bytes.  The other player's copy waits in g_store. */
struct Region {
    void *p;
    size_t n;
};
std::vector<Region> g_regions;
std::vector<u8> g_store[2];
int g_installed;                                    /* (coop::player()) */
int g_tag[kTags];                                   /* thread id -> its player, -1 none */
MenuCarSpec *g_spec2;                               /* player 2's car spec (made once) */

void add_region(void *p, size_t n)
{
    Region r = {p, n};
    g_regions.push_back(r);
}

void make_regions(void)
{
    if (!g_regions.empty())
        return;
    gt2k_game::GameStatus *gs = getGameStatus();
    add_region(&gs->menu, sizeof(gs->menu));                    /* the MenuStatus (it points into itself) */
    add_region(&g_00352728, sizeof(g_00352728));                /* T261: the drawing state */
    add_region(&g_0035272C, sizeof(g_0035272C));
    add_region(&g_00352730, sizeof(g_00352730));
    add_region(&g_00352734, sizeof(g_00352734));
    add_region(&g_00352738, sizeof(g_00352738));
    add_region(&g_0035273C, sizeof(g_0035273C));
    add_region(&g_00352740, sizeof(g_00352740));
    add_region(&g_00352744, sizeof(g_00352744));
    add_region(&g_00352748, sizeof(g_00352748));
    add_region(&g_0035274C, sizeof(g_0035274C));
    add_region(&g_00352750, sizeof(g_00352750));
    add_region(&g_00352754, sizeof(g_00352754));
    add_region(&g_00352758, sizeof(g_00352758));
    add_region(pc_menu_signal_word(), sizeof(int));             /* T248 */
    add_region(&menu_car_spec_instance, sizeof(menu_car_spec_instance));   /* T232 */
    size_t n = 0;
    void *p = pc_garage_color_table(&n);                        /* T036 */
    add_region(p, n);
    p = pc_garage_list_button(&n);                              /* T219 */
    add_region(p, n);
    void *objs[4];
    size_t sizes[4];
    pc_transition_objects(objs, sizes);                         /* T005 */
    for (int i = 0; i < 4; i++)
        add_region(objs[i], sizes[i]);
    add_region((void *)&g_gfx.lastVsync, sizeof(g_gfx.lastVsync)); /* gfx_vsync's count */
    add_region(&g_00352FA8, sizeof(g_00352FA8));                /* T507 */
    /* phase 4: the pre-race menu's (both players' at once in a co-op race's
     * stage): its arguments (T102) and the list of every car (PC) */
    add_region(&g_003514F0, sizeof(g_003514F0));
    p = pc_race_list_state(&n);
    add_region(p, n);
    size_t total = 0;
    for (const Region &r : g_regions)
        total += r.n;
    g_store[0].assign(total, 0);
    g_store[1].assign(total, 0);
}

void save_regions(std::vector<u8> &to)
{
    size_t at = 0;
    for (const Region &r : g_regions) {
        memcpy(to.data() + at, r.p, r.n);
        at += r.n;
    }
}

void load_regions(const std::vector<u8> &from)
{
    size_t at = 0;
    for (const Region &r : g_regions) {
        memcpy(r.p, from.data() + at, r.n);
        at += r.n;
    }
}

/* Player p's state in place (the other's kept). */
void swap_to(int p)
{
    if (p == g_installed || g_regions.empty())
        return;
    save_regions(g_store[g_installed]);
    pc_coop_own_leave(g_installed);
    load_regions(g_store[p]);
    pc_coop_own_enter(p);
    g_installed = p;
    coop::set_player(p);
}

/* The scheduler's dispatch hook: a tagged thread gets its player's state. */
void dispatch_hook(int tid)
{
    if (tid > 0 && tid < kTags && g_tag[tid] >= 0)
        swap_to(g_tag[tid]);
}

/* ---- the session ------------------------------------------------------------------- */

struct Session {
    bool latched;                                   /* CO-OP MODE when player 1 last left the main menu */
    /* PC (2026-12-01, phase 4): the main menu left in this run - before (the
     * boot's autoload resuming a championship, the pages it leads to) CO-OP
     * MODE's setting stands for the latch (latched_now) */
    bool rootLeft;
    bool active;
    bool fresh2 = true;                             /* player 2's state to be made (anew) */
    int p1Tid, p2Tid;
    volatile bool leave;                            /* player 2's menu must leave */
    volatile bool p2Go;                             /* player 2's thread is asked to run their menu */
    volatile bool p2Running;                        /* player 2's menu runs */
    /* PC (2026-12-01, phase 4): a co-op race's stage - player 2's thread runs
     * the job (its pre-race menus), not their GT mode pages */
    int (*job)(int player, void *arg);
    void *jobArg;
};
Session g_sess;

/* ---- the compositor ---------------------------------------------------------------- */

GameObject *g_slot[2];                              /* each player's menu object */
volatile bool g_closing;                            /* the session ends: its last frame black */
volatile bool g_closed;                             /* (that frame drawn) */

/* The render thread on player p's object (its state in place, tagged so
 * that a switch in the middle keeps it), then back to `back'. */
void render_enter(int p)
{
    const int tid = sched::current_thread();
    if (tid > 0 && tid < kTags)
        g_tag[tid] = p;
    swap_to(p);
}

void render_leave(int back)
{
    const int tid = sched::current_thread();
    if (tid > 0 && tid < kTags)
        g_tag[tid] = -1;
    swap_to(back);
}

/* The session's render object: both players' menus.  Each draws into a frame
 * buffer of the render context of its own - player 1 into the first, player
 * 2 into the second, whatever the render thread passes (the PC shows a frame
 * whole before it draws the next one: one picture needs no double buffer) -
 * and keeps its last picture there, which a menu that does not clear its
 * screen every frame needs (PAGE_CLEAR_LATER: a page fades in over the one
 * before).  The renderer shows both, each the largest 4:3 picture in its part
 * of the window or on its monitor (gfx_set_split_present).  Nothing of it is
 * in VRAM: a menu's own buffers need all that one player's menu leaves free
 * (the 3D car's two copies of the screen, its environment map, the car get
 * roulette's buffers) - with a frame of the session's own beside them the
 * car's buffer or its map got none (the car wash: the car's picture 56 x 24
 * pixels off; user report). */
class Compositor : public GameObject {
public:
    void update() override
    {
        const int back = g_installed;
        for (int p = 0; p < 2; p++) {
            if (g_slot[p] != NULL) {
                render_enter(p);
                g_slot[p]->update();
            }
        }
        render_leave(back);
    }

    void render(GSBuffer &) override
    {
        const int back = g_installed;
        /* the split screen's kind (two monitors: the second one kept open).
         * PC (2026-12-08, ROADMAP 136): the menus' own (CO-OP > MENU SPLIT
         * SCREEN) - the races' SPLIT SCREEN > SPLIT SCREEN before (taken
         * here for the races too: since 136 each co-op race takes its own at
         * its start, race_coop_split_take - PC 2026-12-11, ROADMAP 156) */
        int dual = 0;
        const int side = pc_split_menus_frame(&dual);
        pc_aspect_split_menus();
        GSBuffer *screen = g_002F4230.frame.buf;
        for (int p = 0; p < 2; p++) {
            if (g_slot[p] != NULL && !g_closing) {
                render_enter(p);
                g_slot[p]->render(screen[p]);
            } else {                                /* no menu yet, or the session's end: black */
                screen[p].setDrawBuffer();
                gs_set_clear_color(0);
                gs_clear_buffers(PGL_CLEAR_COLOR);
            }
        }
        render_leave(back);
        gfx_set_split_present((u32)screen[0].addr, (u32)screen[1].addr,
                              dual ? PGL_SPLIT_SCREENS : side == 0 ? PGL_SPLIT_ABOVE : PGL_SPLIT_SIDE);
        if (g_closing)
            g_closed = true;
    }

    void virtual_3() override
    {
        const int back = g_installed;
        for (int p = 0; p < 2; p++) {
            if (g_slot[p] != NULL) {
                render_enter(p);
                g_slot[p]->virtual_3();
            }
        }
        render_leave(back);
    }
};
Compositor g_comp;

/* ---- player 2's thread ------------------------------------------------------------- */

alignas(16) unsigned char g_ctl2[sizeof(gt2k_menu::GtmodeControl)];
gt2k_menu::GtmodeControl *g_ctl1;                   /* player 1's (the session's; tests) */

/* Player 2's GT mode menu, as gtmode_main runs player 1's (their heap, their
 * GtmodeControl; the music and the loader thread are player 1's). */
void run_menu2(void)
{
    menu_draw_reset();
    void *heap = memalign(kHeapAlign, kHeapSize);
    menu_heap_push(heap, kHeapSize);
    {
        gt2k_menu::GtmodeControl *ctl = ::new ((void *)g_ctl2) gt2k_menu::GtmodeControl();
        ctl->run();
        gfx_vsync(2);
        ctl->~GtmodeControl();
    }
    menu_heap_pop();
    free(heap);
}

void player2_main(void *)
{
    for (;;) {
        while (!g_sess.p2Go)
            SleepThread();
        g_sess.p2Go = false;
        g_sess.p2Running = true;
        if (g_sess.job != NULL) {
            printf("PC: co-op: player 2's part of the race's stage starts\n");
            g_sess.job(1, g_sess.jobArg);
            printf("PC: co-op: player 2's part of the race's stage left\n");
        } else {
            char page[0x40];
            getGameStatus()->getMenuStatus()->getPage(page);
            printf("PC: co-op: player 2's menu starts on %s\n", page);
            run_menu2();
            getGameStatus()->getMenuStatus()->getPage(page);
            printf("PC: co-op: player 2's menu left (it comes back on %s)\n", page);
        }
        g_sess.p2Running = false;
    }
}

/* Player 2's state made from player 1's: their own MenuStatus (reset, on
 * player 1's page), car spec, no loader yet, the drawing state reset; their
 * money and car are pc_coop's. */
void make_player2(const char *page)
{
    save_regions(g_store[1]);                       /* (player 1's in place: a copy) */
    swap_to(1);
    gt2k_game::MenuStatus *ms = getGameStatus()->getMenuStatus();
    ms->reset();
    ms->setPage(page, -1);
    if (g_spec2 == NULL) {
        menu_car_spec_create();                     /* (player 2's: its global is theirs now) */
        g_spec2 = menu_car_spec_instance;
    }
    menu_car_spec_instance = g_spec2;
    g_00352FA8 = NULL;
    menu_draw_reset();
    *pc_menu_signal_word() = 0;
    swap_to(0);
    g_sess.fresh2 = false;
}

/* The co-op mode of the Simulation Mode entered now (pc_coop_latched) */
bool latched_now(void)
{
    return g_sess.rootLeft ? g_sess.latched : settings::coop();
}

/* The session starts on player 1's thread `tid' (its page `page' the one
 * player 2's state is made on, if it must be): the players' state swapped at
 * the thread switches, the compositor drawing `own' (player 1's object, NULL
 * until its menu sets one) and player 2's, player 2's thread running their
 * menu or the stage's job.  false: no player 2's thread (no session). */
bool session_open(int tid, GameObject *own, const char *page)
{
    make_regions();
    g_sess.p1Tid = tid;
    g_installed = 0;
    coop::set_player(0);
    if (g_sess.fresh2)
        make_player2(page);
    for (int i = 0; i < kTags; i++)
        g_tag[i] = -1;
    g_tag[tid] = 0;
    if (g_sess.p2Tid > 0)
        g_tag[g_sess.p2Tid] = 1;
    sched::set_dispatch_hook(dispatch_hook);

    g_slot[0] = own;
    g_slot[1] = NULL;
    g_sess.leave = false;
    g_sess.active = true;
    pc_coop_session_reset();                        /* (phase 3: no requests, no messages) */
    pc_render_set_object_raw(&g_comp);

    g_sess.p2Go = true;
    if (g_sess.p2Tid <= 0) {
        struct ThreadParam param;
        memset(&param, 0, sizeof(param));
        param.entry = player2_main;
        param.stack = NULL;
        param.stackSize = kPlayer2Stack;
        param.initPriority = kPlayer2Priority;
        const int t = CreateThread(&param);
        if (t <= 0 || t >= kTags) {
            printf("PC: co-op: player 2's thread could not be made (%d): no session\n", t);
            g_sess.active = false;
            g_sess.p2Go = false;
            pc_render_set_object_raw(g_slot[0]);
            sched::set_dispatch_hook(nullptr);
            return false;
        }
        g_sess.p2Tid = t;
        g_tag[t] = 1;
        StartThread(t, NULL);
    } else {
        WakeupThread(g_sess.p2Tid);
    }
    pc_coop_publish();
    return true;
}

/* The session ends on player 1's thread: player 2's menu (or job) leaves and
 * is waited for, one black frame, player 1's object back on the render
 * thread (its last: NULL after a stage). */
void session_close(void)
{
    g_sess.leave = true;
    for (int frames = 0; g_sess.p2Running || g_sess.p2Go; frames++) {
        if (frames > 0 && frames % 600 == 0)
            printf("PC: co-op: player 2's menu still leaving after %d s\n", frames / 60);
        gfx_vsync(1);
    }
    g_sess.leave = false;
    /* the session's last frame black (both frame buffers: the frames after
     * are player 1's alone, double buffered again), then player 1's object */
    g_closed = false;
    g_closing = true;
    for (int frames = 0; !g_closed && frames < 120; frames++)
        gfx_vsync(1);
    g_closing = false;
    g_sess.active = false;
    pc_coop_session_reset();
    GameObject *own = g_slot[0];
    g_slot[0] = g_slot[1] = NULL;
    sched::set_dispatch_hook(nullptr);
    for (int i = 0; i < kTags; i++)
        g_tag[i] = -1;
    swap_to(0);
    pc_render_set_object_raw(own);
    pc_coop_publish();
}

} // namespace

/* ---- the hooks ----------------------------------------------------------------------- */

int pc_coop_player(void)
{
    return coop::player();
}

int pc_coop_session(void)
{
    return g_sess.active ? 1 : 0;
}

void pc_coop_player2_reset(void)
{
    g_sess.fresh2 = true;
}

void pc_coop_root_left(void)
{
    const bool on = settings::coop();
    if (on != latched_now())
        printf("PC: co-op: CO-OP MODE %s for the GT mode entered from the main menu\n", on ? "on" : "off");
    g_sess.latched = on;
    g_sess.rootLeft = true;
}

void pc_coop_pages_begin(gt2k_menu::GtmodeControl *ctl)
{
    if (g_sess.active || !latched_now() || getGameStatus() == NULL)
        return;
    const int tid = sched::current_thread();
    if (tid <= 0 || tid >= kTags || tid == g_sess.p2Tid)
        return;                                     /* (player 2's own page loop) */
    /* the compositor draws both: player 1's object now, player 2's when
     * their menu sets it */
    g_ctl1 = ctl;
    g_sess.job = NULL;
    pc_coop_take_race();                            /* (phase 4: a race both chose and not run: forgotten) */
    if (!session_open(tid, &ctl->render, ctl->pm.currentPage))
        return;
    printf("PC: co-op: the session starts on %s (player 1's thread %d, player 2's %d)\n", ctl->pm.currentPage, tid,
           g_sess.p2Tid);
}

int pc_coop_pages_leave(gt2k_menu::GtmodeControl *)
{
    return g_sess.active && g_sess.leave && sched::current_thread() == g_sess.p2Tid ? 1 : 0;
}

void pc_coop_pages_end(gt2k_menu::GtmodeControl *)
{
    if (!g_sess.active || g_sess.job != NULL || sched::current_thread() != g_sess.p1Tid)
        return;
    /* player 2's menu leaves (its page kept for the next session) */
    session_close();
    g_ctl1 = NULL;
    printf("PC: co-op: the session ends (player 1 leaves the GT mode's pages)\n");
}

/* ---- phase 4: a co-op race's stages ------------------------------------------------ */

int pc_coop_latched(void)
{
    return latched_now() ? 1 : 0;
}

int pc_coop_stage(int (*job)(int player, void *arg), void *arg)
{
    const int tid = sched::current_thread();
    if (g_sess.active || job == NULL || tid <= 0 || tid >= kTags) {
        printf("PC: co-op: a race's stage %s: player 1's part alone\n",
               g_sess.active ? "inside a session" : "on no game thread");
        return job != NULL ? job(0, arg) : 0;
    }
    char page[0x40];
    getGameStatus()->getMenuStatus()->getPage(page);
    g_sess.job = job;
    g_sess.jobArg = arg;
    if (!session_open(tid, NULL, page)) {
        g_sess.job = NULL;
        return job(0, arg);
    }
    const int r = job(0, arg);
    session_close();
    g_sess.job = NULL;
    g_sess.jobArg = NULL;
    return r;
}

int pc_coop_stage_on(void)
{
    return g_sess.active && g_sess.job != NULL ? 1 : 0;
}

int pc_coop_stage_leave(void)
{
    return g_sess.active && g_sess.job != NULL && g_sess.leave && sched::current_thread() == g_sess.p2Tid ? 1 : 0;
}

int pc_coop_here(int player)
{
    if (!g_sess.active)
        return 0;
    if (g_sess.job != NULL)
        return player == 0 || (player == 1 && g_sess.p2Running) ? 1 : 0;
    return pc_coop_control(player) != NULL ? 1 : 0;
}

gt2k_game::MenuStatus *pc_coop_held_menu(void)
{
    gt2k_game::GameStatus *gs = getGameStatus();
    if (gs == NULL || g_regions.empty() || g_regions[0].p != (void *)&gs->menu)
        return NULL;
    return (gt2k_game::MenuStatus *)g_store[1 - g_installed].data();   /* (region 0: the MenuStatus) */
}

int pc_coop_put_player(int player)
{
    const int was = g_installed;
    if (g_sess.active || player < 0 || player > 1) {
        printf("PC: co-op: player %d's state not put in place (%s)\n", player + 1,
               g_sess.active ? "a session runs" : "no such player");
        return was;
    }
    make_regions();
    if (g_sess.fresh2) {
        char page[0x40];
        getGameStatus()->getMenuStatus()->getPage(page);
        make_player2(page);
    }
    swap_to(player);
    return was;
}

namespace {
volatile int g_runners;                             /* co-op runners running (pc_coop_screens_begin) */
int g_screenShown;                                  /* the render thread's last frame: player 2's screen (1) */
}

void pc_coop_screens_begin(void)
{
    g_runners++;
}

void pc_coop_screens_end(void)
{
    if (g_runners > 0)
        g_runners--;
}

void pc_coop_frame_screen(void)
{
    /* (player 2's state put in place on player 1's thread: a screen of
     * theirs; a session's own player 2 is on their thread, drawn split) */
    const bool player2 = g_installed == 1 && !g_sess.active;
    /* PC (2026-12-08, ROADMAP 136): player 2's screens here are menus (a
     * prize, a roulette): on the second monitor by the menus' split (CO-OP >
     * MENU SPLIT SCREEN); a runner keeps it open for either split on two
     * monitors (its race's or its menus') */
    const bool monitors = (int)settings::coop_menu_split() == PC_SPLIT_MONITORS;
    const bool raceMonitors = (int)settings::split_screen() == PC_SPLIT_MONITORS;
    const int screen = monitors && player2 ? 1 : 0;
    if ((monitors && player2) || ((monitors || raceMonitors) && g_runners > 0))
        pacing::want_split_screen();                /* (the second monitor kept open) */
    if (screen != 0)
        gfx_set_present_screen(screen);
    if (screen != g_screenShown) {
        g_screenShown = screen;
        printf("PC: co-op: %s\n", screen != 0 ? "player 2's screen: on the second monitor (the game window black)"
                                              : "player 1's screen: the game window (the second monitor black)");
    }
}

int pc_coop_debug_pause_off(void)
{
    return g_sess.active ? 1 : 0;
}

int pc_coop_render_route(GameObject *obj)
{
    if (!g_sess.active)
        return 0;
    const int tid = sched::current_thread();
    const int p = tid > 0 && tid < kTags ? g_tag[tid] : -1;
    if (p < 0)
        return 0;
    g_slot[p] = obj;
    return 1;
}

gt2k_menu::GtmodeControl *pc_coop_control(int player)
{
    if (!g_sess.active)
        return NULL;
    if (g_sess.job != NULL)
        return NULL;                                /* (a race's stage: no pages) */
    if (player == 0)
        return g_ctl1;
    return player == 1 && g_sess.p2Running ? (gt2k_menu::GtmodeControl *)g_ctl2 : NULL;
}

void pc_coop_debug_pages(char p1[0x40], char p2[0x40])
{
    p1[0] = p2[0] = '\0';
    if (!g_sess.active || g_sess.job != NULL)
        return;
    if (g_ctl1 != NULL)
        memcpy(p1, g_ctl1->pm.currentPage, 0x40);
    if (g_sess.p2Running)
        memcpy(p2, ((gt2k_menu::GtmodeControl *)g_ctl2)->pm.currentPage, 0x40);
    p1[0x3F] = p2[0x3F] = '\0';
}

int pc_coop_debug_player2_running(void)
{
    return g_sess.p2Running ? 1 : 0;
}
