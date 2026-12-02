/* Test-only SDL3 controller. Load in the application being measured. */
#define _DEFAULT_SOURCE
#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static void *serve_pad(void *arg)
{
    const char *path = arg;
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    if (strlen(path) >= sizeof(address.sun_path)) {
        fprintf(stderr, "Latency controller socket path is too long\n");
        return NULL;
    }
    while (!(SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD))
        usleep(1000);

    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.name = "Latency test gamepad";
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick *pad = id ? SDL_OpenJoystick(id) : NULL;
    if (!pad) {
        fprintf(stderr, "Latency controller: %s\n", SDL_GetError());
        return NULL;
    }
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    strcpy(address.sun_path, path);
    if (fd < 0 || bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("Latency controller socket");
    } else {
        fprintf(stderr, "Latency controller ready at %s\n", path);
        for (;;) {
            uint8_t request[2];
            struct sockaddr_un client;
            socklen_t length = sizeof(client);
            ssize_t size = recvfrom(fd, request, sizeof(request), 0, (struct sockaddr *)&client, &length);
            if (size < 0)
                break;
            if (size != sizeof(request))
                continue;
            struct timespec t;
            clock_gettime(CLOCK_MONOTONIC, &t);
            uint64_t ns = (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
            if (!SDL_SetJoystickVirtualButton(pad, request[0], request[1] != 0))
                ns = 0;
            sendto(fd, &ns, sizeof(ns), 0, (struct sockaddr *)&client, length);
        }
    }
    if (fd >= 0)
        close(fd);
    SDL_CloseJoystick(pad);
    SDL_DetachVirtualJoystick(id);
    return NULL;
}

__attribute__((constructor)) static void start_test_controller(void)
{
    const char *path = getenv("OT3_TEST_PAD");
    pthread_t thread;
    if (path && *path && pthread_create(&thread, NULL, serve_pad, (void *)path) == 0)
        pthread_detach(thread);
}
