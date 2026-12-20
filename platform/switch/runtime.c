#include <switch.h>
#include <SDL.h>
#include <GL/gl.h>
#define NX_DEFINE(name) __typeof__(nx_##name) nx_##name;
NX_GL_FUNCTIONS(NX_DEFINE)
int nx_load_gl(void) {
#define NX_LOAD(name) if (!(nx_##name = (__typeof__(nx_##name))SDL_GL_GetProcAddress(#name))) { SDL_Log("Missing " #name); return 0; }
    NX_GL_FUNCTIONS(NX_LOAD)
    return 1;
}

#include "runtime.h"
#include "platform/pc/multiplayer.h"
#include <sys/stat.h>
#include <stdlib.h>

void nx_init(void) {
    mkdir("sdmc:/switch/sanopendreas",0700);
    if (R_SUCCEEDED(socketInitializeDefault())) atexit(socketExit);
}

static SwkbdInline keyboard;
static int active,decision;
static unsigned revision;
static char input[1024];

static void accept_text(const char* text,SwkbdDecidedEnterArg* arg) {
    (void)arg;
    SDL_strlcpy(input,text,sizeof input);
    decision=1;
}
static void cancel_text(void) { decision=-1; }
void nx_keyboard_close(void) {
    if (active) swkbdInlineClose(&keyboard);
    active=decision=0;
    memset(input,0,sizeof input);
}

// Keep pumping the session while the inline keyboard is visible. A server
// can dismiss or replace a dialog before the user has finished typing.
void nx_keyboard_tick(void) {
    int limit=nx_editor_limit();
    int mode=mp_dialog_input() ? 1 : mp_typing() ? 2 : limit ? 3 : 0;
    if (active && (active!=mode || (mode==1 && revision!=mp_dialog_revision())))
        nx_keyboard_close();
    if (!mode) return;
    if (!active) {
        revision=mp_dialog_revision();
        if (mp_password() || limit<0) {
            SwkbdConfig cfg;
            decision=-1;
            if (R_SUCCEEDED(swkbdCreate(&cfg,0))) {
                swkbdConfigMakePresetPassword(&cfg);
                swkbdConfigSetStringLenMax(&cfg,limit<0 ? -limit : 128);
                if (R_SUCCEEDED(swkbdShow(&cfg,input,sizeof input))) decision=1;
                swkbdClose(&cfg);
            }
        } else if (R_FAILED(swkbdInlineCreate(&keyboard))) decision=-1;
        else {
            active=mode;
            if (R_FAILED(swkbdInlineLaunch(&keyboard))) decision=-1;
            else {
                SwkbdAppearArg arg;
                swkbdInlineMakeAppearArg(&arg,SwkbdType_QWERTY);
                swkbdInlineAppearArgSetStringLenMax(&arg,limit ? limit : 128);
                swkbdInlineSetDecidedEnterCallback(&keyboard,accept_text);
                swkbdInlineSetDecidedCancelCallback(&keyboard,cancel_text);
                swkbdInlineAppear(&keyboard,&arg);
            }
        }
    }
    if (!decision && R_FAILED(swkbdInlineUpdate(&keyboard,NULL))) decision=-1;
    if (!decision) return;
    if (decision<0) {
        if (mode==2) mp_chat_cancel();
        else mp_keypress(MP_BACK,SDL_GetTicks());
    } else if (mode==3) nx_editor_submit(input);
    else {
        while (mp_chat_cursor()) mp_chat_delete();
        mp_text(input);
        mp_chat_send();
    }
    nx_keyboard_close();
}
