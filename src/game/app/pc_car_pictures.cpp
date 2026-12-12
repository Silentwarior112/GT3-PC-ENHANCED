/* pc_car_pictures.cpp - PC (2026-12-05, ROADMAP 121, no original): pictures
 * of a car made by the game itself (pc_car_pictures.h). */
#include "libc.h"
#include "game/app/pc_car_pictures.h"
#include "game/app/pc_car_addons.h"                 /* pc_license_test_car */
#include "game/app/pc_dealer_addons.h"              /* PC (2026-12-08, ROADMAP 131): pc_layout_record_pixels */
#include "game/app/pc_menu_tires.h"                 /* PC (2026-12-11, ROADMAP 154): a wheel picture's tyre */
#include "game/app/T002_render_thread.h"            /* GameObject, render_set_object */
#include "game/car/model/T184_car_icon_maker.h"     /* PC (2026-12-11): GsTexPacket (the black reflection) */
#include "game/car/model/T446_car_model.h"          /* car_list_has / car_list_name: a model file's name */
#include "game/car/model/T450_menu_tire_model.h"    /* PC (2026-12-11, ROADMAP 154): MenuTireModel */
#include "game/data/T482_car_equipments.h"          /* PC (2026-12-11, ROADMAP 154): CARDB_WHEEL, WheelRecord */
#include "game/car/physics/T280_car_condition.h"    /* CarCondition (a car by its code: spec_car) */
#include "game/data/T481_car_data_base.h"           /* PC (2026-12-08, ROADMAP 131): nameToCode */
#include "game/data/T485_car_color.h"               /* g_00352D98: a model's colours */
#include "game/data/T489_car_database.h"            /* db_car_count / db_car_code: the cars' list */
#include "game/data/T516_country.h"                 /* g_00352FD8: the layouts' folder */
#include "game/menu/framework/T212_menu_car.h"      /* gt2k_menu::Car */
#include "game/menu/framework/T213_menu_texture.h"  /* MenuTexture */
#include "game/menu/framework/T226_menu_image_holder.h"
#include "game/menu/framework/T229_page_layout.h"   /* the layout whose picture the cars reflect */
#include "game/menu/framework/T241_link_manager.h"  /* PC (2026-12-08, ROADMAP 131): LinkPage (the dealers' logos) */
#include "game/menu/framework/T244_button_data.h"   /* PC (2026-12-08): ButtonData */
#include "game/menu/framework/menu_links_internal.h"    /* PC (2026-12-08): LinkFile, relocate_link_file */
#include "game/menu/framework/T261_menu_draw_state.h"   /* menu_set_draw_buffer */
#include "game/menu/gtmode/T232_menu_car_spec.h"    /* MenuCarSpec */
#include "engine/pgl/G001_flare.h"                  /* gfx_* / pgl_* / gs_*, Tex1Image */
#include "engine/gfx/T451_model_set.h"              /* modelset_set_env_tex */
#include "engine/gfx/T512_render_context.h"         /* g_002F4230 (the depth buffer) */
#include "engine/gfx/T514_gs_buffer.h"              /* GSBuffer */
#include "engine/gfx/T515_tex_set.h"                /* TexSet */
#include "engine/io/T502_file_resolve.h"            /* file_resolve: is a file there */
#include "engine/io/T503_vol_thread.h"              /* vol_device_object */
#include "engine/io/file_loader_internal.h"         /* g_00352FB4: the loader thread runs */
#include "engine/io/T507_async_loader.h"            /* the menus' loader (gt2k_menu::Car loads through it) */
#include "engine/io/T508_loader_thread.h"           /* its thread (the menus start it around themselves) */
#include "engine/pdistd/T532_heap.h"                /* memalign, free */
#include "eekernel.h"                               /* DelayThread */
#include "libgraph.h"                               /* PC (2026-12-11, ROADMAP 154): SCE_GS_PSMCT32 */
#include "platform/car_addons.h"                    /* PC (2026-12-08, ROADMAP 131): the add-on cars (cars) */
#include "platform/car_picture_link.h"              /* the launcher's requests (pc_car_pictures_serve) */
#include "platform/host_file.h"                     /* PC (2026-12-12, ROADMAP 158): the data folder's wheel models */
#include "platform/param_db.h"                      /* the tables' names (a missing row's) */
#include "platform/png_image.h"
#include "platform/scheduler.h"                     /* run_outside, now_seconds */
#include "platform/screenshot.h"                    /* request_to: the frame as a screenshot takes it */
#include "platform/settings.h"                      /* the resolution scale */
#include "platform/modscript.h"                     /* PC (2026-12-11, ROADMAP 154): read_text (a model file's bytes) */
#include "platform/wheel_addons.h"                  /* PC (2026-12-11, ROADMAP 154): the wheel add-ons (wheels) */

#include <math.h>
#include <stdlib.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <vector>

namespace {

/* ---- the styles ---------------------------------------------------------------------- */

/* A car of a picture: where the camera stands, and where the car's outline
 * goes. */
struct ViewSpec {
    f32 round;              /* the camera round the car, degrees from straight before it (90: at its side, the
                               car's front to the picture's left; 270: the other side, front to the right) */
    f32 above;              /* above the ground, degrees */
    f32 away;               /* its distance, in car lengths (far: flat, as a long lens draws) */
    f32 side;               /* and this many car lengths to the right of the car's middle, as the picture shows
                               it, without turning (the two halves of "two side views" are seen from between
                               them: each shows a little of its end) */
    f32 roll;               /* PC (2026-12-05): the camera turned about its view, degrees (the discs' pictures are
                               mostly taken tilted: + turns the car anticlockwise in the picture) */
    f32 steer;              /* PC (2026-12-05): the front wheels turned, degrees of steering (each wheel's own
                               angle follows from it, as in a race; + to the car's left) */
    f32 perMetre;           /* the outline's box this part of the picture's width a metre of its own width (the
                               discs' side views show every car at one scale: a long car fills more of the
                               picture); 0: as large as maxW / maxH allow */
    f32 maxW, maxH;         /* the outline's box at most this part of the picture's width / height (0: free) */
    f32 boxX, boxY;         /* this point of the box (0 left / top .. 1 right / bottom) */
    f32 atX, atY;           /* goes here in the picture (0 .. 1) */
    int second;             /* painted in the second colour */
    f32 turn;               /* PC (2026-12-07): the steering of a request's "left" / "right" (PcCarPicture::wheels),
                               degrees; 0: kTurn */
};

/* PC (2026-12-07): a request's "left" / "right" where a view has no angle of
 * its own (the dealer pictures' usual: the front views' 25 degrees). */
constexpr f32 kTurn = 25.0f;

struct StyleSpec {
    int style;
    int count;
    ViewSpec view[2];
    int baseW, baseH;       /* the picture's shape: the size the discs' own have */
};

/* The figures: each style beside the discs' own pictures of the same cars
 * (the Demio's and the Impreza wagon's two side views; the del Sol's and the
 * Lancer Evolution VII GSR's close-up front, the Evolution VII RS's and the
 * Supra SZR's close-up rear; the Supra RZ's and the Skyline R32's front with
 * a small rear view; the Sprinter Trueno's pair; the Castrol Supra's, the
 * S2000's and the RX-7's side views; the Lancer Evolution VI RS's front view;
 * the FTO's front with a rear view beside it; the dealers' small pictures of
 * eleven of them; the licence centre's 48 thumbnails: their cars 0.195 of the
 * width a metre, the tyres' base at 86 % of the height).  PC (2026-12-05,
 * the user: "The mini.png maker: Car's camera angle is incorrect, should be
 * closer to forward-facing ... Picture styles: Cars don't have the rotation
 * angle they need to match the style closer, and the front wheels also don't
 * turn. Use an existing car like the Supra RZ to match the generated image
 * against the original"): the angles, the tilt and the steering fitted - the
 * game drew each candidate, laid over the disc's picture by the best scale
 * and shift and scored by how alike the two are (their grey and their
 * edges), the minis' one set for all eleven cars - then the steering and the
 * near ties settled by eye (the discs' lighting is not the showroom's: the
 * score alone took the wheels the wrong way); the places are the fitted
 * cars' outlines in the discs' pictures, the mean of a style's cars.  The
 * two side views kept theirs (straight, untilted, as on the discs).  PC
 * (2026-12-06, the user: "check the car_mini maker: Is it rotating the
 * wheels? It looks like it is rotating both the front and back, it should be
 * neither of them"): the mini's steering 0 (was 7.5 - the front wheels
 * only: the rear ones take no steering, just the car's toe, and kept their
 * shape either way; at the mini's 16 degrees from the front the turned front
 * wheel showed its tread).  PC (2026-12-07, the user: "the following Dealer
 * picture styles need the car's wheels straight, not turned: Front View,
 * Close-up, front, Two cars: front and rear. Wrong car has the wheels
 * turned, needs swap: Front view with a rear view beside it. Both cars need
 * the wheels turned: Front view with a small rear view. These should be the
 * defaults, but also add UI controls for the user to set the wheel angle:
 * Just give a left / straight / right setting, left and right uses the
 * current wheel angle we're using now"): steer is each view's default (the
 * front views 0, was 25 / -20 / -20 / -25; the rear view beside a front view
 * 25, the small rear view -25 - their signs from the discs' FTO, Supra RZ
 * and Skyline R32: the turned wheel shows its face to the camera, as there);
 * turn the angle a request's left / right takes (PcCarPicture::wheels): the
 * style's angle (20 the close-up front and the front-and-rear pair, else 25).
 * PC (2026-12-08, ROADMAP 131): the small rear view of the front view with a
 * small rear view in the second colour - every disc picture of that style
 * whose car has more than one colour has its small car in another colour
 * (18 of the US disc's and GT3 Concept's); with the second colour the same
 * as the first, the picture is as before.  PC (2026-12-08, ROADMAP 132; the
 * user: "All of he picture styles need additional comparison passes as they
 * don't look fully accurate", then "Just use one car for each picture
 * style"): the dealer styles fitted again, each to one car's disc picture -
 * coupe_turboplus_00 (two side views), impreza_wrx_00 (close-up front),
 * lancer_evo7_rs_01 (close-up rear), s14_ks_aero_96 (front view with a small
 * rear view), trueno_gt_apex_85 (the front-and-rear pair), nsx_r_92 (side
 * view), celica_gt_four_95 (front view), fto_gpr_97 (front view with a rear
 * view beside it).  The angles: a group fit of seven US cars of the style
 * first, then the one car's (the close-up front from twelve starts - its
 * camera before sat in a false best, higher and more from the side; the
 * close-up rear and the pair's front car keep theirs, already on the disc's
 * outlines); the steering as before.  The size and place: the car's
 * silhouette laid on the disc's, their overlap the score, by the rule the
 * discs' pictures follow (measured on the seven cars a view): the box's
 * width fixed, or a scale a metre for the front view, the front view's main
 * car with a small rear view and the pair's rear car (those capped 10 %
 * over the widest of the seven).  The height caps (maxH, 0 in the close-ups
 * and the two side views as before) 30 % over the car's height, or 10 % over
 * the tallest silhouette of the style on the US disc: only a car taller than
 * any there meets one (the old caps held cars like the pair's smaller than
 * the discs draw them).  The overlap of the silhouettes with the eight disc
 * pictures: 0.835 0.835 0.887 0.840 0.948 0.861 0.891 0.924 before, now
 * 0.948 0.968 0.901 0.939 0.973 0.955 0.977 0.940 (styles 0 .. 7).
 *    round  above  away   side   roll  steer  /m     maxW   maxH   box x, y    at x, y       second turn */
const StyleSpec kStyles[] = {
    {PC_CARPIC_TWO_SIDES, 2,
     {{265.0f, 2.0f, 2.75f, 0.6625f, 0.0f, 0.0f, 0.0f, 1.13f, 0.0f, 1.0f, 0.95f, 0.5045f, 0.67f, 0, 25.0f},
      {266.5f, 1.5f, 4.35f, -0.46f, 0.0f, 0.0f, 0.0f, 1.081f, 0.0f, 0.0f, 1.0f, 0.5408f, 0.6902f, 1, 25.0f}},
     640, 448},
    {PC_CARPIC_CLOSE_FRONT, 1,
     {{43.0f, 28.0f, 1.15f, 0.0f, -2.75f, 0.0f, 0.0f, 0.9802f, 0.0f, 0.0f, 0.85f, 0.2487f, 0.4849f, 0, 20.0f}, {}},
     640, 448},
    {PC_CARPIC_CLOSE_REAR, 1,
     {{155.0f, 15.5f, 0.9f, 0.0f, 9.5f, 0.0f, 0.0f, 0.9976f, 0.0f, 0.0f, 0.95f, 0.2312f, 0.7054f, 0, 25.0f}, {}},
     640, 448},
    {PC_CARPIC_FRONT_SMALL_REAR, 2,
     {{203.0f, 0.5f, 1.95f, 0.0f, 2.0f, -25.0f, 0.0f, 0.2716f, 0.24f, 0.5f, 0.95f, 0.2133f, 0.2255f, 1, 25.0f},
      {341.0f, 10.5f, 1.1f, 0.0f, 12.5f, 25.0f, 0.208f, 0.8649f, 0.70f, 0.2f, 0.8f, 0.3891f, 0.5878f, 0, 25.0f}},
     640, 448},
    {PC_CARPIC_FRONT_AND_REAR, 2,
     {{21.0f, 7.5f, 1.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.4791f, 0.46f, 0.5f, 1.0f, 0.2896f, 0.6266f, 0, 20.0f},
      {190.0f, 7.5f, 1.4f, 0.0f, 0.0f, 0.0f, 0.1761f, 0.6079f, 0.54f, 0.8f, 0.85f, 0.8263f, 0.5843f, 1, 20.0f}},
     640, 448},
    {PC_CARPIC_SIDE, 1,
     {{93.0f, 9.0f, 3.15f, 0.0f, 0.5f, 0.0f, 0.0f, 0.7568f, 0.47f, 0.5f, 0.9f, 0.5064f, 0.4046f, 0, 25.0f}, {}},
     640, 448},
    {PC_CARPIC_FRONT, 1,
     {{341.0f, 7.5f, 1.05f, 0.0f, 15.5f, 0.0f, 0.1935f, 0.7974f, 0.59f, 0.35f, 1.0f, 0.3039f, 0.5134f, 0, 25.0f}, {}},
     640, 448},
    {PC_CARPIC_FRONT_REAR_BESIDE, 2,
     {{15.5f, 6.0f, 1.4f, 0.0f, 0.5f, 0.0f, 0.0f, 0.5244f, 0.52f, 0.5f, 0.8f, 0.3246f, 0.5639f, 0, 25.0f},
      {162.0f, 4.0f, 1.85f, 0.0f, 0.5f, 25.0f, 0.0f, 0.3367f, 0.31f, 0.5f, 0.8f, 0.7832f, 0.5047f, 1, 25.0f}},
     640, 448},
    {PC_CARPIC_MINI, 1,
     {{16.0f, 6.0f, 2.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.76f, 0.86f, 0.5f, 1.0f, 0.52f, 0.90f, 0, 0.0f}, {}},
     51, 27},
    {PC_CARPIC_THUMB, 1,
     {{90.0f, 2.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.195f, 0.97f, 0.72f, 0.5f, 1.0f, 0.506f, 0.86f, 0, 0.0f}, {}},
     72, 32},
    /* PC (2026-12-11, ROADMAP 154): a wheel's (no car: its figures are
     * WheelView's, below) */
    {PC_CARPIC_WHEEL, 0, {{}, {}}, 52, 52},
};

const StyleSpec *style_of(int style)
{
    for (const StyleSpec &s : kStyles)
        if (s.style == style)
            return &s;
    return NULL;
}

/* "round,above,away,side,roll,steer,perMetre,maxW,maxH,boxX,boxY,atX,atY[,second][;the
 * second car's]" (a test: a style's figures tried without a build - in the
 * environment, GT3PC_CARPIC_VIEW, for every picture made, or a request's
 * view=, for its picture: a fit of the figures to the discs' pictures tries
 * hundreds in one run): the views.  PC (2026-12-09, ROADMAP 145; user: "Add
 * a button in the addon cars menu to freely customize the picture style"):
 * the launcher's picture style window sends its figures so - a view's colour
 * (second: 1 the second colour) its 14th number, else the style's own view's
 * (was the view's place: the front view with a small rear view's small car,
 * view 0, is the second colour's), and the turn of a left / right the
 * style's own. */
bool parse_views(const char *e, StyleSpec *s)
{
    if (e == NULL || *e == '\0')
        return false;
    int n = 0;
    ViewSpec views[2];
    while (n < 2) {
        f32 v[14];
        int got = 0;
        char *end = NULL;
        while (got < 14) {
            v[got] = (f32)strtod(e, &end);
            if (end == e)
                break;
            got++;
            e = end;
            if (*e == ',')
                e++;
            else
                break;
        }
        if (got != 13 && got != 14)
            return false;
        const ViewSpec *own = n < s->count ? &s->view[n] : NULL;
        const int second = got == 14 ? (v[13] != 0.0f ? 1 : 0) : own != NULL ? own->second : n;
        views[n] = ViewSpec{v[0], v[1], v[2],  v[3],  v[4],  v[5],  v[6],  v[7],
                            v[8], v[9], v[10], v[11], v[12], second, own != NULL ? own->turn : 0.0f};
        n++;
        if (*e != ';')
            break;
        e++;
    }
    if (n == 0)
        return false;
    s->view[0] = views[0];
    s->view[1] = n > 1 ? views[1] : ViewSpec{};
    s->count = n;
    return true;
}

/* ---- the wheels' pictures (PC 2026-12-11, ROADMAP 154) -------------------------------- */

/* A wheel's picture (PC_CARPIC_WHEEL): the wheel's menu model in a menu tyre
 * as the menus build one (MenuTireModel, T450: the wheel scaled to the
 * tyre's rim, the tyre's strips round it - its tread, sidewall and the black
 * face behind the wheel's spokes), no brake, seen head on with the
 * showroom's lights and no reflection; on the discs' grey, a black disc
 * behind the wheel (the user's mockup: "the 38,38,38 grey background in the
 * corner with a black circle to fill the back of the wheel model").  Every
 * wheel in the same tyre, the same size: the wheels' models are made to the
 * rim (drawn scaled by its radius), so each one fills the tyre as the shop
 * shows it. */
struct WheelView {
    int tire;               /* the menu tyre "menu/tire/n<tire>" */
    f32 width, outer, profile;  /* its size, metres (TireModelBase::setSizeProfile: the sidewall 3/4 of the
                                   profile, the rim the rest of the outer radius) */
    f32 yaw, pitch;         /* the camera's orbit about the wheel's centre, degrees (MenuCarCamera's: the tyre's
                               face looks along its axle, -x) */
    f32 dist;               /* its distance, metres (near: the rim's dish seen in perspective) */
    f32 atX, atY;           /* the wheel's centre in the picture (0 .. 1: left / top .. right / bottom) */
    f32 radius;             /* the tyre's outline's radius, a part of the picture's width */
    f32 tread;              /* where the tread's texture starts round the tyre (0 .. 1; the game's own is
                               random, TirePacket's texOffset: the same picture each time here) */
    f32 disc;               /* the black disc's radius, a part of the tyre's outline's (inside the sidewall:
                               the tyre covers its edge) */
    f32 stretch;            /* the outline's width / its height in the picture's pixels (1: a circle; the discs'
                               pictures 1.12 - measured, below - round on the PS2's 640 x 448 screen) */
    int color;              /* the wheel model's variation (TireModelBase::setColor: the car's colour in a race; a
                               wheel of one look ignores it) */
};

/* Fitted to the discs' own pictures (2026-12-11: 16 of the US disc's wheel
 * shop pictures against this picture maker's renders, their edges' best
 * match inside the rim - 14 of them at 0.88 .. 0.97): the wheel's centre at
 * 0.7335, 0.7110 of the picture, the tyre's outline 0.873 of its width
 * across, 1.121 times as wide as high; the discs' tyre a 235/30 on a 16.8"
 * rim (TireModelBase's own size: setSizeProfile's sidewall 3/4 of 0.094, the
 * rim 0.21335) - its rim 0.74 of the outline, as theirs.  The tread from
 * 0.675: the sidewall's "GRAN TURISMO DEF-01" round the bottom, out of the
 * picture (0.65 .. 0.70 hide it), as the discs' tyres show none. */
constexpr WheelView kWheelView = {1, 0.235f, 0.28385f, 0.094f, 270.0f, 0.0f, 3.0f, 0.7335f, 0.7110f, 0.8734f, 0.675f,
                                  0.97f, 1.1211f, 0};
/* The showroom's lights a wheel's picture has unless the request names
 * others (lights=): set 9 - the discs' dark tyre (13 of 255 inside the
 * outline, theirs 12 .. 15; set 4, the cars' pictures', 28), the wheels a
 * little lighter than theirs (4 wheels: 1.0 .. 1.75 times). */
constexpr int kWheelLights = 9;
/* the discs' background of the wheels' pictures (every one has it, 38, 38, 38), the disc's black */
constexpr u32 kWheelGrey = 0x262626, kWheelBlack = 0x000000;

/* "tire,width,outer,profile,yaw,pitch,dist,atX,atY,radius,tread,disc,stretch,color"
 * (a test: the figures tried without a build - GT3PC_WHEELPIC_VIEW, or a
 * request's wheelview=), any number of them from the first. */
WheelView wheel_view(const char *e, WheelView v)
{
    if (e == NULL || *e == '\0')
        return v;
    f32 *fields[] = {NULL, &v.width, &v.outer, &v.profile, &v.yaw, &v.pitch, &v.dist,
                     &v.atX, &v.atY, &v.radius, &v.tread, &v.disc, &v.stretch, NULL};
    const int last = (int)(sizeof(fields) / sizeof(fields[0])) - 1;
    for (int i = 0; i <= last; i++) {
        char *end = NULL;
        const double d = strtod(e, &end);
        if (end == e)
            break;
        if (i == 0)
            v.tire = (int)d;
        else if (i == last)
            v.color = (int)d;
        else
            *fields[i] = (f32)d;
        e = *end == ',' ? end + 1 : end;
    }
    return v;
}

/* ---- the scene ----------------------------------------------------------------------- */

/* A car as the scene draws it. */
struct Placed {
    int color;
    f32 yaw, pitch, dist;   /* the camera's orbit (MenuCarCamera's) */
    f32 shift;              /* its view moved to the side (MenuCarCamera's shift) */
    f32 roll;               /* turned about its view, degrees (ViewSpec's) */
    f32 steer;              /* the front wheels' steering, radians */
    f32 lookY;              /* the height it looks at */
    f32 focal;
    f32 zoom, moveX, moveY; /* its picture scaled about the frame's middle, then moved (the frame's half
                               width / height as 1, x to the right, y down) */
};

class PictureScene;

struct Session {
    PictureScene *scene = NULL;
    gt2k_menu::PageLayout *layout = NULL;   /* the layout file whose picture the cars reflect */
    Tex1Image *env = NULL;
    MenuCarSpec *spec = NULL;
    gt2k_menu::Car *car = NULL;
    void *buffer = NULL;                    /* the car's model file */
    bool ownLoader = false;                 /* the menus' loader was made here (no menu runs) */
    bool ownThread = false;                 /* and its thread started here */
    char name[0x40] = "";                   /* the car loaded ("": none) */
    char asked[0x40] = "";                  /* (Car::setCar keeps the pointer) */
    /* what the render thread draws */
    Placed placed[2];
    int count = 0;
    u32 clear = 0;                          /* the background, 0x00BBGGRR */
    int lights = 4;
    volatile int frames = 0;                /* drawn so far */
    int noShadow = 0;
    f32 steerNow = 0.0f;                    /* the car being drawn's steering (render thread) */
    /* PC (2026-12-11, ROADMAP 154): a wheel's picture - its menu model, the
     * tyre round it, where the render thread draws it (wheelShown: the wheel
     * in place of the cars) */
    void *wheelBlock = NULL;                /* the model file, relocated */
    std::string wheelName;                  /* the wheel loaded ("": none) */
    std::wstring wheelFrom;                 /* and its Windows path ("": the game's file) */
    TireFile2 *tireFile = NULL;             /* (pc_menu_tire_acquire's: one user) */
    int tireNumber = -1;
    MenuTireModel *tire = NULL;
    void *tireWork = NULL;                  /* its packets */
    WheelView tireBuilt = {};               /* the view it was built for (its size, tread, colour) */
    volatile int wheelShown = 0;
    struct WheelPlaced {
        f32 yaw, pitch, dist, focal;
        f32 zoomX, zoomY, moveX, moveY;     /* as Placed's, each axis its own: the tyre a circle in the picture */
    } wheel = {};
};
Session g;

/* An outline's box by its view (a car's stays: only a new model changes it),
 * in parts of the frame, and the focal length it was measured with. */
struct Fit {
    f32 u0, v0, u1, v1;
    f32 focal;
    f32 metres;                             /* the box's width at the car's middle, as the camera scales it */
};
struct FitKey {
    std::string car;
    int round, above, away, side, roll, steer;  /* (x 100) */
    bool operator<(const FitKey &o) const
    {
        if (car != o.car)
            return car < o.car;
        if (round != o.round)
            return round < o.round;
        if (above != o.above)
            return above < o.above;
        if (away != o.away)
            return away < o.away;
        if (side != o.side)
            return side < o.side;
        if (roll != o.roll)
            return roll < o.roll;
        return steer < o.steer;
    }
};
std::map<FitKey, Fit> g_fits;

/* The camera's turn about the car for `round' degrees from before it (the
 * menu car camera's turn 180 is straight before the car, 270 at its left
 * side: seen in the first pictures made). */
f32 yaw_of(f32 round)
{
    f32 yaw = 180.0f + round;
    while (yaw < 0.0f)
        yaw += 360.0f;
    while (yaw >= 360.0f)
        yaw -= 360.0f;
    return yaw;
}

/* One car into the frame: CarRender::draw's set-up (T245) for one pass
 * straight into the screen buffer - the depth buffer, the picture the car
 * reflects, the camera's projection (its y scale as the showroom's) under
 * the picture's zoom and move - then CarRender::drawModel. */
void draw_car(gt2k_menu::Car &car, const Placed &p)
{
    GSBuffer screen(*g_00352758);
    screen.setField(PGL_FIELD_FRAME);
    pgl_push_attrib(PGL_ATTR_DRAW_BUFFER | PGL_ATTR_DEPTH | PGL_ATTR_TARGET_B | PGL_ATTR_VIEWPORT |
                    PGL_ATTR_SCISSOR);
    car.model.setLamps(0);
    car.model.setDirt(0.0f);
    car.render.setColor(&car.model, car.tires, p.color);
    screen.setDrawBuffer();
    g_002F4230.bufB38.setZBuffer();
    TexSet env;
    env.load(car.render.envImage);
    modelset_set_env_tex(car.render.envImage->tex);

    MenuCarCamera &cam = car.camera;
    cam.clear();
    cam.setType(g.lights);
    cam.setInterest(0.0f, p.lookY, 0.0f);
    cam.setOrbit(p.pitch, p.yaw, p.dist);
    cam.setShift(p.shift, 0.0f);
    cam.setProjection(-320.0f, 320.0f, -224.0f, 224.0f, 0.1f, 1000.0f, p.focal);

    pgl_matrix_mode(PGL_MTX_PROJECTION);
    pgl_push_matrix();
    vu0_load_identity_regs();
    pgl_translate(p.moveX, -p.moveY, 0.0f);
    vu0_scale(p.zoom, p.zoom, 1.0f);
    cam.applyProjection();
    F_00257EF0(1.098f);                     /* (CarRender::draw's car_render_aspect; the viewport's part is 1
                                               for the whole screen) */
    if (p.roll != 0.0f)
        vu0_rotate_z(p.roll);               /* (the camera turned about its view: before the projection) */
    g.steerNow = p.steer;
    pgl_matrix_mode(PGL_MTX_MODELVIEW);
    pgl_push_matrix();
    vu0_load_identity_regs();
    gfx_disable(PGL_CAP_FOG);
    gfx_enable(PGL_CAP_DEPTH_TEST);
    gfx_depth_func(PGL_DEPTHFUNC_LEQUAL);
    gfx_color_mask(1, 1, 1, 1);
    gfx_depth_mask(1);
    gs_clear_buffers(PGL_CLEAR_DEPTH);
    car.render.drawModel(&car.model, car.tires, 0, car.tiresReady);
    g.steerNow = 0.0f;
    pgl_matrix_mode(PGL_MTX_PROJECTION);
    pgl_pop_matrix();
    pgl_matrix_mode(PGL_MTX_MODELVIEW);
    pgl_pop_matrix();
    gfx_disable(PGL_CAP_DEPTH_TEST);
    gfx_disable(PGL_CAP_CPU_LIGHTING);
    gfx_disable(PGL_CAP_CULL_FACE);
    gfx_disable(PGL_CAP_ANTIALIAS);
    gfx_disable(PGL_CAP_ALPHA_TEST);
    gfx_disable(PGL_CAP_DEST_ALPHA);
    gfx_disable(PGL_CAP_BLEND);
    pgl_pop_attrib();
}

/* PC (2026-12-11, ROADMAP 154): the wheel's picture - as draw_car, the tyre
 * alone at the origin: its reflection a black picture (CarIconMaker::
 * drawIcon's, T184: "reflections off"), the showroom's lights (CarRender::
 * setLights through the session's car's camera: placed in the eye's space,
 * as the showroom's are), the camera's view of the wheel's face, the tyre
 * drawn as the menus draw one (MenuTireModel::draw) without its shadow. */
void draw_wheel(const Session::WheelPlaced &p)
{
    GSBuffer screen(*g_00352758);
    screen.setField(PGL_FIELD_FRAME);
    pgl_push_attrib(PGL_ATTR_DRAW_BUFFER | PGL_ATTR_DEPTH | PGL_ATTR_TARGET_B | PGL_ATTR_VIEWPORT |
                    PGL_ATTR_SCISSOR);
    GSBuffer env(SCE_GS_PSMCT32, 128, 128);
    env.setDrawBuffer();
    gs_set_clear_color_f(0.0f, 0.0f, 0.0f, 1.0f);
    gs_clear_buffers(PGL_CLEAR_COLOR);
    GsTexPacket envTex;
    env.makeTexRegs(&envTex.regs);
    modelset_set_env_tex(&envTex.regs);
    screen.setDrawBuffer();
    g_002F4230.bufB38.setZBuffer();

    MenuCarCamera &cam = g.car->camera;
    cam.clear();
    cam.setType(g.lights);
    cam.setInterest(0.0f, 0.0f, 0.0f);
    cam.setOrbit(p.pitch, p.yaw, p.dist);
    cam.setShift(0.0f, 0.0f);
    cam.setProjection(-320.0f, 320.0f, -224.0f, 224.0f, 0.01f, 1000.0f, p.focal);

    pgl_matrix_mode(PGL_MTX_PROJECTION);
    pgl_push_matrix();
    vu0_load_identity_regs();
    pgl_translate(p.moveX, -p.moveY, 0.0f);
    vu0_scale(p.zoomX, p.zoomY, 1.0f);
    cam.applyProjection();
    F_00257EF0(1.098f);
    pgl_matrix_mode(PGL_MTX_MODELVIEW);
    pgl_push_matrix();
    vu0_load_identity_regs();
    gfx_disable(PGL_CAP_FOG);
    gfx_enable(PGL_CAP_DEPTH_TEST);
    gfx_depth_func(PGL_DEPTHFUNC_LEQUAL);
    gfx_color_mask(1, 1, 1, 1);
    gfx_depth_mask(1);
    gs_clear_buffers(PGL_CLEAR_DEPTH);
    gfx_enable(PGL_CAP_CULL_FACE);
    gfx_front_face(PGL_FRONT_CCW);
    pgl_push_matrix();
    g.car->render.setLights(0);
    cam.applyView();
    g.tire->draw(0.0f, 0.0f, 0.0f, 1, 0);
    pgl_pop_matrix();
    gfx_front_face(PGL_FRONT_CCW);
    pgl_matrix_mode(PGL_MTX_PROJECTION);
    pgl_pop_matrix();
    pgl_matrix_mode(PGL_MTX_MODELVIEW);
    pgl_pop_matrix();
    gfx_disable(PGL_CAP_DEPTH_TEST);
    gfx_disable(PGL_CAP_CPU_LIGHTING);
    gfx_disable(PGL_CAP_CULL_FACE);
    gfx_disable(PGL_CAP_ANTIALIAS);
    gfx_disable(PGL_CAP_ALPHA_TEST);
    gfx_disable(PGL_CAP_DEST_ALPHA);
    gfx_disable(PGL_CAP_BLEND);
    pgl_pop_attrib();
}

/* The render thread's object: the background, the car's loading (as
 * gt2k_menu::Car's update runs it), the cars - or (PC 2026-12-11, ROADMAP
 * 154) a wheel. */
class PictureScene : public GameObject {
public:
    virtual void render(GSBuffer &buf)
    {
        gfx_set_field_mode(PGL_FIELD_HALF_CUR);
        buf.setDrawBuffer();
        menu_set_draw_buffer(&buf, &buf);
        gs_set_clear_color(g.clear);
        gs_clear_buffers(PGL_CLEAR_COLOR);
        if (g.wheelShown != 0 && g.tire != NULL && g.car != NULL) {
            draw_wheel(g.wheel);
        } else if (g.car != NULL) {
            g.car->loadStep();
            if (g.car->ready != 0 && g.car->tiresReady != 0)
                for (int i = 0; i < g.count; i++)
                    draw_car(*g.car, g.placed[i]);
        }
        g.frames++;
    }
};

/* ---- the frame taken ------------------------------------------------------------------ */

struct Shot {
    std::vector<uint8_t> px;                /* w x h rows of R, G, B, A */
    int w = 0, h = 0;
};

std::atomic<int> g_shotState{0};            /* 0 none, 1 asked, 2 there, 3 not taken */
Shot g_shot;

void shot_sink(void *, std::vector<uint8_t> &&rgba, int w, int h)
{
    g_shot.px = std::move(rgba);
    g_shot.w = w;
    g_shot.h = h;
    g_shotState = w > 0 && h > 0 ? 2 : 3;
}

void wait_frames(int n)
{
    const int at = g.frames;
    const double until = sched::now_seconds() + 5.0;
    while (g.frames - at < n && sched::now_seconds() < until)
        DelayThread(2000);
}

/* The frame as shown once the scene's changes are drawn. */
bool grab(Shot *out, std::string *why)
{
    wait_frames(3);
    g_shotState = 1;
    if (!screenshot::request_to(shot_sink, NULL)) {
        g_shotState = 0;
        *why = "another picture is being taken";
        return false;
    }
    const double until = sched::now_seconds() + 20.0;
    while (g_shotState == 1 && sched::now_seconds() < until)
        DelayThread(2000);
    if (g_shotState != 2) {
        *why = g_shotState == 1 ? "the renderer did not give the picture"
                                : "the renderer could not take the picture (the log says why)";
        g_shotState = 0;
        return false;
    }
    g_shotState = 0;
    *out = std::move(g_shot);
    g_shot = Shot();
    return true;
}

/* ---- the pictures' arithmetic (outside the game's CPU) -------------------------------- */

/* How much of what the camera drew covers a pixel: its black and white
 * pictures differ by what is not car. */
inline f32 cover(const uint8_t *black, const uint8_t *white)
{
    const int d = ((int)white[0] - black[0]) + ((int)white[1] - black[1]) + ((int)white[2] - black[2]);
    return 1.0f - (f32)std::max(0, std::min(765, d)) / 765.0f;
}

struct BoxJob {
    const Shot *black, *white;
    int x0, y0, x1, y1;                     /* the outline's box (pixels; x1 < x0: nothing drawn) */
};

void box_work(void *arg)
{
    BoxJob &j = *static_cast<BoxJob *>(arg);
    const int w = j.black->w, h = j.black->h;
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; y++) {
        const uint8_t *b = &j.black->px[(size_t)y * w * 4], *wh = &j.white->px[(size_t)y * w * 4];
        int first = -1, last = -1;
        for (int x = 0; x < w; x++)
            if (cover(b + x * 4, wh + x * 4) > 0.5f) {
                if (first < 0)
                    first = x;
                last = x;
            }
        if (first >= 0) {
            x0 = std::min(x0, first);
            x1 = std::max(x1, last);
            if (y0 > y)
                y0 = y;
            y1 = y;
        }
    }
    j.x0 = x0;
    j.y0 = y0;
    j.x1 = x1;
    j.y1 = y1;
}

/* The part [x0, x1) x [y0, y1) of a frame (its pixels; fractions count) as
 * ow x oh pixels of three floats: each the mean of what it covers. */
void scale_part(const Shot &s, double x0, double y0, double x1, double y1, int ow, int oh, std::vector<f32> &out)
{
    out.assign((size_t)ow * oh * 3, 0.0f);
    const double kx = (x1 - x0) / ow, ky = (y1 - y0) / oh;
    /* the columns' spans, once */
    struct Span {
        int a, b;                           /* source pixels a .. b */
        f32 wa, wb;                         /* the first's and the last's weights (the ones between: 1) */
        f32 inv;
    };
    auto span_of = [](double lo, double hi, int size) {
        Span sp;
        lo = std::max(0.0, std::min((double)size, lo));
        hi = std::max(lo, std::min((double)size, hi));
        sp.a = std::min(size - 1, (int)floor(lo));
        sp.b = std::min(size - 1, std::max(sp.a, (int)ceil(hi) - 1));
        if (sp.a == sp.b) {
            sp.wa = (f32)std::max(1e-6, hi - lo);
            sp.wb = 0.0f;
        } else {
            sp.wa = (f32)((double)(sp.a + 1) - lo);
            sp.wb = (f32)(hi - (double)sp.b);
        }
        const f32 total = sp.wa + sp.wb + (f32)std::max(0, sp.b - sp.a - 1);
        sp.inv = total > 0.0f ? 1.0f / total : 0.0f;
        return sp;
    };
    std::vector<Span> cols((size_t)ow);
    for (int x = 0; x < ow; x++)
        cols[(size_t)x] = span_of(x0 + x * kx, x0 + (x + 1) * kx, s.w);
    std::vector<f32> row((size_t)ow * 3);
    int have = -1;                          /* the source row `row' holds */
    auto fill_row = [&](int sy) {
        if (have == sy)
            return;
        have = sy;
        const uint8_t *p = &s.px[(size_t)sy * s.w * 4];
        for (int x = 0; x < ow; x++) {
            const Span &c = cols[(size_t)x];
            f32 r = p[c.a * 4] * c.wa, gg = p[c.a * 4 + 1] * c.wa, b = p[c.a * 4 + 2] * c.wa;
            for (int sx = c.a + 1; sx < c.b; sx++) {
                r += p[sx * 4];
                gg += p[sx * 4 + 1];
                b += p[sx * 4 + 2];
            }
            if (c.b > c.a) {
                r += p[c.b * 4] * c.wb;
                gg += p[c.b * 4 + 1] * c.wb;
                b += p[c.b * 4 + 2] * c.wb;
            }
            row[(size_t)x * 3] = r * c.inv;
            row[(size_t)x * 3 + 1] = gg * c.inv;
            row[(size_t)x * 3 + 2] = b * c.inv;
        }
    };
    for (int y = 0; y < oh; y++) {
        const Span r = span_of(y0 + y * ky, y0 + (y + 1) * ky, s.h);
        f32 *o = &out[(size_t)y * ow * 3];
        for (int sy = r.a; sy <= r.b; sy++) {
            const f32 wgt = (sy == r.a ? r.wa : sy == r.b ? r.wb : 1.0f) * r.inv;
            fill_row(sy);
            for (int i = 0; i < ow * 3; i++)
                o[i] += row[(size_t)i] * wgt;
        }
    }
}

struct OutJob {
    const Shot *first, *white;              /* the frame (on black when `white' is there too) */
    double x0, y0, x1, y1;                  /* the picture's part of the frame */
    int w, h;
    const std::wstring *file;
    bool ok;
    /* PC (2026-12-11, ROADMAP 154): a wheel's picture - what the frame drew
     * (on black and on white: its alpha) over `outside', a disc of `inside'
     * under it (its centre and radii in the picture's pixels: an ellipse in
     * a stretched picture); opaque */
    bool disc = false;
    double cx = 0.0, cy = 0.0, rx = 0.0, ry = 0.0;
    u32 inside = 0, outside = 0;            /* 0xRRGGBB */
};

/* How much of the pixel (x, y) the disc covers (4 x 4 points of it). */
f32 disc_cover(const OutJob &j, int x, int y)
{
    int n = 0;
    for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
            const double dx = (x + (sx + 0.5) / 4.0 - j.cx) / j.rx, dy = (y + (sy + 0.5) / 4.0 - j.cy) / j.ry;
            n += dx * dx + dy * dy <= 1.0 ? 1 : 0;
        }
    return (f32)n / 16.0f;
}

void out_work(void *arg)
{
    OutJob &j = *static_cast<OutJob *>(arg);
    std::vector<f32> a, b;
    scale_part(*j.first, j.x0, j.y0, j.x1, j.y1, j.w, j.h, a);
    if (j.white != NULL)
        scale_part(*j.white, j.x0, j.y0, j.x1, j.y1, j.w, j.h, b);
    std::vector<uint8_t> px((size_t)j.w * j.h * 4);
    auto byte_of = [](f32 v) { return (uint8_t)std::max(0.0f, std::min(255.0f, v + 0.5f)); };
    for (size_t i = 0; i < (size_t)j.w * j.h; i++) {
        const f32 *c = &a[i * 3];
        if (j.disc && j.white != NULL) {
            /* (PC 2026-12-11, ROADMAP 154) on black the frame is colour x
             * alpha: that + (1 - alpha) x the background */
            const f32 *wv = &b[i * 3];
            f32 alpha = 1.0f - ((wv[0] - c[0]) + (wv[1] - c[1]) + (wv[2] - c[2])) / 765.0f;
            alpha = std::max(0.0f, std::min(1.0f, alpha));
            const f32 k = disc_cover(j, (int)(i % (size_t)j.w), (int)(i / (size_t)j.w));
            for (int ch = 0; ch < 3; ch++) {
                const int shift = 16 - 8 * ch;
                const f32 bg = k * (f32)((j.inside >> shift) & 0xFF) + (1.0f - k) * (f32)((j.outside >> shift) & 0xFF);
                px[i * 4 + (size_t)ch] = byte_of(c[ch] + (1.0f - alpha) * bg);
            }
            px[i * 4 + 3] = 255;
            continue;
        }
        if (j.white == NULL) {
            px[i * 4] = byte_of(c[0]);
            px[i * 4 + 1] = byte_of(c[1]);
            px[i * 4 + 2] = byte_of(c[2]);
            px[i * 4 + 3] = 255;
            continue;
        }
        /* on black the frame is colour x alpha, on white that + (1 - alpha) */
        const f32 *wv = &b[i * 3];
        f32 alpha = 1.0f - ((wv[0] - c[0]) + (wv[1] - c[1]) + (wv[2] - c[2])) / 765.0f;
        alpha = std::max(0.0f, std::min(1.0f, alpha));
        if (alpha < 1.0f / 510.0f) {
            px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = px[i * 4 + 3] = 0;
            continue;
        }
        px[i * 4] = byte_of(c[0] / alpha);
        px[i * 4 + 1] = byte_of(c[1] / alpha);
        px[i * 4 + 2] = byte_of(c[2] / alpha);
        px[i * 4 + 3] = byte_of(alpha * 255.0f);
    }
    j.ok = png_image::encode_file(*j.file, px.data(), j.w, j.h, 1.0, j.white != NULL && !j.disc);
}

/* ---- the session ---------------------------------------------------------------------- */

bool file_there(const char *path)
{
    FileLoc loc;
    return path != NULL && path[0] != '\0' && file_resolve(path, &loc, &vol_device_object) == 0;
}

/* The picture the menus' cars reflect: the texture of a car view's item
 * ("car_render_garage" ...) in the GT mode's layouts - the first one found. */
bool find_env(std::string *why)
{
    if (g.env != NULL)
        return true;
    const char *code = g_00352FD8.code();
    if (code == NULL)
        code = "US";
    static const int kOrder[] = {2, 1, 3, 4, 5, 6, 7, 8, 9};
    gt2k_menu::PageLayout *layout = new gt2k_menu::PageLayout(NULL);
    for (int n : kOrder) {
        char path[0x40];
        sprintf(path, "menu/%s/gt_mode%d.pmb", code, n);
        if (!file_there(path) || layout->readFile(path) == 0)
            continue;
        gt2k_menu::MenuLayoutData *d = layout->data;
        for (int p = 0; p < d->pageCount && g.env == NULL; p++) {
            gt2k_menu::MenuPage *page = d->pages[p];
            for (int l = 0; l < page->layerCount && g.env == NULL; l++) {
                gt2k_menu::MenuLayer *layer = page->layers[l];
                for (int o = 0; o < layer->objectCount; o++) {
                    gt2k_menu::MenuLayoutItem *item = layer->objects[o];
                    if (!(item->flags & gt2k_menu::ITEM_HAS_TEXTURE) || item->type == NULL ||
                        item->type->name == NULL || strncmp(item->type->name, "car_render", 10) != 0)
                        continue;
                    /* (unpacked into a block of its own when it is gzipped: kept for the run) */
                    MenuImageHolder holder(item, layout->getTexture(item));
                    if (holder.data == NULL)
                        continue;
                    g.env = holder.data;
                    printf("PC: car pictures: the cars reflect %s, page %s, item %s\n", path, page->name, item->name);
                    break;
                }
            }
        }
        if (g.env != NULL) {
            g.layout = layout;
            return true;
        }
        layout->unloadFile();
    }
    delete layout;
    *why = "the menus' reflection picture was not found (menu/<language>/gt_mode*.pmb)";
    return false;
}

bool session_start(std::string *why)
{
    if (g.scene != NULL)
        return true;
    if (!find_env(why))
        return false;
    if (g.spec == NULL)
        g.spec = new MenuCarSpec();
    if (g.buffer == NULL)
        g.buffer = memalign(0x40, MENU_CAR_BUFFER_SIZE);
    if (g.buffer == NULL) {
        *why = "no memory for the car's model";
        return false;
    }
    /* the menus' loader and its thread, which a menu makes as it starts
     * (T015 / T038: loader_thread_start; T043 / T023: async_loader_create)
     * and no one else: the car's model file comes through them */
    if (g_00352FB4 == 0) {
        loader_thread_start();
        g.ownThread = true;
    }
    if (async_loader_get() == NULL) {
        async_loader_create(0);
        g.ownLoader = true;
    }
    if (g.car == NULL) {
        g.car = new gt2k_menu::Car(g.env, g.spec, 0, g.buffer);
        g.car->setDrawMirror(0);
    }
    g.count = 0;
    g.clear = 0;
    g.scene = new PictureScene();
    render_set_object(g.scene);
    return true;
}

/* What pc_cardb_misses counted, for an answer or the log: "no row of
 * BRAKECONTROLLER for it (2 rows in all)". */
std::string missing_rows()
{
    int table = -1;
    u64 code = 0;
    const int n = pc_cardb_misses(&table, &code);
    std::string name = "table " + std::to_string(table);
    for (const paramdb::TableDef &t : paramdb::param_tables())
        if (t.index == table)
            name = t.name;
    std::string s = "no row of " + name + " for it";
    if (n > 1)
        s += " (" + std::to_string(n) + " rows in all)";
    return s;
}

/* The car `name' into the spec (none when the game has no such car):
 *   a label of the car database ("demio_glx_00");
 *   "#<hex>": a car's code there - what the "cars" list gives
 *       (pc_car_pictures_serve): the game knows its cars by their codes, the
 *       labels' hashes, and has no labels to list;
 *   "@<test>": the car of a licence test ("@L0B0001") as the game sets it up
 *       (pc_car_addons.h pc_license_test_car) - its body is the one the
 *       licence centre's picture of the test is named by. */
bool spec_car(const char *name, std::string *why)
{
    g.spec->clear();
    /* a part's row that is not there: a record of zeros while the car is
     * set up, and no car (T481 pc_cardb_guard: the set-up reads the parts'
     * records without a look) */
    pc_cardb_guard(1);
    if (name[0] != '#' && name[0] != '@') {
        g.spec->setCar(name);
    } else {
        const bool ok = name[0] == '#' ? g.spec->equip.setCar((u64)strtoull(name + 1, NULL, 16)) != 0
                                       : pc_license_test_car(name + 1, &g.spec->equip);
        if (ok) {
            CarCondition cond;              /* (as MenuCarSpec::setCar: a new car, everything 0) */
            g.spec->car.SetupShowRoomCar(&g.spec->equip, &cond);
            g.spec->current = &g.spec->equip;
        }
    }
    pc_cardb_guard(0);
    if (pc_cardb_misses(NULL, NULL) != 0) {
        g.spec->clear();
        *why = std::string("the car database's rows of ") + name + " are not whole: " + missing_rows();
        return false;
    }
    if (g.spec->getEquipments() == NULL || g.spec->getCode() == 0) {
        *why = std::string("the game has no car ") + name;
        return false;
    }
    return true;
}

/* The car `name' in the scene, its model and tyres in. */
bool load_car(const char *name, std::string *why)
{
    if (!session_start(why))
        return false;
    if (strcmp(g.name, name) == 0 && g.car->ready != 0 && g.car->tiresReady != 0)
        return true;
    g.count = 0;
    g.name[0] = '\0';
    wait_frames(2);                         /* (nothing of the old car drawn any more) */
    g.car->setCar(NULL);
    if (!spec_car(name, why))
        return false;
    /* PC (2026-12-06): a model with no model files - the game would show the
     * first model of its list in its place (T446 car_list_find gives 0) */
    if (!car_list_has(g.spec->getCode())) {
        *why = std::string("the car's model (its RACINGMODIFY row's Model) has no model files: an add-on's day\\ "
                           "and menu\\ files are named by it (the game would show ") +
               car_list_name(g.spec->getCode()) + " in its place)";
        g.spec->clear();
        return false;
    }
    strncpy(g.asked, name, sizeof(g.asked) - 1);
    g.asked[sizeof(g.asked) - 1] = '\0';
    g.car->setCar(g.asked);
    if (g.car->modelPath[0] == '\0' || !file_there(g.car->modelPath)) {
        *why = std::string("the car's menu model is not there: ") + g.car->modelPath;
        g.car->setCar(NULL);
        return false;
    }
    const double until = sched::now_seconds() + 30.0;
    while ((g.car->ready == 0 || g.car->tiresReady == 0) && sched::now_seconds() < until)
        DelayThread(2000);
    if (g.car->ready == 0 || g.car->tiresReady == 0) {
        printf("PC: car pictures: %s not loaded after %d frames (the loader %s)\n", g.car->modelPath, g.frames,
               loader_idle() ? "idle" : "busy");
        *why = std::string("the car's menu model did not load: ") + g.car->modelPath;
        g.car->setCar(NULL);
        return false;
    }
    strncpy(g.name, name, sizeof(g.name) - 1);
    g.name[sizeof(g.name) - 1] = '\0';
    printf("PC: car pictures: %s: model %s, %d colour(s)\n", name, g.car->modelPath, g.car->model.colorCount);
    return true;
}

/* The camera of a view (not yet placed: its picture as the camera draws
 * it). */
Placed camera_of(const ViewSpec &v, f32 focalScale)
{
    const f32 length = std::max(1.0f, (f32)g.spec->car.spec.length * 0.001f);
    const f32 height = std::max(0.5f, (f32)g.spec->car.spec.height * 0.001f);
    Placed p;
    p.color = 0;
    p.yaw = yaw_of(v.round);
    p.pitch = -v.above;
    p.dist = v.away * length;
    p.shift = -v.side * length;             /* (the camera to the right: what it sees to the left) */
    p.roll = v.roll;
    p.steer = v.steer * (3.14159265f / 180.0f);
    p.lookY = height * 0.45f;
    /* (the car's length some 40 % of the frame's width from its side: every view whole in the frame) */
    p.focal = 0.40f * 640.0f * v.away * focalScale;
    p.zoom = 1.0f;
    p.moveX = p.moveY = 0.0f;
    return p;
}

/* The outline's box of a view: the measuring picture - the car alone, no
 * shadow, on black and on white. */
bool measure(const ViewSpec &v, Fit *fit, std::string *why)
{
    const FitKey key{g.name,
                     (int)lroundf(v.round * 100.0f),
                     (int)lroundf(v.above * 100.0f),
                     (int)lroundf(v.away * 100.0f),
                     (int)lroundf(v.side * 100.0f),
                     (int)lroundf(v.roll * 100.0f),
                     (int)lroundf(v.steer * 100.0f)};
    const auto it = g_fits.find(key);
    if (it != g_fits.end()) {
        *fit = it->second;
        return true;
    }
    f32 focalScale = 1.0f;
    for (int attempt = 0; attempt < 4; attempt++) {
        Shot black, white;
        g.count = 0;
        g.noShadow = 1;
        g.placed[0] = camera_of(v, focalScale);
        g.clear = 0x000000;
        g.count = 1;
        bool ok = grab(&black, why);
        if (ok) {
            g.clear = 0xFFFFFF;
            ok = grab(&white, why);
        }
        g.count = 0;
        g.noShadow = 0;
        if (!ok)
            return false;
        if (white.w != black.w || white.h != black.h) {
            *why = "the frame changed its size while the car was measured";
            return false;
        }
        BoxJob j{&black, &white, 0, 0, 0, 0};
        sched::run_outside(box_work, &j);
        if (j.x1 < j.x0) {
            *why = "the car's model draws nothing";
            return false;
        }
        const int edge = std::max(2, black.w / 400);
        if (j.x0 < edge || j.y0 < edge || j.x1 >= black.w - edge || j.y1 >= black.h - edge) {
            focalScale *= 0.6f;             /* (cut by the frame: from further out) */
            continue;
        }
        fit->u0 = (f32)j.x0 / (f32)black.w;
        fit->u1 = (f32)(j.x1 + 1) / (f32)black.w;
        fit->v0 = (f32)j.y0 / (f32)black.h;
        fit->v1 = (f32)(j.y1 + 1) / (f32)black.h;
        fit->focal = g.placed[0].focal;
        /* (the frustum is 640 wide at the focal length: a width X at the
         * distance Z covers focal / 640 x X / Z of the frame) */
        fit->metres = (fit->u1 - fit->u0) * g.placed[0].dist * 640.0f / fit->focal;
        g_fits[key] = *fit;
        return true;
    }
    *why = "the car does not fit the measuring picture";
    return false;
}

/* The picture's part of the frame (parts of it): the frame is 640 x 448
 * units shown 4:3, the picture baseW x baseH of them. */
void picture_part(const StyleSpec &s, f32 *cw, f32 *ch)
{
    const f32 aspect = (f32)s.baseW / (f32)s.baseH;
    if (aspect >= 640.0f / 448.0f) {
        *cw = 1.0f;
        *ch = (640.0f / aspect) / 448.0f;
    } else {
        *ch = 1.0f;
        *cw = 448.0f * aspect / 640.0f;
    }
}

/* The resolution scale that gives the frame `width' pixels or more (the back
 * buffer's 4:3 part being `shown' wide), 100 .. 400 %. */
int scale_for(int width, int shown)
{
    const int pct = (int)ceil((double)width * 100.0 / (double)std::max(1, shown));
    return std::max(100, std::min(400, pct));
}

int g_shown = 0;                            /* the frame's width at 100 % (0: not measured yet) */

/* PC (2026-12-11, ROADMAP 154): the frame on black and on white, of one
 * size - taken again (up to three times) when a resolution scale just set
 * reached the frame between the two (the session's first wheel: the scale
 * set four frames before was not always there yet). */
bool grab_pair(Shot *black, Shot *white, const char *changed, std::string *why)
{
    for (int attempt = 0; attempt < 3; attempt++) {
        g.clear = 0x000000;
        if (!grab(black, why))
            return false;
        g.clear = 0xFFFFFF;
        if (!grab(white, why))
            return false;
        if (white->w == black->w && white->h == black->h)
            return true;
        printf("PC: car pictures: the frame went from %d x %d to %d x %d between two shots - taken again\n",
               black->w, black->h, white->w, white->h);
        wait_frames(4);
    }
    *why = changed;
    return false;
}

/* ---- a wheel's picture (PC 2026-12-11, ROADMAP 154) --------------------------------------- */

constexpr u32 kTireRoom = 0x12000;          /* a tyre's packets: a menu car's four fit (T212's MENU_CAR_TIRE_ROOM) */

struct FileJob {
    std::wstring path;
    std::string bytes;
    bool ok;
};
void file_work(void *arg)
{
    FileJob &j = *static_cast<FileJob *>(arg);
    j.ok = modscript::read_text(j.path, &j.bytes);
}

/* The wheel off the scene, its file freed (the tyre kept: its next wheel
 * builds it again).  The renderer's executor reads a model from the game's
 * memory as it runs a frame, a frame behind the render thread: the frames
 * that drew it - a render call under way when the wheel went off, then the
 * one kicked before the next render - run to their end before the file is
 * freed or the tyre built again (2026-12-11: the third wheel of a session
 * crashed the executor in gt3vif::decodePart - make_wheel had taken the
 * wheel off without waiting, so this freed its file at once). */
void unload_wheel()
{
    if (g.wheelShown != 0 || g.wheelBlock != NULL) {
        g.wheelShown = 0;
        wait_frames(2);                     /* (nothing of it drawn any more) */
        gfx_sync_pipeline();                /* (the frames that drew it executed) */
    }
    if (g.wheelBlock != NULL)
        free(g.wheelBlock);
    g.wheelBlock = NULL;
    g.wheelName.clear();
    g.wheelFrom.clear();
}

/* The wheel `pic' asks for in the session's tyre (of the view's number and
 * size): its menu model read (the Windows file pic.wheelFile, else the
 * game's "menu/wheel/<name>") and relocated, the tyre built round it. */
bool load_wheel(const PcCarPicture &pic, const WheelView &v, std::string *why)
{
    if (!session_start(why))
        return false;
    g.count = 0;                            /* (no car drawn meanwhile) */
    const WheelView &b = g.tireBuilt;       /* (setSizeProfile works out the tyre's own outer radius: not compared) */
    /* (a Windows file - a wheel add-on's, which its maker may change while
       this game runs - read each time) */
    if (g.tire != NULL && g.wheelBlock != NULL && pic.wheelFile.empty() && g.wheelName == pic.wheel &&
        g.tireNumber == v.tire && b.width == v.width && b.outer == v.outer && b.profile == v.profile &&
        b.tread == v.tread && b.color == v.color)
        return true;
    unload_wheel();
    if (g.tireFile != NULL && g.tireNumber != v.tire) {
        pc_menu_tire_release(g.tireFile);
        g.tireFile = NULL;
    }
    if (g.tireFile == NULL) {
        g.tireFile = pc_menu_tire_acquire(v.tire, NULL);
        g.tireNumber = v.tire;
        if (g.tireFile == NULL) {
            *why = "the game has no menu tyre menu/tire/n" + std::to_string(v.tire) + " (the log says why)";
            return false;
        }
    }
    void *block = NULL;
    u32 size = 0;
    char path[0x80];
    if (!pic.wheelFile.empty()) {
        FileJob j{pic.wheelFile, std::string(), false};
        sched::run_outside(file_work, &j);
        if (!j.ok || j.bytes.empty()) {
            *why = "the wheel's model file could not be read";
            return false;
        }
        size = (u32)j.bytes.size();
        block = memalign(0x40, (size + 0x3F) & ~0x3Fu);
        if (block != NULL)
            memcpy(block, j.bytes.data(), size);
        snprintf(path, sizeof(path), "%s's model file", pic.wheel.c_str());
    } else {
        wheel_file_path(path, pic.wheel.c_str(), 1);
        FileLoc loc;
        if (file_resolve(path, &loc, &vol_device_object) != 0) {
            *why = std::string("the game has no menu model of the wheel: ") + path;
            return false;
        }
        size = (u32)loc.size;
        block = file_read_blocking(path, NULL, 0, 1, &vol_device_object);
    }
    if (block == NULL) {
        *why = std::string("no memory for ") + path;
        return false;
    }
    WheelFile2 *w = (WheelFile2 *)block;
    if (size < 0x20 || memcmp(block, "GTTW", 4) != 0 || w->model == NULL) {
        free(block);
        *why = std::string(path) + " is no wheel model file (GTTW)";
        return false;
    }
    wheel_file_relocate(w);
    if (g.tire == NULL) {
        g.tire = new MenuTireModel();
        g.tireWork = memalign(0x40, kTireRoom);
        if (g.tireWork == NULL) {
            free(block);
            *why = "no memory for the tyre";
            return false;
        }
    }
    g.tire->setPosition(0);
    g.tire->setColor(v.color);
    g.tire->setWheelFile(w);
    g.tire->setTireFile(g.tireFile);
    g.tire->setWheelModel(NULL);            /* (no brake: the car's part) */
    g.tire->setSizeProfile(v.width, v.outer, v.profile);
    g.tire->packet.texOffset = v.tread;
    g.tire->build(g.tireWork, 30);          /* (the menus' 30 segments: MENU_TIRE_SEGMENTS) */
    g.tireBuilt = v;
    g.wheelBlock = block;
    g.wheelName = pic.wheel;
    g.wheelFrom = pic.wheelFile;
    /* (its looks: a variation the view's colour picks - flags 8: none, 2: by the side; the textures'
       picture / CLUT variations and the material sets) */
    int looks = 0;
    for (int i = 0; i < w->model->nTex; i++)
        if (w->model->tex != NULL && w->model->tex[i] != NULL && w->model->tex[i]->ptrTable != NULL)
            looks = std::max(looks, (int)w->model->tex[i]->ptrTable[0]);
    printf("PC: car pictures: wheel %s: %s, %u bytes, in menu/tire/n%d; flags %d, %d texture variations, "
           "%d material sets, colour %d\n",
           pic.wheel.c_str(), pic.wheelFile.empty() ? path : "the add-on's file", size, v.tire, w->flags, looks,
           (int)w->model->nMaterialSets, v.color);
    return true;
}

/* The wheel's picture (pc_car_picture_make's, for PC_CARPIC_WHEEL): the
 * tyre's outline measured (on black and white, as a car's), then the camera's
 * picture scaled - each axis on its own: the tyre a circle in the picture
 * whatever the frame's shape - so that the outline's centre and radius are
 * the view's; taken on black and on white and laid over the grey with the
 * black disc. */
bool make_wheel(const PcCarPicture &pic, const std::wstring &file, std::string *why)
{
    const double t0 = sched::now_seconds();
    WheelView v = wheel_view(getenv("GT3PC_WHEELPIC_VIEW"), kWheelView);
    v = wheel_view(pic.view.c_str(), v);    /* (a request's wheelview=) */
    if (pic.wheel.empty()) {
        *why = "the request names no wheel";
        return false;
    }
    if (!load_wheel(pic, v, why))
        return false;
    g.lights = pic.lights >= 0 && pic.lights <= 11 ? pic.lights : kWheelLights;
    const StyleSpec *s = style_of(PC_CARPIC_WHEEL);
    StyleSpec style = *s;
    style.baseW = pic.width;                /* (the picture's own shape: a square one as the discs') */
    style.baseH = pic.height;
    f32 cw, ch;
    picture_part(style, &cw, &ch);
    const int before = settings::render_scale();
    if (g_shown == 0) {
        settings::set_render_scale(100);
        wait_frames(4);
        Shot probe;
        g.clear = 0;
        if (!grab(&probe, why)) {
            settings::set_render_scale(before);
            return false;
        }
        g_shown = probe.w;
    }
    /* (the tyre larger than the picture: its part of the frame three pixels a picture's pixel or more) */
    const int wantW = (int)((f32)pic.width * 3.0f / cw), wantH = (int)((f32)pic.height * 3.0f / ch);
    const int pct = std::max(scale_for(wantW, g_shown), scale_for(wantH * 4 / 3, g_shown));
    if (settings::render_scale() != pct) {
        settings::set_render_scale(pct);
        wait_frames(4);
    }
    /* the outline: the tyre at the frame's middle, half its height */
    Session::WheelPlaced p = {};
    p.yaw = v.yaw;
    p.pitch = -v.pitch;
    p.dist = v.dist;
    p.focal = 0.5f * 448.0f * v.dist / (2.0f * std::max(0.05f, v.outer));
    p.zoomX = p.zoomY = 1.0f;
    Shot black, white;
    g.wheel = p;
    g.wheelShown = 1;
    bool ok = grab_pair(&black, &white, "the frame changed its size while the wheel was measured", why);
    BoxJob box{&black, &white, 0, 0, 0, 0};
    if (ok) {
        sched::run_outside(box_work, &box);
        if (box.x1 < box.x0) {
            *why = "the wheel's model draws nothing (seen from the back?)";
            ok = false;
        }
    }
    if (!ok) {
        g.wheelShown = 0;
        return false;
    }
    /* the outline's box onto the circle the view wants (frame parts) */
    const f32 u0 = (f32)box.x0 / (f32)black.w, u1 = (f32)(box.x1 + 1) / (f32)black.w;
    const f32 v0 = (f32)box.y0 / (f32)black.h, v1 = (f32)(box.y1 + 1) / (f32)black.h;
    /* (the picture's height's part: the same pixels, over the stretch) */
    const f32 radiusY = v.radius * (f32)pic.width / ((f32)pic.height * std::max(0.1f, v.stretch));
    const f32 tx = 0.5f + (v.atX - 0.5f) * cw, ty = 0.5f + (v.atY - 0.5f) * ch;
    p.zoomX = 2.0f * v.radius * cw / (u1 - u0);
    p.zoomY = 2.0f * radiusY * ch / (v1 - v0);
    p.moveX = 2.0f * (tx - 0.5f) - p.zoomX * 2.0f * ((u0 + u1) * 0.5f - 0.5f);
    p.moveY = 2.0f * (ty - 0.5f) - p.zoomY * 2.0f * ((v0 + v1) * 0.5f - 0.5f);
    g.wheel = p;
    Shot first, second;
    ok = grab_pair(&first, &second, "the frame changed its size while the picture was taken", why);
    g.wheelShown = 0;
    if (!ok)
        return false;
    OutJob j;
    j.first = &first;
    j.white = &second;
    j.x0 = (0.5 - cw * 0.5) * first.w;
    j.x1 = (0.5 + cw * 0.5) * first.w;
    j.y0 = (0.5 - ch * 0.5) * first.h;
    j.y1 = (0.5 + ch * 0.5) * first.h;
    j.w = pic.width;
    j.h = pic.height;
    j.file = &file;
    j.ok = false;
    j.disc = true;
    j.cx = v.atX * pic.width;
    j.cy = v.atY * pic.height;
    j.rx = v.disc * v.radius * pic.width;
    j.ry = v.disc * radiusY * pic.height;
    j.inside = kWheelBlack;
    j.outside = kWheelGrey;
    sched::run_outside(out_work, &j);
    if (!j.ok) {
        *why = "the picture could not be written";
        return false;
    }
    printf("PC: car pictures: wheel %s, %d x %d from a %d x %d frame (%d %%), outline %d x %d pixels, %d ms\n",
           pic.wheel.c_str(), pic.width, pic.height, first.w, first.h, pct, box.x1 + 1 - box.x0, box.y1 + 1 - box.y0,
           (int)((sched::now_seconds() - t0) * 1000.0));
    return true;
}

} // namespace

int pc_car_pictures_no_shadow(void)
{
    return g.noShadow;
}

f32 pc_car_pictures_steer(void)
{
    return g.steerNow;
}

void pc_car_picture_base_size(int style, int *w, int *h)
{
    const StyleSpec *s = style_of(style);
    *w = s != NULL ? s->baseW : 640;
    *h = s != NULL ? s->baseH : 448;
}

bool pc_car_picture_colors(const char *car, std::vector<PcCarPictureColor> *out, std::string *why)
{
    out->clear();
    if (!load_car(car, why))
        return false;
    const int n = std::min(64, g.spec->getColorCount());
    u32 rgb[64];
    if (n > 0)
        g.spec->getColors(rgb, 0);
    for (int i = 0; i < n; i++) {
        const char *name = g.spec->getColorName(i);
        PcCarPictureColor c;
        c.name = name != NULL ? name : "";
        c.rgb = ((rgb[i] & 0xFF) << 16) | (rgb[i] & 0xFF00) | ((rgb[i] >> 16) & 0xFF);
        out->push_back(c);
    }
    return true;
}

bool pc_car_picture_make(const PcCarPicture &pic, const std::wstring &file, std::string *why)
{
    const StyleSpec *found = style_of(pic.style);
    if (found == NULL) {
        *why = "no such picture style";
        return false;
    }
    if (pic.width < 8 || pic.height < 8 || pic.width > 8192 || pic.height > 8192) {
        *why = "the picture's size must be 8 .. 8192 pixels a side";
        return false;
    }
    if (pic.style == PC_CARPIC_WHEEL)       /* PC (2026-12-11, ROADMAP 154): a wheel's (no car) */
        return make_wheel(pic, file, why);
    unload_wheel();                         /* (a car's: the wheel off the scene) */
    StyleSpec style = *found;
    if (!parse_views(pic.view.c_str(), &style))
        parse_views(getenv("GT3PC_CARPIC_VIEW"), &style);
    /* PC (2026-12-07): each car's front wheels as asked - left / right the
     * view's angle (its turn, else its own steering's, else kTurn), straight
     * 0; else the style's */
    for (int i = 0; i < style.count && i < 2; i++) {
        ViewSpec &v = style.view[i];
        const int w = pic.wheels[i];
        if (w != PC_CARPIC_WHEELS_LEFT && w != PC_CARPIC_WHEELS_STRAIGHT && w != PC_CARPIC_WHEELS_RIGHT)
            continue;
        const f32 turn = v.turn > 0.0f ? v.turn : fabsf(v.steer) > 0.0f ? fabsf(v.steer) : kTurn;
        v.steer = (f32)w * turn;
    }
    const double t0 = sched::now_seconds();
    if (!load_car(pic.car.c_str(), why))
        return false;
    g.lights = pic.lights >= 0 && pic.lights <= 11 ? pic.lights : 4;

    /* the frame fine enough: three of its pixels (or more) a pixel of the
     * picture, as far as the resolution scale goes */
    f32 cw, ch;
    picture_part(style, &cw, &ch);
    const int before = settings::render_scale();
    if (g_shown == 0) {
        settings::set_render_scale(100);
        wait_frames(4);
        Shot probe;
        g.count = 0;
        g.clear = 0;
        if (!grab(&probe, why)) {
            settings::set_render_scale(before);
            return false;
        }
        g_shown = probe.w;
    }
    const int wantW = (int)((f32)pic.width * 3.0f / cw), wantH = (int)((f32)pic.height * 3.0f / ch);
    const int pct = std::max(scale_for(wantW, g_shown), scale_for(wantH * 4 / 3, g_shown));
    if (settings::render_scale() != pct) {
        settings::set_render_scale(pct);
        wait_frames(4);
    }

    bool ok = true;
    Placed placed[2];
    for (int i = 0; ok && i < style.count; i++) {
        const ViewSpec &v = style.view[i];
        Fit fit;
        ok = measure(v, &fit, why);
        if (!ok)
            break;
        Placed p = camera_of(v, 1.0f);
        p.focal = fit.focal;
        p.color = pic.color[v.second != 0 ? 1 : 0];
        /* the outline's box as large as the style allows, its point where
         * the style wants it (the frame's parts; the picture's part of the
         * frame is in its middle) */
        const f32 bw = fit.u1 - fit.u0, bh = fit.v1 - fit.v0;
        f32 zoom = 1e9f;
        if (v.perMetre > 0.0f)              /* (the outline's own width: whatever the database says of the car) */
            zoom = std::min(zoom, v.perMetre * fit.metres * cw / bw);
        if (v.maxW > 0.0f)
            zoom = std::min(zoom, v.maxW * cw / bw);
        if (v.maxH > 0.0f)
            zoom = std::min(zoom, v.maxH * ch / bh);
        if (zoom > 1e8f)
            zoom = 1.0f;
        const f32 ax = fit.u0 + v.boxX * bw, ay = fit.v0 + v.boxY * bh;
        const f32 tx = 0.5f + (v.atX - 0.5f) * cw, ty = 0.5f + (v.atY - 0.5f) * ch;
        p.zoom = zoom;
        p.moveX = 2.0f * (tx - 0.5f) - zoom * 2.0f * (ax - 0.5f);
        p.moveY = 2.0f * (ty - 0.5f) - zoom * 2.0f * (ay - 0.5f);
        placed[i] = p;
        /* (where the outline's box went, in parts of the picture: a fit of
         * the figures to the discs' pictures reads it) */
        auto pic_u = [&](f32 u) { return (0.5f + zoom * (u - 0.5f) + p.moveX * 0.5f - (0.5f - cw * 0.5f)) / cw; };
        auto pic_v = [&](f32 v) { return (0.5f + zoom * (v - 0.5f) + p.moveY * 0.5f - (0.5f - ch * 0.5f)) / ch; };
        printf("PC: car pictures: view %d: the outline's box %d %d %d %d (ten-thousandths of the picture)\n", i,
               (int)lroundf(pic_u(fit.u0) * 10000.0f), (int)lroundf(pic_v(fit.v0) * 10000.0f),
               (int)lroundf(pic_u(fit.u1) * 10000.0f), (int)lroundf(pic_v(fit.v1) * 10000.0f));
    }

    Shot first, white;
    if (ok) {
        g.count = 0;
        for (int i = 0; i < style.count; i++)
            g.placed[i] = placed[i];
        g.clear = pic.transparent ? 0x000000
                                  : ((pic.background & 0xFF) << 16) | (pic.background & 0xFF00) |
                                        ((pic.background >> 16) & 0xFF);
        g.count = style.count;
        ok = grab(&first, why);
        if (ok && pic.transparent) {
            g.clear = 0xFFFFFF;
            ok = grab(&white, why);
            if (ok && (white.w != first.w || white.h != first.h)) {
                *why = "the frame changed its size while the picture was taken";
                ok = false;
            }
        }
        g.count = 0;
    }
    if (ok) {
        OutJob j;
        j.first = &first;
        j.white = pic.transparent ? &white : NULL;
        j.x0 = (0.5 - cw * 0.5) * first.w;
        j.x1 = (0.5 + cw * 0.5) * first.w;
        j.y0 = (0.5 - ch * 0.5) * first.h;
        j.y1 = (0.5 + ch * 0.5) * first.h;
        j.w = pic.width;
        j.h = pic.height;
        j.file = &file;
        j.ok = false;
        sched::run_outside(out_work, &j);
        if (!j.ok) {
            *why = "the picture could not be written";
            ok = false;
        } else {
            /* (PC 2026-12-07: the front wheels' steering of each car, degrees: + to the car's left) */
            char wheels[48];
            snprintf(wheels, sizeof(wheels), style.count > 1 ? "%g / %g" : "%g", (double)style.view[0].steer,
                     (double)style.view[1].steer);
            /* (PC 2026-12-09, ROADMAP 145: "custom" - the figures the request's, the picture style window's) */
            printf("PC: car pictures: %s style %d%s, %d x %d from a %d x %d frame (%d %%), front wheels %s, %d ms\n",
                   pic.car.c_str(), pic.style, pic.view.empty() ? "" : " custom", pic.width, pic.height, first.w,
                   first.h, pct, wheels, (int)((sched::now_seconds() - t0) * 1000.0));
        }
    }
    return ok;
}

void pc_car_pictures_end(void)
{
    if (g.scene == NULL)
        return;
    g.count = 0;
    unload_wheel();                         /* PC (2026-12-11, ROADMAP 154): a wheel's, its tyre */
    if (g.tireFile != NULL)
        pc_menu_tire_release(g.tireFile);
    g.tireFile = NULL;
    g.tireNumber = -1;
    delete g.tire;
    g.tire = NULL;
    if (g.tireWork != NULL)
        free(g.tireWork);
    g.tireWork = NULL;
    render_set_object(NULL);
    wait_frames(0);
    DelayThread(50000);                     /* (the render thread past its last frame of it) */
    delete g.scene;
    g.scene = NULL;
    /* the car (its tyres' packets, its loader) goes with the scene: the next
     * picture makes them again */
    if (g.car != NULL) {
        g.car->setCar(NULL);
        delete g.car;
        g.car = NULL;
    }
    g.name[0] = '\0';
    if (g.ownLoader) {
        async_loader_destroy();
        g.ownLoader = false;
    }
    if (g.ownThread) {                      /* (its idle steps free what the car deferred to it first) */
        loader_thread_stop();
        g.ownThread = false;
    }
}

/* ---- the launcher's requests ----------------------------------------------------------- */

namespace {

struct LineJob {
    std::string line;
    bool ok;
};
void read_work(void *arg)
{
    LineJob &j = *static_cast<LineJob *>(arg);
    j.ok = car_picture_link::read(&j.line);
}

std::vector<std::string> split(const std::string &s, char sep)
{
    std::vector<std::string> out;
    size_t at = 0;
    for (;;) {
        const size_t e = s.find(sep, at);
        out.push_back(s.substr(at, e == std::string::npos ? std::string::npos : e - at));
        if (e == std::string::npos)
            break;
        at = e + 1;
    }
    return out;
}

/* (a tab or a line end inside an answer's field would break it) */
std::string field(std::string s)
{
    for (char &c : s)
        if (c == '\t' || c == '\r' || c == '\n')
            c = ' ';
    return s;
}

/* PC (2026-12-08, ROADMAP 131): a dealer's car's name logo, to be written. */
struct LogoFile {
    std::wstring path;
    std::vector<uint8_t> rgba;              /* R, G, B, A bytes (A 0 .. 255) */
    int w, h;
    bool ok;
};
void write_logos(void *arg)
{
    for (LogoFile &l : *static_cast<std::vector<LogoFile> *>(arg))
        l.ok = png_image::encode_file(l.path, l.rgba.data(), l.w, l.h, 1.0, true);
}

/* PC (2026-12-08, ROADMAP 131; the launcher's Picture packs tab shows a
 * car's logo where its dealer picture puts it): the name logo of every car
 * of the dealers' pages, as the discs' pages show it - the link file
 * menu/gt_mode.mbl's pages with "set_car_code" buttons (a car each: its
 * help layer holds its logo, the first picture there, beside its price), the
 * page's layout file menu/<country>/gt_mode<pmb>.pmb - into `folder'
 * (with '\') as <label>.png, its alpha the picture's.  Both files read as
 * they are on the disc (not through the menus: no add-on car, no picture of
 * car_dealerbg\ in them).  *list: "\t<label>\t<model>" a logo written; *n
 * their count. */
bool dealer_logos(const std::wstring &folder, std::string *list, int *n, std::string *why)
{
    using namespace gt2k_menu;
    const char *code = g_00352FD8.code();
    if (code == NULL)
        code = "US";
    LinkFile *links = (LinkFile *)file_read_blocking("menu/gt_mode.mbl", 0, 0, 1, &vol_device_object);
    if (links == NULL) {
        *why = "the dealers' menu (menu/gt_mode.mbl) could not be read";
        return false;
    }
    relocate_link_file(links, links);
    std::map<int, std::vector<const LinkPage *>> byFile;   /* the dealers' pages by their layout file */
    for (int i = 0; i < links->count; i++) {
        const LinkPage *p = links->pages[i];
        for (int k = 0; k < p->count; k++)
            if (strcmp(p->items[k]->exec, "set_car_code") == 0) {
                byFile[p->pmb].push_back(p);
                break;
            }
    }
    std::vector<LogoFile> files;
    std::vector<std::string> labels;
    for (const auto &e : byFile) {
        char path[0x40];
        snprintf(path, sizeof(path), "menu/%s/gt_mode%d.pmb", code, e.first);
        MenuLayoutData *d = file_there(path) ? (MenuLayoutData *)file_read_blocking(path, 0, 0, 1, &vol_device_object)
                                             : NULL;
        if (d == NULL) {
            printf("PC: car pictures: logos: %s could not be read\n", path);
            continue;
        }
        relocate_archive(d, d);
        for (const LinkPage *lp : e.second) {
            MenuPage **page = find_page(d->pages, d->pageCount, lp->name);
            for (int k = 0; page != NULL && k < lp->count; k++) {
                const ButtonData *b = lp->items[k];
                if (strcmp(b->exec, "set_car_code") != 0 ||
                    std::find(labels.begin(), labels.end(), std::string(b->name)) != labels.end())
                    continue;
                MenuLayer **layer = find_layer((*page)->layers, (*page)->layerCount, b->help);
                const MenuLayoutItem *logo = NULL;
                for (int i = 0; layer != NULL && i < (*layer)->itemCount && logo == NULL; i++)
                    if ((*layer)->items[i]->flags & ITEM_HAS_TEXTURE)
                        logo = (*layer)->items[i];
                std::vector<uint32_t> px;
                LogoFile l;
                if (logo == NULL || !pc_layout_record_pixels(d, logo, &px, &l.w, &l.h))
                    continue;
                l.rgba.resize(px.size() * 4);
                for (size_t i = 0; i < px.size(); i++) {
                    const uint32_t c = px[i], a = (c >> 24) & 0xFF;
                    l.rgba[i * 4] = (uint8_t)(c & 0xFF);
                    l.rgba[i * 4 + 1] = (uint8_t)((c >> 8) & 0xFF);
                    l.rgba[i * 4 + 2] = (uint8_t)((c >> 16) & 0xFF);
                    l.rgba[i * 4 + 3] = (uint8_t)(a >= 0x80 ? 255 : a * 2);  /* (the GS's 0x80 is opaque) */
                }
                const std::string label = b->name;
                l.path = folder + std::wstring(label.begin(), label.end()) + L".png";  /* (a label: ASCII) */
                l.ok = false;
                files.push_back(std::move(l));
                labels.push_back(label);
            }
        }
        free(d);
    }
    free(links);
    sched::run_outside(write_logos, &files);
    *n = 0;
    for (size_t i = 0; i < files.size(); i++) {
        if (!files[i].ok)
            continue;
        CarEquipments e;
        pc_cardb_guard(1);
        const bool ok = e.setCar(nameToCode(labels[i].c_str())) != 0;
        pc_cardb_guard(0);
        const bool model = ok && pc_cardb_misses(NULL, NULL) == 0 && car_list_has(e.getModelCode());
        *list += "\t" + labels[i] + "\t" + (model ? car_list_name(e.getModelCode()) : "");
        (*n)++;
    }
    printf("PC: car pictures: logos: %d of the dealers' cars' logos written\n", *n);
    return true;
}

/* PC (2026-12-11, ROADMAP 154): a WHEEL row's wheel's name (its Filename:
 * its model files', its pictures'), "" none. */
std::string wheel_name_of(const WheelRecord *r)
{
    const char *s = r != NULL ? g_002EBD88.getString(r->nameText) : NULL;
    return s != NULL ? s : "";
}

/* PC (2026-12-12, ROADMAP 158; user: "the tool should make thumbnails for
 * every wheel model in the data folder"): the wheel models of the data
 * folder's menu/wheel/ as the game reads it - the mod folders', the data
 * folder's, the add-ons' (wheel_menu files), the disc image's
 * (host_file_list) - each a file that is one (GTTW: data_US has a stray
 * t00.png there), read outside the game's CPU. */
struct WheelFolderJob {
    std::vector<std::string> models;        /* by name (any case), a name once */
    std::vector<std::string> others;        /* the files that are no wheel model */
};
void wheel_folder_add(const char *name, void *arg)
{
    static_cast<std::vector<std::string> *>(arg)->push_back(name);
}
bool same_wheel_name(const std::string &a, const std::string &b)
{
    return _stricmp(a.c_str(), b.c_str()) == 0;
}
bool has_wheel_name(const std::vector<std::string> &v, const std::string &name)
{
    for (const std::string &s : v)
        if (same_wheel_name(s, name))
            return true;
    return false;
}
void wheel_folder_work(void *arg)
{
    WheelFolderJob &j = *static_cast<WheelFolderJob *>(arg);
    std::vector<std::string> files;
    host_file_list("host:data/menu/wheel", wheel_folder_add, &files);
    host_file_quiet(1);                     /* (probes: not the file log's reads) */
    for (const std::string &name : files) {
        /* ("<name>.gz": the packed copy of the file beside it, as the volume's
           listing leaves it out - host_file_toc) */
        if (name.empty() || (name.size() > 3 && _stricmp(name.c_str() + name.size() - 3, ".gz") == 0) ||
            has_wheel_name(j.models, name) || has_wheel_name(j.others, name))
            continue;
        const int fd = host_file_open(("host:data/menu/wheel/" + name).c_str());
        char magic[4] = {};
        const bool model = fd >= 0 && host_file_read_at(fd, 0, magic, 4) == 4 && memcmp(magic, "GTTW", 4) == 0;
        if (fd >= 0)
            host_file_close(fd);
        (model ? j.models : j.others).push_back(name);
    }
    host_file_quiet(0);
    std::sort(j.models.begin(), j.models.end(),
              [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
}

/* PC (2026-12-11, ROADMAP 154): the wheels' list - every WHEEL row's wheel
 * once, in the table's order: "\t<name>\t<1: its menu model is there>\t<1: a
 * wheel add-on's>" each; *n their count.  PC (2026-12-12, ROADMAP 158): then
 * every other wheel model of the data folder (wheel_folder_work: the cars'
 * own wheels - am0006 ... - and any a mod adds), by name: wheel_thumbs makes
 * a picture of each (the game's menus show the WHEEL rows' alone). */
void wheel_list(std::string *list, int *n)
{
    WheelFolderJob folder;
    sched::run_outside(wheel_folder_work, &folder);
    std::vector<std::string> seen;
    int rowWheels = 0, addons = 0;
    const int rows = g_002EBD88.getNumOfElements(CARDB_WHEEL);
    for (int i = 0; i < rows; i++) {
        const std::string name = wheel_name_of((const WheelRecord *)g_002EBD88.getElement(CARDB_WHEEL, i));
        if (name.empty() || has_wheel_name(seen, name))
            continue;
        seen.push_back(name);
        char path[0x80];
        wheel_file_path(path, name.c_str(), 1);
        bool addon = false;
        for (const wheel_addons::Wheel &w : wheel_addons::wheels())
            addon = addon || w.id == name;
        const bool model = has_wheel_name(folder.models, name) || file_there(path);
        *list += "\t" + field(name) + "\t" + (model ? "1" : "0") + "\t" + (addon ? "1" : "0");
        (*n)++;
        rowWheels += model ? 1 : 0;
        addons += addon ? 1 : 0;
    }
    int others = 0;
    for (const std::string &name : folder.models) {
        if (has_wheel_name(seen, name))
            continue;
        seen.push_back(name);
        *list += "\t" + field(name) + "\t1\t0";
        (*n)++;
        others++;
    }
    std::string left;
    for (const std::string &name : folder.others)
        left += (left.empty() ? "; not wheel models, left out: " : ", ") + name;
    printf("PC: car pictures: wheels: %d wheel models in menu/wheel - %d of the WHEEL table's wheels (%d of them "
           "add-ons), %d others (the cars' own, a mod's)%s\n",
           rowWheels + others, rowWheels, addons, others, left.c_str());
}

/* PC (2026-12-11, ROADMAP 154; a test's, and the user's to compare with):
 * the wheels' pictures as the discs' menus have them - in the GT mode's
 * layouts (menu/<country>/gt_mode<n>.pmb, as on the disc: no add-on, no
 * picture of wheel_thumbs\ in them) every picture named by a WHEEL row's
 * wheel (the shop's makers' pages', the garage's) - into `folder' (with '\')
 * as <wheel>.png, a wheel once; *n their count.  PC (2026-12-12, ROADMAP
 * 158): and the garage's 52 x 52 pictures of the cars' own wheels (named by
 * a wheel model no WHEEL row names). */
bool wheel_pictures_dump(const std::wstring &folder, std::string *list, int *n, std::string *why)
{
    using namespace gt2k_menu;
    const char *code = g_00352FD8.code();
    if (code == NULL)
        code = "US";
    std::vector<LogoFile> files;
    std::vector<std::string> names;
    for (int f = 1; f <= 9; f++) {
        char path[0x40];
        snprintf(path, sizeof(path), "menu/%s/gt_mode%d.pmb", code, f);
        MenuLayoutData *d = file_there(path) ? (MenuLayoutData *)file_read_blocking(path, 0, 0, 1, &vol_device_object)
                                             : NULL;
        if (d == NULL)
            continue;
        relocate_archive(d, d);
        for (int p = 0; p < d->pageCount; p++)
            for (int l = 0; l < d->pages[p]->layerCount; l++) {
                const MenuLayer *layer = d->pages[p]->layers[l];
                for (int i = 0; i < layer->itemCount; i++) {
                    const MenuLayoutItem *it = layer->items[i];
                    if (!(it->flags & ITEM_HAS_TEXTURE) ||
                        std::find(names.begin(), names.end(), std::string(it->name)) != names.end())
                        continue;
                    /* (PC 2026-12-12, ROADMAP 158: and a picture named by a wheel
                       model no WHEEL row names - the garage's of each car's own
                       wheel, 52 x 52) */
                    char model[0x80];
                    if (g_002EBD88.getRecord(CARDB_WHEEL, nameToCode(it->name)) == NULL &&
                        (it->w < 51.5f || it->w > 52.5f || it->h < 51.5f || it->h > 52.5f ||
                         !file_there(wheel_file_path(model, it->name, 1))))
                        continue;
                    std::vector<uint32_t> px;
                    LogoFile out;
                    if (!pc_layout_record_pixels(d, it, &px, &out.w, &out.h))
                        continue;
                    out.rgba.resize(px.size() * 4);
                    for (size_t k = 0; k < px.size(); k++) {
                        const uint32_t c = px[k], a = (c >> 24) & 0xFF;
                        out.rgba[k * 4] = (uint8_t)(c & 0xFF);
                        out.rgba[k * 4 + 1] = (uint8_t)((c >> 8) & 0xFF);
                        out.rgba[k * 4 + 2] = (uint8_t)((c >> 16) & 0xFF);
                        out.rgba[k * 4 + 3] = (uint8_t)(a >= 0x80 ? 255 : a * 2);  /* (the GS's 0x80 is opaque) */
                    }
                    const std::string name = it->name;
                    out.path = folder + std::wstring(name.begin(), name.end()) + L".png";  /* (a wheel's name: ASCII) */
                    out.ok = false;
                    files.push_back(std::move(out));
                    names.push_back(name);
                }
            }
        free(d);
    }
    if (files.empty()) {
        *why = "the menus have no wheel's picture (menu/<country>/gt_mode*.pmb)";
        return false;
    }
    sched::run_outside(write_logos, &files);
    *n = 0;
    for (size_t i = 0; i < files.size(); i++)
        if (files[i].ok) {
            *list += "\t" + names[i] + "\t" + std::to_string(files[i].w) + "x" + std::to_string(files[i].h);
            (*n)++;
        }
    printf("PC: car pictures: wheel pictures: %d of the menus' wheel pictures written\n", *n);
    return true;
}

} // namespace

void pc_car_pictures_serve(void)
{
    car_picture_link::write("ready\t1");
    for (;;) {
        LineJob j;
        sched::run_outside(read_work, &j);
        if (!j.ok)
            break;                          /* (the launcher went away) */
        const std::vector<std::string> f = split(j.line, '\t');
        std::string why;
        if (f[0] == "quit")
            break;
        if (f[0] == "car" && f.size() >= 2) {
            /* car <label>: its colours */
            std::vector<PcCarPictureColor> colors;
            if (!pc_car_picture_colors(f[1].c_str(), &colors, &why)) {
                car_picture_link::write("error\t" + field(why));
                continue;
            }
            std::string out = "colors\t" + std::to_string(colors.size());
            for (const PcCarPictureColor &c : colors) {
                char rgb[16];
                snprintf(rgb, sizeof(rgb), "%06X", (unsigned)c.rgb);
                out += std::string("\t") + rgb + "\t" + field(car_picture_link::game_text(c.name));
            }
            car_picture_link::write(out);
            continue;
        }
        if (f[0] == "cars") {
            /* cars: every car of the database whose model the game has - its
             * code ("#<hex>": a car for the other requests), its model file's
             * name, its colours, its name (the picture packs: a picture a
             * model; PC 2026-12-06, the Tools window's Picture packs tab) */
            std::string out;
            int n = 0;
            for (int i = 0; i < db_car_count(); i++) {
                const u64 code = (u64)db_car_code(i);
                CarEquipments e;
                char hex[24];
                snprintf(hex, sizeof(hex), "#%08X%08X", (unsigned)(code >> 32), (unsigned)code);
                /* (a car whose parts' rows are not all there - the European
                 * database has some, cars the game never gives - is left out:
                 * its set-up would end the game, spec_car has the why) */
                pc_cardb_guard(1);
                const bool ok = e.setCar(code) != 0;
                pc_cardb_guard(0);
                if (pc_cardb_misses(NULL, NULL) != 0) {
                    printf("PC: car pictures: car %s is left out of the cars: %s\n", hex, missing_rows().c_str());
                    continue;
                }
                if (!ok || !car_list_has(e.getModelCode()))
                    continue;
                const char *n1 = db_car_name((s64)code), *n2 = db_car_name2((s64)code);
                const std::string name = std::string(n1 != NULL ? n1 : "") + (n2 != NULL && n2[0] != '\0' ? " " : "") +
                                         (n2 != NULL ? n2 : "");
                out += std::string("\t") + hex + "\t" + car_list_name(e.getModelCode()) + "\t" +
                       std::to_string(g_00352D98.getNumColors(e.getModelCode())) + "\t" +
                       field(car_picture_link::game_text(name));
                n++;
            }
            /* PC (2026-12-08, ROADMAP 131): then the add-on cars' codes -
             * "addons", their count, each "#<code>" (the launcher's list of
             * the dealers' pictures has the game's own cars alone; a
             * launcher that reads the four fields a car stops before them) */
            std::string addons;
            int added = 0;
            for (const car_addons::Addon &a : car_addons::list()) {
                if (a.car.empty())
                    continue;
                const u64 code = (u64)nameToCode(a.car.c_str());
                char hex[24];
                snprintf(hex, sizeof(hex), "#%08X%08X", (unsigned)(code >> 32), (unsigned)code);
                addons += std::string("\t") + hex;
                added++;
            }
            car_picture_link::write("cars\t" + std::to_string(n) + out + "\taddons\t" + std::to_string(added) + addons);
            continue;
        }
        if (f[0] == "tests") {
            /* tests: the licence tests' cars as the game sets them up - the
             * test ("@<test>" is its car for the other requests), the model
             * file's name and the colour's number, from 1: what the licence
             * centre's picture of the test is named by (pc_car_addons.h) */
            static const char *const kClasses[] = {"L0B", "L0A", "LIB", "LIA", "L0S", "L0R"};
            std::string out;
            int n = 0;
            for (const char *cls : kClasses)
                for (int t = 1; t <= 8; t++) {
                    char test[16];
                    snprintf(test, sizeof(test), "%s%04d", cls, t);
                    CarEquipments e;
                    pc_cardb_guard(1);
                    const bool ok = pc_license_test_car(test, &e);
                    pc_cardb_guard(0);
                    if (pc_cardb_misses(NULL, NULL) != 0) {
                        printf("PC: car pictures: test %s is left out of the tests: its car: %s\n", test,
                               missing_rows().c_str());
                        continue;
                    }
                    if (!ok || !car_list_has(e.getModelCode()))
                        continue;
                    const char *shortName = e.getShortName();
                    out += std::string("\t") + test + "\t" + car_list_name(e.getModelCode()) + "\t" +
                           std::to_string(std::max(0, e.getColorIndex()) + 1) + "\t" +
                           field(car_picture_link::game_text(shortName != NULL ? shortName : ""));
                    n++;
                }
            car_picture_link::write("tests\t" + std::to_string(n) + out);
            continue;
        }
        if (f[0] == "logos") {
            /* PC (2026-12-08, ROADMAP 131): logos <folder> - the dealers'
             * cars' name logos (dealer_logos) */
            std::string list;
            int n = 0;
            if (f.size() < 2 || f[1].empty())
                why = "the request names no folder";
            else if (dealer_logos(car_picture_link::wide(f[1]), &list, &n, &why)) {
                car_picture_link::write("logos\t" + std::to_string(n) + list);
                continue;
            }
            car_picture_link::write("error\t" + field(why));
            continue;
        }
        if (f[0] == "wheels") {
            /* PC (2026-12-11, ROADMAP 154): wheels - the WHEEL rows' wheels
             * (wheel_list: name, menu model there, an add-on's) */
            std::string list;
            int n = 0;
            wheel_list(&list, &n);
            car_picture_link::write("wheels\t" + std::to_string(n) + list);
            continue;
        }
        if (f[0] == "wheelpics") {
            /* PC (2026-12-11, ROADMAP 154): wheelpics <folder> - the menus'
             * own pictures of the wheels (wheel_pictures_dump) */
            std::string list;
            int n = 0;
            if (f.size() < 2 || f[1].empty())
                why = "the request names no folder";
            else if (wheel_pictures_dump(car_picture_link::wide(f[1]), &list, &n, &why)) {
                car_picture_link::write("wheelpics\t" + std::to_string(n) + list);
                continue;
            }
            car_picture_link::write("error\t" + field(why));
            continue;
        }
        if (f[0] == "views") {
            /* PC (2026-12-09, ROADMAP 145): views <style> - the style's
             * figures (its views, as a request's view= takes them, the 14th
             * its colour; the 15th the turn of a left / right, which view=
             * does not take): what the launcher's picture style window starts
             * from */
            const StyleSpec *s = f.size() > 1 && !f[1].empty() ? style_of(atoi(f[1].c_str())) : NULL;
            if (s == NULL) {
                car_picture_link::write("error\tno such picture style");
                continue;
            }
            std::string out = "views\t" + std::to_string(s->count);
            for (int i = 0; i < s->count && i < 2; i++) {
                const ViewSpec &v = s->view[i];
                char b[400];
                snprintf(b, sizeof(b), "\t%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%d,%g", (double)v.round,
                         (double)v.above, (double)v.away, (double)v.side, (double)v.roll, (double)v.steer,
                         (double)v.perMetre, (double)v.maxW, (double)v.maxH, (double)v.boxX, (double)v.boxY,
                         (double)v.atX, (double)v.atY, v.second, (double)(v.turn > 0.0f ? v.turn : kTurn));
                out += b;
            }
            car_picture_link::write(out);
            continue;
        }
        if (f[0] == "make") {
            /* make key=value ...: car style color1 color2 bg alpha w h lights out (PC 2026-12-07: wheels) */
            PcCarPicture pic;
            std::string out;
            for (size_t i = 1; i < f.size(); i++) {
                const size_t eq = f[i].find('=');
                if (eq == std::string::npos)
                    continue;
                const std::string k = f[i].substr(0, eq), v = f[i].substr(eq + 1);
                if (k == "car")
                    pic.car = v;
                else if (k == "style")
                    pic.style = atoi(v.c_str());
                else if (k == "color1")
                    pic.color[0] = atoi(v.c_str());
                else if (k == "color2")
                    pic.color[1] = atoi(v.c_str());
                else if (k == "bg")
                    pic.background = (u32)strtoul(v.c_str(), NULL, 16);
                else if (k == "alpha")
                    pic.transparent = atoi(v.c_str()) != 0;
                else if (k == "w")
                    pic.width = atoi(v.c_str());
                else if (k == "h")
                    pic.height = atoi(v.c_str());
                else if (k == "lights")
                    pic.lights = atoi(v.c_str());
                else if (k == "view")
                    pic.view = v;
                else if (k == "wheels") {
                    /* PC (2026-12-07): "left,straight" - each car's front
                     * wheels (left / straight / right; else the style's) */
                    const std::vector<std::string> each = split(v, ',');
                    for (size_t c = 0; c < each.size() && c < 2; c++)
                        pic.wheels[c] = each[c] == "left"       ? PC_CARPIC_WHEELS_LEFT
                                        : each[c] == "straight" ? PC_CARPIC_WHEELS_STRAIGHT
                                        : each[c] == "right"    ? PC_CARPIC_WHEELS_RIGHT
                                                                : PC_CARPIC_WHEELS_STYLE;
                } else if (k == "wheel")    /* PC (2026-12-11, ROADMAP 154): style 18's wheel, */
                    pic.wheel = v;
                else if (k == "wheelfile")  /* its model file (a wheel add-on's), */
                    pic.wheelFile = car_picture_link::wide(v);
                else if (k == "wheelview")  /* figures tried (wheel_view) */
                    pic.view = v;
                else if (k == "out")
                    out = v;
            }
            if ((pic.style == PC_CARPIC_WHEEL ? pic.wheel.empty() : pic.car.empty()) || out.empty())
                why = pic.style == PC_CARPIC_WHEEL ? "the request names no wheel or no file"
                                                   : "the request names no car or no file";
            else if (pc_car_picture_make(pic, car_picture_link::wide(out), &why)) {
                car_picture_link::write("done");
                continue;
            }
            car_picture_link::write("error\t" + field(why));
            continue;
        }
        car_picture_link::write("error\tnot understood");
    }
    pc_car_pictures_end();
}
