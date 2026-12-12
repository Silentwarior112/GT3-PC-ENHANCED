/* race_coop.h - PC (2026-12-01, ROADMAP 113 phase 4, no original): the
 * co-op mode's race - a GT mode race (or a championship's) with both players
 * (docs/coop.md "Races"; the user's spec there verbatim).
 *
 * The field: player 1 is entry 0, player 2 entry 1 in a computer car's place
 * (the event keeps its count; user, 2026-11-30); a co-op race has 3 cars at
 * least, so a computer car is always in it (user, 2026-12-01) - a race of 2
 * (a rally, or [Game] RaceCars 2) gets player 2 added.  Both players start
 * at the back, player 1 ahead of player 2 (as the 2-player battle's computer
 * cars race, game/app/pc_split_battle.h); the computer cars before them by
 * power, as GT3 orders its grid.
 *
 * The race is the 2-player battle's split screen (RaceSplitBattle, T137: two
 * pads, two views and HUDs, the replay of both inputs) with the single
 * player race's rules (DynamicsConductorSinglePlayer, T316: the event's
 * laps, tyre wear and boost; a rolling start hands each player's car over
 * at the same moment) and the GT mode's result boards (ResultArcade,
 * ResultChampionship) for both players: "race on until both finish" (user,
 * 2026-12-01) - a player who finishes first has their car driven on by the
 * computer, and the result board comes up when the second player is in.
 * Both players' rows are lit.
 *
 * The runners - the pre-race menus of both players, the results, the money,
 * the prize cars: game/app/pc_coop_race.h.
 *
 * PC (2026-12-01, user: "Qualify support"): the co-op qualifying session -
 * QUALIFY both players chose in the pre-race menus (the free session of
 * GT3's runners, T053) - is the same split screen with GT3's free practice
 * (T136 / T315): every car on the track, no laps to run, the order by best
 * lap, the QUALIFY HUD; both players start from their pit boxes, the computer
 * cars out on the lap as GT3's; the pause menu's EXIT ends it for both, as a
 * co-op race's.  After it the grid is by best lap (race_coop_order_by_time,
 * a championship's orderByTime), as GT3's after its player's session. */
#ifndef GAME_RACE_COOP_H
#define GAME_RACE_COOP_H

#include "game/game.h"
#include "game/race/modes/T137_race_split_battle.h"    /* base RaceSplitBattle */
#include "game/race/modes/T151_race_championship.h"    /* base RaceChampionshipInformation; ResultChampionship */
#include "game/race/core/T152_race_gtmode_information.h"   /* base RaceGTmodeInformation */
#include "game/race/dynamics/T315_dc_free_practice.h"     /* base DynamicsConductorFreePractice */
#include "game/race/dynamics/T316_dc_single_player.h"     /* base DynamicsConductorSinglePlayer */
#include "game/menu/records/T117_result_arcade.h"        /* base ResultArcade */
#include "game/menu/records/T118_result_championship.h"  /* base ResultChampionship */

class RaceEntryCar;
class RaceInformation;
class RaceOrganization;
class RacePS2Base;

/* The players' entries: 0 player 1, 1 player 2.  A co-op race has 3 cars at
 * least (user, 2026-12-01: "While in CO-OP mode, the minimum cars in a race
 * should be 3, so all races always have at least 1 bot opponent"). */
enum { RACE_COOP_PLAYERS = 2, RACE_COOP_MIN_CARS = 3 };

/* A co-op GT mode race's information: player 1's car (RaceGTmodeInformation
 * ::car) and player 2's (car2). */
class RaceCoopInformation : public RaceGTmodeInformation {
public:
    RaceCoopInformation();
    virtual ~RaceCoopInformation();
    /* Entry 0 the base's; entry 1 player 2's car, input id 0x101. */
    virtual void setupEntry(RaceEntryCar *entry);
    /* Random opponents for the cars 2..count-1, the entry order reset (the
     * runner orders the grid: race_coop_grid). */
    virtual void setupOrganization(RaceOrganization *org);

    CarEquipments car2;                     /* player 2's car */
};

/* A co-op championship's information: player 2 is entry 1 (entries[1], its
 * car and points; suspended into the save with the others - the save's format
 * as GT3's, the coop2p add-on marks it a co-op one: game/app/pc_coop.h). */
class RaceCoopChampionshipInformation : public RaceChampionshipInformation {
public:
    RaceCoopChampionshipInformation();
    virtual ~RaceCoopChampionshipInformation();
    /* Entry 0 the base's; entry 1 player 2's car (entries[1]), input id
     * 0x101. */
    virtual void setupEntry(RaceEntryCar *entry);
    /* A new championship's first session: opponents drawn for the cars
     * 2..count-1 (entry 1 is player 2's); the others the base's (the
     * opponents put back, entry 1 player 2's car). */
    virtual void setupOrganization(RaceOrganization *org);

    /* Player 2's car (entries[1]). */
    void setPlayer2Car(const CarEquipments &c);
    /* orderByPowerWeight with both players at the back (race_coop_grid). */
    void orderGrid(RaceOrganization *org);
    /* A session's points: every car's of its place, but a player who did
     * not finish (the race left from the pause menu) none - as GT3's
     * addPoints / addEnemyPoints for its one player. */
    void addSessionPoints(RaceOrganization *org, const int finished[RACE_COOP_PLAYERS]);
    /* The championship's winner among the players: the one with the more
     * points (player 1 on a tie) when they are above every computer car's,
     * else -1 (a computer car leads or shares the lead). */
    int  leader();
};

/* The conductor: the single player race's, with player 2's car started as
 * player 1's (a rolling start: both handed over together). */
class DynamicsConductorCoop : public DynamicsConductorSinglePlayer {
public:
    /* A rolling start: both players' countdowns; each player gets their car
     * when theirs runs out (the start event once). */
    virtual void virtual_12();
    /* A rolling start: the players' cars start as GT3's player's (start
     * type 8); else the base's. */
    virtual int  getSpecialStart(int car, int *startType, int *startArg, int *speedKmh);
};

/* The result boards: their sequence starts once both players are in; both
 * players' rows lit. */
class ResultCoop : public ResultArcade {
public:
    ResultCoop() : coopOrg(NULL) {}
    virtual void start(RaceOrganization &org, int replay);
    virtual void goal(RaceOrganization &org, int car);
    virtual int  isPlayer(int car);

    RaceOrganization *coopOrg;              /* start's (isPlayer reads the cars) */
};

class ResultCoopChampionship : public ResultChampionship {
public:
    ResultCoopChampionship() : coopOrg(NULL) {}
    virtual void start(RaceOrganization &org, int replay);
    virtual void update(RaceOrganization &org, Control *pad);
    virtual void goal(RaceOrganization &org, int car);
    virtual int  isPlayer(int car);

    RaceOrganization *coopOrg;
};

/* PC (2026-12-02): a co-op race shown behind the pre-race menus of both
 * players (a stage), each menu over its player's own view
 * (race_coop_menu_view, T112): the co-op race and the co-op solitaire races
 * (race_solitaire_coop.h). */
class RaceCoopViews {
public:
    virtual ~RaceCoopViews() {}
    /* The view behind player p's pre-race menu: theirs (their camera view,
     * their screen's display). */
    virtual void menuView(int player) = 0;
};

/* PC (2026-12-11, ROADMAP 156, user: "co-op is not respecting the
 * split-screen screen mode: Is stuck on horizontal regardless of the
 * setting"): the start of every co-op race - RaceCoop, RaceCoopQualify, the
 * co-op runs of the solitaire races (race_solitaire_coop.h); live, its
 * replay, the race behind the pre-race menus - takes the split screen's kind
 * from [Graphics] SplitScreen (pc_split_side_take, game/app/pc_aspect.h), as
 * the 2-player battle's display does at its start.  Until ROADMAP 136 the
 * session's compositor took it each menu frame; since the menus have their
 * own setting nothing took it in a co-op session.  Logged. */
void race_coop_split_take(void);

/* The co-op race.  Not a registered race class: a co-op race's replay is
 * not saved (phase 6). */
class RaceCoop : public RaceSplitBattle, public RaceCoopViews {
public:
    RaceCoop();
    virtual ~RaceCoop();
    /* The battle's, then the result board of the race or the championship
     * (setChampionship) in a race. */
    virtual void virtual_8(int replay);
    virtual const char *virtual_24();       /* "RaceCoop" */
    /* The battle's (the icons), the icons given to both result boards. */
    virtual void virtual_43();

    /* The board: the championship's points (1) or the race's (0). */
    void setChampionship(int on) { champ = on; }
    /* The view behind player p's pre-race menu: theirs (camera view p, its
     * display). */
    virtual void menuView(int player);

    DynamicsConductorCoop  dcCoop;          /* RaceBase::dc (the battle's dc2P unused) */
    ResultCoop             resultCoop;
    ResultCoopChampionship resultChamp;
    int                    champ;
};

/* The qualifying session's conductor: GT3's free practice with both players'
 * cars started as its player's. */
class DynamicsConductorCoopQualify : public DynamicsConductorFreePractice {
public:
    /* The players' cars from their pit boxes (GT3's player's start: type 6,
     * each car its own box); the computer cars the base's, out on the lap. */
    virtual int  getSpecialStart(int car, int *startType, int *startArg, int *speedKmh);
    /* The base's (player 1's "start the qualifying attack"), then player 2's
     * at their own start line crossing. */
    virtual void virtual_16(int car, u32 ms, int frac50, f32 t);
};

/* The co-op qualifying session.  Not a registered race class (no replay is
 * kept, as GT3 keeps none of its session). */
class RaceCoopQualify : public RaceSplitBattle {
public:
    RaceCoopQualify();
    virtual ~RaceCoopQualify();
    /* The battle's, without a result board (the free practice has none). */
    virtual void virtual_8(int replay);
    virtual const char *virtual_24();       /* "RaceCoopQualify" */
    /* The icons, given to both HUDs (the free practice's pole icons). */
    virtual void virtual_43();

    DynamicsConductorCoopQualify dcQualify; /* RaceBase::dc */
};

/* race_organization_create: the cars of a co-op race - `n' (the event's,
 * through [Game] RaceCars), RACE_COOP_MIN_CARS at least; any other
 * information: n. */
int  race_coop_cars(RaceInformation *info, int n);
/* The grid of a co-op race (after GT3's order by power, which put player 1
 * last): the computer cars ahead in their order, player 1, player 2 last. */
void race_coop_grid(RaceOrganization *org);
/* After a co-op qualifying session: every car's grid place by its best lap,
 * as GT3's race_order_by_time after its player's session (ties in the entry
 * order; a car without a lap after those with one) - when either player set
 * a lap (GT3's: when its player did).  1: the grid changed, 0: neither player
 * set a lap. */
int  race_coop_order_by_time(RaceOrganization *org);
/* Either player set a lap in the qualifying session (a championship's grid
 * by time: RaceChampionshipInformation::orderByTime). */
int  race_coop_qualified(RaceOrganization *org);
/* ShortmenuRender::render (T112), before the race view behind a menu: a
 * co-op race (RaceCoopViews: a co-op race, a co-op solitaire race) shows the
 * menu's player their own view; any other race nothing. */
void race_coop_menu_view(RacePS2Base *race, int player);
/* The co-op race object while one exists (NULL: none) - for the test
 * harnesses. */
RaceCoop *race_coop_current(void);
/* The co-op qualifying session while one exists (NULL: none) - tests. */
RaceCoopQualify *race_coop_qualify_current(void);

#endif /* GAME_RACE_COOP_H */
