#include "platform/pc/multiplayer.h"
#include "platform/pc/group_commands.h"
#include "platform/pc/pad_state.h"
#include "game.h"
#include "platform/pc/atmosphere.h"
#include "platform/pc/hud.h"
#include "gpu.h"
#include "platform/pc/car.h"
#include "platform/pc/pedestrians.h"
#include "audio/aepedaudio.h"
#include "audio/audioengine.h"
#include "platform/pc/scm.h"
#include "platform/pc/audio.h"
#include "platform/pc/assets/anim_source.h"
#include "platform/pc/platform/files.h"
#include "platform/pc/game_state_bridge.h"
#include <cstdio>

namespace ctr {
pc_world_view game;
enum Stage { Open, Collision, Actor, Spawn, Cars, Peds, Hud, Ready };
static Stage stage;
int load() {
    constexpr char root[] = "sdmc:/3ds/sanopendreas/game";
    int result = 0;
    auto &world = game.world;
    switch (stage) {
    case Open:
        game.low_end = 1;
        game.view_range = 150;
        if (!gamefiles_init(&world.files, root) ||
            !gamefiles_check_sa10(&world.files, SA10_CTR) ||
            !gamefiles_resolve(&world.files, "models/gta3.img", world.files.archives[0]) ||
            !original_world_load_archive(&world, 0))
            return -1;
        pc_files_set_root(root);
        pc_anim_set_root(root);
        pc_game_load_text();
        pc_water_open(&world.files);
        pc_sky_open(&world.files);
        pc_environment_init(2495, -1664);
        result = 1;
        break;
    case Collision:
        result = linkCollision();
        break;
    case Actor:
        result = pc_actor_step();
        break;
    case Spawn:
        result = pc_walk_spawn(&game);
        break;
    case Cars:
        result = pc_vehicle_step(&game);
        break;
    case Peds:
        result = pc_peds_step(&game);
        break;
    case Hud:
        result = pc_hud_step(&game);
        break;
    case Ready:
        return 1;
    }
    if (result < 0 && stage != Cars)
        return -1;
    if (result) {
        stage = Stage(stage + 1);
        printf("  Loading %d / %d\n", int(stage), int(Ready));
    }
    return 0;
}
void closeGame() {
    if (stage >= Hud)
        pc_hud_close();
    pc_sky_close();
    pc_water_close();
    if (stage >= Peds)
        pc_peds_close(&game);
    if (stage >= Cars)
        pc_vehicle_close(&game);
    if (stage >= Actor)
        pc_actor_close();
    original_world_close(&game.world);
}
void move(unsigned held, unsigned down, float dt) {
    if (pc_script_panel()) {
        pc_actions idle{};
        pc_sample_pad(held&KEY_A ? SA_INPUT_PRIMARY : held&KEY_B ? SA_INPUT_SECONDARY : 0,0,
                      int(!!(held&KEY_RIGHT))-int(!!(held&KEY_LEFT)),
                      int(!!(held&KEY_DOWN))-int(!!(held&KEY_UP)),0,0);
        pc_play_move(&game,&idle,0,0,0,dt);
        return;
    }
    const bool orders=(held & KEY_R) && !pc_vehicle_state().occupied_handle && !mp_playing() && !mp_connecting();
    pc_group_input(orders && (held & KEY_DUP),orders && (held & KEY_DDOWN),game.yaw);
    if (orders) { held &= ~(KEY_DUP|KEY_DDOWN); down &= ~(KEY_DUP|KEY_DDOWN); }
    if ((held & KEY_L) && !pc_vehicle_state().occupied_handle) {
        if (down & KEY_DLEFT) pc_weapon_cycle(-1);
        if (down & KEY_DRIGHT) pc_weapon_cycle(1);
        if (down & KEY_DUP) pc_weapon_reload();
        held &= ~(KEY_DLEFT | KEY_DRIGHT | KEY_DUP);
    }
    unsigned bits = 0;
    circlePosition pad{};
    hidCircleRead(&pad);
    if ((held & KEY_CPAD_UP) || pad.dy > 36)
        bits |= SA_INPUT_UP;
    if ((held & KEY_CPAD_DOWN) || pad.dy < -36)
        bits |= SA_INPUT_DOWN;
    if ((held & KEY_CPAD_RIGHT) || pad.dx > 36)
        bits |= SA_INPUT_RIGHT;
    if ((held & KEY_CPAD_LEFT) || pad.dx < -36)
        bits |= SA_INPUT_LEFT;
    if (held & KEY_B)
        bits |= SA_INPUT_SECONDARY;
    if (held & KEY_A)
        bits |= SA_INPUT_PRIMARY;
    if (held & KEY_L)
        bits |= SA_INPUT_WALK;
    if (held & KEY_R)
        bits |= SA_INPUT_AIM;
    if (held & KEY_Y)
        bits |= SA_INPUT_JUMP;
    if (held & KEY_X)
        bits |= SA_INPUT_INTERACT;
    bool pitch = false;
    if (pc_vehicle_state().occupied_handle) {
        pitch = held & KEY_L;
        if (pitch && (held & KEY_DUP))
            bits |= SA_INPUT_NOSE_DOWN;
        if (pitch && (held & KEY_DDOWN))
            bits |= SA_INPUT_NOSE_UP;
        if ((held & KEY_R) && (held & KEY_L))
            bits |= SA_INPUT_HORN;
        if (held & KEY_B)
            bits |= SA_INPUT_UP;
        if ((held & KEY_A) && !(held & KEY_R))
            bits |= SA_INPUT_DOWN;
    }
    unsigned edges = 0;
    if (down & KEY_Y)
        edges |= SA_INPUT_JUMP;
    if (down & KEY_X)
        edges |= SA_INPUT_INTERACT;
    if ((held & KEY_L) && !pc_vehicle_state().occupied_handle && (held & KEY_DDOWN)) {
        bits|=SA_INPUT_DUCK;
        if (down & KEY_DDOWN) edges |= SA_INPUT_DUCK;
        held &= ~KEY_DDOWN;
    }
    pc_actions actions{};
    pc_actions_update(bits, edges, -game.yaw, dt, &actions);
    float turn = int(!!(held & KEY_DRIGHT)) - int(!!(held & KEY_DLEFT));
    float look = pitch ? 0 : int(!!(held & KEY_DUP)) - int(!!(held & KEY_DDOWN));
    unsigned extra=0;
    if (held&KEY_TOUCH) {
        touchPosition pos{};
        hidTouchRead(&pos);
        extra=pc_touch_key(pos.px,pos.py,320,240);
    }
    actions.steering_x=copysignf(fminf(1.f,fmaxf(0.f,(abs(pad.dx)-36)/114.f)),pad.dx);
    pc_sample_pad(bits,extra,
                  actions.steering_x,abs(pad.dy)>36 ? -pad.dy/150.f : 0,turn,-look);
    pc_play_move(&game, &actions, bits, turn * 2.3f, look * 1.7f, dt);
}
} // namespace ctr
