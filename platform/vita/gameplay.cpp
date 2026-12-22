#include "platform/pc/checkpoints.h"
#include "platform/pc/group_commands.h"
#include "platform/pc/pad_state.h"
#include "src/multiplayer/codepage.h"
#include "runtime.h"
#include "src/multiplayer/rcon.h"
#include "platform/pc/multiplayer.h"
extern "C" {
#include "platform/pc/gameplay.h"
#include "platform/pc/hud.h"
#include "platform/pc/assets/anim_source.h"
#include "platform/pc/game_state_bridge.h"
#include "platform/pc/platform/files.h"
}
#include <cmath>
#include <cstdio>
#include <psp2/kernel/processmgr.h>
#include <psp2/ime_dialog.h>
#include <psp2/touch.h>
#include <psp2/sysmodule.h>
#include <vitaGL.h>

void pc_menu_text(const char *s,float x,float y,float size,unsigned rgb);

namespace vita {
namespace {
pc_world_view view;
bool dialog, ownIme;
unsigned keyboardRevision;
bool serverInput,consolePassword;
SceWChar16 text[129],initial[129];
void endKeyboard() {
    if (dialog) {
        sceImeDialogAbort();
        sceImeDialogTerm();
        dialog=false;
    }
    for (auto& ch:text) ch=0;
    mp_chat_cancel();
}
void openKeyboard(bool password=false,unsigned recall=0) {
    if (sceSysmoduleIsLoaded(SCE_SYSMODULE_IME)!=0) {
        if (sceSysmoduleLoadModule(SCE_SYSMODULE_IME)<0) {
            mp_chat_notice("IME MODULE UNAVAILABLE");
            return;
        }
        ownIme=true;
    }
    static const SceWChar16 title[]={'S','A',':','M','P',' ','C','h','a','t',0};
    SceImeDialogParam param;
    sceImeDialogParamInit(&param);
    param.type=SCE_IME_TYPE_DEFAULT;
    param.dialogMode=SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
    static const SceWChar16 prompt[]={'S','A',':','M','P',' ','I','n','p','u','t',0};
    serverInput=mp_dialog_input();
    keyboardRevision=mp_dialog_revision();
    static const SceWChar16 login[]={'R','C','O','N',' ','P','a','s','s','w','o','r','d',0};
    consolePassword=password;
    param.title=password ? login : serverInput ? prompt : title;
    if (password || mp_password()) param.textBoxMode=SCE_IME_DIALOG_TEXTBOX_MODE_PASSWORD;
    param.maxTextLength=password ? 116 : 128;
    initial[0]=text[0]=0;
    if (recall && !serverInput && !password) {
        mp_chat_open();
        while (recall--) mp_chat_recall(-1);
        const auto* line=mp_draft();
        unsigned i=0;
        while (line[i] && i<128) { initial[i]=mp::text::decode(uint8_t(line[i])); ++i; }
        initial[i]=0;
        mp_chat_cancel();
    }
    param.initialText=initial;
    param.inputTextBuffer=text;
    if (sceImeDialogInit(&param)<0) {
        mp_chat_notice("CANNOT OPEN KEYBOARD");
        return;
    }
    dialog=true;
    mp_chat_open();
}
void keyboardTick() {
    if ((!mp_playing() && !mp_dialog_input()) || keyboardRevision!=mp_dialog_revision() ||
        (!serverInput && mp_modal())) return endKeyboard();
    if (sceImeDialogGetStatus()!=SCE_COMMON_DIALOG_STATUS_FINISHED) return;
    SceImeDialogResult result{};
    bool send=sceImeDialogGetResult(&result)>=0 && result.button==SCE_IME_DIALOG_BUTTON_ENTER;
    sceImeDialogTerm();
    dialog=false;
    if (send) {
        if (consolePassword) mp_text("/rcon login ");
        for (unsigned i=0;i<128 && text[i];i++) {
            unsigned cp=text[i];
            if (cp>=0xd800 && cp<=0xdbff && text[i+1]>=0xdc00 && text[i+1]<=0xdfff)
                ++i; // A surrogate pair needs only one fallback glyph.
            mp_text_codepoint(cp);
        }
        for (auto& ch:text) ch=0;
        if (!serverInput && !consolePassword) {
            const auto* password=mp::Rcon(mp_draft()).password;
            if (password && !*password) {
                mp_chat_cancel();
                return openKeyboard(true);
            }
        }
        mp_chat_send();
    } else if (serverInput) mp_keypress(MP_BACK,0);
    endKeyboard();
}
enum Stage { Open, Collision, Actor, Spawn, Vehicle, Peds, Hud, Ready, Explorer };
Stage stage = Open;
bool opened, paused, freeCamera, muted;
int volume = 40;
uint32_t previous;
Camera saved;
constexpr char Root[] = "ux0:data/sanopendreas/game";
void map(const unsigned char light[3]) {
    Camera c;
    c.x = view.x;
    c.y = view.z;
    c.z = -view.y;
    drawWorld(c, light, view.clock.hour, view.view_range);
}

int step() {
    switch (stage) {
    case Open:
        if (!hasWorld() || !pc_world_open(&view, Root))
            return -1;
        opened = true;
        view.draw_map = map;
        view.low_end = 1;
        view.view_range = 240;
        pc_anim_set_root(Root);
        pc_files_set_root(Root);
        pc_game_load_text();
        pc_environment_init(view.x, view.y);
        return 1;
    case Collision:
        return pc_collision_step(&view.world);
    case Actor:
        return pc_actor_step();
    case Spawn:
        return pc_walk_spawn(&view);
    case Vehicle:
        return pc_vehicle_step(&view);
    case Peds:
        return pc_peds_step(&view);
    case Hud:
        return pc_hud_step(&view);
    default:
        return 0;
    }
}

void loading() {
    const auto start = sceKernelGetProcessTimeWide();
    do {
        int result = step();
        if (result) {
            if (result < 0 && stage != Vehicle) {
                closeGame();
                stage = Explorer;
            } else
                stage = Stage(stage + 1);
            fprintf(stderr, "Vita stage %d, result %d, vehicles %d, peds %d\n", int(stage), result,
                    int(view.draw_vehicle != nullptr), int(view.draw_peds != nullptr));
        }
    } while (stage < Ready && sceKernelGetProcessTimeWide() - start < 8000);
}
} // namespace

const ipl_instance *instanceFor(unsigned index, int id) {
    if (!opened || stage != Ready || freeCamera || index >= view.world.instance_count)
        return nullptr;
    auto *in = view.world.instances + index;
    return in->model == id ? in : nullptr;
}

bool chatKeyboardActive() { return dialog; }
void closeGame() {
    endKeyboard();
    if (ownIme) { sceSysmoduleUnloadModule(SCE_SYSMODULE_IME); ownIme=false; }
    if (!opened)
        return;
    mp_close();
    pc_hud_close();
    pc_peds_close(&view);
    pc_vehicle_close(&view);
    pc_actor_close();
    pc_collision_close();
    pc_world_close(&view);
    opened = false;
}

void play(Camera &camera, Controls controls, float dt, unsigned fps, bool yolo) {
    auto held = controls.held;
    auto pressed = held & ~previous;
    previous = held;
    if (stage < Ready) {
        loading();
        if (stage==Ready && yolo) pc_weapon_toggle();
        if (stage>=Actor && mp_connecting()) {
            pc_world_draw(&view,Width,Height);
            pc_hud_draw(&view,Width,Height,0);
        } else if (stage >= Actor)
            render(camera, fps);
        else {
            glClearColor(.08f, .10f, .17f, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }
        drawProgress(unsigned(stage), unsigned(Ready));
        return;
    }
    if (stage == Explorer) {
        camera.update(controls, dt);
        render(camera, fps);
        return;
    }
    dt = fminf(.1f, fmaxf(0, dt));
    const auto now=uint32_t(sceKernelGetProcessTimeWide()/1000);
    if(!dialog && mp_playing() && (pressed & SA_INPUT_PAUSE)) {
        mp_close();
        return;
    }
    mp_tick(now,&view);
    static bool touching=false,sampling=false;
    unsigned extra=0;
    const bool pointer=mp_object_editor() || mp_server_menu() || mp_map_open();
    if ((pointer || mp_playing()) && !dialog) {
        if (!sampling) sampling=sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START)>=0;
        SceTouchData touch{};
        if (sceTouchPeek(SCE_TOUCH_PORT_FRONT,&touch,1)>0) {
            if (!pointer && !mp_modal() && !mp_typing() && touch.reportNum)
                extra=pc_touch_key(touch.report[0].x,touch.report[0].y,1920,1088);
            if (pointer && !touching && touch.reportNum)
                mp_pointer(touch.report[0].x*.5f,touch.report[0].y*.5f,Width,Height,1);
            touching=touch.reportNum!=0;
        }
    } else touching=false;
    if (!dialog && mp_playing() && (pressed & SA_INPUT_SCREEN) && (mp_map_open() || (held & SA_INPUT_NOSE_UP)) && !mp_typing()) {
        mp_map_toggle();
        pc_world_draw(&view,Width,Height);
        pc_hud_draw(&view,Width,Height,0);
        return;
    }
    if (!dialog && mp_playing() && (pressed & SA_INPUT_SCREEN) && (held & SA_INPUT_NOSE_DOWN) &&
        (mp_scores_open() || !mp_modal())) {
        mp_scores(!mp_scores_open());
        pc_world_draw(&view,Width,Height);
        pc_hud_draw(&view,Width,Height,0);
        return;
    }
    static unsigned recall=0;
    if (!dialog && mp_playing() && !mp_modal() && (pressed&SA_INPUT_SCREEN) &&
        (held&(SA_INPUT_WALK|SA_INPUT_JUMP))) {
        if (held&SA_INPUT_WALK) mp_chat_toggle();
        else mp_request_capture();
        pc_world_draw(&view,Width,Height);
        pc_hud_draw(&view,Width,Height,0);
        return;
    }
    if (dialog || ((mp_dialog_input() || (mp_playing() && !mp_modal())) && (pressed & SA_INPUT_SCREEN))) {
        if (dialog) keyboardTick();
        else {
            recall=!mp_dialog_input() && (held&SA_INPUT_HORN) ? recall%16+1 : 0;
            openKeyboard(false,recall);
        }
        pc_world_draw(&view,Width,Height);
        pc_hud_draw(&view,Width,Height,0);
        return;
    }
    if (mp_playing() && paused) { paused=false;pc_sound_pause(false); }
    if (mp_modal() || mp_visible() || (paused && !freeCamera && (pressed & SA_INPUT_INTERACT))) {

        if(!mp_visible() && !mp_modal()) mp_open("ux0:data/sanopendreas/multiplayer.cfg");
        else if(pressed & SA_INPUT_PAUSE) mp_close();
        else if(pressed & SA_INPUT_PRIMARY) mp_keypress(MP_BACK,now);
        else if(pressed & SA_INPUT_SECONDARY) mp_keypress(MP_ACCEPT,now);
        else if(pressed & SA_INPUT_JUMP) mp_keypress(MP_DELETE,now);
        else if(pressed & SA_INPUT_NOSE_DOWN) mp_keypress(MP_UP,now);
        else if(pressed & SA_INPUT_NOSE_UP) mp_keypress(MP_DOWN,now);
        else if(pressed & SA_INPUT_HORN) mp_keypress(MP_LEFT,now);
        else if(pressed & SA_INPUT_WALK) mp_keypress(MP_RIGHT,now);

        pc_world_draw(&view,Width,Height);
        pc_hud_draw(&view,Width,Height,0);
        return;
    }
    if (!paused && !mp_playing() && (held&SA_INPUT_AIM) && (pressed&SA_INPUT_PAUSE))
        pc_request_save();
    else if (pressed & SA_INPUT_PAUSE)
        paused = !paused;
    const bool panel=!freeCamera && !paused && pc_script_panel();
    const bool orders=!panel && !paused && !freeCamera && (held & SA_INPUT_AIM) &&
                      !pc_vehicle_state().occupied_handle && !mp_playing() && !mp_connecting();
    pc_group_input(orders && (held & SA_INPUT_NOSE_DOWN),orders && (held & SA_INPUT_NOSE_UP),view.yaw);
    if (orders) {
        held &= ~(SA_INPUT_NOSE_UP|SA_INPUT_NOSE_DOWN);
        pressed &= ~(SA_INPUT_NOSE_UP|SA_INPUT_NOSE_DOWN);
    }
    if (!panel && !freeCamera && !pc_vehicle_state().occupied_handle) {
        if (paused) {
            if (pressed & SA_INPUT_PRIMARY) pc_weapon_toggle();
        } else {
            if (pressed & SA_INPUT_HORN) pc_weapon_cycle(-1);
            if ((pressed & SA_INPUT_WALK) && !pc_phone_prompt()) pc_weapon_cycle(1);
            if (pressed & SA_INPUT_NOSE_DOWN) pc_weapon_reload();
        }
    }
    if (paused && !freeCamera) {
        // Physical D-pad left/right map to horn/walk outside the pause panel.
        if (pressed & SA_INPUT_HORN)
            view.view_range = fmaxf(160, view.view_range - 40);
        if (pressed & SA_INPUT_WALK)
            view.view_range = fminf(240, view.view_range + 40);
        if (pressed & SA_INPUT_NOSE_DOWN)
            volume = volume < 64 ? volume + 4 : 64;
        if (pressed & SA_INPUT_NOSE_UP)
            volume = volume > 0 ? volume - 4 : 0;
        if (pressed & SA_INPUT_JUMP)
            muted = !muted;
        if (pressed & (SA_INPUT_NOSE_DOWN | SA_INPUT_NOSE_UP | SA_INPUT_JUMP))
            pc_sound_level(muted ? 0 : volume);
    }
    if (!mp_playing() && !paused && (pressed & SA_INPUT_SCREEN)) {
        freeCamera = !freeCamera;
        if (freeCamera) {
            saved = camera;
            camera = {view.x, view.z, -view.y, view.yaw, -view.pitch};
        } else
            camera = saved;
    }
    if (pressed & (SA_INPUT_PAUSE | SA_INPUT_SCREEN))
        pc_sound_pause(paused || freeCamera);
    if (freeCamera) {
        controls.held &= ~SA_INPUT_PAUSE;
        camera.paused = paused;
        if (!paused)
            camera.update(controls, dt);
        render(camera, fps);
        return;
    }
    if (panel) {
        pc_actions idle{};
        float x=int(!!(held&SA_INPUT_WALK))-int(!!(held&SA_INPUT_HORN));
        float y=int(!!(held&SA_INPUT_NOSE_UP))-int(!!(held&SA_INPUT_NOSE_DOWN));
        pc_sample_pad(held&SA_INPUT_SECONDARY ? SA_INPUT_PRIMARY : held&SA_INPUT_PRIMARY ? SA_INPUT_SECONDARY : 0,
                      0,x ? x : controls.strafe,y ? y : -controls.forward,0,0);
        pc_play_move(&view,&idle,0,0,0,dt);
    } else if (!paused) {
        unsigned buttons = held;
        if (pc_vehicle_state().occupied_handle) {
            if (held & SA_INPUT_SECONDARY)
                buttons |= SA_INPUT_UP;
            if ((held & SA_INPUT_PRIMARY) && !(held & SA_INPUT_AIM))
                buttons |= SA_INPUT_DOWN;
        }
        pc_actions actions{};
        pc_actions_update(buttons, pressed, -view.yaw, dt, &actions);
        actions.duck=!pc_vehicle_state().occupied_handle && (pressed & SA_INPUT_NOSE_UP);
        auto axis = [](float v) { return copysignf(fmaxf(0, (fabsf(v) - .16f) / .84f), v); };
        unsigned padButtons=buttons;
        if (!pc_vehicle_state().occupied_handle && (held&SA_INPUT_NOSE_UP))
            padButtons=(buttons&~SA_INPUT_NOSE_UP)|SA_INPUT_DUCK;
        actions.steering_x=axis(controls.strafe);
        pc_sample_pad(padButtons,
                      extra,actions.steering_x,-axis(controls.forward),axis(controls.turn),-axis(controls.look));
        pc_play_move(&view, &actions, buttons, axis(controls.turn) * 2.3f, axis(controls.look) * 1.7f, dt);
    }
    pc_world_draw(&view, Width, Height);
    pc_hud_draw(&view, Width, Height, paused ? 0 : dt);
    glDisable(GL_TEXTURE_2D);
    overlay(paused, fps);
    if (paused) {
        drawSettings(muted ? 0 : volume, unsigned(view.view_range));
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glColor4ub(20,24,44,255);
        glRectf(336,418,624,452);
        pc_menu_text("TRIANGLE   MULTIPLAYER",348,426,12,0xffca72);
        if (!freeCamera && !pc_vehicle_state().occupied_handle)
            pc_menu_text(pc_weapon_yolo() ? "CIRCLE   YOLO ON" : "CIRCLE   YOLO OFF",348,462,12,0xffca72);
        glDisable(GL_BLEND);
    }
}
} // namespace vita
