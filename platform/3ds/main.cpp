#include "src/multiplayer/stream_profile.h"
#include "platform/pc/checkpoints.h"
#include "platform/pc/mp_projection.h"
#include "src/multiplayer/codepage.h"
#include "gpu.h"
#include "platform/pc/atmosphere.h"
#include "metrics.h"
#include "game.h"
#include "platform/pc/frontend.h"
#include "audio/audioengine.h"
#include "platform/pc/hud.h"
#include "platform/pc/game_state_bridge.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <malloc.h>

extern "C" {
u32 __stacksize__ = 512 * 1024;
u32 __ctru_linear_heap_size = 24 * 1024 * 1024;
}
namespace {

ctr::Metrics metrics;
bool paused, muted;
int volume = 40;
void adjust(u32 down) {
    if (down & KEY_A) pc_weapon_toggle();
    if (down & KEY_DLEFT)
        ctr::game.view_range = fmaxf(90, ctr::game.view_range - 30);
    if (down & KEY_DRIGHT)
        ctr::game.view_range = fminf(240, ctr::game.view_range + 30);
    if (down & KEY_DUP)
        volume = volume < 64 ? volume + 4 : 64;
    if (down & KEY_DDOWN)
        volume = volume > 0 ? volume - 4 : 0;
    if (down & KEY_Y)
        muted = !muted;
    if (down & (KEY_DUP | KEY_DDOWN | KEY_Y))
        pc_sound_level(muted ? 0 : volume);
}
constexpr char Pack[] = "sdmc:/3ds/sanopendreas/world.ctr";
constexpr char Settings[] = "sdmc:/3ds/sanopendreas/multiplayer.cfg";
u32 *network;
bool online() {
    if (network)
        return true;
    network = static_cast<u32 *>(memalign(4096, 1024 * 1024));
    if (network && R_SUCCEEDED(socInit(network, 1024 * 1024)))
        return true;
    free(network);
    network = nullptr;
    return false;
}
// Bottom console is 40 x 30 characters. Keys use 32-pixel touch cells.
constexpr char keys[][11]={"1234567890","qwertyuiop","asdfghjkl/","zxcvbnm.,?","!@#_-+:;()"};
bool upper;
unsigned keyPage;
PrintConsole* bottom;
namespace keyboard {
#include "src/multiplayer/chat_font.inc"
}
// Extended keys use the same masks as the HUD. libctru's console font is ASCII.
unsigned extendedKey(unsigned row,unsigned column) {
    unsigned byte=128+(keyPage-2)*50+row*10+column;
    return byte<=255 && mp::text::decode(byte)!=0xfffd ? byte : 0;
}
void drawKey(unsigned byte,int x,int y) {
    if (byte<128 || !bottom || !bottom->frameBuffer) return;
    unsigned glyph=mp::text::glyph(byte);
    x-=keyboard::widths[glyph]/2;
    for (int i=0;i<16*14;++i) {
        unsigned shade=(keyboard::ink[glyph][i/4]>>(2*(i%4)))&3;
        if (shade) bottom->frameBuffer[(x+i%16)*240+239-y-i/16]=shade==3 ? 0xffff : shade==2 ? 0xad55 : 0x52aa;
    }
}
constexpr unsigned specials[]={228,246,252,223,196,214,220,233,123,125};
constexpr const char* labels[]={"ae","oe","ue","ss","Ae","Oe","Ue","e'","{","}"};
char keyAt(int row,int column) {
    char c=keys[row][column];
    return upper && c>='a' && c<='z' ? char(c-32) : c;
}
void chatTouch(u32 down) {
    if (mp_dialog_input() && (down&KEY_B)) return mp_keypress(MP_BACK,0);
    if (down&KEY_SELECT) {
        upper=false; keyPage=0;
        if (mp_typing()) mp_chat_cancel();
        else mp_chat_open();
        return;
    }
    if (!mp_dialog_input()) {
        if (down&KEY_DUP) return mp_chat_recall(-1);
        if (down&KEY_DDOWN) return mp_chat_recall(1);
        if (down&KEY_L) return mp_chat_scroll(-1);
        if (down&KEY_R) return mp_chat_scroll(1);
    }
    if (down&KEY_B) return mp_chat_cancel();
    if (down&KEY_A) return mp_chat_send();
    if (down&KEY_DLEFT) return mp_chat_move(-1);
    if (down&KEY_DRIGHT) return mp_chat_move(1);
    if (down&KEY_Y) return mp_chat_delete();
    if (down&KEY_X) {
        keyPage=(keyPage+1)%5;
        if (keyPage==1 && mp::text::page!=1252) ++keyPage;
        return;
    }
    if (!(down&KEY_TOUCH)) return;
    touchPosition pos{};
    hidTouchRead(&pos);
    if (pos.px>=320 || pos.py<40) return;
    if (pos.py<200) {
        if (keyPage>=2) {
            unsigned byte=extendedKey((pos.py-40)/32,pos.px/32);
            if (byte) mp_text_codepoint(mp::text::decode(byte));
            return;
        }
        if (keyPage==1 && pos.py<72) return mp_text_codepoint(specials[pos.px/32]);
        char s[]={keyAt((pos.py-40)/32,pos.px/32),0};
        mp_text(s);
        return;
    }
    switch (pos.px/64) {
    case 0: upper=!upper; break;
    case 1: mp_text(" "); break;
    case 2: mp_chat_delete(); break;
    case 3: if (mp_dialog_input()) mp_keypress(MP_BACK,0); else mp_chat_cancel(); break;
    case 4: mp_chat_send(); break;
    }
}
void panel(bool ready, bool explore, unsigned fps, bool failed) {
    if (mp_object_editor()) {
        printf("\x1b[2J\x1b[2;3HOBJECT EDITOR");
        printf("\x1b[6;5HAxis -              Axis +");
        printf("\x1b[13;5HLeft / -            Right / +");
        printf("\x1b[20;5HStep                Select / Save");
        printf("\x1b[27;5HCancel");
        return;
    }
    if (mp_typing()) {
        auto s=mp_draft();
        size_t n=strlen(s);
        printf("\x1b[2J\x1b[1;1H\x1b[36;1m  open.mp INPUT             %3u / 128\x1b[0m",unsigned(n));
        const unsigned cursor=mp_chat_cursor(),first=cursor>36 ? cursor-36 : 0;
        printf("\x1b[3;2H");
        for (unsigned i=first;i<=n && i<=first+36;i++) {
            if (i==cursor) putchar('|');
            if (s[i]) putchar(uint8_t(s[i])<128 ? s[i] : ' ');
        }
        printf("\x1b[5;2HX: Next page %u/%u   CP%u",keyPage+1-(keyPage && mp::text::page!=1252),mp::text::page==1252 ? 5u : 4u,mp::text::page);
        for (int i=0;i<5;i++) {
            printf("\x1b[%d;1H",7+4*i);
            for (int j=0;j<10;j++) {
                if (keyPage>=2) printf(extendedKey(i,j) ? "[  ]" : "    ");
                else if (i==0 && keyPage==1) printf("[%-2s]",labels[j]);
                else printf("[%c] ",keyAt(i,j));
            }
        }
        printf("\x1b[28;1H\x1b[36;1m %-7s SPACE   DEL     BACK    SEND\x1b[0m",upper?"abc":"ABC");
        fflush(stdout);
        for (int k=0;s[k];++k) {
            unsigned byte=uint8_t(s[k]);
            if (byte<128) continue;
            unsigned glyph=mp::text::glyph(byte);
            for (int j=0;j<14;++j) for (int i=0;i<8;++i) {
                unsigned bit=j*16+1+i*keyboard::widths[glyph]/8;
                if ((keyboard::ink[glyph][bit/4]>>(2*(bit%4)))&3)
                    bottom->frameBuffer[((k+1)*8+i)*240+239-13-j]=0xffff;
            }
        }
        if (keyPage>=2) {
            for (unsigned i=0;i<5;++i) for (unsigned j=0;j<10;++j)
                drawKey(extendedKey(i,j),16+j*32,45+i*32);
        }
        GSPGPU_FlushDataCache(bottom->frameBuffer,320*240*2);
        return;
    }
    printf("\x1b[2J\x1b[1;1H\x1b[36;1m  SanOpendreas   /   NINTENDO 3DS\x1b[0m\n\n");
    if (!ready)
        printf("  Missing or invalid SD data\n  Run make -j4 3ds-stage\n\n");
    if (failed)
        printf("  Network initialization failed\n");
    if (paused) {
        printf("  PERFORMANCE SETTINGS\n\n"
               "  Left / Right   View range  %3d m\n"
               "  Up / Down      Volume      %3d%%\n"
               "  Y              Sound       %s\n\n"
               "  A              YOLO (on foot)\n"
               "  B / START      Resume\n"
               "  X              Exit game\n",
               int(ctr::game.view_range), volume * 100 / 64,
               !audio::enabled()  ? "N/A"
               : muted || !volume ? "Off"
                                  : "On");
        if (!audio::enabled())
            printf("\n  Audio device unavailable\n");
        return;
    }
    if (mp_playing() && !mp_modal()) {
        printf("  SELECT  Chat        START  Disconnect"
               "\x1b[5;1H\x1b[36;1m   YES       NO       BACK     ACTION"
               "\x1b[10;1H----------------------------------------"
               "\x1b[15;1H   LEFT     BEHIND    RIGHT    CROUCH"
               "\x1b[20;1H----------------------------------------"
               "\x1b[25;1H   <         ^         v         >\x1b[0m");
        return;
    }
    if (mp_visible()) {
        printf("  MULTIPLAYER\n\n  D-Pad          Navigate / edit\n  A              Confirm\n  B           "
               "   Back\n  Y              Delete\n");
    } else if (explore) {
        printf("  WORLD EXPLORER\n\n  Circle Pad     Fly\n  L / R          Lower / raise\n  B              "
               "Move faster\n  D-Pad          Look\n");
    } else {
        auto car = pc_vehicle_state();
        if (!mp_playing() && car.occupied_handle)
            printf("  DRIVING    %3d km/h   HP %d\n\n  Circle Pad     Steer\n  B / A          Gas / "
                   "brake\n  Y              Handbrake\n  R              Horn\n  L + Up/Down    Air pitch\n "
                   " X              Exit\n",
                   int(fabsf(car.speed) * 3.6f), car.health);
        else {
            printf("  %s\n\n  Circle Pad     Move\n  L / B          Walk / sprint\n  Y              Jump\n "
                   " R / A          Aim / attack\n",
                   mp_playing() ? "ONLINE" : "FREE ROAM");
            if (!mp_playing())
                printf("  X              Enter car\n  L + Left/Right Weapon\n  L + Up         Reload\n");
        }
        printf("  D-Pad          Look\n");
    }
    if (ready && !mp_playing() && !mp_visible())
        printf("  Touch          Switch camera\n");
    if (ready && !mp_playing())
        printf("  SELECT         %s\n", mp_playing() || mp_visible() ? "Disconnect" : "Multiplayer");
    if (!mp_playing()) printf("  START          %s\n\n  %u FPS   CPU %.1f ms   GPU %.1f ms\n",
           ready && !mp_visible() && !mp_playing() ? "Settings" : "Exit", fps, metrics.cpuMs,
           metrics.gpuMs);
}
} // namespace
int main() {
    gfxInitDefault();
    bottom=consoleInit(GFX_BOTTOM, nullptr);
    osSetSpeedupEnable(true);
    printf("\n  SanOpendreas  /  Loading world...\n");
    if (!ctr::init()) {
        printf("  GPU initialization failed\n");
        while (aptMainLoop()) {
            hidScanInput();
            if (hidKeysDown() & KEY_START)
                break;
            gspWaitForVBlank();
        }
        gfxExit();
        return 1;
    }
    bool world = vita::openWorld(Pack);
    bool player = world && ctr::initEntities();
    auto &game = ctr::game;
    game.clock = {12, 0, 1, 1, 1, 0};
    bool ready = false, freeCamera = false;
    bool loading = player && ctr::openCollision();
    auto camera = vita::spawn();
    u32 previous = osGetTime(), last = previous;
    unsigned frames = 0, fps = 0;
    bool failed = false, soundPaused = false;
    int choice=FRONT_GAME;
#ifndef CTR_BENCHMARK
    if (loading) {
        choice=FRONT_WAIT;
        printf("\x1b[2J\x1b[H\n  D-Pad    Navigate\n  A        Select / skip\n  B        Back\n");
        pc_front_open("sdmc:/3ds/sanopendreas/game");
    }
#endif
    while (aptMainLoop()) {
        if (mp_quit_requested()) break;
        const unsigned cap=mp_fps_limit();
        if (cap) {
            const u32 elapsed=u32(osGetTime())-previous;
            if (elapsed<1000/cap) svcSleepThread((1000/cap-elapsed)*1000000LL);
        }
        const u64 tick = svcGetSystemTick();
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld(), now = osGetTime();
        float dt = (now - previous) * .001f;
        previous = now;
        if (choice==FRONT_WAIT) {
            unsigned buttons=0;
            if (down & KEY_UP) buttons|=FRONT_UP;
            if (down & KEY_DOWN) buttons|=FRONT_DOWN;
            if (down & (KEY_A|KEY_START)) buttons|=FRONT_OK;
            if (down & KEY_B) buttons|=FRONT_BACK;
            if (down & KEY_LEFT) buttons|=FRONT_LEFT;
            if (down & KEY_RIGHT) buttons|=FRONT_RIGHT;
            if (down & KEY_Y) buttons|=FRONT_DELETE;
            ctr::begin(camera,nullptr);
            ctr::endFog();
            bool serverPanel=mp_visible();
            choice=pc_front_frame(buttons,dt,400,240);
            if (!serverPanel && mp_visible()) failed=!online();
            if (choice!=FRONT_WAIT) {
                pc_front_close();
                printf("\x1b[2J\x1b[H\n  Loading world...\n");
            }
            C3D_FrameEnd(0);
            if (choice==FRONT_QUIT) break;
            continue;
        }
        if (mp_object_editor() && (down&KEY_TOUCH)) {
            touchPosition pos{};
            hidTouchRead(&pos);
            const mp_key keys[]={MP_UP,MP_DOWN,MP_LEFT,MP_RIGHT,MP_DELETE,MP_ACCEPT,MP_BACK,MP_BACK};
            if (pos.py>=16 && pos.py<240) mp_keypress(keys[2*((pos.py-16)/56)+(pos.px>=160)],now);
            down=held=0;
        }
        if (mp_playing() && (down&KEY_START)) {
            mp_close();
            down=held=0;
        } else if (mp_playing() && !mp_modal() && !mp_typing() && (down&KEY_SELECT) && (held&(KEY_DLEFT|KEY_DRIGHT))) {
            if (held&KEY_DLEFT) mp_chat_toggle();
            else mp_request_capture();
            down=held=0;
        } else if (mp_playing() && (down&KEY_SELECT) && (mp_map_open() || (held&KEY_DDOWN)) && !mp_typing()) {
            mp_map_toggle();
            down=held=0;
        } else if (mp_playing() && (down&KEY_SELECT) && (mp_scores_open() || (held&KEY_DUP)) && !mp_typing()) {
            mp_scores(!mp_scores_open());
            down=held=0;
        } else if (mp_dialog_input() || (mp_playing() && !mp_modal() && (mp_typing() || (down&KEY_SELECT)))) {
            chatTouch(down);
            down=held=0;
        }
        if (ready && !paused && !mp_playing() && (held&KEY_L) && (down&KEY_START)) {
            pc_request_save();
            held=down=0;
        } else if (down & KEY_START) {
            if (!ready || mp_visible() || mp_playing())
                break;
            paused = !paused;
            held = down = 0;
        } else if (paused) {
            if (down & KEY_X)
                break;
            if (down & KEY_B)
                paused = false;
            else
                adjust(down);
            held = down = 0;
        }
        if (loading) {
            int result = 0;
            do
                result = ctr::load();
            while (!result && osGetTime() - now < 8);
            loading = result == 0;
            ready = result > 0;
            if (ready && choice==FRONT_YOLO) pc_weapon_toggle();
            if (loading && !mp_connecting()) {
                gspWaitForVBlank();
                continue;
            }
            if (loading) down=held=0;
            if (result<0 && mp_visible()) mp_close();
            previous = last = osGetTime();
            dt = 0;
        }
#ifdef CTR_BENCHMARK
        static unsigned step = 0;
        ++step;
        dt = 1.f / 30;
        held = down = 0;
        if (step > 100 && step <= 180)
            held = KEY_DRIGHT;
#endif
        if (ready && (down & KEY_SELECT)) {
            if (mp_visible() || mp_playing())
                mp_close();
            else if ((failed = !online()) == false) {
                freeCamera = false;
                mp_open(Settings);
            }
            down = 0;
        }
        if (mp_visible() || mp_modal()) {
            if (down & KEY_A)
                mp_keypress(MP_ACCEPT, now);
            else if (down & KEY_B)
                mp_keypress(MP_BACK, now);
            else if (down & KEY_Y)
                mp_keypress(MP_DELETE, now);
            else if (down & KEY_DUP)
                mp_keypress(MP_UP, now);
            else if (down & KEY_DDOWN)
                mp_keypress(MP_DOWN, now);
            else if (down & KEY_DLEFT)
                mp_keypress(MP_LEFT, now);
            else if (down & KEY_DRIGHT)
                mp_keypress(MP_RIGHT, now);
        }
        if (ready)
            mp_tick(now, &game);
        bool menu = paused || mp_visible() || mp_modal() || mp_typing();
        if (!menu && !mp_playing() && ready && (down & KEY_TOUCH)) {
            freeCamera = !freeCamera;
            if (freeCamera)
                camera = {game.x, game.z, -game.y, game.yaw, -game.pitch};
        }
        bool explore = (!ready && !loading) || freeCamera;
        const bool silence = explore || paused || mp_visible();
        if (soundPaused != silence) {
            soundPaused = silence;
            pc_sound_pause(silence);
        }
        if (!menu && explore) {
            vita::Controls c{};
            circlePosition pad{};
            hidCircleRead(&pad);
            c.strafe = pad.dx / 150.f;
            c.forward = pad.dy / 150.f;
            c.lift = int(!!(held & KEY_R)) - int(!!(held & KEY_L));
            if (held & KEY_B)
                c.held |= SA_INPUT_SECONDARY;
            c.turn = int(!!(held & KEY_DRIGHT)) - int(!!(held & KEY_DLEFT));
            c.look = int(!!(held & KEY_DUP)) - int(!!(held & KEY_DDOWN));
            camera.update(c, dt);
        } else if (ready && !menu) {
            ctr::move(held, down, dt);
        }
        mp_camera savedView;
        const bool connecting=!explore && mp_connect_view(&game,&savedView);
        mp_lens lens{game.yaw,game.pitch,0,0};
        const bool fixed=ready && !explore && !connecting && mp_render_view(&game,&savedView,&lens);
        const float yaw=lens.yaw,pitch=lens.pitch;
        auto view = explore ? camera : vita::Camera{game.x, game.z, -game.y, yaw, -pitch};
        pc_environment env{};
        if (ready || connecting)
            pc_environment_update(&game.clock, game.clock_fraction, game.x, game.y, game.z, game.view_range,
                                  &env);
        const u64 wait = svcGetSystemTick();
        ctr::begin(view, ready || connecting ? &env : nullptr, lens.halfHeight, lens.roll);
        const u64 resume = svcGetSystemTick();
        if (ready || connecting) {
            game.aspect = 400.f / 240;
            ++game.frame;
            ctr::sky(view, env);
        }
        C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
        C3D_AlphaTest(true, GPU_GREATER, 114);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
        const bool drawScene=!ready || explore || pc_process_world();
        if (world && drawScene)
            vita::drawWorld(view, ready || connecting ? env.light : nullptr, game.clock.hour,
                            ready || connecting ? game.view_range : 150);
        if (connecting) {
            if (ready) {
                mp_draw_class(env.light);
                pc_water_draw(&game);
            }
            mp_restore_view(&game,&savedView);
        } else if (ready && !explore && drawScene) {
            if (game.draw_vehicle)
                game.draw_vehicle(env.light);
            if (game.draw_peds)
                game.draw_peds(env.light);
            if (game.draw_actor)
                game.draw_actor(env.light);
            pc_water_draw(&game);
            if (game.draw_vehicle)
                pc_draw_world_blips(&game);
        }
        if (fixed) mp_restore_view(&game,&savedView);
        ctr::endFog();
        if ((ready && !explore) || connecting) pc_weather_overlay(yaw,400.f/240,1);
        if ((ready && !explore) || connecting)
            pc_hud_draw(&game, 400, 240, menu ? 0 : dt);
        mp_capture_frame(400,240);
        static mp::StreamProfile profile;
        profile.sample(mp_game::radarSession(),"sdmc:/3ds/sanopendreas/stream-profile.csv",unsigned(dt*1000000.f));
        metrics.sample(tick, wait, resume);
        C3D_FrameEnd(0);
#ifdef CTR_BENCHMARK
        if (step == 40 || step == 100 || step == 180) {
            if (auto *log = fopen("sdmc:/3ds/sanopendreas/benchmark.txt", step == 40 ? "w" : "a")) {
                fprintf(log, "%u frames=%u fps=%.2f cpu=%.2f gpu=%.2f ms\n", step, metrics.samples,
                        1000 * metrics.samples / metrics.interval, metrics.cpu / metrics.samples,
                        metrics.gpu / metrics.samples);
                fclose(log);
            }
            metrics.publish();
        }
        if (step == 180)
            break;
#endif
        if (now - last >= 1000) {
#ifndef CTR_BENCHMARK
            metrics.publish();
#endif
            fps = frames * 1000 / (now - last);
            frames = 0;
            last = now;
        }
        if (!loading && (!frames || hidKeysDown() || frames % 10 == 0))
            panel(ready, explore, fps, failed);
        ++frames;
    }
    mp_close();
    if (network) {
        socExit();
        free(network);
    }
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    if (choice==FRONT_WAIT) pc_front_close();
    ctr::closeGame();
    ctr::closeCollision();
    ctr::closeEntities();
    vita::closeWorld();
    C3D_FrameEnd(0);
    ctr::shutdown();
    gfxExit();
}
