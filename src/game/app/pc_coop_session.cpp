/* pc_coop_session.cpp - PC (2026-12-01, ROADMAP 113 phase 3): the co-op
 * session's rules and messages (pc_coop_session.h).  No original: new PC
 * code.
 *
 * Every hook runs on the thread of the player whose menu it serves, with that
 * player's state in place (pc_coop_player); the scheduler runs one game thread
 * at a time, so the two players' requests need no lock.  A request holds the
 * asker's button (its page waits); once agreed, the asker's own thread runs it
 * again with its own hooks stepping aside (g_bypass) - player 1's for a way out
 * of the pages, the seller's for a sale.  The held button takes frames (its
 * decide effect, the page's fade), in which the other player's thread runs:
 * the other's hooks stay on (PC 2026-12-01: one flag for both let player 1
 * enter a free run alone while player 2's sale ran - a stress run). */
#include "game/app/pc_coop_session.h"
#include "game/app/app_internal.h"                  /* MAIN_MODE_CHAMPIONSHIP */
#include "game/app/pc_coop.h"                       /* pc_coop_player, pc_coop_car */
#include "game/app/pc_coop_menus.h"                 /* pc_coop_session, pc_coop_control */
#include "game/app/pc_progress.h"                   /* pc_progress_event_title / _series_title */
#include "game/menu/framework/T211_page_manager.h"  /* PageManager */
#include "game/menu/framework/T214_menu_control.h"  /* MenuControl (decide, cancel, left, right) */
#include "game/menu/framework/T233_menu_sound.h"    /* menu_play_se, MENU_SE_* */
#include "game/menu/framework/T244_button_data.h"   /* ButtonData, BUTTON_* */
#include "game/menu/gtmode/T043_gtmode_control.h"   /* GtmodeControl (pm, control1) */
#include "game/save/T429_game_status.h"             /* getGameStatus, GarageCar, MenuStatus */
#include "game/save/T427_menu_status.h"             /* MenuStatus (garageIndex, wheelIndex) */
#include "platform/coop_osd.h"
#include "platform/ui_text.h"                       /* tr, trf */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace {

using gt2k_menu::ButtonData;
using gt2k_menu::GtmodeControl;
using gt2k_menu::PageManager;

enum Kind { REQ_NONE, REQ_ENTER, REQ_SELL };

/* A player's request (one at a time: the asker's page waits on it). */
struct Request {
    Kind kind = REQ_NONE;
    std::string what, item;         /* the key: the way out and its event / test / course; a sale: the car's serial */
    std::string title;              /* what the messages call it */
    PageManager *pm = nullptr;      /* the held button, run on the asker's thread once agreed */
    ButtonData *rec = nullptr;
    int index = 0, effect = 0;
    bool back = false;              /* the map's Back (the main menu) */
    bool agreed = false;            /* the other player chose the same / accepted */
    bool closing = false;           /* a sale accepted: the accepter's garage pages close first */
};

Request g_req[2];
int g_answer[2];                    /* the ACCEPT / DECLINE lit for the player who answers (1: DECLINE) */
int g_restart[2];                   /* the garage changed under the player: 1 a car, 2 wheels */
/* the shared garage (PC 2026-12-01, user: "Shared garage"): the player's
 * garage pages closed for the other player's sale they accepted (1), the car
 * sold (2) - its list opens again; the car's name for the note */
int g_reopen[2];
std::string g_sold[2];
bool g_leaving;                     /* both players go: the pages wait for the session's end */
bool g_bypass[2];                   /* the player's held button runs: its hooks step aside */
bool g_raceBoth;                    /* phase 4: both chose a race (go_race; phase 5: a licence test, go_license;
                                       2026-12-02: a machine test, a free run): it is a co-op one */
std::string g_stageStart;           /* what a stage's START starts ("": a race) */
/* phase 4: each player's pre-race menu in a race's stage (its pages' Back is
 * the EXIT request; the car setting menu's is its own) */
PageManager *g_stagePm[2];

/* The garage's pages: its list, a car's pages and their popups (Home > Garage;
 * the trade's are its own) */
bool garage_page(const char *page)
{
    static const char *const kPages[] = {"hm/hm_gr", "hm/hm_gr_panel", "hm/hm_car", "hm/hm_car_spec",
                                         "hm/hm_wheel", "hm/hm_change_wheel_sure", "hm/hm_wheel_changed",
                                         "hm/hm_sell_sure", "hm/hm_sold"};
    for (const char *g : kPages)
        if (strcmp(page, g) == 0)
            return true;
    return false;
}

/* Player p is in the garage: its page, or the page under its popup */
bool in_garage(int p)
{
    GtmodeControl *ctl = pc_coop_control(p);
    if (ctl == nullptr)
        return false;
    const char *base = ctl->pm.history.getFirst();
    return garage_page(ctl->pm.currentPage) || (base != nullptr && garage_page(base));
}

/* The shared garage: player p, in the garage, accepted the other player's
 * sale - their garage pages close before the car is sold (the caller holds
 * the sale meanwhile: closing takes frames), and its list opens again after
 * (g_reopen; pc_coop_page_frame holds the page in between).  GT3's list draws
 * the car of each of its places every frame (GarageButton::car): a list made
 * before the sale drew a car no longer in the garage (a crash, reproduced),
 * and a car's page names its car by its place (GET IN, SELL: garageIndex). */
void close_garage_for_sale(int p, PageManager *pm, const std::string &title)
{
    printf("PC: co-op: player %d's garage closes for player %d's sale of %s\n", p + 1, 2 - p, title.c_str());
    g_reopen[p] = 1;
    g_sold[p] = title;
    pm->closeAllPages();
}

/* The garage's list made anew (its pages closed), as GT3 opens it from Home */
void open_garage_list(PageManager *pm)
{
    pm->setPage("hm/hm_gr", 0);
    pm->startPage("hm/hm");
}

/* The garage car the pages in place are on */
GarageCar *selected_car()
{
    return getGameStatus()->getCar(getGameStatus()->getMenuStatus()->garageIndex);
}

/* A licence test's name: "L0B0001" -> "B-1", "LIA0003" -> "IA-3" */
std::string license_title(const char *code)
{
    if (strlen(code) < 7)
        return trf("LICENSE %s", code);
    std::string cls = code[1] == '0' ? std::string(1, code[2]) : std::string(code + 1, 2);
    char test[24];
    snprintf(test, sizeof(test), "%s-%d", cls.c_str(), atoi(code + 3));
    return trf("LICENSE %s", test);
}

/* A machine test's name: M400 -> 0-400 M, M1000 -> 0-1000 M, MMAX -> TOP SPEED */
std::string machine_title(const char *code)
{
    if (strcmp(code, "MMAX") == 0)
        return trf("MACHINE TEST: %s", tr("TOP SPEED"));
    char what[24];
    snprintf(what, sizeof(what), "0-%d M", atoi(code + 1));
    return trf("MACHINE TEST: %s", what);
}

std::string upper(const char *s)
{
    std::string out(s);
    for (char &c : out)
        c = (char)toupper((unsigned char)c);
    return out;
}

/* A decided button that leaves the pages: its key and title (r->what, item,
 * title); car: the way needs the other player's car too.  false: not one. */
bool way_out(const ButtonData *rec, Request *r, bool *car)
{
    gt2k_game::MenuStatus *ms = getGameStatus()->getMenuStatus();
    const char *e = rec->exec;
    char mode[16];
    *car = false;
    /* phase 4: a co-op race's pre-race / result menus (T113's actions; the
     * car setting is each player's own; SAVE REPLAY is not offered in co-op
     * until phase 6: shortmenu_root_check, T111).  PC (2026-12-01, user:
     * "Qualify support"): QUALIFY (the free session) too - both players'
     * qualifying session (game/app/pc_coop_race.h) */
    if (pc_coop_stage_on()) {
        if (strcmp(e, "qm_start") == 0 || strcmp(e, "qm_go_race") == 0)
            r->title = g_stageStart.empty() ? std::string(tr("RACE")) : g_stageStart;
        else if (strcmp(e, "qm_free_run") == 0)
            r->title = tr("QUALIFY");
        else if (strcmp(e, "qm_records") == 0)
            r->title = tr("RECORDS");       /* (2026-12-02: a machine test's, a free run's; player 1's screen) */
        else if (strcmp(e, "qm_replay") == 0)
            r->title = tr("REPLAY");
        else if (strcmp(e, "qm_option") == 0)
            r->title = tr("OPTIONS");
        else if (strcmp(e, "qm_next_session") == 0)
            r->title = tr("NEXT RACE");
        else if (strcmp(e, "qm_save_game") == 0)
            r->title = tr("SAVE");
        else if (strcmp(e, "qm_exit") == 0)
            r->title = tr("EXIT");          /* (its messages: "... WANTS TO EXIT.") */
        else
            return false;
        r->what = strcmp(e, "qm_go_race") == 0 ? "qm_start" : e;   /* (one action, two names) */
        return true;
    }
    if (strcmp(e, "go_race") == 0) {
        snprintf(mode, sizeof(mode), "/%d", ms->raceMode);
        r->item = std::string(ms->event) + mode;
        r->title = ms->raceMode == MAIN_MODE_CHAMPIONSHIP
                       ? trf("%s CHAMPIONSHIP", pc_progress_series_title(ms->event).c_str())
                       : pc_progress_event_title(ms->event);
        *car = true;
    } else if (strcmp(e, "go_preview") == 0) {
        r->item = ms->event;
        r->title = trf("%s DEMO", pc_progress_event_title(ms->event).c_str());
    } else if (strcmp(e, "go_license") == 0) {
        r->item = rec->name;
        r->title = license_title(rec->name);
    } else if (strcmp(e, "go_machine_test") == 0) {
        r->item = rec->name;
        r->title = machine_title(rec->name);
        *car = true;
    } else if (strcmp(e, "go_free_run") == 0) {
        r->item = rec->name;
        r->title = trf("FREE RUN: %s", upper(rec->name).c_str());
        *car = true;
    } else if (strcmp(e, "go_save_in_home") == 0) {
        r->title = tr("SAVE");
    } else if (strcmp(e, "go_trade") == 0) {
        r->title = tr("TRADE");
    } else {
        return false;
    }
    r->what = e;
    return true;
}

/* Each player's messages from the requests */
void publish()
{
    for (int p = 0; p < 2; p++) {
        const int o = 1 - p;
        const Request &mine = g_req[p], &theirs = g_req[o];
        std::string banner;
        if (theirs.kind == REQ_ENTER && !theirs.agreed)
            banner = theirs.what == "qm_exit" ? trf("PLAYER %d WANTS TO EXIT.", o + 1)
                                              : trf("PLAYER %d WANTS TO ENTER: %s", o + 1, theirs.title.c_str());
        coop_osd::set_banner(p, banner);
        if (mine.kind == REQ_ENTER && !mine.agreed && mine.what == "qm_exit")
            coop_osd::set_box(p, tr("YOU ARE WAITING TO EXIT."), coop_osd::BOX_CANCEL, 0);
        else if (mine.kind == REQ_ENTER && !mine.agreed)
            coop_osd::set_box(p, trf("YOU ARE WAITING TO ENTER: %s", mine.title.c_str()), coop_osd::BOX_CANCEL, 0);
        else if (mine.kind == REQ_SELL && !mine.agreed)
            coop_osd::set_box(p, trf("YOU ARE REQUESTING TO SELL %s.", mine.title.c_str()), coop_osd::BOX_CANCEL, 0);
        else if (theirs.kind == REQ_SELL && !theirs.agreed)
            coop_osd::set_box(p, trf("PLAYER %d WANTS TO SELL %s.", o + 1, theirs.title.c_str()),
                              coop_osd::BOX_ACCEPT_DECLINE, g_answer[p]);
        else
            coop_osd::set_box(p, std::string(), coop_osd::BOX_NO_BUTTONS, 0);
    }
}

/* A button refused: the refused sound, a note to the player, the log */
void refuse(int p, const std::string &note, const char *why)
{
    menu_play_se(MENU_SE_REFUSED);
    coop_osd::note(p, note);
    printf("PC: co-op: player %d refused: %s\n", p + 1, why);
}

/* Player p asks for a way out (r): joins the other's same request (both go:
 * player 1's way), else is refused (not ready) or waits.  The onButton /
 * back hooks' answer: 1 the button goes on now (player 1 joining). */
int ask_enter(int p, const Request &r, bool needsCar)
{
    const int o = 1 - p;
    Request &theirs = g_req[o];
    if (theirs.kind == REQ_ENTER && !theirs.agreed && theirs.what == r.what && theirs.item == r.item) {
        printf("PC: co-op: player %d joins player %d's request (%s): both go\n", p + 1, o + 1, r.title.c_str());
        g_leaving = true;
        if (r.what == "go_race" || r.what == "go_license" || r.what == "go_machine_test" || r.what == "go_free_run")
            g_raceBoth = true;              /* (phase 4: the race is a co-op one; phase 5: the licence test;
                                               2026-12-02: the machine test, the free run) */
        if (p == 0) {
            theirs = Request();             /* (player 2's menu leaves with the session) */
            publish();
            return 1;                       /* player 1's button goes on: the pages are left */
        }
        theirs.agreed = true;               /* player 1's held button runs on its thread */
        menu_play_se(MENU_SE_DECIDE);
        publish();
        return 0;
    }
    if (needsCar && pc_coop_car(o) < 0) {
        refuse(p, trf("PLAYER %d IS NOT READY: %s", o + 1, tr("NOT IN A CAR")), "the other player has no car");
        return 0;
    }
    g_req[p] = r;
    menu_play_se(MENU_SE_CONFIRM);
    printf("PC: co-op: player %d asks to enter %s (%s %s): waits for player %d\n", p + 1, r.title.c_str(),
           r.what.c_str(), r.item.c_str(), o + 1);
    publish();
    return 0;
}

} // namespace

int pc_coop_button(PageManager *pm, ButtonData *rec)
{
    if (!pc_coop_session() || g_bypass[pc_coop_player()] || rec == NULL)
        return 1;
    const int p = pc_coop_player(), o = 1 - p;
    (void)pm;
    /* (the garage is both players' at once: PC 2026-12-01, user: "Shared
     * garage" - its door refused the other player before; a sale takes care
     * of a player in the garage: pc_coop_page_frame) */
    /* only one player can get in a car (the garage's GET IN, a dealer's
     * "ride it now?" after a purchase: check_ride_car) */
    if (strcmp(rec->exec, "ride_car") == 0 || strcmp(rec->exec, "check_ride_car") == 0) {
        const GarageCar *car = selected_car();
        if (car != NULL && car->index == pc_coop_car(o)) {
            refuse(p, trf("PLAYER %d IS IN THIS CAR.", o + 1), "the other player is in the car");
            return 0;
        }
    }
    return 1;
}

int pc_coop_decide(PageManager *pm, ButtonData *rec, int index, int effect)
{
    if (!pc_coop_session() || g_bypass[pc_coop_player()] || rec == NULL)
        return 1;
    const int p = pc_coop_player(), o = 1 - p;
    /* phase 4: a car setting's memory card screens (its load / save) in a
     * co-op race's stage - the other player's menu shows the race whose
     * course data the save's work buffer takes */
    if (pc_coop_stage_on() && (strcmp(rec->exec, "go_load") == 0 || strcmp(rec->exec, "go_save") == 0)) {
        refuse(p, tr("NOT AVAILABLE IN CO-OP RACES."), "a car setting's memory card in a co-op race");
        return 0;
    }
    if (!pc_coop_here(o))
        return 1;                           /* (the other player's menu is not there yet: alone) */
    Request r;
    r.pm = pm;
    r.rec = rec;
    r.index = index;
    r.effect = effect;
    bool needsCar = false;
    if ((rec->flags & gt2k_menu::BUTTON_ACTION_MASK) == gt2k_menu::BUTTON_DECIDE && way_out(rec, &r, &needsCar)) {
        r.kind = REQ_ENTER;
        return ask_enter(p, r, needsCar);
    }
    if (strcmp(rec->exec, "sell_car") == 0) {
        GarageCar *car = selected_car();    /* (getName1 is not const) */
        if (car == NULL)
            return 1;
        if (g_req[o].kind != REQ_NONE) {
            refuse(p, trf("PLAYER %d IS BUSY.", o + 1), "a sale while the other player waits on a request");
            return 0;
        }
        r.kind = REQ_SELL;
        r.what = rec->exec;
        r.item = std::to_string(car->index);
        r.title = car->getName1();
        g_req[p] = r;
        g_answer[o] = 1;                    /* (DECLINE lit first) */
        menu_play_se(MENU_SE_CONFIRM);
        printf("PC: co-op: player %d asks to sell %s (serial %d): waits for player %d's answer\n", p + 1,
               r.title.c_str(), car->index, o + 1);
        publish();
        return 0;
    }
    return 1;
}

int pc_coop_back_exit(PageManager *pm)
{
    if (!pc_coop_session() || g_bypass[pc_coop_player()])
        return 1;
    const int p = pc_coop_player();
    if (!pc_coop_here(1 - p))
        return 1;
    Request r;
    r.kind = REQ_ENTER;
    r.what = "main_menu";
    r.title = tr("MAIN MENU");
    if (pc_coop_stage_on()) {
        /* phase 4: Back on a pre-race / result menu leaves the event (its
         * result stays QM_EXIT: run_short_menu): the EXIT request; any other
         * menu of the stage (the car setting) leaves on its own */
        if (pm != g_stagePm[p])
            return 1;
        r.what = "qm_exit";
        r.title = tr("EXIT");
    }
    r.pm = pm;
    r.back = true;
    return ask_enter(p, r, false);
}

int pc_coop_page_frame(PageManager *pm, gt2k_menu::MenuControl *pad)
{
    if (!pc_coop_session())
        return 0;
    const int p = pc_coop_player(), o = 1 - p;
    if (pc_coop_stage_on())
        g_stagePm[p] = pm;                  /* (phase 4: the pre-race menu's pages) */
    Request &mine = g_req[p];
    /* agreed: the held button runs (player 1's way out, the seller's sale -
     * once the accepter's garage pages are closed) */
    if (mine.kind != REQ_NONE && mine.agreed) {
        if (mine.closing)
            return 1;
        const Request r = mine;
        mine = Request();
        publish();
        printf("PC: co-op: player %d's %s goes ahead\n", p + 1, r.kind == REQ_SELL ? "sale" : "request");
        g_bypass[p] = true;
        if (r.back)
            r.pm->back();
        else
            r.pm->onButton(r.rec, r.index, r.effect);
        g_bypass[p] = false;
        return 1;
    }
    if (g_leaving)
        return 1;                           /* (both go: nothing more on these pages) */
    gt2k_menu::MenuControl &c = *pad;
    /* its own request: CANCEL (Cross / Circle on it, Square / Triangle) */
    if (mine.kind != REQ_NONE) {
        if (c.decide != 0 || c.cancel != 0) {
            printf("PC: co-op: player %d cancels its request (%s)\n", p + 1, mine.title.c_str());
            mine = Request();
            menu_play_se(MENU_SE_CANCEL);
            publish();
        }
        return 1;
    }
    /* the other's sale: ACCEPT / DECLINE (left / right, Cross / Circle; Square
     * / Triangle declines); accepted, the page waits for it (the seller's
     * thread sells the car: the garage's lists change) */
    Request &theirs = g_req[o];
    if (theirs.kind == REQ_SELL && theirs.agreed)
        return 1;
    if (theirs.kind == REQ_SELL) {
        if (c.left != 0 || c.right != 0) {
            const int lit = c.left != 0 ? 0 : 1;
            if (lit != g_answer[p]) {
                g_answer[p] = lit;
                menu_play_se(MENU_SE_CURSOR);
                publish();
            }
        }
        if (c.decide != 0 && g_answer[p] == 0) {
            printf("PC: co-op: player %d accepts player %d's sale of %s\n", p + 1, o + 1, theirs.title.c_str());
            theirs.agreed = true;
            menu_play_se(MENU_SE_DECIDE);
            publish();
            /* the shared garage (PC 2026-12-01, user: "Shared garage"): the
             * accepter's garage pages close before the sale */
            if (in_garage(p)) {
                theirs.closing = true;
                close_garage_for_sale(p, pm, theirs.title);
                theirs.closing = false;
            }
        } else if (c.cancel != 0 || c.decide != 0) {
            printf("PC: co-op: player %d declines player %d's sale of %s\n", p + 1, o + 1, theirs.title.c_str());
            theirs = Request();
            coop_osd::note(o, trf("PLAYER %d DECLINED.", p + 1));
            menu_play_se(MENU_SE_CANCEL);
            publish();
        }
        return 1;
    }
    /* the shared garage: its pages closed for the other's sale, which has run
     * - its list again, without the car (nothing sold: the list as it was) */
    if (g_reopen[p] != 0) {
        const bool sold = g_reopen[p] == 2;
        g_reopen[p] = 0;
        printf("PC: co-op: player %d's garage opens again after player %d's sale of %s%s\n", p + 1, o + 1,
               g_sold[p].c_str(), sold ? "" : " (nothing sold)");
        if (sold)
            coop_osd::note(p, trf("PLAYER %d SOLD %s.", o + 1, g_sold[p].c_str()));
        open_garage_list(pm);
        return 1;
    }
    /* the garage changed under it (the other player bought a car or wheels):
     * its list again, made anew */
    if (g_restart[p] != 0) {
        const int what = g_restart[p];
        g_restart[p] = 0;
        if (in_garage(p)) {
            printf("PC: co-op: player %d's garage made again (player %d bought %s)\n", p + 1, o + 1,
                   what == 2 ? "wheels" : "a car");
            coop_osd::note(p, what == 2 ? trf("PLAYER %d BOUGHT WHEELS.", o + 1) : trf("PLAYER %d BOUGHT A CAR.", o + 1));
            pm->closeAllPages();
            open_garage_list(pm);
            return 1;
        }
    }
    return 0;
}

void pc_coop_garage_changed(gt2k_game::GameStatus *gs, int wheels, int removedAt)
{
    if (gs != getGameStatus())
        return;
    const int o = 1 - pc_coop_player();
    /* the other player's selected car / wheel: a position in the shared list
     * (GT3 keeps only the running car's in step, addCar / removeCar) - in a
     * session or between them (a prize car after a race) */
    gt2k_game::MenuStatus *held = pc_coop_held_menu();
    if (held != nullptr) {
        int &at = wheels ? held->wheelIndex : held->garageIndex;
        const int was = at;
        if (removedAt < 0 && at >= 0)
            at++;                           /* (a new one at the head) */
        else if (removedAt >= 0 && removedAt < at)
            at--;
        else if (removedAt >= 0 && removedAt == at)
            at = -1;                        /* (theirs went) */
        if (at != was && pc_coop_session())
            printf("PC: co-op: player %d's selected %s moves with the list: %d -> %d\n", o + 1,
                   wheels ? "wheel" : "car", was, at);
    }
    if (pc_coop_session() && removedAt < 0 && in_garage(o))
        g_restart[o] = wheels ? 2 : 1;
    if (pc_coop_session() && removedAt >= 0 && !wheels && g_reopen[o] == 1)
        g_reopen[o] = 2;                    /* (the sale its garage closed for) */
}

void pc_coop_session_reset(void)
{
    g_req[0] = g_req[1] = Request();
    g_answer[0] = g_answer[1] = 1;
    g_restart[0] = g_restart[1] = 0;
    g_reopen[0] = g_reopen[1] = 0;
    g_sold[0].clear();
    g_sold[1].clear();
    g_leaving = false;
    g_bypass[0] = g_bypass[1] = false;
    g_stagePm[0] = g_stagePm[1] = nullptr;
    coop_osd::clear();
}

int pc_coop_take_race(void)
{
    const int both = g_raceBoth ? 1 : 0;
    g_raceBoth = false;
    return both;
}

void pc_coop_stage_title(const char *what, const char *item)
{
    if (what == NULL)
        g_stageStart.clear();
    else if (strcmp(what, "go_machine_test") == 0)
        g_stageStart = machine_title(item);
    else if (strcmp(what, "go_free_run") == 0)
        g_stageStart = trf("FREE RUN: %s", upper(item).c_str());
    else
        g_stageStart.clear();
}
