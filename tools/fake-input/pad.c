// A controller for tests, loaded into the program with LD_PRELOAD: SDL's virtual joystick, so that everything from SDL's events on is what a
// real controller goes through. Reads commands from the pipe $XMN_FAKE_PAD: button NAME 0|1 | axis NAME -1..1
#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static void* feed(void* path) {
    while (!(SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD)) usleep(50000);
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.name = "Test pad";
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    SDL_Joystick* pad = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&d));
    if (!pad) { fprintf(stderr, "fake pad: %s\n", SDL_GetError()); return NULL; }
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    FILE* in = fopen(path, "r+"); // also for writing, so that the pipe never ends
    char op[16], name[32];
    double value;
    while (in && fscanf(in, "%15s %31s %lf", op, name, &value) == 3)
        if (op[0] == 'b') SDL_SetJoystickVirtualButton(pad, SDL_GetGamepadButtonFromString(name), value != 0);
        else SDL_SetJoystickVirtualAxis(pad, SDL_GetGamepadAxisFromString(name), (Sint16)(value * 32767));
    return NULL;
}
__attribute__((constructor)) static void start(void) {
    char* path = getenv("XMN_FAKE_PAD");
    pthread_t t;
    if (path && !pthread_create(&t, NULL, feed, path)) pthread_detach(t);
}
