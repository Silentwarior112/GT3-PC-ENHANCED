/* pc_debugcam.cpp - the debug camera (pc_debugcam.h).  No original: new PC
 * code. */
#include "game/app/pc_debugcam.h"
#include "engine/pgl/G001_flare.h"              /* pgl_get_matrix / pgl_load_matrix, vu0_scale, the LOD bias */
#include "game/app/pc_detail.h"                 /* pc_fov_applied */
#include "game/course/T457_runway.h"            /* the road's triangles (pc_debugcam_ground) */
#include "platform/debug_camera.h"
#include "platform/frame_step.h"
#include "platform/scheduler.h"
#include "platform/settings.h"
#include "platform/ui_text.h"                   /* PC (2026-11-16): the interface's languages */

#include <math.h>
#include <stdio.h>
#include <string.h>

#define DEBUGCAM_YAW_RATE    120.0f         /* degrees a second at full deflection */
#define DEBUGCAM_PITCH_RATE  90.0f
#define DEBUGCAM_PITCH_MAX   89.0f
#define DEBUGCAM_SPEED_START 15.0f          /* m/s */
#define DEBUGCAM_SPEED_MIN   0.5f
#define DEBUGCAM_SPEED_MAX   500.0f
#define DEBUGCAM_SPEED_HOLD  4.0f           /* x this a second, held */
#define DEBUGCAM_SPEED_STEP  1.25f          /* x this a mouse wheel notch */
#define DEBUGCAM_FOV_RATE    45.0f          /* degrees a second, held */
#define DEBUGCAM_FOV_STEP    5.0f           /* degrees a notch */
#define DEBUGCAM_FOV_MIN     10.0f
#define DEBUGCAM_FOV_MAX     150.0f
#define DEBUGCAM_DEAD_ZONE   0.1f
#define DEBUGCAM_MOUSE_DEG   0.05f          /* degrees a count of the mouse's movement (raw: 40 an inch at 800 dpi) */
#define DEBUGCAM_GROUND_MIN  0.3f           /* m: the eye above the road at the least (as the chase camera's, pc_freecam) */
/* PC (2026-11-17): its near plane (pc_debugcam_projection): the race cameras'
 * own (CameraManager proj.nearClip, T383), nearer at a wide field of view -
 * the plane's half height no more than a 60 degree view's there (tan 30
 * degrees x 0.1 m) - but not nearer than DEBUGCAM_NEAR_MIN (the depth
 * buffer's 24 bits far away) */
#define DEBUGCAM_NEAR        0.1f           /* m */
#define DEBUGCAM_NEAR_MIN    0.02f          /* m */
#define DEBUGCAM_NEAR_FOV    60.0f          /* degrees */
#define DEBUGCAM_GROUND_RISE 1.0f           /* m: the road rising this, and the step moved, is still the same road */

static const f32 kDegToRad = 0.017453292f;

/* PC (2026-11-28): the eye at the frames drawn before the last one, with
 * their clocks (pc_debugcam_frame; newest last, a ring) - the camera's
 * velocity for the sound ticks (eye_velocity) - and the listener of the sound
 * tick running (pc_debugcam_sound_begin .. _end): the eye carried on to the
 * tick's time and where it was a tick before. */
enum { DEBUGCAM_HIST = 64 };
static struct {
    double at[DEBUGCAM_HIST];
    f32 eye[DEBUGCAM_HIST][3];
    int n, pos;                             /* samples held, the next one's place */
} s_hist;
static struct {
    int on;
    f32 eye[3], prev[3];
} s_sound;
#define DEBUGCAM_SOUND_STEP_MAX (0.9f * 5.524167f)  /* m a tick: 0.9 of the speed of sound a tick
                                                       (race_entry_internal.h SOUND_SPEED_PER_FRAME) */
#define DEBUGCAM_SOUND_GAP      0.25                /* s: frames further apart than this (a stall): no velocity
                                                       across them */
#define DEBUGCAM_VEL_SPAN       (1.0 / 60.0)        /* s: the velocity over the frames of at least this long */
static const void *s_forced;                /* the onboard camera put in the chase view (pc_debugcam_mount) */
static int s_forcedMount;                   /* its mount before */
static int s_stepFrames;                    /* it was on in this tick step pause (pc_debugcam_step_frames) */

/* 0 off; 1 on, to start from the camera at its next view; 2 flying */
static struct {
    int state;
    f32 eye[3];
    f32 yaw, pitch;                         /* degrees: the heading (atan2 of forward's x, z), up + */
    f32 sR, sU;                             /* the sides of the camera's right / up axes (its handedness) */
    f32 len[3];                             /* the lengths of the camera matrix's axes */
    f32 base[16];                           /* the camera's matrix at the start (its w column) */
    f32 fov;                                /* degrees, vertical; 0: the camera's (pc_debugcam_projection) */
    f32 speed;                              /* m/s */
    double last;                            /* the last frame's time */
    int onGround;                           /* the ground collision has found the road */
    f32 groundY, height;                    /* the road's height, the eye's above it */
    f32 groundEye[3];                       /* the eye as pc_debugcam_ground left it */
} s = {0, {0, 0, 0}, 0, 0, 1, 1, {1, 1, 1}, {0}, 0, DEBUGCAM_SPEED_START, 0.0};

static f32 clampf(f32 v, f32 lo, f32 hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static f32 dot3(const f32 *a, const f32 *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* An analog input past its dead zone, squared (a key's 1 stays 1). */
static f32 shape(f32 v)
{
    const f32 a = fabsf(v);
    if (a <= DEBUGCAM_DEAD_ZONE)
        return 0.0f;
    const f32 l = clampf((a - DEBUGCAM_DEAD_ZONE) / (1.0f - DEBUGCAM_DEAD_ZONE), 0.0f, 1.0f);
    return v > 0.0f ? l * l : -l * l;
}

/* The axes of the heading and pitch: forward, right, up (world). */
static void axes(f32 *f, f32 *r, f32 *u)
{
    const f32 y = s.yaw * kDegToRad, p = s.pitch * kDegToRad;
    f[0] = cosf(p) * sinf(y);
    f[1] = sinf(p);
    f[2] = cosf(p) * cosf(y);
    r[0] = s.sR * cosf(y);
    r[1] = 0.0f;
    r[2] = -s.sR * sinf(y);
    u[0] = s.sU * (r[1] * f[2] - r[2] * f[1]);
    u[1] = s.sU * (r[2] * f[0] - r[0] * f[2]);
    u[2] = s.sU * (r[0] * f[1] - r[1] * f[0]);
}

/* Started from the camera's view matrix cam (its axes: the rotation's
 * columns, right, up and back - the projection looks down -z; the eye from
 * the translation, t = -eye A).  0: a degenerate matrix. */
static int start_from(const f32 *cam)
{
    f32 a[3][3];
    for (int k = 0; k < 3; k++) {
        for (int j = 0; j < 3; j++)
            a[k][j] = cam[4 * j + k];
        s.len[k] = sqrtf(dot3(a[k], a[k]));
        if (!(s.len[k] > 0.0f))
            return 0;
        for (int j = 0; j < 3; j++)
            a[k][j] /= s.len[k];
    }
    for (int j = 0; j < 3; j++)
        s.eye[j] = -(cam[12] * a[0][j] / s.len[0] + cam[13] * a[1][j] / s.len[1] + cam[14] * a[2][j] / s.len[2]);
    const f32 fwd[3] = {-a[2][0], -a[2][1], -a[2][2]};
    s.yaw = atan2f(fwd[0], fwd[2]) / kDegToRad;
    s.pitch = clampf(asinf(clampf(fwd[1], -1.0f, 1.0f)) / kDegToRad, -DEBUGCAM_PITCH_MAX, DEBUGCAM_PITCH_MAX);
    s.sR = 1.0f;
    s.sU = 1.0f;
    f32 f[3], r[3], u[3];
    axes(f, r, u);
    s.sR = dot3(a[0], r) >= 0.0f ? 1.0f : -1.0f;
    axes(f, r, u);
    s.sU = dot3(a[1], u) >= 0.0f ? 1.0f : -1.0f;
    memcpy(s.base, cam, sizeof(s.base));
    s.fov = 0.0f;
    s.onGround = 0;
    return 1;
}

/* The road at (x, z): of its triangles there the highest not above limit, else
 * the lowest above it (runway_query's highest would be a bridge overhead).
 * 0: no road there. */
static int ground_at(const Runway *r, f32 x, f32 z, f32 limit, f32 *height)
{
    const u16 *cell = runway_map_find(r->triMap, x, z);
    int found = 0;
    f32 best = 0.0f;
    for (; cell != NULL && cell[0] != 0; cell += cell[0] + 2) {
        const RunwaySector *sector = &r->sectors[cell[1]];
        for (int i = 0; i < cell[0]; i++) {
            const RunwayTri *t = &sector->tris[cell[2 + i]];
            if (!runway_tri_contains(t, sector->verts, x, z))
                continue;
            const f32 h = runway_tri_height(t, sector->verts, x, z);
            if (!found || (h <= limit ? best > limit || h > best : best > limit && h < best)) {
                best = h;
                found = 1;
            }
        }
    }
    *height = best;
    return found;
}

int pc_debugcam_on(void)
{
    return debug_camera::active() ? 1 : 0;
}

int pc_debugcam_owns(int view)
{
    return view == 0 && s.state != 0 && debug_camera::active();
}

int pc_debugcam_step_frames(void)
{
    if (debug_camera::active())
        s_stepFrames = 1;
    return s_stepFrames;
}

static void hist_reset(void)
{
    s_hist.n = 0;
    s_hist.pos = 0;
}

static void hist_push(double at, const f32 *eye)
{
    s_hist.at[s_hist.pos] = at;
    memcpy(s_hist.eye[s_hist.pos], eye, sizeof(s_hist.eye[0]));
    s_hist.pos = (s_hist.pos + 1) % DEBUGCAM_HIST;
    if (s_hist.n < DEBUGCAM_HIST)
        s_hist.n++;
}

/* The eye's velocity (m/s): the eye now (the last frame's, at its clock
 * s.last) against the newest earlier frame at least DEBUGCAM_VEL_SPAN before
 * it - a tick's worth of frames, whatever their rate - else the oldest held.
 * Both are eyes as drawn at their frames' clocks, so the quotient is the
 * camera's mean velocity between them whichever frames a tick falls among.
 * 0: no earlier frame (just started, after a stall): no motion. */
static int eye_velocity(f32 *v)
{
    v[0] = v[1] = v[2] = 0.0f;
    int pick = -1;
    for (int k = 1; k <= s_hist.n; k++) {
        const int i = (s_hist.pos - k + DEBUGCAM_HIST) % DEBUGCAM_HIST;
        pick = i;
        if (s.last - s_hist.at[i] >= DEBUGCAM_VEL_SPAN)
            break;
    }
    if (pick < 0)
        return 0;
    const double dt = s.last - s_hist.at[pick];
    if (!(dt > 0.0005))
        return 0;
    for (int j = 0; j < 3; j++)
        v[j] = (s.eye[j] - s_hist.eye[pick][j]) / (f32)dt;
    return 1;
}

void pc_debugcam_sound_begin(double tickTime, double tickStep)
{
    s_sound.on = 0;
    if (s.state != 2 || !debug_camera::active())
        return;
    f32 v[3];
    eye_velocity(v);
    /* the eye at the tick's time: the last frame's carried on by the time
     * since its clock (a tick lies after the last drawn frame's clock and
     * not after the next one's; held to a tenth of a second either way) */
    const f32 ahead = clampf((f32)(tickTime - s.last), -0.05f, 0.1f);
    f32 step[3] = {v[0] * (f32)tickStep, v[1] * (f32)tickStep, v[2] * (f32)tickStep};
    const f32 len = sqrtf(dot3(step, step));
    const f32 k = len > DEBUGCAM_SOUND_STEP_MAX ? DEBUGCAM_SOUND_STEP_MAX / len : 1.0f;
    for (int j = 0; j < 3; j++) {
        s_sound.eye[j] = s.eye[j] + v[j] * ahead;
        s_sound.prev[j] = s_sound.eye[j] - step[j] * k;
    }
    s_sound.on = 1;
}

void pc_debugcam_sound_end(void)
{
    s_sound.on = 0;
}

int pc_debugcam_listener_prev(int view, f32 *xyz)
{
    f32 eye[3];
    if (!pc_debugcam_eye(view, eye))
        return 0;
    /* (outside a sound tick, or the camera just started: no motion) */
    memcpy(xyz, s_sound.on ? s_sound.prev : eye, sizeof(eye));
    return 1;
}

int pc_debugcam_side(int view, f32 *xyz)
{
    if (!pc_debugcam_owns(view) || s.state != 2)
        return 0;
    f32 f[3], r[3], u[3];
    axes(f, r, u);
    for (int j = 0; j < 3; j++)
        xyz[j] = r[j] * s.len[0];           /* (as the view matrix's column 0, pc_debugcam_view) */
    return 1;
}

int pc_debugcam_view(int view, const f32 *cam, f32 *out)
{
    if (!pc_debugcam_owns(view))
        return 0;
    if (s.state == 1) {
        if (!start_from(cam))
            return 0;
        s.state = 2;
        hist_reset();                       /* PC (2026-11-28): the eye jumped to the camera's */
    }
    f32 f[3], r[3], u[3];
    axes(f, r, u);
    memcpy(out, s.base, 16 * sizeof(f32));
    for (int j = 0; j < 3; j++) {
        out[4 * j + 0] = r[j] * s.len[0];
        out[4 * j + 1] = u[j] * s.len[1];
        out[4 * j + 2] = -f[j] * s.len[2];
    }
    /* (PC 2026-11-28: a sound tick's view from the eye at the tick's time) */
    const f32 *eye = s_sound.on ? s_sound.eye : s.eye;
    for (int k = 0; k < 3; k++)
        out[12 + k] = -(eye[0] * out[k] + eye[1] * out[4 + k] + eye[2] * out[8 + k]);
    return 1;
}

int pc_debugcam_eye(int view, f32 *xyz)
{
    if (!pc_debugcam_owns(view) || s.state != 2)
        return 0;
    const f32 *eye = s_sound.on ? s_sound.eye : s.eye;  /* (PC 2026-11-28: a sound tick's) */
    xyz[0] = eye[0];
    xyz[1] = eye[1];
    xyz[2] = eye[2];
    return 1;
}

void pc_debugcam_projection(int view)
{
    if (!pc_debugcam_owns(view) || s.state != 2)
        return;
    f32 m[16];
    pgl_get_matrix(m);
    const f32 sy = fabsf(m[5]);
    if (!(sy > 0.0f))
        return;
    const f32 half = atanf(1.0f / sy);
    if (s.fov <= 0.0f)
        s.fov = clampf(2.0f * half / kDegToRad, DEBUGCAM_FOV_MIN, DEBUGCAM_FOV_MAX);     /* the camera's */
    /* PC (2026-11-17): its own near plane.  The camera's projection is the
     * game camera's in view, and a replay's course camera (DesignerCamera::
     * setProjection, T398) puts its near plane at 0.07 m x its zoom - 1.6 m
     * at a zoom of 22.9 (a 5 degree telephoto shot), whatever it changed to
     * as the replay cut: from the debug camera everything nearer than that
     * was clipped away, at 150 degrees a cut some 6 m high and 8 m wide in
     * front of the eye (user report: "a large area around the camera being
     * culled ... Gets worse as the FOV increases"; reproduced offline, the
     * scratch dcam harness).  The z terms of the frustum (pgl_frustum:
     * m10 = -(f + n) / (f - n), m14 = -2 f n / (f - n); the field of view
     * settings and the aspect scale x and y alone) give its n and f; the
     * far plane is kept, the near one put at the debug camera's. */
    if (m[11] < 0.0f && m[15] == 0.0f && m[10] != 1.0f && m[10] != -1.0f) {
        const f32 n = m[14] / (m[10] - 1.0f), f = m[14] / (m[10] + 1.0f);
        const f32 wide = tanf(0.5f * DEBUGCAM_NEAR_FOV * kDegToRad) / tanf(0.5f * s.fov * kDegToRad);
        const f32 nd = clampf(DEBUGCAM_NEAR * wide, DEBUGCAM_NEAR_MIN, DEBUGCAM_NEAR);
        if (n > 0.0f && f > nd && nd != n) {
            m[10] = -(f + nd) / (f - nd);
            m[14] = -2.0f * f * nd / (f - nd);
            pgl_load_matrix(m);
        }
    }
    const f32 k = tanf(half) / tanf(0.5f * s.fov * kDegToRad);
    vu0_scale(k, k, 1.0f);
    /* PC (2026-11-17): the texture LOD bias its own field of view's (user:
     * "make it use the debug camera's own FOV").  The camera's setLodBias
     * (applyProjection, T397: -log2 of its zoom, + textureLODBias) kept the
     * game camera's: after a replay's telephoto shot (zoom 22.9: 4.5 levels
     * finer) a wide debug view drew the finest mip levels far away - the
     * textures shimmered.  The zoom scales the projection's y (the frustum's
     * focal), so the debug view's magnification of the camera's own
     * projection - its scale k times the FIELD OF VIEW setting's
     * (pc_fov_applied: the debug camera's angle is the one shown) - moves
     * the bias by -log2 of it, and the camera's zoom drops out: the bias is
     * that of a camera showing the debug camera's angle, whichever was in
     * view (VariableCameraBase's own setProjection biases a zoom it does not
     * use: there it is half a level off, as the camera's own was). */
    const f32 mag = k * pc_fov_applied();
    if (mag > 0.0f)
        gfx_tex_param(PGL_TEXPARAM_LOD_BIAS, gfx_get_tex_lod_bias() - (int)lroundf(256.0f * log2f(mag)));
}

void pc_debugcam_frame(double clock)
{
    /* PC (2026-11-28): the frame's clock (pc_frame_real_clock), where this
     * read the time itself (pc_frame_render_begin says why); and the eye of
     * the frame before with its clock, for the sound ticks' velocity - not
     * across a stall */
    if (s.state == 2 && clock - s.last <= DEBUGCAM_SOUND_GAP && clock > s.last)
        hist_push(s.last, s.eye);
    else if (s.state != 2 || clock - s.last > DEBUGCAM_SOUND_GAP)
        hist_reset();
    const f32 dt = clampf((f32)(clock - s.last), 0.0f, 0.1f);
    s.last = clock;
    if (!frame_step::paused())
        s_stepFrames = 0;
    if (!debug_camera::active()) {
        s.state = 0;
        return;
    }
    if (s.state == 0) {
        s.state = 1;                        /* (from the camera at the next view) */
        return;
    }
    debug_camera::Controls c;
    debug_camera::read(&c);
    if (s.state != 2)
        return;
    /* the look: a rate (the sticks, keys), and the mouse's movement */
    s.yaw += s.sR * (shape(c.lookRight) * DEBUGCAM_YAW_RATE * dt + (f32)c.lookRightCounts * DEBUGCAM_MOUSE_DEG);
    if (s.yaw > 180.0f)
        s.yaw -= 360.0f;
    if (s.yaw < -180.0f)
        s.yaw += 360.0f;
    s.pitch = clampf(s.pitch + shape(c.lookUp) * DEBUGCAM_PITCH_RATE * dt + (f32)c.lookUpCounts * DEBUGCAM_MOUSE_DEG,
                     -DEBUGCAM_PITCH_MAX, DEBUGCAM_PITCH_MAX);
    /* the speed and the field of view, said as they change */
    char text[256];                         /* (PC 2026-11-16: 64 before - UTF-8 translations) */
    const f32 speed = s.speed;
    if (c.faster != 0.0f)
        s.speed *= powf(DEBUGCAM_SPEED_HOLD, shape(c.faster) * dt);
    if (c.fasterSteps != 0)
        s.speed *= powf(DEBUGCAM_SPEED_STEP, (f32)c.fasterSteps);
    s.speed = clampf(s.speed, DEBUGCAM_SPEED_MIN, DEBUGCAM_SPEED_MAX);
    if (s.speed != speed) {
        snprintf(text, sizeof(text), tr("DEBUG CAMERA SPEED %.1f M/S"), s.speed);
        debug_camera::notice(text, 1.0);
    }
    if (s.fov > 0.0f && (c.fov != 0.0f || c.fovSteps != 0)) {
        const f32 fov = s.fov;
        s.fov = clampf(s.fov + shape(c.fov) * DEBUGCAM_FOV_RATE * dt + (f32)c.fovSteps * DEBUGCAM_FOV_STEP,
                       DEBUGCAM_FOV_MIN, DEBUGCAM_FOV_MAX);
        if (s.fov != fov) {
            snprintf(text, sizeof(text), tr("DEBUG CAMERA FIELD OF VIEW %.0f"), s.fov);
            debug_camera::notice(text, 1.0);
        }
    }
    /* the move: forward / right in the heading's horizontal plane (with the
     * Y-axis look forward is along the look, the pitch too), up vertically */
    const f32 y = s.yaw * kDegToRad, p = settings::debug_camera_y_look() ? s.pitch * kDegToRad : 0.0f;
    const f32 fwd[3] = {cosf(p) * sinf(y), sinf(p), cosf(p) * cosf(y)}, right[3] = {s.sR * cosf(y), 0.0f, -s.sR * sinf(y)};
    const f32 mf = shape(c.forward), mr = shape(c.right), mu = shape(c.up);
    for (int j = 0; j < 3; j++)
        s.eye[j] += (fwd[j] * mf + right[j] * mr) * s.speed * dt;
    s.eye[1] += mu * s.speed * dt;
}

void pc_debugcam_ground(const Runway *runway)
{
    if (s.state != 2 || !settings::debug_camera_ground()) {
        s.onGround = 0;
        return;
    }
    const f32 dx = s.eye[0] - s.groundEye[0], dz = s.eye[2] - s.groundEye[2];
    const f32 limit = s.onGround ? s.groundY + DEBUGCAM_GROUND_RISE + sqrtf(dx * dx + dz * dz) : s.eye[1];
    f32 h;
    const int found = ground_at(runway, s.eye[0], s.eye[2], limit, &h);
    if (s.onGround)
        s.height += s.eye[1] - s.groundEye[1];  /* the vertical moves since the last frame */
    else if (found) {
        s.height = s.eye[1] - h;            /* the height it is at */
        s.onGround = 1;
    } else
        return;                             /* off the road, none yet: it flies freely */
    if (found)
        s.groundY = h;                      /* (off the road: the last road's height kept) */
    if (s.height < DEBUGCAM_GROUND_MIN)
        s.height = DEBUGCAM_GROUND_MIN;
    s.eye[1] = s.groundY + s.height;
    memcpy(s.groundEye, s.eye, sizeof(s.eye));
}

void pc_debugcam_race(int on)
{
    debug_camera::race(on != 0);
    s.state = 0;
    s_forced = NULL;                        /* (a camera of the race gone, or not yet made) */
    s_stepFrames = 0;
}

int pc_debugcam_mount(const void *key, int live, int mount, int chase)
{
    if (live && debug_camera::active()) {
        if (s_forced != key) {
            s_forced = key;
            s_forcedMount = mount;
        }
        return chase;
    }
    if (s_forced == key) {
        s_forced = NULL;
        return s_forcedMount;               /* the player's view back */
    }
    return mount;
}
