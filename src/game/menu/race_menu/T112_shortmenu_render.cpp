/* T112 - gt2k_menu::ShortmenuRender, the renderer of the short menu.
 * 0x0012C978..0x0012CB70.
 *
 * A RenderBase that also runs (update) and draws (render) the race the
 * menu is shown over, when one is set (run_short_menu's race argument).
 *
 * Includes (data pass): retail's .rodata (0x00314C08..0x00314CD0) is
 * "bad_alloc", the vtable, then the type names ShortmenuControl,
 * SmartIndexT<int>, ShortmenuRender, RaceCameraBase, UnitArena<64> (reverse
 * definition order: the race base first, this file's class, then the
 * control's header); no garage, race display or menu class, no .sdata.
 * "bad_alloc" is unreferenced, hence the anchor. */
// DATA_START 0x00314C08
#include <new>                             /* "bad_alloc" (retail's first .rodata item) */
#define GAME_T153_EMITS_TYPEINFO            /* UnitArena<64>'s type name */
#include "game/race/core/T153_race_course.h"          /* (seen, not used) */
#include "game/race/core/T130_race_ps2_base.h"        /* RacePS2Base (update, drawView), RaceCameraBase */
#include "game/menu/race_menu/T112_shortmenu_render.h"
#include "game/menu/race_menu/T111_shortmenu_control.h"    /* (seen, not used: ShortmenuControl, SmartIndexT<int>) */
#include "game/menu/framework/T261_menu_draw_state.h"      /* g_00352750 / g_0035274C */
#include "game/app/pc_aspect.h"                 /* PC: pc_aspect_menu_view */
#include "game/app/pc_coop.h"                   /* PC (2026-12-01, ROADMAP 113 phase 4): pc_coop_player */
#include "game/race/modes/race_coop.h"          /* PC (phase 4): race_coop_menu_view */

namespace gt2k_menu {

/* RenderBase(), the vptr, then the two members (raceActive is stored
 * first). */
// FUNC 0x0012C978 gt2k_menu::ShortmenuRender::ShortmenuRender
ShortmenuRender::ShortmenuRender()
    : RenderBase()
{
    raceActive = 1;
    race = NULL;
}

/* Called by ShortmenuControl::begin: the render thread draws this. */
// FUNC 0x0012C9B8 gt2k_menu::ShortmenuRender::begin
void ShortmenuRender::begin()
{
    attach();
}

/* Called by ShortmenuControl::end: the transition, then the tree released. */
// FUNC 0x0012C9D8 gt2k_menu::ShortmenuRender::end
void ShortmenuRender::end()
{
    detach();
}

/* GameObject slot 1 (index.txt: ShortmenuRender::virtual_1).  A frame of
 * the race while raceActive (RaceBase::update, a virtual call), then the
 * object tree (RootObject::virtual_1 called directly on the member: unlike
 * RenderBase::update, no pause check). */
// FUNC 0x0012C9F8 gt2k_menu::ShortmenuRender::update
void ShortmenuRender::update()
{
    /* PC (2026-12-01, ROADMAP 113 phase 4): a co-op race's stage shows the
     * race behind both players' menus - player 1's runs it, player 2's only
     * draws it (game/app/pc_coop_race.h) */
    if (race != NULL && raceActive != 0 && pc_coop_player() == 0)
        race->update();
    root.virtual_1();
}

/* GameObject slot 2 (index.txt: ShortmenuRender::virtual_2).  The
 * per-frame screen clear off (g_00352750, its colour g_0035274C), the race
 * view under the menu (RacePS2Base::drawView with the buffer), then
 * RenderBase's drawing of the menu. */
// FUNC 0x0012CA50 gt2k_menu::ShortmenuRender::render
void ShortmenuRender::render(GSBuffer &buf)
{
    g_00352750 = 0;
    g_0035274C = 0;
    if (race != NULL) {
        pc_aspect_menu_view(1);             /* PC: a 4:3 menu over the race (game/app/pc_aspect.h) */
        race_coop_menu_view(race, pc_coop_player());    /* PC (phase 4): a co-op race: the player's own view */
        race->drawView(&buf);
        pc_aspect_menu_view(0);
    }
    RenderBase::render(buf);
}

// FUNC 0x0012CAB0 gt2k_menu::ShortmenuRender::setRace
void ShortmenuRender::setRace(RacePS2Base *r)
{
    race = r;
}

// FUNC 0x0012CAB8 gt2k_menu::ShortmenuRender::clearRace
void ShortmenuRender::clearRace()
{
    race = NULL;
}

/* No callers (ShortmenuControl::mainLoop does the same store itself). */
// FUNC 0x0012CAC0 gt2k_menu::ShortmenuRender::stopRace
void ShortmenuRender::stopRace()
{
    raceActive = 0;
}

/* No callers. */
// FUNC 0x0012CAC8 gt2k_menu::ShortmenuRender::startRace
void ShortmenuRender::startRace()
{
    raceActive = 1;
}

} /* namespace gt2k_menu */


// FUNC 0x0012CB28 gt2k_menu::ShortmenuRender::~ShortmenuRender
/* implicit in game/menu/race_menu/T112_shortmenu_render.h; egcs emits this copy (slot
 * [0]): the inline ~RenderBase (RootObject::~RootObject(&root, 2), then
 * GameObject::~GameObject(this, flags), which does the delete); no vptr
 * store. */
/* implicit: ~RootObject, ~GameObject (inline base destructor) */
