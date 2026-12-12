/* wheel.cpp - the USB steering wheels of GT3 PC (wheel.h). */
#include "platform/wheel.h"
#include "platform/cockpit_osd.h"              /* PC (2026-11-08): the cockpit camera's calibration */
#include "platform/debug_camera.h"
#include "platform/gamepad.h"
#include "platform/input_map.h"
#include "platform/log.h"                      /* PC (2026-11-29) */
#include "platform/settings_menu.h"
#include "platform/system_menu.h"
#include "platform/window.h"

#include <atomic>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace wheel {
namespace {

using namespace input_map;

float control_value(const Profile &p, int c, const Sources &s)
{
    float v = 0.0f;
    for (int slot = 0; slot < kSlots; slot++) {
        const float x = value(p.map[c][slot], s);
        if (x > v)
            v = x;
    }
    return v;
}

/* the mouse wheel's notches (window::mouse_wheel) since the last read */
uint32_t g_wheelUp[2], g_wheelDown[2];

/* PC (2026-11-29): Input=both - the device each player last touched
 * (preferred / touched): the wheel until either was.  The changes are
 * logged, the first kSwitchesLogged of a run (a player going back and forth
 * must not fill the log). */
std::atomic<bool> g_lastWheel[2] = {{true}, {true}};
std::atomic<int> g_switches{0};
constexpr int kSwitchesLogged = 24;

/* PC (2026-11-29): read's own (the game's thread: T479's update).  What it
 * last gave the game, for the touches: the buttons and D-pad directions down
 * (bit i = report button i, 12..15 = up, down, left, right) and what the
 * steering's and the pedals' travel were last counted from (touch_grew).
 * The steering counts from 1/32 of its half travel more (14 degrees of a
 * 900 degree wheel), a pedal from 1/16 of its travel. */
struct Touch {
    unsigned down;
    int steer, gas, brake;
};
Touch g_touch[2];
constexpr int kSteerTouch = 0x10, kPedalTouch = 0x10;
enum : unsigned { kDownUp = 1u << 12, kDownDown = 1u << 13, kDownLeft = 1u << 14, kDownRight = 1u << 15 };
/* PC (2026-11-29): the settings / Esc menu had the input at the last read,
 * and the buttons (Touch::down's bits) held since it closed: released for
 * the game until they are let go. */
bool g_menuWas[2];
unsigned g_menuHeld[2];

} // namespace

bool read(int port, State *out)
{
    gamepad::Joystick joy;
    if (port < 0 || port > 1 || !gamepad::read_wheel(port, &joy))
        return false;
    memset(out, 0, sizeof(*out));
    out->x = 0x200;
    out->hat = 8;
    const bool menu = settings_menu::shown() || system_menu::shown();
    if (menu)
        g_menuWas[port] = true;             /* PC (2026-11-29): what closes it does not reach the game (below) */
    if (menu || debug_camera::holds_input())
        return true;                        /* the menus (or the debug camera, unlocked) have the input: at rest */
    const int prof = kWheel1 + port;
    const Profile &p = profile(prof);
    const JoySource js = {joy.buttonCount, joy.axisCount, joy.hatCount, joy.buttons, joy.axes, joy.hats};
    uint32_t up, down;
    window::mouse_wheel(&up, &down);
    const int notches = (up != g_wheelUp[port] ? 1 : 0) | (down != g_wheelDown[port] ? 2 : 0);
    g_wheelUp[port] = up;
    g_wheelDown[port] = down;
    gamepad::Devices devs;                  /* (pedals of their own, a shifter...: `@<name>') */
    gamepad::read_devices(&devs);
    const Sources s = {nullptr, &js, window::key_down, notches, devs.src, devs.count};

    /* the steering: right - left, its dead zone about the centre */
    float steer = control_value(p, WHEEL_STEER_RIGHT, s) - control_value(p, WHEEL_STEER_LEFT, s);
    const float mag = apply_deadzone(fabsf(steer), deadzone(prof, 0) / 100.0f);
    steer = steer < 0.0f ? -mag : mag;
    out->x = 0x200 + (int)lroundf(steer * 0x1FF);
    out->gas = (int)lroundf(apply_deadzone(control_value(p, WHEEL_GAS, s), deadzone(prof, 1) / 100.0f) * 255.0f);
    out->brake = (int)lroundf(apply_deadzone(control_value(p, WHEEL_BRAKE, s), deadzone(prof, 2) / 100.0f) * 255.0f);
    for (int i = 0; i < kWheelButtons; i++)
        out->buttons[i] = control_value(p, WHEEL_CROSS + i, s) >= 0.5f ? 1 : 0;
    /* the D-pad as a hat: 0 up, clockwise */
    bool u = control_value(p, WHEEL_UP, s) >= 0.5f, d = control_value(p, WHEEL_DOWN, s) >= 0.5f;
    bool l = control_value(p, WHEEL_LEFT, s) >= 0.5f, r = control_value(p, WHEEL_RIGHT, s) >= 0.5f;
    /* PC (2026-11-29, with the wheel navigating the settings / Esc menu:
     * menu_buttons): the buttons and D-pad directions held when the menu
     * closed - the Circle that closed it, the Cross that chose BACK - stay
     * released until they are let go.  The game's own menus take a wheel's
     * Cross and Circle as their confirm (T479 translate): the press that
     * closed the menu confirmed whatever the game had chosen under it. */
    unsigned on = (u ? kDownUp : 0) | (d ? kDownDown : 0) | (l ? kDownLeft : 0) | (r ? kDownRight : 0);
    for (int i = 0; i < kWheelButtons; i++)
        on |= out->buttons[i] ? 1u << i : 0;
    if (g_menuWas[port]) {
        g_menuHeld[port] = on;
        g_menuWas[port] = false;
    }
    g_menuHeld[port] &= on;
    if (g_menuHeld[port] != 0) {
        const unsigned held = g_menuHeld[port];
        for (int i = 0; i < kWheelButtons; i++)
            if ((held >> i) & 1)
                out->buttons[i] = 0;
        u = u && !(held & kDownUp);
        d = d && !(held & kDownDown);
        l = l && !(held & kDownLeft);
        r = r && !(held & kDownRight);
        on &= ~held;
    }
    /* PC (2026-11-29): the player's touches of the wheel (Input=both) */
    {
        Touch &t = g_touch[port];
        bool touch = (on & ~t.down) != 0;
        t.down = on;
        touch |= touch_grew(&t.steer, abs(out->x - 0x200), kSteerTouch);
        touch |= touch_grew(&t.gas, out->gas, kPedalTouch);
        touch |= touch_grew(&t.brake, out->brake, kPedalTouch);
        if (touch)
            touched(port, true);
    }
    const int dy = (d ? 1 : 0) - (u ? 1 : 0), dx = (r ? 1 : 0) - (l ? 1 : 0);
    static const int kHat[3][3] = {{7, 0, 1}, {6, 8, 2}, {5, 4, 3}};    /* [dy + 1][dx + 1] */
    out->hat = kHat[dy + 1][dx + 1];
    /* PC (2026-11-08): the cockpit camera's calibration (cockpit_osd.h) has
     * the calibrating player's D-pad and Cross / Circle / Triangle while it
     * is on (the other player's wheel takes it over with a press): their
     * state to it, and - when they are its - released for the game */
    if (cockpit_osd::active()) {
        const unsigned held = (u ? cockpit_osd::kPadUp : 0) | (d ? cockpit_osd::kPadDown : 0) |
                              (l ? cockpit_osd::kPadLeft : 0) | (r ? cockpit_osd::kPadRight : 0) |
                              (out->buttons[WHEEL_CROSS - WHEEL_CROSS] ? cockpit_osd::kPadCross : 0) |
                              (out->buttons[WHEEL_CIRCLE - WHEEL_CROSS] ? cockpit_osd::kPadCircle : 0) |
                              (out->buttons[WHEEL_TRIANGLE - WHEEL_CROSS] ? cockpit_osd::kPadTriangle : 0);
        if (cockpit_osd::pad_state(1, port, held)) {
            out->hat = 8;
            out->buttons[WHEEL_CROSS - WHEEL_CROSS] = 0;
            out->buttons[WHEEL_CIRCLE - WHEEL_CROSS] = 0;
            out->buttons[WHEEL_TRIANGLE - WHEEL_CROSS] = 0;
        }
    }
    return true;
}

bool connected(int port)
{
    gamepad::Joystick joy;
    return port >= 0 && port <= 1 && gamepad::read_wheel(port, &joy);
}

bool preferred(int port)
{
    /* PC (2026-11-29): Input=both - the one last touched */
    switch (player_input(port)) {
    case kInputController:
        return false;
    case kInputBoth:
        return port < 0 || port > 1 || g_lastWheel[port].load(std::memory_order_relaxed);
    default:
        return true;
    }
}

/* PC (2026-11-29) */
void touched(int port, bool wheel)
{
    if (port < 0 || port > 1 || g_lastWheel[port].exchange(wheel) == wheel)
        return;
    /* (logged where it decides: Input=both with the wheel there - the
     * controller of port 1 always is, it has the keyboard) */
    if (player_input(port) != kInputBoth || !connected(port))
        return;
    const int n = g_switches.fetch_add(1);
    if (n < kSwitchesLogged)
        pclog::write("input: player %d plays with the %s now (Input=both: the device last touched)%s", port + 1,
                     wheel ? "wheel" : "controller",
                     n == kSwitchesLogged - 1 ? " - further changes are not logged" : "");
}

/* PC (2026-11-29) */
bool menu_buttons(int port, unsigned *out)
{
    *out = 0;
    gamepad::Joystick joy;
    if (port < 0 || port > 1 || !gamepad::read_wheel(port, &joy))
        return false;
    const Profile &p = profile(kWheel1 + port);
    const JoySource js = {joy.buttonCount, joy.axisCount, joy.hatCount, joy.buttons, joy.axes, joy.hats};
    gamepad::Devices devs;                  /* (a D-pad or buttons on a device of their own: `@<name>') */
    gamepad::read_devices(&devs);
    const Sources s = {nullptr, &js, nullptr, 0, devs.src, devs.count};
    static const struct {
        int control;
        unsigned bit;                       /* gamepad::State::buttons' */
    } kMenu[] = {{WHEEL_UP, 1u << 4},   {WHEEL_RIGHT, 1u << 5},   {WHEEL_DOWN, 1u << 6},
                 {WHEEL_LEFT, 1u << 7}, {WHEEL_CIRCLE, 1u << 13}, {WHEEL_CROSS, 1u << 14}};
    for (const auto &m : kMenu)
        if (value(p.map[m.control][0], s) >= 0.5f)
            *out |= m.bit;
    return true;
}

/* PC (2026-11-20) */
void force(int port, float f)
{
    gamepad::set_wheel_force(port, f);
}

void spring(int port, bool on, float k, float clip)
{
    gamepad::set_wheel_spring(port, on, k, clip);
}

/* PC (2026-11-20) */
static std::atomic<bool> g_gameFfb[2] = {{true}, {true}};

void set_game_ffb(int port, bool on)
{
    if (port >= 0 && port <= 1)
        g_gameFfb[port].store(on, std::memory_order_relaxed);
}

bool game_ffb(int port)
{
    return port < 0 || port > 1 || g_gameFfb[port].load(std::memory_order_relaxed);
}

} // namespace wheel
