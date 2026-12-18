#pragma once
#include "engine/input_bits.h"
#include "platform/pc/frontend.h"
#include "platform/pc/input_bridge.h"
#include <SDL.h>

// Keep a single active gamepad. Device indexes change on removal, so match
// button events by instance ID and rescan only on device changes.
static inline SDL_GameController *pc_pad_find(SDL_GameController *pad) {
    if (pad && SDL_GameControllerGetAttached(pad)) return pad;
    if (pad) SDL_GameControllerClose(pad);
    int count=SDL_NumJoysticks();
    for (int i=0;i<count;i++) if (SDL_IsGameController(i)) {
        pad=SDL_GameControllerOpen(i);
        if (pad) return pad;
    }
    return NULL;
}

static inline unsigned pc_pad_menu(int button) {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return FRONT_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return FRONT_RIGHT;
    case SDL_CONTROLLER_BUTTON_X: return FRONT_DELETE;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return FRONT_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return FRONT_DOWN;
    case SDL_CONTROLLER_BUTTON_A:
    case SDL_CONTROLLER_BUTTON_START: return FRONT_OK;
    case SDL_CONTROLLER_BUTTON_B: return FRONT_BACK;
    default: return 0;
    }
}

static inline float pc_pad_axis(SDL_GameController *pad,SDL_GameControllerAxis axis) {
    int value=SDL_GameControllerGetAxis(pad,axis);
    const int dead=6500;
    if (value>dead) return (value-dead)/(32767.f-dead);
    if (value< -dead) return (value+dead)/(32768.f-dead);
    return 0;
}

static inline uint32_t pc_pad_buttons(SDL_GameController *pad,int driving) {
    if (!pad) return 0;
    float x=pc_pad_axis(pad,SDL_CONTROLLER_AXIS_LEFTX);
    float y=pc_pad_axis(pad,SDL_CONTROLLER_AXIS_LEFTY);
    uint32_t bits=0;
    if (driving && SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_DPAD_UP)) bits|=SA_INPUT_NOSE_DOWN;
    if (driving && SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_DPAD_DOWN)) bits|=SA_INPUT_NOSE_UP;
    if (x<-.2f) bits|=SA_INPUT_LEFT;
    if (x>.2f) bits|=SA_INPUT_RIGHT;
    if (y<-.2f) bits|=SA_INPUT_UP;
    if (y>.2f) bits|=SA_INPUT_DOWN;
    if (SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_Y)) bits|=SA_INPUT_INTERACT;
    if (SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_A)) bits|=SA_INPUT_SECONDARY;
    if (SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_X)) bits|=SA_INPUT_JUMP;
    if (SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_LEFTSTICK)) bits|=driving ? SA_INPUT_HORN : SA_INPUT_DUCK;
    if (driving && SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) {
        bits|=SA_INPUT_AIM;
        if (SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) bits|=SA_INPUT_PRIMARY;
    }
    if (SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>8192)
        bits|=driving ? SA_INPUT_DOWN : SA_INPUT_AIM;
    if (SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>8192)
        bits|=driving ? SA_INPUT_UP : SA_INPUT_PRIMARY;
    return bits;
}

// Merely connecting a controller must never turn on mouse aim assist.
static inline void pc_pad_aim(pc_actions *actions,uint32_t padButtons,int mouseAim) {
    actions->free_aim=mouseAim || !(padButtons&(SA_INPUT_AIM|SA_INPUT_PRIMARY));
}
