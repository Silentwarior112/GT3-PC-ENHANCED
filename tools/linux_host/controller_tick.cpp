// Exercise the Linux gamepad read with no window or event pump between ticks.
#include "libpad.h"
#include "platform/gamepad.h"
#include "platform/pad_pc.h"
#include <SDL3/SDL.h>
#include <cstdio>

namespace {
int failures;
void check(bool passed, const char *message)
{
    if (!passed) {
        std::fprintf(stderr, "%s\n", message);
        ++failures;
    }
}

template<class F> bool wait_for(F condition)
{
    const Uint64 deadline = SDL_GetTicks() + 2000;
    do {
        if (condition())
            return true;
        SDL_Delay(1);
    } while (SDL_GetTicks() < deadline);
    return false;
}

bool cross_on_tick()
{
    unsigned char answer[32]{};
    pad_pc::take_taps();
    check(scePadRead(0, 0, answer) == sizeof(answer), "Port 1 did not answer");
    return (answer[3] & 0x40) == 0;
}

void exercise(SDL_Joystick *joy, int device)
{
    input_map::PadSource raw{};
    if (!wait_for([&] { return gamepad::read_raw(0, &raw) && gamepad::device_present(device); })) {
        check(false, "Worker did not open both views of the virtual controller");
        return;
    }
    check(!cross_on_tick(), "Idle controller reported Cross");
    SDL_SetJoystickVirtualAxis(joy, SDL_GAMEPAD_AXIS_LEFTX, 24000);
    SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH, true);
    check(cross_on_tick(), "First game tick missed the press");
    gamepad::Devices devices;
    gamepad::read_devices(&devices);
    check(gamepad::read_raw(0, &raw) && raw.axes[SDL_GAMEPAD_AXIS_LEFTX] == 24000 &&
          devices.gamepad[device - 1] && devices.pad[device - 1].axes[SDL_GAMEPAD_AXIS_LEFTX] == 24000,
          "First game tick missed the axis change on the port or named device");

    gamepad::sample_for_tick(); // Another sample sees the same held button.
    gamepad::DevicePresses taps;
    gamepad::take_pressed_devices(&taps);
    check(!taps.pad[device - 1] && !taps.joy[device - 1][0], "Named device latched a held button again");
    SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH, false);
    check(!cross_on_tick(), "Held button was latched again and delayed the release");

    // The background worker sees a complete tap between game ticks.
    SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH, true);
    SDL_UpdateJoysticks();
    check(wait_for([&] { return gamepad::read_raw(0, &raw) && (raw.buttons & 1); }), "Worker missed tap press");
    SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_SOUTH, false);
    SDL_UpdateJoysticks();
    check(wait_for([&] { return gamepad::read_raw(0, &raw) && !(raw.buttons & 1); }), "Worker missed tap release");
    gamepad::take_pressed_devices(&taps);
    check((taps.pad[device - 1] & 1) && taps.joy[device - 1][0], "Named device missed the tap");
    check(cross_on_tick(), "Port missed the tap");
    check(!cross_on_tick(), "Port repeated the tap");
}
} // namespace

int main()
{
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xffff/0x0001");
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.name = "OT3 tick test controller";
    desc.vendor_id = 0xffff;
    desc.product_id = 1;
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;

    input_map::init("/dev/null");
    const int device = input_map::device_id(desc.name);
    if (!gamepad::init())
        return 1;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick *joy = id ? SDL_OpenJoystick(id) : nullptr;
    check(joy && device > 0, "Virtual controller setup failed");
    if (joy && device > 0) {
        scePadPortOpen(0, 0, nullptr);
        exercise(joy, device);
        scePadPortClose(0, 0);
    }
    if (joy)
        SDL_CloseJoystick(joy);
    if (id) {
        SDL_DetachVirtualJoystick(id);
        check(wait_for([&] { return !gamepad::device_present(device); }), "Unplugged device stayed connected");
    }
    desc.type = SDL_JOYSTICK_TYPE_WHEEL;
    desc.name = "OT3 tick test wheel";
    const SDL_JoystickID wheel = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick *steering = wheel ? SDL_OpenJoystick(wheel) : nullptr;
    gamepad::Joystick axes;
    check(steering && wait_for([&] { return gamepad::read_wheel(0, &axes); }), "Wheel did not connect");
    if (steering) {
        SDL_SetJoystickVirtualAxis(steering, 0, -16000);
        pad_pc::take_taps();
        check(gamepad::read_wheel(0, &axes) && axes.axes[0] == -16000, "First game tick missed wheel steering");
        SDL_CloseJoystick(steering);
    }
    if (wheel)
        SDL_DetachVirtualJoystick(wheel);
    gamepad::shutdown();
    gamepad::sample_for_tick();
    return failures ? 1 : 0;
}
