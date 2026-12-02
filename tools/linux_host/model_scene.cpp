// Exercise the production GTM1 interpreter, material selector and PGL recorder.
#include "engine/gfx/T451_model_set.h"
#include "engine/gfx/T512_render_context.h"
#include "engine/gfx/model_set_internal.h"
#include "engine/pgl/native/pgl_bridge.h"
#include "game/car/model/T446_car_model.h"
#include "game/car/model/tire_model_internal.h"
#include "game/car/model/T456_car_model_file.h"

namespace {
CarModel car;
CarModelFile *carFile;
Tex1Image *environment;
void *packet;
constexpr int packetBytes = 4 << 20;
}

bool init_model_scene(const void *data, size_t bytes, const void *texture, size_t texBytes)
{
    carFile = static_cast<CarModelFile *>(memalign(64, bytes));
    if (!carFile)
        return false;
    memcpy(carFile, data, bytes);
    carmodelfile_relocate(carFile);
    car.setModel(carFile->body(), 0);
    environment = static_cast<Tex1Image *>(memalign(64, texBytes));
    if (!environment)
        return false;
    memcpy(environment, texture, texBytes);
    tex1_relocate(environment);
    packet = memalign(64, packetBytes);
    if (!packet)
        return false;
    gfx_init_default(2);
    g_002F4250.init();
    return g_002F4250.alloc(2 * 640 * 448, NULL) == 0;
}

int draw_model_scene(int color, bool lamps, int lod, float yaw, float dirt, int ticks)
{
    gfx_set_packet_buffer(packet, packetBytes);
    gfx_begin_packet();
    g_002F4250.lock();
    gfx_set_draw_buffer(0, 0, 640, 448);
    gfx_set_depth_buffer(640 * 448, 0x30);
    gfx_set_field_mode(PGL_FIELD_FRAME);
    gfx_set_draw_area(0, 0, 640, 448);
    gfx_color_mask(1, 1, 1, 1);
    gfx_depth_mask(1);
    gs_set_clear_color(0x80302010);
    gs_set_clear_depth(1);
    gs_clear_buffers(PGL_CLEAR_COLOR | PGL_CLEAR_DEPTH);

    pgl_matrix_mode(PGL_MTX_PROJECTION);
    vu0_load_identity_regs();
    pgl_frustum(-0.50f, 0.50f, -0.35f, 0.35f, 0.1f, 100.0f, 1);
    pgl_matrix_mode(PGL_MTX_MODELVIEW);
    vu0_load_identity_regs();
    const float ambient[] = {0.55f, 0.55f, 0.55f, 1};
    const float white[] = {0.85f, 0.85f, 0.85f, 1};
    const float sun[] = {0.4f, 0.8f, 0.5f, 0};
    gfx_enable(PGL_CAP_LIGHT0);
    pgl_lightfv(PGL_CAP_LIGHT0, PGL_LIGHT_DIFFUSE, white);
    pgl_lightfv(PGL_CAP_LIGHT0, PGL_LIGHT_SPECULAR, white);
    pgl_lightfv(PGL_CAP_LIGHT0, PGL_LIGHT_POSITION, sun);
    pgl_light_modelfv(PGL_LIGHTMODEL_AMBIENT, ambient);
    pgl_translate(0, -0.5f, -5.5f);
    vu0_rotate_x(12);
    vu0_rotate_y(yaw);
    g_002F4250.loadTex1(environment);
    modelset_set_env_tex(environment->tex);
    car.color = color;
    car.setLamps(lamps);
    car.callback.lod = lod;
    modelset_pc_set_detail(PC_DETAIL_GAME);
    car.setDirt(dirt);
    modelset_reset_anims(car.model);
    for (int i = 0; i < ticks; ++i)
        car.animate();
    car.applyAnims();

    int before = g_00352AF0;
    car.beginFade();
    car.draw();
    car.endFade();
    modelset_set_env_tex(NULL);
    g_002F4250.unlock();
    gfx_end_packet();
    pglr_kick();
    return g_00352AF0 - before;
}

// Level two submits its wheel face even when the visibility test faces away.
bool verify_hidden_wheel_face()
{
    RaceTireModel wheel;
    wheel.setPosition(0);
    wheel.setTireFile(carFile->tire());
    wheel.setWheelFile(carFile->wheel());
    wheel.setColor(0);
    wheel.faceVisible = 0;
    auto &coarse = wheel.packets[RACE_TIRE_HEXAGON];
    coarse.setup(&wheel, 8, 0, 0, 0, RACE_TIRE_HEXAGON, 0);
    alignas(64) static u8 geometry[64 << 10];
    coarse.virtual_1(geometry);

    gfx_set_packet_buffer(packet, packetBytes);
    gfx_begin_packet();
    g_002F4250.lock();
    GsTexRegs table[2]{};
    table[0] = environment->tex[0];
    memset(&table[TEX2_WHEEL_FACE], 0xff, sizeof(GsTexRegs));
    modelset_set_env_tex(table);
    coarse.draw(16, 0, 0, 0);
    auto *model = wheel.wheelFile->model;
    Tex1Image *face = model->texSets ? model->texSets[RACE_TIRE_HEXAGON][WHEEL_TEX_FACE]
                                     : model->tex[WHEEL_TEX_FACE];
    bool ready = face && memcmp(&table[TEX2_WHEEL_FACE], face->tex, sizeof(GsTexRegs)) == 0;
    modelset_set_env_tex(NULL);
    g_002F4250.unlock();
    gfx_end_packet();
    if (ready)
        pglr_kick();
    return ready;
}
