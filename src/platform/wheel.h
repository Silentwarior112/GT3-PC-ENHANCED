/* wheel.h - the USB steering wheels of GT3 PC (no Windows headers: the
 * engine's USB wheel driver, engine/input/usb_pc.cpp, includes it).
 *
 * Wheel 1 / 2 (the game's USB wheel ports 1 / 2, players 1 / 2) is a
 * Logitech Driving Force (USB 0x46D:0xC294, which GT3 knows) built through
 * the mapping of gt3pc.ini [Wheel1] / [Wheel2] (platform/input_map.h) from
 * the wheel's SDL joystick (platform/gamepad.h), the devices its bindings
 * name (pedals of their own, a shifter...) and the keyboard and mouse.
 * It is connected while its joystick is.  The steering and pedal dead zones
 * apply to the virtual steering (right - left) and pedals.  PC (2026-11-20):
 * the game's force feedback (engine/input/usb_pc.cpp decodes its Driving
 * Force commands) is played on the wheel's own (platform/wheel_ffb.h).
 * PC (2026-11-29): the wheel navigates the settings menu and the Esc menu
 * too (menu_buttons), and a player may play with both the wheel and the
 * controller, one at a time (preferred, touched). */
#pragma once

namespace wheel {

struct State {
    int x;                                  /* the steering, 0..0x3FF (0x200 centred, 0 full left) */
    int gas, brake;                         /* the pedals pressed, 0..0xFF */
    unsigned char buttons[12];              /* the Driving Force's, in its report's order (1 pressed) */
    int hat;                                /* the D-pad: 0 up .. 7 up-left clockwise, 8 none */
};

/* The wheel of `port' (0, 1); false when it is not connected. */
bool read(int port, State *out);
/* The same without reading it. */
bool connected(int port);
/* Player `port' + 1 plays with the wheel while both it and the controller
 * are connected ([WheelN] Input=wheel, the default); false: with the
 * controller (Input=controller).  PC (2026-11-29, user: "add another device
 * mode "BOTH" ... the gamepad and wheel can both be used in the menus.
 * Racing still uses only one or the other as it does now"): Input=both - the
 * one of the two the player last touched (touched), the wheel until either
 * was. */
bool preferred(int port);
/* PC (2026-11-29): player `port' + 1 touched the wheel (`wheel') or the
 * controller: a button newly pressed, or a stick, the steering or a pedal
 * moved further from its rest (not back to it: a release, a centring
 * spring's swing and a resting device's jitter are no touch).  By the two
 * devices' reads (read here; platform/pad_pc.cpp's answer), from what the
 * game gets of them: the dead zones applied, nothing while a menu has the
 * input.  Any thread. */
void touched(int port, bool wheel);
/* An analog control's distance from its rest, m, is a touch once it grew by
 * `step' from the least it has been at since the last one (*ref, which
 * follows it down). */
inline bool touch_grew(int *ref, int m, int step)
{
    if (m < *ref)
        *ref = m;
    if (m < *ref + step)
        return false;
    *ref = m;
    return true;
}

/* PC (2026-11-29, user: "Wheel devices need to be able to navigate the F2 /
 * Esc menu"): the wheel of `port' for the settings menu and the Esc menu, as
 * a controller's buttons (gamepad::State's bits: 4 Up, 5 Right, 6 Down, 7
 * Left, 13 Circle, 14 Cross) - its mapping's D-pad, Cross and Circle
 * ([WheelN] Up / Down / Left / Right / Cross / Circle), from the device
 * slot alone (the wheel's joystick and the devices its bindings name; the
 * keyboard is the menus' own) and whatever the player plays with; not the
 * steering nor the pedals (a wheel left turned would run a value away).
 * false when the wheel is not connected.  A button held when the menu
 * closes stays released for the game until it is let go (read; pad_pc.cpp
 * the same for a controller's). */
bool menu_buttons(int port, unsigned *out);

/* PC (2026-11-20): the force feedback the game asks of the wheel of `port':
 * the steering force -1..1, + to the right (sent every tick), the centring
 * spring (k: the coefficient 0..1, clip: the most force 0..1). */
void force(int port, float f);
void spring(int port, bool on, float k, float clip);
/* PC (2026-11-20): GT3's own Force Feedback option of player `port' (its
 * Options; GameOptions forceFeedback1p / 2p - off, the race sends no
 * steering force), as the game last told it (game/app/pc_ffb.h, every tick;
 * on until then): the settings menu's FORCE FEEDBACK STRENGTH says so.  Any
 * thread. */
void set_game_ffb(int port, bool on);
bool game_ffb(int port);

} // namespace wheel
