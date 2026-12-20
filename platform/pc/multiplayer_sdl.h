#pragma once
#include <SDL.h>
#ifdef __ANDROID__
#include "platform/android/touch.h"
#endif
#include "platform/pc/multiplayer.h"

#ifdef __cplusplus
extern "C"
#endif
int mp_directory_page(int jump);

// SDL_StopTextInput can flush queued SDL_TEXTINPUT events. Keep input
// active across KEYDOWN, including dead keys and modifier combinations.
static inline void pc_mp_text_focus(void) {
#ifndef __SWITCH__
#ifdef __ANDROID__
    int active=touch_editing() || mp_typing();
#else
    int active=mp_visible() || mp_typing();
#endif
    if (active && !SDL_IsTextInputActive()) SDL_StartTextInput();
    if (!active && SDL_IsTextInputActive()) SDL_StopTextInput();
#endif
}
static inline void pc_mp_menu_key(SDL_Keycode key) {
    if (mp_typing()) {
        switch (key) {
        case SDLK_HOME: return mp_chat_move(-128);
        case SDLK_END: return mp_chat_move(128);
        case SDLK_LEFT: return mp_chat_move(-1);
        case SDLK_RIGHT: return mp_chat_move(1);
        case SDLK_DELETE: return mp_chat_forward_delete();
        }
    }
    switch (key) {
    case SDLK_F4: mp_close(); break;
    case SDLK_ESCAPE: mp_keypress(MP_BACK,0); break;
    case SDLK_KP_ENTER:
    case SDLK_RETURN: mp_keypress(MP_ACCEPT,SDL_GetTicks()); break;
    case SDLK_UP: mp_keypress(MP_UP,0); break;
    case SDLK_DOWN: mp_keypress(MP_DOWN,0); break;
    case SDLK_LEFT: mp_keypress(MP_LEFT,0); break;
    case SDLK_RIGHT: mp_keypress(MP_RIGHT,0); break;
    case SDLK_BACKSPACE: mp_keypress(MP_DELETE,0); break;
    }
    pc_mp_text_focus();
}
static inline int pc_mp_dialog_event(SDL_Window* window,const SDL_Event* event) {
    if (event->type==SDL_MOUSEBUTTONUP || event->type==SDL_MOUSEBUTTONDOWN) {
        if (event->button.button==SDL_BUTTON_LEFT) {
            if ((event->type==SDL_MOUSEBUTTONUP)!=mp_selecting_labels()) return 1;
        } else if (event->type==SDL_MOUSEBUTTONUP) return 1;
    }
    if (event->type==SDL_MOUSEMOTION || event->type==SDL_MOUSEBUTTONDOWN || event->type==SDL_MOUSEBUTTONUP) {
        int motion=event->type==SDL_MOUSEMOTION;
        if (!motion && event->button.button==SDL_BUTTON_RIGHT) pc_mp_menu_key(SDLK_ESCAPE);
        else if (motion || event->button.button==SDL_BUTTON_LEFT) {
            int width,height;
            SDL_GetWindowSize(window,&width,&height);
            mp_pointer(motion ? event->motion.x : event->button.x,
                       motion ? event->motion.y : event->button.y,width,height,
                       motion ? 0 : (event->button.clicks>1 ? 2 : 1));
            pc_mp_text_focus();
        }
        return 1;
    }
    if (event->type==SDL_MOUSEWHEEL) {
        if (event->wheel.y) mp_keypress(event->wheel.y>0 ? MP_UP : MP_DOWN,0);
        return 1;
    }
    if (event->type==SDL_TEXTINPUT && mp_dialog_input()) mp_text(event->text.text);
    if (event->type==SDL_KEYDOWN) {
        SDL_Keycode key=event->key.keysym.sym;
        if (event->key.repeat && (key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_ESCAPE)) return 1;
        if (key==SDLK_PAGEUP) key=SDLK_LEFT;
        if (key==SDLK_PAGEDOWN) key=SDLK_RIGHT;
        pc_mp_menu_key(key);
    }
    return event->type==SDL_KEYDOWN || event->type==SDL_TEXTINPUT ||
           event->type==SDL_MOUSEBUTTONUP;
}
