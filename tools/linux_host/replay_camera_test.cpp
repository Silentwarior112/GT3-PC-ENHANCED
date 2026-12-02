#include "engine/pgl/G001_flare.h"
#include "game/app/pc_frame.h"
#include "game/camera/T396_camera_request.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

static_assert(offsetof(CameraRequest, pcCutSerial) == 0x14 && sizeof(CameraRequest) == 0x18);

// Small camera moves also exercise cuts that cannot be detected from distance or FOV.
static bool draw(const char *name, const void *view, PcCameraShot shot, float x, float expected, bool blend)
{
    alignas(16) float m[16] = {};
    m[0] = m[5] = m[10] = m[15] = 1;
    pgl_matrix_mode(PGL_MTX_PROJECTION);
    m[8] = x / 64;
    pgl_load_matrix(m);
    pgl_matrix_mode(PGL_MTX_MODELVIEW);
    m[8] = 0;
    m[12] = x;
    pgl_load_matrix(m);

    g_pcViewLag = 0.5f;
    pc_view_interpolate(view, shot);
    pgl_get_matrix(m);
    const float actual = m[12];
    pgl_matrix_mode(PGL_MTX_PROJECTION);
    pgl_get_matrix(m);
    pgl_matrix_mode(PGL_MTX_MODELVIEW);
    if (actual == expected && m[8] == expected / 64 && g_pcViewLag == (blend ? 0.5f : 0.0f))
        return true;
    fprintf(stderr, "%s: view x=%g, projection offset=%g, lag=%g\n", name, actual, m[8], g_pcViewLag);
    return false;
}

int main()
{
    CameraRequest view, mirror;
    F_0020EDE8(&view);
    F_0020EDE8(&mirror);
    F_0020EE50(&view, 1);
    PcCameraShot shot{&view, view.pcCutSerial, 0, 0};
    const PcCameraShot other{&mirror, mirror.pcCutSerial, 0, 0};
    pc_frame_tick_begin();
    if (!draw("first shot", &view, shot, 0, 0, false) ||
        !draw("first mirror shot", &mirror, other, 0, 0, false)) return 1;
    pc_frame_tick_begin();
    if (!draw("continuous shot", &view, shot, 2, 1, true)) return 1;

    // The director reuses the same camera. The next update clears its flag before the next draw.
    F_0020EE50(&view, 1);
    pc_frame_tick_begin();
    F_0020EE10(&view);
    shot.cutSerial = view.pcCutSerial;
    if (!draw("director cut after flag clear", &view, shot, 4, 4, false) ||
        !draw("mirror across main cut", &mirror, other, 4, 3, true)) return 1;
    pc_frame_tick_begin();
    if (!draw("after cut", &view, shot, 6, 5, true)) return 1;

    ++shot.mount;
    if (!draw("mount switch on same tick", &view, shot, 7, 7, false)) return 1;
    ++shot.custom;
    if (!draw("custom switch on same tick", &view, shot, 8, 8, false)) return 1;
    if (sizeof(uintptr_t) > 4) {
        // Opaque camera identities with equal low words, never dereferenced.
        shot.camera = reinterpret_cast<const void *>(reinterpret_cast<uintptr_t>(shot.camera) ^ (1ULL << 32));
        pc_frame_tick_begin();
        if (!draw("64-bit camera identity", &view, shot, 10, 10, false)) return 1;
    }
    // A second race can reuse the same view and camera allocations.
    pc_frame_tick_begin();
    F_0020EDE8(&view);
    shot.cutSerial = view.pcCutSerial;
    if (!draw("reinitialized view", &view, shot, 12, 12, false)) return 1;
    return 0;
}
