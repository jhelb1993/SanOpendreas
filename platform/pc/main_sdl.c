#include "platform/pc/checkpoints.h"
#include "platform/pc/group_commands.h"
#include "platform/pc/pad_state.h"
#include "platform/pc/hud.h"
#include "platform/pc/frontend.h"
#ifdef __SWITCH__
#include "platform/switch/runtime.h"
#include <GL/gl.h>
#else
#include <SDL_opengl.h>
#endif
#include "platform/pc/multiplayer_sdl.h"
#include "platform/pc/world_view.h"
#include "platform/pc/gameplay.h"
#include "platform/pc/assets/anim_source.h"
#include "platform/pc/game_state_bridge.h"
#include "platform/pc/platform/files.h"
#include "engine/input_bits.h"

#include <SDL.h>
#include "platform/pc/controller_sdl.h"
#include <stdio.h>

static char* preferences_dir(void) {
#ifdef __SWITCH__
    return SDL_strdup(NX_ROOT);
#else
    return SDL_GetPrefPath(NULL, "sanopendreas");
#endif
}

#if defined(PC_DEFAULT_LOWEND) || defined(__ANDROID__)
#define DEFAULT_LOW_END 1
#else
#define DEFAULT_LOW_END 0
#endif

static int graphics_preference(int save, int value) {
    char *dir = preferences_dir();
    if (!dir) return value;
    char path[4096];
    int length = SDL_snprintf(path, sizeof path, "%sgraphics-" PC_PROFILE ".cfg", dir);
    SDL_free(dir);
    if (length < 0 || length >= (int)sizeof path) return value;
    FILE *file = fopen(path, save ? "w" : "r");
    if (file) {
        if (save) fprintf(file, "%d\n", value);
        else {
            int c = fgetc(file);
            if (c == '0' || c == '1') value = c - '0';
        }
        if (fclose(file)) perror(path);
    } else if (save) perror(path);
    return value;
}

static void graphics_settings(SDL_Window *window, pc_world_view *view) {
    SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, -1, "Cancel"},
        {0, 0, "Standard (1280 x 720)"},
        {0, 1, "Low-End (960 x 540)"}
    };
    buttons[1 + view->low_end].flags = SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
    SDL_MessageBoxData dialog = {SDL_MESSAGEBOX_INFORMATION, window, "Graphics Settings",
        view->low_end ? "Current preset is Low-End. View distance is 200 m."
                      : "Current preset is Standard. View distance is 350 m.",
        3, buttons, NULL};
    int choice = -1;
    if (SDL_ShowMessageBox(&dialog, &choice)) {
        fprintf(stderr, "Graphics dialog failed: %s\n", SDL_GetError());
    } else if (choice == 0 || choice == 1) {
        pc_world_set_low_end(view, choice);
        SDL_RestoreWindow(window);
        SDL_SetWindowSize(window, choice ? 960 : 1280, choice ? 540 : 720);
        graphics_preference(1, choice);
    }
}

static void multiplayer_menu(SDL_Keycode key) {
    if (mp_playing() && !mp_modal()) { mp_close(); return; }
    if (!mp_visible() && !mp_modal()) {
        char *dir=preferences_dir();
        char path[4096];
        int n=SDL_snprintf(path,sizeof path,"%smultiplayer.cfg",dir?dir:"");
        mp_open(dir && n>0 && n<(int)sizeof path ? path : NULL);
        SDL_free(dir);
        pc_mp_text_focus();
        return;
    }
    pc_mp_menu_key(key);
}

int main(int argc, char **argv) {
    const char *source = argc > 1 ? argv[1] : SDL_getenv("SANOPENDREAS_GAME");
#ifdef __SWITCH__
    nx_init();
    if (!source || !*source) source = NX_ROOT "game";
#else
    if (!source || !*source) source = "game";
#endif
    static pc_world_view view;
    if (!pc_world_open(&view, source)) {
        fprintf(stderr, "Could not load original game data from %s\n"
                        "Pass the GTA San Andreas PC 1.0 directory as the first argument "
                        "or set SANOPENDREAS_GAME.\n", source);
        return 1;
    }
    pc_anim_set_root(source);
    pc_files_set_root(source);
    pc_game_load_text();
    pc_environment_init(view.x,view.y);
#ifdef __ANDROID__
    // Use SDL's synthesized clicks only for multiplayer UI (including double taps).
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"1");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS,"0");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        pc_world_close(&view);
        return 1;
    }
    // Also find the pack beside the executable when copied to another machine.
    if (!SDL_getenv("SANOPENDREAS_PC_PACK")) {
        char *base=SDL_GetBasePath();
        if (base) {
            char path[4096];
            const char *names[]={"pc-lowend.pak","../pc-lowend.pak"};
            for (unsigned i=0;i<2;i++) {
                int n=SDL_snprintf(path,sizeof path,"%s%s",base,names[i]);
                FILE *f=n>0 && n<(int)sizeof path ? fopen(path,"rb") : NULL;
                if (!f) continue;
                fclose(f);
                SDL_setenv("SANOPENDREAS_PC_PACK",path,0);
                break;
            }
            SDL_free(base);
        }
    }
    pc_world_set_low_end(&view, graphics_preference(0, DEFAULT_LOW_END));
#ifdef __SWITCH__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,0);
#endif
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
#if defined(PC_PORTMASTER) || defined(__ANDROID__)
    // GL4ES translates the desktop calls into the SDL-owned ES context.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
#if defined(PC_PORTMASTER) || defined(__ANDROID__)
    SDL_Window *window = SDL_CreateWindow("SanOpendreas",0,0,640,480,
        SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP);
#else
    SDL_Window *window = SDL_CreateWindow("SanOpendreas PC - original world",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, view.low_end ? 960 : 1280, view.low_end ? 540 : 720,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
#endif
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : NULL;
#ifdef __SWITCH__
    SDL_StopTextInput();
    if (context && !nx_load_gl()) {
        SDL_GL_DeleteContext(context);
        context=NULL;
    }
#endif
    if (!context) {
        fprintf(stderr, "OpenGL: %s\n", SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        pc_world_close(&view);
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    SDL_GameController *pad=NULL;
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)==0) pad=pc_pad_find(NULL);
    pc_front_open(source);
    int choice=FRONT_WAIT;
    enum { COLLISION, ACTOR, SPAWN, VEHICLE, PEDS, HUD, READY, EXPLORER };
    int stage = COLLISION, walking = 0;
    int volume = 40, muted = 0, paused = -1;
    float saved_yaw = 0, saved_pitch = 0;
    uint64_t previous = SDL_GetPerformanceCounter();
    int running = 1, focused = 1, capture = 0, attack = 0, aim = 0;
    uint32_t previous_buttons = 0;
    while (running && !mp_quit_requested()) {
        const unsigned fpsCap=mp_fps_limit();
        if (fpsCap) {
            uint64_t freq=SDL_GetPerformanceFrequency();
            uint64_t elapsed=SDL_GetPerformanceCounter()-previous;
            if (elapsed<freq/fpsCap) SDL_Delay((uint32_t)((freq/fpsCap-elapsed)*1000/freq));
        }
        int mx = 0, my = 0, clicked = 0;
        unsigned front_keys=0, taps=0;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
#ifdef __ANDROID__
            if (event.type==SDL_KEYDOWN && event.key.keysym.sym==SDLK_AC_BACK)
                event.key.keysym.sym=SDLK_ESCAPE;
            if (mp_connecting() && !mp_modal() && event.type==SDL_MOUSEBUTTONDOWN &&
                event.button.which==SDL_TOUCH_MOUSEID) {
                int w,h;
                SDL_GetWindowSize(window,&w,&h);
                mp_pointer(event.button.x,event.button.y,w,h,1);
                continue;
            }
            if (!mp_visible() && !mp_modal()) {
                if ((event.type==SDL_MOUSEMOTION && event.motion.which==SDL_TOUCH_MOUSEID) ||
                    ((event.type==SDL_MOUSEBUTTONDOWN || event.type==SDL_MOUSEBUTTONUP) &&
                     event.button.which==SDL_TOUCH_MOUSEID)) continue;
                if (event.type==SDL_FINGERDOWN || event.type==SDL_FINGERMOTION || event.type==SDL_FINGERUP) {
                    int w,h;
                    SDL_GetWindowSize(window,&w,&h);
                    if (!focused || !h || mp_typing()) continue;
                    if (choice==FRONT_WAIT && event.type==SDL_FINGERDOWN)
                        front_keys|=touch_front((event.tfinger.x-.5f)*540*w/h,event.tfinger.y*540);
                    else if (stage==READY && walking) touch_event(&event.tfinger,w,h,&mx,&my);
                    continue;
                }
            }
            if (event.type==SDL_WINDOWEVENT && event.window.event==SDL_WINDOWEVENT_FOCUS_LOST)
                touch_reset();
#endif
            if (event.type == SDL_QUIT) running = 0;
            if (event.type==SDL_CONTROLLERDEVICEADDED || event.type==SDL_CONTROLLERDEVICEREMOVED) {
                pad=pc_pad_find(pad);
                continue;
            }
#ifdef __SWITCH__
            if (mp_typing() || nx_editor_limit()) continue;
#endif
            if (event.type==SDL_CONTROLLERBUTTONDOWN && pad && focused &&
                event.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                int button=event.cbutton.button;
                if (choice==FRONT_WAIT) front_keys|=pc_pad_menu(button);
                else if (stage==READY && walking && !mp_playing() && button==SDL_CONTROLLER_BUTTON_START &&
                         SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_LEFTSHOULDER))
                    pc_request_save();
                else if (stage==READY && mp_playing() && button==SDL_CONTROLLER_BUTTON_BACK)
                {
                    if (mp_map_open() || SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_DPAD_DOWN)) mp_map_toggle();
#ifdef __SWITCH__
                    else if (!mp_scores_open() && !SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_DPAD_UP))
                        mp_chat_open();
#endif
                    else mp_scores(!mp_scores_open());
                }
#if defined(__SWITCH__) || defined(PC_PORTMASTER) || defined(__ANDROID__)
                else if (stage==READY && mp_playing() && !mp_modal() && button==SDL_CONTROLLER_BUTTON_START)
                    mp_close();
#endif
                else if (stage==READY && (mp_visible() || mp_modal())) {
                    switch (pc_pad_menu(button)) {
                    case FRONT_OK: mp_keypress(MP_ACCEPT,SDL_GetTicks()); break;
                    case FRONT_BACK: mp_keypress(MP_BACK,0); break;
                    case FRONT_LEFT: mp_keypress(MP_LEFT,0); break;
                    case FRONT_RIGHT: mp_keypress(MP_RIGHT,0); break;
                    case FRONT_UP: mp_keypress(MP_UP,0); break;
                    case FRONT_DOWN: mp_keypress(MP_DOWN,0); break;
                    case FRONT_DELETE: mp_keypress(MP_DELETE,0); break;
                    }
                    pc_mp_text_focus();
                }
                else if (stage==READY && walking && !mp_visible() && !mp_typing() && !pc_script_panel()) {
                    if (button==SDL_CONTROLLER_BUTTON_LEFTSHOULDER) pc_weapon_cycle(-1);
                    if (button==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) pc_weapon_cycle(1);
                    if (button==SDL_CONTROLLER_BUTTON_B) pc_weapon_reload();
                }
                continue;
            }
            if (mp_visible() && !mp_connecting()) {
                if (event.type==SDL_KEYDOWN) {
                    SDL_Keycode k=event.key.keysym.sym;
                    int jump=k==SDLK_PAGEUP ? -1 : k==SDLK_PAGEDOWN ? 1 : k==SDLK_HOME ? -1000 : k==SDLK_END ? 1000 : 0;
                    if (jump && mp_directory_page(jump)) continue;
                }
                if (event.type==SDL_MOUSEBUTTONDOWN) {
                    int w,h;
                    SDL_GetWindowSize(window,&w,&h);
                    if (event.button.button==SDL_BUTTON_LEFT)
                        mp_pointer(event.button.x,event.button.y,w,h,event.button.clicks);
                    if (event.button.button==SDL_BUTTON_RIGHT) mp_keypress(MP_BACK,SDL_GetTicks());
                    continue;
                }
                if (choice!=FRONT_WAIT && event.type==SDL_MOUSEWHEEL && event.wheel.y) {
                    mp_keypress(event.wheel.y>0 ? MP_UP : MP_DOWN,SDL_GetTicks());
                    continue;
                }
            }
            if (choice==FRONT_WAIT) {
                if (mp_visible() && event.type==SDL_TEXTINPUT) mp_text(event.text.text);
                if (event.type==SDL_KEYDOWN && !event.key.repeat) {
                    if (mp_visible() && (event.key.keysym.sym==SDLK_w || event.key.keysym.sym==SDLK_s ||
                                         event.key.keysym.sym==SDLK_SPACE)) continue;
                    switch (event.key.keysym.sym) {
                    case SDLK_w: case SDLK_UP: front_keys|=FRONT_UP; break;
                    case SDLK_s: case SDLK_DOWN: front_keys|=FRONT_DOWN; break;
                    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: front_keys|=FRONT_OK; break;
                    case SDLK_ESCAPE: front_keys|=FRONT_BACK; break;
                    case SDLK_BACKSPACE: front_keys|=mp_visible() ? FRONT_DELETE : FRONT_BACK; break;
                    case SDLK_LEFT: front_keys|=FRONT_LEFT; break;
                    case SDLK_RIGHT: front_keys|=FRONT_RIGHT; break;
                    }
                }
                if (event.type==SDL_MOUSEWHEEL && event.wheel.y)
                    front_keys|=event.wheel.y>0 ? FRONT_UP : FRONT_DOWN;
                if (event.type==SDL_MOUSEBUTTONDOWN)
                    front_keys|=event.button.button==SDL_BUTTON_LEFT ? FRONT_OK : FRONT_BACK;
                continue;
            }
            if (stage==READY && mp_playing() && event.type==SDL_KEYDOWN &&
                event.key.keysym.sym==SDLK_F4 && !(event.key.keysym.mod&KMOD_SHIFT)) {
                if (!event.key.repeat && !mp_typing() && !mp_modal()) mp_choose_class();
                continue;
            }
            if (stage==READY && mp_playing() && !mp_modal() && event.type==SDL_KEYDOWN) {
                SDL_Keycode key=event.key.keysym.sym;
                if (key==SDLK_PAGEUP || key==SDLK_PAGEDOWN) {
                    mp_chat_scroll(key==SDLK_PAGEUP ? -1 : 1);
                    continue;
                }
                if (!event.key.repeat && key==SDLK_F7) { mp_chat_toggle(); continue; }
                if (!event.key.repeat && key==SDLK_F8) { mp_request_capture(); continue; }
            }
            if (stage==READY && mp_playing() && !mp_typing() && event.type==SDL_KEYDOWN &&
                !event.key.repeat && event.key.keysym.sym==SDLK_m) {
                mp_map_toggle();
                attack=aim=clicked=0;
                continue;
            }
            if (stage==READY && mp_playing() && !mp_typing() &&
                ((event.type==SDL_KEYDOWN && !event.key.repeat) || event.type==SDL_KEYUP) &&
                event.key.keysym.sym==SDLK_TAB) {
                mp_scores(event.type==SDL_KEYDOWN);
                continue;
            }
            if (event.type==SDL_WINDOWEVENT && event.window.event==SDL_WINDOWEVENT_FOCUS_LOST)
                mp_scores(0);
            if (mp_modal()) {
                attack=aim=clicked=0;
                if (pc_mp_dialog_event(window,&event)) continue;
            } else if (mp_typing()) {
                if (event.type==SDL_TEXTINPUT) mp_text(event.text.text);
                if (event.type==SDL_KEYDOWN) {
                    switch (event.key.keysym.sym) {
                    case SDLK_HOME: case SDLK_END: case SDLK_LEFT: case SDLK_RIGHT:
                    case SDLK_DELETE: pc_mp_menu_key(event.key.keysym.sym); break;
                    case SDLK_UP: mp_chat_recall(-1); break;
                    case SDLK_DOWN: mp_chat_recall(1); break;
                    case SDLK_ESCAPE: mp_chat_cancel(); break;
                    case SDLK_BACKSPACE: mp_chat_delete(); break;
                    case SDLK_RETURN: case SDLK_KP_ENTER: mp_chat_send(); break;
                    }
                    if (!mp_typing()) SDL_StopTextInput();
                }
                if (event.type==SDL_KEYDOWN || event.type==SDL_TEXTINPUT ||
                    event.type==SDL_MOUSEBUTTONDOWN || event.type==SDL_MOUSEMOTION) continue;
            } else if (mp_playing() && event.type==SDL_KEYDOWN && !event.key.repeat &&
                       (event.key.keysym.sym==SDLK_t || event.key.keysym.sym==SDLK_F6)) {
                attack=aim=clicked=0;
                mp_chat_open();
                pc_mp_text_focus();
                continue;
            }
            if (stage==READY && event.type==SDL_KEYDOWN && (mp_visible() || (walking && event.key.keysym.sym==SDLK_F4))) {
                if(!event.key.repeat || (event.key.keysym.sym!=SDLK_F4 && event.key.keysym.sym!=SDLK_ESCAPE &&
                    event.key.keysym.sym!=SDLK_RETURN && event.key.keysym.sym!=SDLK_KP_ENTER))
                    multiplayer_menu(event.key.keysym.sym);
                capture=mx=my=attack=aim=clicked=0;
                SDL_SetRelativeMouseMode(SDL_FALSE);
                continue;
            }
            if (mp_visible() && event.type==SDL_TEXTINPUT) mp_text(event.text.text);
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && !pc_script_panel())
                running = 0;
            if (stage==READY && walking && !mp_visible() && !mp_typing() && !pc_script_panel()) {
                if (event.type==SDL_MOUSEWHEEL) pc_weapon_cycle(event.wheel.y);
                if (event.type==SDL_KEYDOWN && !event.key.repeat) {
                    switch (event.key.keysym.sym) {
                    case SDLK_y: taps|=PAD_YES; break;
                    case SDLK_n: taps|=PAD_NO; break;
                    case SDLK_BACKSPACE: taps|=PAD_BACK; break;
                    case SDLK_LCTRL: taps|=PAD_ACTION; break;
                    case SDLK_F5: pc_request_save(); break;
                    case SDLK_F6: pc_weapon_toggle(); break;
                    case SDLK_q: pc_weapon_cycle(1); break;
                    case SDLK_r: pc_weapon_reload(); break;
                    }
                }
            }
            if (event.type == SDL_KEYDOWN && stage == READY) {
                SDL_Keycode key = event.key.keysym.sym;
                if (key == SDLK_F3 && !event.key.repeat) muted = !muted;
                if (key == SDLK_MINUS || key == SDLK_EQUALS) {
                    volume = SDL_clamp(volume + (key == SDLK_MINUS ? -4 : 4), 0, 64);
                    muted = 0;
                }
                if (key == SDLK_F3 || key == SDLK_MINUS || key == SDLK_EQUALS)
                    pc_sound_level(muted ? 0 : volume);
            }
            if (!mp_playing() && event.type == SDL_KEYDOWN && !event.key.repeat && event.key.keysym.sym == SDLK_F1) {
                pc_sound_pause(1);
                paused = 1;
                capture = mx = my = attack = aim = clicked = 0;
                SDL_SetRelativeMouseMode(SDL_FALSE);
                graphics_settings(window, &view);
                previous = SDL_GetPerformanceCounter();
            }
            if (!mp_playing() && event.type == SDL_KEYDOWN && !event.key.repeat && event.key.keysym.sym == SDLK_F2 && stage == READY) {
                if (walking) { saved_yaw = view.yaw; saved_pitch = view.pitch; }
                else { view.yaw = saved_yaw; view.pitch = saved_pitch; }
                walking = !walking;
                view.draw_actor = walking ? pc_actor_draw : NULL;
            }
            if (event.type == SDL_WINDOWEVENT) {
                if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    focused = capture = mx = my = attack = aim = clicked = 0;
                    SDL_SetRelativeMouseMode(SDL_FALSE);
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                    focused = 1;
                    previous = SDL_GetPerformanceCounter();
                }
            }
            if (!capture) continue;
            if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) {
                int down = event.type == SDL_MOUSEBUTTONDOWN;
                if (event.button.button == SDL_BUTTON_LEFT) {
                    attack = down;
                    clicked |= down; // Preserve taps released within the same frame.
                }
                if (event.button.button == SDL_BUTTON_RIGHT) aim = down;
            }
            if (event.type == SDL_MOUSEMOTION) {
                mx += event.motion.xrel;
                my += pc_mouse_inverted() ? -event.motion.yrel : event.motion.yrel;
            }
        }
        if (!running) break;
#ifdef __SWITCH__
        nx_keyboard_tick();
#endif
        if (choice==FRONT_WAIT) {
            int w,h;
            SDL_GL_GetDrawableSize(window,&w,&h);
            glViewport(0,0,w,h);
            uint64_t now=SDL_GetPerformanceCounter();
            int serverPanel=mp_visible();
            choice=pc_front_frame(front_keys,(float)(now-previous)/SDL_GetPerformanceFrequency(),w,h);
#ifdef __ANDROID__
            pc_mp_text_focus();
#else
            if (!serverPanel && mp_visible()) pc_mp_text_focus();
#endif
            if (serverPanel && !mp_visible()) SDL_StopTextInput();
            previous=now;
            if (choice==FRONT_WAIT) SDL_GL_SwapWindow(window);
            else {
                pc_front_close();
                if (choice==FRONT_QUIT) break;
            }
            continue;
        }
        if (focused && stage >= READY && !capture && !mp_visible() && !mp_modal()) {
#ifndef __ANDROID__
            if (SDL_SetRelativeMouseMode(SDL_TRUE) < 0)
                fprintf(stderr, "Relative mouse unavailable: %s\n", SDL_GetError());
#endif
            capture = 1;
        }
        if (stage < READY) {
            static const char* const labels[]={"Loading collisions","Loading player","Finding ground",
                                               "Loading vehicles","Loading pedestrians","Loading radar"};
            static int shown=-1;
            if (shown!=stage) {
                shown=stage;
                int w,h;
                SDL_GL_GetDrawableSize(window,&w,&h);
                glViewport(0,0,w,h);
                pc_front_loading(w,h,labels[stage],stage,READY);
                SDL_GL_SwapWindow(window);
            }
            // Keep the loading screen up until the requested mode owns the camera.
            Uint32 start = SDL_GetTicks();
            do {
                int result = stage == COLLISION ? pc_collision_step(&view.world) :
                             stage == ACTOR ? pc_actor_step() :
                             stage == SPAWN ? pc_walk_spawn(&view) :
                             stage == VEHICLE ? pc_vehicle_step(&view) :
                             stage == PEDS ? pc_peds_step(&view) : pc_hud_step(&view);
                if (stage == VEHICLE && result < 0) result = 1;
                if (result < 0) {
                    fprintf(stderr, "On-foot stage %d unavailable, using free camera.\n",stage);
                    pc_actor_close();
                    pc_collision_close();
                    stage = EXPLORER;
                    break;
                }
                if (result && ++stage == READY) {
                    if (choice==FRONT_YOLO) pc_weapon_toggle();
                    walking = 1;
                    break;
                }
                if (stage!=shown) break;
            } while (SDL_GetTicks() - start < 8);
            previous = SDL_GetPerformanceCounter();
            if (stage<READY) continue;
        }
        if (stage == READY) {
            mp_tick(SDL_GetTicks(),&view);
            if (mp_modal() && capture) {
                capture=mx=my=attack=aim=clicked=0;
                SDL_SetRelativeMouseMode(SDL_FALSE);
            }
            pc_mp_text_focus();
        }
        if (stage == READY && paused != (!focused || !walking || mp_visible())) {
            paused = !focused || !walking || mp_visible();
            pc_sound_pause(paused);
        }
        uint64_t now = SDL_GetPerformanceCounter();
        float dt = (float)(now - previous) / (float)SDL_GetPerformanceFrequency();
        previous = now;
        if(mp_visible() || mp_modal() || mp_typing()) {
#ifdef __ANDROID__
            touch_reset();
#endif
            int w,h;
            SDL_GL_GetDrawableSize(window,&w,&h);
            pc_world_draw(&view,w,h);
            pc_hud_draw(&view,w,h,0);
            mp_capture_frame(w,h);
            SDL_GL_SwapWindow(window);
            continue;
        }
        const uint8_t *keys = SDL_GetKeyboardState(NULL);
        uint32_t buttons =
            (keys[SDL_SCANCODE_W] ? SA_INPUT_UP : 0) |
            (keys[SDL_SCANCODE_S] ? SA_INPUT_DOWN : 0) |
            (keys[SDL_SCANCODE_A] ? SA_INPUT_LEFT : 0) |
            (keys[SDL_SCANCODE_D] ? SA_INPUT_RIGHT : 0) |
            (keys[SDL_SCANCODE_LSHIFT] ? SA_INPUT_SECONDARY : 0) |
            (keys[SDL_SCANCODE_LALT] ? SA_INPUT_WALK : 0) |
            (keys[SDL_SCANCODE_SPACE] ? SA_INPUT_JUMP : 0) |
            (keys[SDL_SCANCODE_C] ? SA_INPUT_DUCK : 0) |
            ((keys[SDL_SCANCODE_I] || keys[SDL_SCANCODE_KP_8]) ? SA_INPUT_NOSE_DOWN : 0) |
            ((keys[SDL_SCANCODE_K] || keys[SDL_SCANCODE_KP_2]) ? SA_INPUT_NOSE_UP : 0) |
            (keys[SDL_SCANCODE_H] ? SA_INPUT_HORN : 0) |
            (keys[SDL_SCANCODE_E] ? SA_INPUT_INTERACT : 0) |
            (walking && (attack || clicked) ? SA_INPUT_PRIMARY : 0) |
            (walking && aim ? SA_INPUT_AIM : 0);
        if (dt > .1f) dt = .1f;
        SDL_GameController *active=focused && walking ? pad : NULL;
        uint32_t padButtons=active ? pc_pad_buttons(active,pc_vehicle_state().occupied_handle!=0) : 0;
#ifdef __ANDROID__
        float touchX=0;
        if (focused && walking) buttons|=touch_buttons(pc_vehicle_state().occupied_handle!=0,&touchX);
#endif
        float x=!!(buttons&SA_INPUT_RIGHT)-!!(buttons&SA_INPUT_LEFT);
#ifdef __ANDROID__
        if (touchX) x=touchX;
#endif
        const float y=!!(buttons&SA_INPUT_DOWN)-!!(buttons&SA_INPUT_UP);
        buttons|=padButtons;
        unsigned extra=taps;
        if (keys[SDL_SCANCODE_Y]) extra|=PAD_YES;
        if (keys[SDL_SCANCODE_N]) extra|=PAD_NO;
        if (keys[SDL_SCANCODE_BACKSPACE]) extra|=PAD_BACK;
        if (keys[SDL_SCANCODE_LCTRL]) extra|=PAD_ACTION;
        if (keys[SDL_SCANCODE_Z]) extra|=PAD_LOOK_LEFT;
        if (keys[SDL_SCANCODE_X]) extra|=PAD_LOOK_RIGHT;
        if (keys[SDL_SCANCODE_B] || (SDL_GetMouseState(NULL,NULL)&SDL_BUTTON_MMASK)) extra|=PAD_BEHIND;
        if (keys[SDL_SCANCODE_KP_4]) extra|=PAD_LEFT;
        if (keys[SDL_SCANCODE_KP_6]) extra|=PAD_RIGHT;
        if (active) {
            if (SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_DPAD_LEFT)) extra|=PAD_NO;
            if (SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) extra|=PAD_YES;
            const int modifier=SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_RIGHTSTICK);
            const int verticalKey=SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_DPAD_UP) ||
                                  SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_DPAD_DOWN);
            if (modifier && !verticalKey) extra|=PAD_BEHIND;
            if (!pc_vehicle_state().occupied_handle || modifier) {
                if (modifier && verticalKey && mp_playing()) buttons&=~(SA_INPUT_NOSE_UP|SA_INPUT_NOSE_DOWN);
                if (SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_DPAD_UP)) extra|=PAD_ACTION;
                if (SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_DPAD_DOWN)) extra|=PAD_BACK;
            }
        }
        if (walking && pc_script_panel()) {
            if (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER] ||
                (active && SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_A))) buttons|=SA_INPUT_PRIMARY;
            if (keys[SDL_SCANCODE_ESCAPE] || (active && SDL_GameControllerGetButton(active,SDL_CONTROLLER_BUTTON_B)))
                buttons|=SA_INPUT_SECONDARY;
            if (keys[SDL_SCANCODE_LEFT] || (extra&PAD_NO)) buttons|=SA_INPUT_LEFT;
            if (keys[SDL_SCANCODE_RIGHT] || (extra&PAD_YES)) buttons|=SA_INPUT_RIGHT;
            if (keys[SDL_SCANCODE_UP] || (extra&PAD_ACTION)) buttons|=SA_INPUT_UP;
            if (keys[SDL_SCANCODE_DOWN] || (extra&PAD_BACK)) buttons|=SA_INPUT_DOWN;
        }
        if (walking && (extra&PAD_YES) && pc_phone_prompt()) {
            buttons|=SA_INPUT_WALK;
            extra&=~PAD_YES;
        }
        pc_group_input(walking && focused && (extra&PAD_YES),walking && focused && (extra&PAD_NO),view.yaw);
        const float steeringX = !focused ? 0 : x || !active ? x : pc_pad_axis(active,SDL_CONTROLLER_AXIS_LEFTX);
        pc_sample_pad(focused ? buttons : 0,focused ? extra : 0,
            steeringX,
            !focused ? 0 : y || !active ? y : pc_pad_axis(active,SDL_CONTROLLER_AXIS_LEFTY),
            active ? pc_pad_axis(active,SDL_CONTROLLER_AXIS_RIGHTX) : 0,
            active ? pc_pad_axis(active,SDL_CONTROLLER_AXIS_RIGHTY) : 0);
        float stickTurn=active ? pc_pad_axis(active,SDL_CONTROLLER_AXIS_RIGHTX)*2.3f : 0;
        float stickLook=active ? -pc_pad_axis(active,SDL_CONTROLLER_AXIS_RIGHTY)*1.7f : 0;
        const float mouse_turn = mx * .003f;
        pc_actions actions;
        pc_actions_update(buttons, buttons & ~previous_buttons, -view.yaw - mouse_turn - stickTurn*dt, dt, &actions);
        actions.steering_x=steeringX;
        pc_pad_aim(&actions,padButtons,aim);
        previous_buttons = buttons;
        float speed = actions.sprint ? 55.0f : actions.walk ? 8.0f : 16.0f;
        float turn = stickTurn + (float)(keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT]) * 1.8f +
                     (dt > 0 ? mouse_turn / dt : 0);
        float look = stickLook + (float)(keys[SDL_SCANCODE_UP] - keys[SDL_SCANCODE_DOWN]) * 1.8f -
                     (dt > 0 ? my * .003f / dt : 0);
        float vertical = (float)(keys[SDL_SCANCODE_SPACE] -
                                 keys[SDL_SCANCODE_LCTRL]) * speed;
        if (walking) pc_play_move(&view, &actions, buttons, turn, look, dt);
        else if (stage >= READY) pc_world_move(&view, actions.world_x * speed, actions.world_y * speed,
                                           turn, -look, vertical, dt);
        int width, height;
        SDL_GL_GetDrawableSize(window, &width, &height);
        pc_world_draw(&view, width, height);
        if (walking) pc_hud_draw(&view, width, height, dt);
        mp_capture_frame(width,height);
#ifdef __ANDROID__
        if (walking && !mp_modal() && !mp_visible() && !mp_typing())
            touch_draw(width,height,pc_vehicle_state().occupied_handle!=0);
#endif
        SDL_GL_SwapWindow(window);
        static unsigned frames;
        if (++frames % 30 == 0 || frames == 1) {
            char title[192], driving[68];
            pc_vehicle_status vehicle = pc_vehicle_state();
            const char *model = vehicle.model == 596 ? "Police" : vehicle.model == 426 ? "Premier" : vehicle.model == 401 ? "Bravura" : "Greenwood";
            snprintf(driving, sizeof driving, "%s %.0f km/h | Space Handbrake | E Exit", model, vehicle.speed * 3.6f);
            const char *mode = stage < READY ? "Loading" : !walking ? "Free camera" :
                               pc_vehicle_busy() ? "Using vehicle door" :
                               vehicle.occupied_handle ? driving : pc_vehicle_near() ? "E Enter vehicle" : "On foot";
            snprintf(title, sizeof title,
                     "F1 Settings | F4 Multiplayer | F3 Sound %d%% | %s | %s | %02u:%02u - %.0f %.0f %.0f | %s",
                     muted ? 0 : volume * 100 / 64,
                     view.low_end ? (view.packed ? "Low-End packed" : "Low-End original") : "Standard",
                     mode,
                     view.clock.hour, view.clock.minute, view.x, view.y, view.z,
                     pc_game_zone(view.x, view.y) ? pc_game_zone(view.x, view.y) : "San Andreas");
            SDL_SetWindowTitle(window, title);
        }
    }
#ifdef __SWITCH__
    nx_keyboard_close();
#endif
    if (choice==FRONT_WAIT) pc_front_close();
    mp_close();
    SDL_SetRelativeMouseMode(SDL_FALSE);
    pc_hud_close();
    pc_peds_close(&view);
    pc_vehicle_close(&view);
    pc_actor_close();
    pc_collision_close();
    pc_world_close(&view);
    if (pad) SDL_GameControllerClose(pad);
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
