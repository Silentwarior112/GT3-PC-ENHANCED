#pragma once
#include "platform/linux/kms_scanout.h"
#include <SDL3/SDL.h>

namespace linux_host {
// An advertised desktop socket belongs to the caller's session. A failed
// connection should report the desktop error without trying to claim a VT.
inline const char *video_driver()
{
    const char *driver = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
    if (driver && *driver)
        return driver;
    const char *session = std::getenv("XDG_SESSION_TYPE");
    const char *display = std::getenv("WAYLAND_DISPLAY");
    const char *socket = std::getenv("WAYLAND_SOCKET");
    return (display && *display) || (socket && *socket) || (session && std::strcmp(session, "wayland") == 0)
        ? "wayland" : "kmsdrm";
}

inline bool init_video()
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, video_driver());
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        return false;
    if (std::strcmp(SDL_GetCurrentVideoDriver(), "kmsdrm") == 0)
        configure_kms_scanout();
    return true;
}
}
