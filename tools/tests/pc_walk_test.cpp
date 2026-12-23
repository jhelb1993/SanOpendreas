#include "game/vehicle_damage.h"
#include "platform/pc/checkpoints.h"
#include "platform/pc/script_audio.h"
#include "platform/pc/script_tasks.h"
#include "platform/pc/script_hud.h"
#include "platform/pc/preview.h"
#include "platform/pc/script_world.h"
#include "platform/pc/script_stream.h"
#include "platform/pc/mp_projection.h"
#include "platform/pc/group_commands.h"
#include "game/scm_player_rules.h"
#include "game/pursuit.h"
#include "platform/pc/pad_state.h"
#include "mem/mem.h"
#include "platform/pc/entity_view.h"
#include <algorithm>
#include "src/multiplayer/codepage.h"
#include "platform/pc/textdraw.h"
#include "platform/pc/mp_ui.h"
#include "platform/pc/online_world.h"
#include "platform/pc/fight.h"
#include "platform/pc/vehicle_pose.h"
#include "src/multiplayer/session.h"
#include "src/multiplayer/hit.h"
#include "game/animstore.h"
#include "platform/pc/jetpack.h"
extern "C" {
#include "platform/pc/gameplay.h"
#include "platform/pc/hud.h"
#include "platform/pc/frontend.h"
#include "platform/pc/assets/anim_source.h"
#include "platform/pc/game_state_bridge.h"
#include "platform/pc/platform/files.h"
}
#include "engine/input_bits.h"
#include "platform/pc/weapons.h"
#include "platform/pc/weapon_pose.h"
#include "platform/pc/heavy.h"
#include "platform/pc/ground_light.h"
#include "game/particles.h"
#include "audio/aeaudio.h"
#include "platform/pc/street.h"
#include "platform/pc/climb.h"
#include "platform/pc/multiplayer.h"
#include <unistd.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include "mp_short_rpc.h"
#include "platform/pc/car.h"
#include "platform/pc/bike_steering.h"
#include "platform/pc/tyre_effects.h"
#include "game/skidmarks.h"
#include "audio/aebankloader.h"
#include "audio/audioengine.h"
#include "audio/aesoundmanager.h"
#include "platform/pc/audio.h"
#include "platform/pc/mission_stream.h"
#include "game/scm_dialogue.h"
#include "platform/pc/audio_stream.h"
#include "platform/pc/radar.h"
#include "platform/pc/scm.h"
#include "game/scm_vm.h"
#include "game/scm_host.h"
#include "game/weather.h"
#include "game/vehicle_environment.h"
#include <initializer_list>
#include "platform/pc/road_rules.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/gait.h"
#include "platform/pc/police.h"
#include "platform/pc/police_chase.h"
#include "platform/pc/population.h"
#include "game/collision.h"
#include "game/world.h"
#include "platform/pc/custom_models.h"
#include "game/player.h"
#include "game/waterlevel.h"
#include <GL/gl.h>
#include <SDL.h>
#include "platform/pc/multiplayer_sdl.h"
#include "platform/pc/controller_sdl.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pc_world_view view;
static const char* prefix;

extern "C" int pc_prop_pose(const ipl_instance*,float*);
static ipl_instance* testBox;

static int captureWidth=640,captureHeight=360;
static void readFrame(const char* name) {
    assert(glGetError()==GL_NO_ERROR);
    if (!prefix) return;
    static unsigned char image[600*800*3];
    glReadPixels(0,0,captureWidth,captureHeight,GL_RGB,GL_UNSIGNED_BYTE,image);
    char path[4096];
    snprintf(path,sizeof path,"%s-%s.ppm",prefix,name);
    FILE* file=fopen(path,"wb");
    assert(file);
    fprintf(file,"P6\n%d %d\n255\n",captureWidth,captureHeight);
    for (int row=captureHeight-1;row>=0;--row)
        fwrite(image+row*captureWidth*3,3,captureWidth,file);
    fclose(file);
}

static void capture(const char* name,bool hud=false) {
    for (int i=0;i<36;++i) {
        pc_world_draw(&view,captureWidth,captureHeight);
        if (!view.mesh_reads) break;
    }
    if (hud) pc_hud_draw(&view,captureWidth,captureHeight,1.f/60);
    readFrame(name);
}

static void frontendTest(const char* root) {
    auto frame=[](unsigned keys=0) { return pc_front_frame(keys,.1f,640,360); };
    pc_front_open(root);
    for (int i=0;i<180;i++) {
        assert(frame()==FRONT_WAIT);
        if (i==50) readFrame("logo");
        if (i==158) readFrame("title");
    }
    readFrame("menu");
    assert(frame(FRONT_DOWN)==FRONT_WAIT);
    assert(frame(FRONT_OK)==FRONT_WAIT && mp_visible());
    if (getenv("PC_TEST_DIRECTORY")) {
        for (int i=0;i<100;i++) { SDL_Delay(20); assert(frame()==FRONT_WAIT); }
        readFrame("internet");
        assert(mp_directory_page(1) && frame()==FRONT_WAIT);
        readFrame("internet-next");
        assert(mp_directory_page(-1));
        assert(frame(FRONT_UP)==FRONT_WAIT);
        assert(frame(FRONT_OK)==FRONT_WAIT);
        mp_text("role");
        assert(frame(FRONT_OK)==FRONT_WAIT);
        readFrame("filtered");
        assert(mp_pointer(190,55,640,360,1)); // LAN tab in the 540-unit menu

        for (int i=0;i<12;i++) { SDL_Delay(10); assert(frame()==FRONT_WAIT); }
        readFrame("lan");
        assert(frame(FRONT_LEFT)==FRONT_WAIT);
    }
    readFrame("server");
    if (getenv("PC_TEST_LOCKED")) {
        auto press=[&](unsigned k) { assert(frame(k)==FRONT_WAIT); };
        press(FRONT_LEFT);
        for (int i=0;i<8;i++) { SDL_Delay(10); press(0); }
        readFrame("locked");
        press(FRONT_DOWN); press(FRONT_DOWN); press(FRONT_OK);
        mp_text("Test 42!");
        press(FRONT_OK);
        press(FRONT_DOWN); press(FRONT_OK);
        readFrame("saved");
        press(FRONT_DOWN); press(FRONT_DOWN); press(FRONT_OK);
        readFrame("favorites");
        press(FRONT_BACK); press(FRONT_DOWN); press(FRONT_OK);
        for (int i=0;i<12;i++) { SDL_Delay(10); press(0); }
        readFrame("listed");
        press(FRONT_BACK); press(FRONT_BACK);
    }
    assert(frame(FRONT_BACK)==FRONT_WAIT && !mp_visible());
    assert(frame(FRONT_UP)==FRONT_WAIT);
    assert(frame(FRONT_OK)==FRONT_WAIT);
    assert(frame(FRONT_DOWN)==FRONT_WAIT);
    readFrame("modes");
    assert(frame(FRONT_BACK)==FRONT_WAIT);
    assert(frame(FRONT_UP)==FRONT_WAIT);
    assert(frame(FRONT_OK)==FRONT_QUIT);
    pc_front_close();
    for (int mode=0;mode<2;mode++) {
        pc_front_open(root);
        assert(frame(FRONT_OK)==FRONT_WAIT);
        assert(frame(FRONT_OK)==FRONT_WAIT);
        assert(frame(FRONT_OK)==FRONT_WAIT);
        if (mode) assert(frame(FRONT_DOWN)==FRONT_WAIT);
        assert(frame(FRONT_OK)==(mode ? FRONT_YOLO : FRONT_GAME));
        pc_front_close();
    }
    if (getenv("PC_TEST_JOIN")) {
        pc_front_open(root);
        assert(frame(FRONT_OK)==FRONT_WAIT);
        assert(frame(FRONT_OK)==FRONT_WAIT);
        assert(frame(FRONT_DOWN)==FRONT_WAIT);
        assert(frame(FRONT_OK)==FRONT_WAIT && mp_visible());
        if (getenv("PC_TEST_LOCKED")) {
            assert(frame(FRONT_RIGHT)==FRONT_WAIT);
            assert(frame(FRONT_RIGHT)==FRONT_WAIT);
            readFrame("favorite-tab");
            assert(frame(FRONT_OK)==FRONT_WAIT);
        } else { assert(frame(FRONT_LEFT)==FRONT_WAIT); assert(frame(FRONT_DOWN)==FRONT_WAIT); }
        if (getenv("PC_TEST_MP_DL")) {
            for (int i=0;i<6;i++) assert(frame(FRONT_DOWN)==FRONT_WAIT);
            assert(frame(FRONT_OK)==FRONT_WAIT);
            for (int i=0;i<6;i++) assert(frame(FRONT_UP)==FRONT_WAIT);
        }
        auto choice=frame(FRONT_OK);
        for (int i=0;i<80 && choice==FRONT_WAIT;++i) {
            SDL_Delay(100);
            choice=frame();
        }
        assert(choice==FRONT_MP);
        pc_front_close();
    }
    puts("Intro, navigation, open.mp, back, quit, regular and YOLO choices OK");
}

static void hudTest() {
    auto& p=player::g;
    assert(p.health==100 && p.maxHealth==100 && p.money==0);
    int jobs=0;
    while (!pc_hud_step(&view)) assert(++jobs<=144);
    assert(jobs==144);
    view.clock.hour=9; view.clock.minute=5;
    capture("hud",true);
    auto red=[](int x) {
        unsigned char pixel[4];
        glReadPixels(x,296,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
        return pixel[0];
    };
    assert(red(600)>180);
    p.money=350; p.health=50;
    view.yaw=1.5707963f;
    view.clock.hour=23; view.clock.minute=59;
    capture("hud-turn",true);
    assert(red(600)<100 && red(530)>180);
    p.money=-123; p.maxHealth=200; p.health=0;
    capture("hud-empty",true);
    assert(red(530)<100);
    char path[]="/tmp/sanopendreas-menu-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    close(fd);
    mp_open(path); mp_keypress(MP_LEFT,1);
    assert(mp_visible());
    auto key=[](mp_key k){mp_keypress(k,1);};
    key(MP_UP); key(MP_ACCEPT); mp_text("Max_23"); key(MP_ACCEPT);
    key(MP_UP); key(MP_ACCEPT); mp_text("8123"); key(MP_ACCEPT);
    key(MP_UP); key(MP_ACCEPT); key(MP_RIGHT); key(MP_DOWN); key(MP_ACCEPT);
    capture("multiplayer",true);
    key(MP_BACK); key(MP_BACK);
    assert(!mp_visible());
    auto *settings=fopen(path,"r");
    char stored[60]{};
    assert(settings && fread(stored,1,sizeof stored-1,settings)>0);
    fclose(settings);
    assert(!strcmp(stored,"117.0.0.1\n8123\nMax_23\nCP 1252\n"));
    mp_open(path); mp_keypress(MP_LEFT,1);
    key(MP_UP); key(MP_ACCEPT); mp_text("cancel"); key(MP_BACK);
    mp_close();
    settings=fopen(path,"r");
    assert(settings && fread(stored,1,sizeof stored-1,settings)>0);
    fclose(settings);
    assert(!strcmp(stored,"117.0.0.1\n8123\nMax_23\nCP 1252\n"));
    auto savedPassword=[&]() {
        FILE* in=fopen(path,"r");
        char data[256]{};
        assert(in && fread(data,1,sizeof data-1,in)>0);
        fclose(in);
        return strstr(data,"Example 42!")!=nullptr;
    };
    mp_open(path); mp_keypress(MP_LEFT,1);
    key(MP_DOWN); key(MP_DOWN); key(MP_ACCEPT);
    mp_text("Example 42!"); key(MP_ACCEPT);
    key(MP_DOWN);
    assert(!savedPassword());
    key(MP_ACCEPT);
    assert(savedPassword());
    key(MP_ACCEPT);
    assert(!savedPassword());
    key(MP_ACCEPT);
    assert(savedPassword());
    mp_close();
    mp_open(path); mp_keypress(MP_LEFT,1);
    for (int i=0;i<4;i++) key(MP_DOWN);
    key(MP_ACCEPT);
    assert(!savedPassword());
    mp_close();
    // The final editor row is the global receive policy. Reopen the
    // menu between toggles to check that the saved choice is restored.
    for (bool required:{true,false}) {
        mp_open(path); key(MP_LEFT);
        for (int i=0;i<4;i++) key(MP_UP);
        key(MP_ACCEPT);
        if (required) capture("omp-required",true);
        mp_close();
        FILE* in=fopen(path,"r");
        char data[256]{};
        assert(in && fread(data,1,sizeof data-1,in)>0);
        fclose(in);
        assert((strstr(data,"OMP_REQUIRED")!=nullptr)==required);
    }
    unlink(path);
    puts("Favorite password opt-in, disable and removal OK");
    puts("Required open.mp receive mode saved and disabled via browser OK");
    pc_hud_close();
    puts("HUD loading, drawing and health changes OK");
}

static void impactComparison() {
    using namespace pc_car;
    using namespace vehicle_damage;
    assert(healthLoss(25,1500,1,false,false,false)==0);
    auto loss=[](bool occupied,bool playerSource,bool strong,int model=492,int source=492) {
        return int(lroundf(healthLoss(225,1500,1,occupied,playerSource,strong,model,source)));
    };
    assert(loss(true,false,false)==60 && loss(true,false,true)==20);
    assert(loss(false,false,false)==30 && loss(false,false,true)==10);
    assert(loss(false,true,false)==80 && loss(false,true,true)==10);
    assert(loss(false,true,false,428)==560 && loss(false,false,false,428)==30);
    assert(loss(false,false,false,564)==900 && loss(false,true,false,492,432)==1200);
    assert(component(15,Part::Panel)==0 && component(15,Part::Door)>150);
    assert(component(25,Part::Glass)==0 && component(26,Part::Glass)>150);
    auto& a=cars[0];
    auto& b=cars[1];
    const auto beforeA=a,beforeB=b;
    for (int speed:{2,12,21}) {
        a={};
        a.exists=true;
        a.type=onlineType(492);
        assert(modelFor(a.type).ide.id==492);
        a.x=780; a.y=-2220; a.z=50; a.heading=1.5707963f;
        b=a; b.x-=5; a.speed=speed;
        Car coast=a;
        for (int tick=0;tick<60;tick++) applyAirResistance(coast);
        assert(coast.speed>0 && coast.speed<speed);
        fprintf(stderr,"Greenwood %d m/s drag-only after 1 s %.4f\n",speed,coast.speed);
        assert(contact(a,a));
        assert(fabsf(a.speed+b.speed-speed)<.001f);
        assert((a.health<1000)==(speed>3) && a.health==b.health);
        assert(speed<=3 || ((a.damaged&Front) && (b.damaged&Rear)));
        fprintf(stderr,"Greenwood %d m/s -> %.4f %.4f HP %d %d panels %u %u\n",
                speed,a.speed,b.speed,int(a.health),int(b.health),a.damaged,b.damaged);
    }
    a=beforeA; b=beforeB;
}

static void roadTest() {
    impactComparison();
    using namespace pc_car;
    Junction light{};
    assert(light.limit(0,true,true,36)==0 && light.waiting);
    assert(light.limit(720,true,true,36)>8 && light.committed);
    assert(light.limit(0,true,true,25)>8);
    light={};
    assert(light.limit(600,false,true,144)<6 && light.waiting);
    assert(light.limit(600,false,true,49)==0 && light.waiting);
    assert(light.limit(599,false,true,49)>6 && light.committed);
    assert(light.limit(600,false,true,49)>6 && !light.waiting);
    light={};
    assert(light.limit(0,true,false,100)>8 && !light.committed);

    assert(light.limit(0,true,false,36,true)==0 && light.waiting);
    assert(light.limit(0,true,false,36,false)>8 && light.committed);
    assert(light.limit(0,true,false,25,true)>8 && !light.waiting);
    for (int style=0;style<=6;++style)
        assert(obeySignals(style)==(style==0 || style==1 || style==5 || style==6));

    // Straight northbound road with a stationary obstacle and an oncoming car.
    auto& a=cars[0];
    auto& b=cars[1];
    auto& other=cars[2];
    auto original=a;
    veh::TrafficRoute route{};
    peddata::PathNode start{},end{};
    end.y=800;
    assert(route.segment(start,end));
    a.x=1.35f; a.y=0; a.heading=0; a.speed=7;
    b=a; b.y=12; b.speed=0;
    other=a; other.x=-1.35f; other.y=32; other.heading=3.14159265f;
    Passing pass{};
    assert(pass.steer(a,route,10000,false,1)==0);
    other={};
    assert(pass.steer(a,route,10000,true,1)==0);
    assert(pass.steer(a,route,400,false,1)==0);
    assert(pass.steer(a,route,10000,false,1)<0 && pass.target==2);
    a.x-=3; a.y=13;
    assert(pass.steer(a,route,7569,false,1)<0);
    a.y=21;
    assert(pass.steer(a,route,6241,false,1)==0);
    a.x+=3;
    assert(pass.steer(a,route,6241,false,1)==0 && !pass.target);
    a.y=0; b.speed=2;
    assert(pass.steer(a,route,10000,false,1)<0);

    // Glancing impact transfers lateral momentum and spins both cars.
    // A lower-index car behind us is separating and must not mask this hit.
    for (int sign:{-1,1}) {
        a=original;
        b=other=a;
        b.x+=5;
        other.x-=5;
        a.speed=14;
        a.lateral=sign*7;
        assert(contact(a,a) && !b.coast && other.coast);
        assert(sign*other.lateral>.1f && sign*a.lateral>sign*other.lateral);
        assert(fabsf(a.lateral+other.lateral-sign*7)<.001f);
        assert(fabsf(a.speed+other.speed-14)<.001f);
        assert(fabsf(a.yawRate)>.1f && fabsf(other.yawRate)>.1f);
        float energy=magnitude(a)*magnitude(a)+magnitude(other)*magnitude(other);
        const auto& h=modelFor(a.type).handling;
        for (const Car* car:{&a,&other})
            energy+=car->vertical*car->vertical+(h.turn_mass/h.mass)*
                (car->yawRate*car->yawRate+car->rollRate*car->rollRate+car->pitchRate*car->pitchRate);
        assert(energy<14*14+7*7);
    }
    // Two approaching cars on opposite sides must both receive impulses
    // in the same contact pass. No second broad-phase query is required.
    a=original;
    a.speed=a.lateral=a.vertical=0;
    a.yawRate=a.pitchRate=a.rollRate=0;
    b=other=a;
    b.x+=5;
    other.x-=5;
    b.speed=12;
    other.speed=-12;
    assert(contact(a,a));
    assert(b.coast && other.coast && b.health<1000 && other.health<1000);
    assert(fabsf(a.speed+b.speed+other.speed)<.002f);
    // The default road and hard car-body groups use different entries
    // in the original surface.dat matrix.
    assert(fabsf(bodyFriction(63)-.25f)<.001f && bodyFriction(0)>bodyFriction(63));
    other={};

    // A fast chassis can cross the other vehicle entirely between its
    // start and end poses. The specialized vehicle sweep must see it.
    a=original;
    a.heading=1.5707963f;
    a.x=780; a.y=-2220; a.z=50;
    a.speed=120;
    a.lateral=a.vertical=a.pitchRate=a.rollRate=a.yawRate=0;
    b=a;
    b.x-=12;
    b.speed=0;
    Car sweepStart=a, sweepEnd=a;
    sweepEnd.x-=24;
    assert(!overlaps(sweepStart,a) && !overlaps(sweepEnd,a));
    assert(!sweepContact(sweepStart,sweepEnd,a,.1f) && b.health==1000);
    assert(sweepContact(sweepStart,sweepEnd,a) && b.health<1000 && b.coast);
    a=sweepStart; b.health=1000; a.noCollision=true;
    assert(!sweepContact(sweepStart,sweepEnd,a) && b.health==1000);
    a=original; b={};

    // A low-speed slide along a bumper must still move during the tick
    // in which the impact is resolved, even with a single substep.
    a=original; b=a; b.x-=6;
    while (b.x<a.x && !overlaps(a,a)) b.x+=.01f;
    b.x-=.05f;
    assert(!overlaps(a,a));
    a.speed=7; a.lateral=6; a.coast=70;
    coastStep(a);
    fprintf(stderr,"slide coast %u dx %.4f dy %.4f speed %.3f lat %.3f yaw %.3f b %.3f\n",b.coast,a.x-original.x,a.y-original.y,a.speed,a.lateral,a.yawRate,b.speed);
    assert(b.coast && a.y>original.y+.05f);
    // Crossing above another car clears the roof. Landing transfers a
    // vertical impulse to the lower car before the hubs reach the road.
    a=original; b=a;
    a.z+=3;
    a.vertical=-6;
    assert(!overlaps(a,a));
    while (a.z>b.z && !overlaps(a,a)) a.z-=.025f;
    assert(a.z>b.z+.75f && contact(a,a));
    assert(a.supported && b.vertical<0 && fabsf(a.vertical+b.vertical+6)<.001f);
    assert(a.health<1000 && b.health<1000 && !((a.damaged|b.damaged)&(Front|Rear)));
    a=original; b=a; b.x-=5; a.speed=2;
    assert(contact(a,a) && !a.damaged && !b.damaged);
    a.speed=21;
    const float incoming=a.speed+b.speed;
    assert(contact(a,a) && a.health<1000 && b.health<1000);
    assert((a.damaged&Front) && (b.damaged&Rear));
    assert(fabsf(a.speed+b.speed-incoming)<.001f);
    assert(a.speed>0 && b.speed>a.speed && b.speed-a.speed<1.1f);
    float startX=b.x;
    coastStep(b);
    assert(b.x<startX);
    updateScript(17);
    auto status=pc_vehicle_state();
    assert(status.health==a.health && fabsf(status.velocity[0]-vx(a))<.001f);
    b={};
    view.x=a.x-6; view.y=a.y-2; view.z=a.z+1.6f;
    view.yaw=1.24f; view.pitch=.23f;
    capture("damage");
    repair(a);
    assert(a.health==1000 && !a.damaged);
    capture("repaired");
    b=original; b.heading=0; b.x-=3.5f;
    a.speed=14;
    assert(contact(a,a) && (b.damaged&(RightFront|RightRear)));
    assert(b.lateral< -3 && b.coast);
    a=original; b=a; b.x-=5; b.heading+=3.14159265f;
    a.speed=b.speed=12;
    assert(contact(a,a));
    fprintf(stderr,"Head-on at 12 m/s each: %.3f %.3f m/s\n",a.speed,b.speed);
    assert(a.speed<0 && b.speed<0 && a.speed>-.7f && b.speed>-.7f);
    a=original; b=a; b.x-=5; a.occupied=true; a.speed=26;
    assert(contact(a,a) && b.health<a.health && a.health<1000 && b.playerDamage);
    assert((a.damaged&(Front|Hood|Glass))==(Front|Hood|Glass));
    b={}; a=original;

    // Repeated longitudinal impacts strike both the bonnet and boot.
    // Reset the approach velocities, preserving the actual damage state.
    auto crash=[&]() {
        a.speed=25; b.speed=-25;
        for (Car* car:{&a,&b}) {
            car->yawRate=car->pitchRate=car->rollRate=car->lateral=car->vertical=0;
        }
        assert(contact(a,a));
    };
    b=a; b.x-=5;
    crash();
    assert((a.damaged&Hood) && (b.damaged&Trunk) && !a.freeDoors && !b.freeDoors);
    crash();
    assert((a.missing&Front) && (b.missing&Rear));
    assert((a.freeDoors&1) && (b.freeDoors&2) && a.doors[0]>0 && b.doors[1]>0);
    a.speed=b.speed=0;
    for (int i=0;i<60;i++) stepDamageVisuals();
    assert(!a.doors[0] && !b.doors[1] && (a.freeDoors&1) && (b.freeDoors&2));
    for (int i=0;i<256 && (!(a.missing&Hood) || !(b.missing&Trunk));i++) crash();
    assert((a.missing&Hood) && (b.missing&Trunk) && !a.freeDoors && !b.freeDoors);
    repair(a); repair(b);
    assert(!a.missing && !b.missing && !a.damaged && !b.damaged);
    b={}; a=original;

    // Look directly at a signal in the original exterior map.
    bool found=false;
    for (size_t i=0;i<view.world.instance_count;i++) {
        const auto& in=view.world.instances[i];
        if (in.area || in.model!=1351) continue;
        const auto* t=in.transform;
        double m[9];
        ipl_rotation(t[3],t[4],t[5],t[6],m);
        view.x=t[0]-5*m[3]; view.y=t[1]-5*m[4]; view.z=t[2]+2.7f;
        view.yaw=atan2f(m[3],m[4]); view.pitch=0;
        auto lamp=[](bool red) {
            unsigned char pixels[48*48][4];
            glReadPixels(296,156,48,48,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
            int count=0;
            for (const auto& rgb:pixels) {
                int diff=int(rgb[0])-rgb[1];
                if (red ? diff>120 : diff< -120) ++count;
            }
            return count;
        };
        bool east=fabs(m[1])>fabs(m[0]);
        capture("signal");
        assert(lamp(east)>20);
        for (int j=0;j<730;j++) trafficStep(view.low_end);
        capture("signal-change");
        assert(lamp(!east)>20);
        found=true;
        break;
    }
    assert(found);
    pc_vehicle_close(&view);
    puts("Junction phases, passing, vehicle contact, panel damage and repair OK");
}

// Use the desktop host with a small SCM program in place of PCDRIVE.
// No mission scripts or external fixtures are required.
static void testScmPlayerCommands() {
    struct Probe final : scm::Host {
        int calls=0;
        void addMoney(int) override { ++calls; }
        int getMoney() override { ++calls; return 0; }
        void setWanted(int,bool) override { ++calls; }
        void giveCharWeapon(int,int,int) override { ++calls; }
        void setCharWeapon(int,int) override { ++calls; }
    } probe;
    scm::Vm vm;
    constexpr uint8_t I=scm::PARAM_INT8;
    auto check=[&](std::initializer_list<uint8_t> bytes) {
        assert(vm.openBuffer(bytes.begin(),bytes.size(),128));
        vm.setHost(&probe);
        const int tid=vm.startThread(0,0,"TRUNC");
        assert(tid>=0);
        vm.update(0);
        assert(vm.thread(tid)->faulted && !probe.calls);
        vm.shutdown();
    };
    check({0x09,1,I,1,I});
    check({0x0b,1,I});
    check({0x0d,1,I,1,I});
    check({0x0e,1,I,1,I});
    check({0x10,1,I});
    check({0xb2,1,I,2,I,22,I});
    check({0xb9,1,I,2,I});
}

// Measure the path in the starting frame. A correct steering sign alone
// does not guarantee that the vehicle actually moves to the intended side.
static void checkTurn(const pc_car::Car& start,const pc_car::Car& end,int sign,int model) {
    const float left=-(end.x-start.x)*cosf(start.heading)-(end.y-start.y)*sinf(start.heading);
    const float yaw=remainderf(end.heading-start.heading,6.2831853f);
    fprintf(stderr,"Steering %d %s: heading %.2f deg, left %.3f m after 20 ticks at initial 7 m/s\n",
            model,sign>0 ? "left" : "right",yaw*57.29578f,left);
    assert(sign*yaw>0 && sign*left>0 && sign*end.yawRate>0);
}

static void rulesTest() {
    testScmPlayerCommands();
    {
        using namespace scm::player_rules;
        assert(moneyAfter(1,INT32_MAX)==99999999 && moneyAfter(-1,INT32_MIN)==-9999999);
        assert(moneyAfter(10,-12)==-2);
        assert(points(10.9f)==10 && points(NAN)==0 && points(INFINITY)==INT32_MAX && points(-INFINITY)==INT32_MIN);
        struct { float health,maxHealth,armour,maxArmour; } state{5,100,5,50};
        increaseLimit(state,false,10);
        assert(state.health==110 && state.maxHealth==110 && state.armour==5);
        increaseLimit(state,true,-60);
        increaseLimit(state,false,-200);
        assert(state.armour==0 && state.maxArmour==0 && state.health==1 && state.maxHealth==1);
        assert(!applyWanted(3,2,true) && !applyWanted(3,3,true) && applyWanted(3,4,true) && applyWanted(3,0,false));
        scm::Inventory inv{};
        inv.give(22,8);
        assert(selectWeapon(inv,22) && !selectWeapon(inv,23) && inv.selected==22);
        assert(selectWeapon(inv,0) && !inv.selected);
    }
    using namespace pc_car;
    auto& vm=pc_scm::runtime();
    assert(weather::g.region==weather::findRegion(player::g.x,player::g.y));
    auto& p=player::g;
    if (getenv("PC_TEST_FIST_CAR")) {
        assert(audio::enabled() && aebank::sample(aebank::find(39,65,false)));
        auto& c=current();
        assert(c.exists && !c.occupied && p.weaponType==0);
        p.x=c.x+1.25f*cosf(c.heading);
        p.y=c.y+1.25f*sinf(c.heading);
        p.z=c.z-.75f;
        float heading=c.heading+1.5707963f;
        pc_audio::update(view,0);
        int voices=aesound::playing(-1,aesound::OWNER_VEHICLE);
        pc_ped::strike(heading+3.14159265f,8);
        assert(c.health==1000 && !c.damaged && aesound::playing(-1,aesound::OWNER_VEHICLE)==voices);
        c.rules|=scm::EntityRules::Melee;
        pc_ped::strike(heading,8);
        assert(c.health==1000 && !c.damaged);
        assert(aesound::playing(-1,aesound::OWNER_VEHICLE)==voices+1);
        auto started=aesound::stats().started;
        pc_audio::update(view,0);
        assert(aesound::stats().started>started);
        c.rules&=~scm::EntityRules::Melee;
        for (int i=0;i<3;i++) pc_ped::strike(heading,8);
        assert(c.health==988 && (c.damaged&RightFront) && c.dent(RightFront)==3);
        assert(!c.burst && !c.missing && c.playerDamage);
        repair(c);
        assert(c.health==1000 && !c.damaged && !c.dent(RightFront));
        for (int i=0;i<12;i++) {
            float from[]={c.x+4*cosf(c.heading),c.y+4*sinf(c.heading),c.z+.02f*i};
            float to[]={c.x,c.y,c.z+.02f*i};
            bulletMark(c,from,to);
        }
        assert(c.scars.count==8 && c.scars.sparkUntil>effectTime());
        for (int i=0;i<10;i++) {
            float from[]={c.x+4*cosf(c.heading),c.y+4*sinf(c.heading),c.z+.3f+.05f*i};
            float to[]={c.x,c.y,from[2]};
            bulletMark(c,from,to);
        }
        assert(c.scars.windows);
        repair(c);
        assert(!c.scars.count && !c.scars.windows);
        puts("Fists: miss, metal impact audio, proof flag, door dent and repair OK");
        return;
    }
    if (getenv("PC_TEST_CAR_FIRE")) {
        while (!pc_peds_step(&view)) {}
        auto& c=current();
        assert(selected==0 && c.exists && !c.occupied);
        c.health=249;
        for (int i=0;i<299;++i) stepDamage();
        repair(c);
        stepDamage();
        assert(c.health==1000 && !c.wreckTicks && !c.burnTicks);
        int h=pc_ped::createScript(4,-1,c.x,c.y,c.z);
        assert(h>1);
        pc_ped::board(h,1,0);
        assert(pc_ped::occupant(1,0)==h);
        p.health=p.armour=100;
        c.occupied=true;
        p.x=c.x; p.y=c.y; p.z=c.z;
        cars[1]=c;
        cars[1].occupied=false;
        cars[1].x+=3;
        cars[1].y+=.5f;
        vm.damage.record(scm::Parent::Car,1,scm::Parent::Char,h);
        c.playerDamage=false;
        c.health=1;
        for (int i=0;i<299;++i) stepDamage();
        assert(c.health && p.health==100 && pc_ped::lookup(h)->health);
        stepDamage();
        assert(!c.health && c.wreckTicks && cars[1].health>0 && cars[1].health<250);
        assert(cars[1].burnTicks==0);
        assert(vm.damage.matches(scm::Parent::Car,2,scm::Parent::Char,h));
        assert(fabsf(cars[1].rollRate)+fabsf(cars[1].pitchRate)+fabsf(cars[1].yawRate)>.001f);
        assert(vm.effects.explosions[0].life && vm.effects.explosions[0].type==4);
        explode(c);
        assert(!vm.effects.explosions[1].life);
        updateScript(17);
        assert(!p.health && !p.armour && !pc_ped::lookup(h)->health);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("Vehicle fire, repair, seated driver and passenger, blast and secondary fire OK");
        return;
    }
    if (getenv("PC_TEST_PARA")) {
        const auto original=p;
        const auto saved=current();
        for (int id:{487,593}) {
            int models[Capacity]={id};
            for (int n=0;n<160 && modelFor(onlineType(id)).ide.id!=id;n++)
                streamOnline(view.world,models,0);
            auto& c=current();
            c.type=onlineType(id);
            assert(modelFor(c.type).ide.id==id);
            c.occupied=true;
            c.z=90;
            c.speed=18;
            scriptLeave();
            updateScript(16);
            assert(!c.occupied && player::inAir() && pc_weapons::inventory(1)->has(46));
            pc_weapons::inventory(1)->remove(46);
            c=saved;
        }
        clearOnlineModels();
        p=original;
        pc_walk_resume(p.x,p.y,p.z);
        puts("Helicopter and plane bailout OK");
    }
    if (getenv("PC_TEST_JET")) {
        const auto original=p;
        p.heading=0;
        pc_jetpack::dropPickup();
        p.y-=1.6f;
        updateScript(16);
        assert(!pc_jetpack::active());
        for (int i=0;i<60;i++) updateScript(16);
        assert(pc_jetpack::active());
        vm.endJetpack();
        p=original;
    }
    uint8_t code[512]{};
    assert(vm.openBuffer(code,sizeof code,128));
    constexpr uint8_t I=scm::PARAM_INT8,S=scm::PARAM_INT16,G=scm::PARAM_GLOBAL_VAR,F=scm::PARAM_FLOAT;
    auto run=[&](std::initializer_list<uint8_t> commands,std::initializer_list<uint8_t> prefix={}) {
        const auto size=prefix.size()+commands.size();
        assert(size+2<=sizeof code);
        if (prefix.size()) memcpy(code,prefix.begin(),prefix.size());
        memcpy(code+prefix.size(),commands.begin(),commands.size());
        code[size]=0x4e;
        code[size+1]=0;
        int id=vm.startThread(0,0,"PCRULES");
        assert(id>=0);
        vm.update(0);
        assert(!vm.thread(id)->faulted && !vm.thread(id)->active);
        return vm.thread(id)->condResult;
    };
    {
        const int saved=p.money;
        p.money=99999998;
        run({0x09,1,I,0,I,5,0x0b,1,I,0,G,0,0});
        assert(vm.globalInt(0)==99999999 && p.money==99999999);
        p.money=saved;
        vm.setGlobalInt(0,0);
    }
    if (getenv("PC_TEST_HOST_PORT")) {
        while (!pc_peds_step(&view)) {}
        auto exec=[&](std::initializer_list<uint8_t> op,std::initializer_list<uint8_t> prefix={}) {
            const auto before=vm.stats().stubbedOpcodes;
            const bool result=run(op,prefix);
            assert(vm.stats().stubbedOpcodes==before);
            printf("HOST %04X\n",op.begin()[0]+256*op.begin()[1]);
            return result;
        };
        auto out=[&]{return vm.globalInt(0);};
        {
            exec({0xfd,3,I,0,I,2});
            assert(mp_game::steeringInput(1,false)==0 && mp_game::steeringInput(-1,false)==0);
            assert(mp_game::steeringInput(.25f,false)==1);
            exec({0xfd,3,I,0,I,1});
            assert(mp_game::steeringInput(0,false)==.25f);
            exec({0xfd,3,I,0,I,100});
            assert(vm.presentation().steering.delay==9);
            assert(mp_game::steeringInput(1,true)==0);
            for (int i=0;i<9;i++) assert(mp_game::steeringInput(.5f,false)==0);
            assert(mp_game::steeringInput(0,false)==.5f);
            exec({0xfd,3,I,0,I,0});
            assert(mp_game::steeringInput(.33f,false)==.33f);
            exec({0x2c,5,I,0,S,44,1});
            assert(vm.presentation().drunk==255);
            exec({0x2c,5,I,0,I,0});
            assert(!vm.presentation().drunk);
        }
        {
            // 098A overrides only mission actors. Zero restores normal hearing.
            const int h=pc_ped::createScript(4,-1,p.x,p.y+16,p.z);
            assert(h);
            auto& listener=*pc_ped::scriptActor(h);
            auto heard=[&] {
                listener.event={};
                pc_street::gunshot(1,22,p.x,p.y,p.z+1);
                return listener.event.current(0)==15;
            };
            assert(!heard());
            vm.setGlobalFloat(32,16);
            exec({0x8a,9,G,32,0});
            assert(heard());
            vm.setGlobalFloat(32,0);
            exec({0x8a,9,G,32,0});
            assert(!heard());
            listener.y=p.y+15;
            assert(heard());
            pc_ped::removeScript(h,false);
        }
        {
            // Use stock coordinates, exercise reversed bounds and isolate one tag.
            vm.setGlobalFloat(32,2046);
            vm.setGlobalFloat(36,-1636);
            vm.setGlobalFloat(40,14);
            exec({0xa6,7,G,32,0,G,36,0,G,40,0,G,44,0,G,48,0,G,52,0});
            assert(vm.globalFloat(44)==2046.375f && vm.globalFloat(48)==-1635.875f && vm.globalFloat(52)==13.625f);
            vm.setGlobalFloat(40,2047);
            vm.setGlobalFloat(56,-1635);
            auto status=[&](uint8_t value) {
                exec({3,7,G,40,0,G,56,0,G,32,0,G,36,0,I,value});
            };
            auto check=[&](int count) {
                exec({2,7,G,32,0,G,36,0,G,40,0,G,56,0,G,0,0});
                assert(out()==count*100);
                exec({0xe1,8,G,0,0});
                assert(out()==count);
            };
            status(1);
            check(1);
            status(0);
            check(0);
            const float origin[]={2044.375f,-1635.875f,13.625f};
            const float direction[]={1,0,0},away[]={-1,0,0};
            assert(!vm.sprayTag(origin,away,4) && !vm.sprayTag(origin,direction,1));
            for (int i=1;i<=28;i++) assert(vm.sprayTag(origin,direction,2)==8*i*100/229);
            auto tags=vm.tags();
            int index=0;
            while (index<100 && tags.alpha[index]!=224) ++index;
            assert(index<100);
            tags.alpha[index]=229;
            vm.restoreTags(tags);
            check(1);
            tags.alpha[index]=228;
            vm.restoreTags(tags);
            check(0);
            tags.alpha[index]=224;
            vm.restoreTags(tags);
            check(0);
            assert(vm.sprayTag(origin,direction,2)==100);
            assert(vm.tags().alpha[index]==232);
            const auto& text=vm.missionHud().small;
            assert(!strcmp(text.key,"TAG_ONE") && text.remaining==5000);
            assert(text.count==2 && text.numbers[0]==1 && text.numbers[1]==100);
            for (int i=0;i<5;i++) assert(vm.sprayTag(origin,direction,2)==100);
            assert(vm.tags().alpha[index]==255);
            check(1);
            status(0);
            check(0);
        }
        {
            vm.setGlobalFloat(32,p.x);
            vm.setGlobalFloat(36,p.y);
            vm.setGlobalFloat(40,p.z);
            auto distance=[&] { return hypotf(hypotf(vm.globalFloat(0)-p.x,vm.globalFloat(4)-p.y),
                                             vm.globalFloat(8)-p.z); };
            assert(exec({0xc1,2,G,32,0,G,36,0,G,40,0,G,0,0,G,4,0,G,8,0}));
            const float first=distance();
            assert(first<160);
            assert(exec({0xd3,3,G,32,0,G,36,0,G,40,0,G,0,0,G,4,0,G,8,0,G,12,0}));
            assert(distance()==first && vm.globalFloat(12)>=0 && vm.globalFloat(12)<360);
            assert(exec({0xd3,4,G,32,0,G,36,0,G,40,0,I,2,G,0,0,G,4,0,G,8,0}));
            const float second=distance();
            assert(second>=first && second<160);
            assert(exec({0xf8,6,G,32,0,G,36,0,G,40,0,I,2,G,0,0,G,4,0,G,8,0,G,12,0}));
            assert(distance()==second && vm.globalFloat(12)>=0 && vm.globalFloat(12)<360);
            vm.setGlobalFloat(32,10000);
            assert(!exec({0xc1,2,G,32,0,G,36,0,G,40,0,G,0,0,G,4,0,G,8,0}));
            assert(!out() && !vm.globalInt(4) && !vm.globalInt(8));
        }
        {
            while (!pc_hud_step(&view)) {}
            run({0xd8,3});
            assert(vm.saveMenuRequested() && !run({0xd9,3}));
            pc_actions idle{};
            pc_play_move(&view,&idle,0,0,0,.016f);
            assert(checkpoints::active() && vm.saveMenuRequested());
            pc_hud_draw(&view,640,360,0);
            assert(!vm.saveMenuRequested() && run({0xd9,3}));
            pc_sample_pad(SA_INPUT_SECONDARY,0,0,0,0,0);
            pc_play_move(&view,&idle,0,0,0,.016f);
            pc_sample_pad(0,0,0,0,0,0);
            assert(!checkpoints::active() && run({0xfa,9}) && !run({0xfa,9}));
        }
        {
            // 0330 bypasses exhaustion without refilling the normal reserve.
            const auto saved=p;
            const float yaw=view.yaw,pitch=view.pitch;
            auto stamina=[&](float value) {
                vm.setGlobalFloat(48,value);
                run({0x2a,6,I,22,G,48,0});
                player::refillSprint();
                assert(p.fitness.stamina==value && p.sprint==100);
            };
            auto unlimited=[&](bool on) { exec({0x30,3,I,0,I,uint8_t(on)}); };
            auto step=[&](int frames,bool moving=true,bool sprint=true) {
                pc_actions keys{};
                keys.sprint=sprint;
                while (frames--) {
                    // Alternate around the spawn so we stay on the same road.
                    keys.world_y=moving ? (p.y>saved.y ? -1.f : 1.f) : 0.f;
                    pc_walk_move(&view,&keys,0,0,1.f/60);
                }
            };
            pc_walk_resume(saved.x,saved.y,saved.z);
            stamina(100);
            exec({0x30,3,I,1,I,1});
            assert(!vm.rules().controls.neverTired);
            step(240);
            assert(fabsf(p.sprint-50)<.01f && pc_actor_motion()==PC_SPRINT);
            unlimited(true);
            step(500);
            assert(fabsf(p.sprint-50)<.01f && pc_actor_motion()==PC_SPRINT);
            unlimited(false);
            step(240);
            assert(p.sprint==0 && p.fitness.ticks[player::Fitness::Sprint]==980);
            step(1);
            assert(pc_actor_motion()==PC_RUN && p.sprint>0 && p.sprint<.04f);
            const float reserve=p.sprint;
            unlimited(true);
            step(2);
            assert(pc_actor_motion()==PC_SPRINT && p.sprint==reserve);
            run({0xaf,6,I,0,I,1});
            step(1);
            assert(pc_actor_motion()==PC_RUN && p.sprint>reserve);
            run({0xaf,6,I,0,I,0});
            unlimited(false);
            step(380,false);
            assert(p.sprint<40 && pc_actor_motion()==PC_IDLE);
            step(1);
            assert(pc_actor_motion()==PC_RUN);
            step(5,false);
            assert(p.sprint>40);
            step(1);
            assert(pc_actor_motion()==PC_SPRINT);
            stamina(0);
            step(300);
            assert(p.sprint==0);
            step(1);
            assert(pc_actor_motion()==PC_RUN);
            pc_walk_resume(saved.x,saved.y,saved.z);
            view.yaw=yaw;
            view.pitch=pitch;
            p=saved;
            player::refillSprint();
        }
        {
            const int lang=pc_game_language(),captions=pc_game_subtitles();
            pc_game_set_text_options(0,1);
            exec({0xfb,9,G,0,0});
            assert(!out() && !exec({0x0c,4}) && exec({0xc8,9}));
            pc_game_set_text_options(2,0);
            assert(exec({0x0f,10}) && !exec({0x0f,10}));
            assert(exec({0x0c,4}) && !exec({0xc8,9}));
            exec({0xfb,9,G,0,0});
            assert(out()==2);
            pc_game_set_text_options(lang,captions);
            exec({0xfb,9,G,0,0});
            pc_game_viewport(800,600);
            assert(!exec({0x2b,10}));
            pc_game_viewport(1280,720);
            assert(exec({0x2b,10}));
        }
        auto stat=[&](uint8_t id) {
            run({0x52,6,S,id,0,G,0,0});
            return out();
        };
        vm.setGlobalFloat(32,p.x);
        vm.setGlobalFloat(36,p.y);
        vm.setGlobalFloat(40,p.z);
        vm.setGlobalFloat(44,2.5f);
        exec({0x53,0,I,0,G,32,0,G,36,0,G,40,0,G,0,0});
        assert(out()==0 && exec({0x56,2,I,0}) && !exec({0x56,2,I,1}));
        p.money=15;
        exec({9,1,I,0,I,5});
        assert(exec({10,1,I,0,I,19}) && !exec({10,1,I,0,I,20}));
        exec({11,1,I,0,G,0,0});
        assert(out()==20);
        const float health=p.maxHealth,armour=p.maxArmour;
        exec({0x5e,5,I,0,I,10});
        exec({0x5f,5,I,0,I,5});
        exec({0x45,9,I,0,G,0,0});
        assert(p.health==health+10 && p.maxHealth==p.health && p.armour==armour+5 && out()==int(p.armour));

        exec({0x17,3});
        assert(stat(146)==1);
        const int passes=stat(147);
        exec({0x18,3,9,'T','E','S','T','_','0','0','1'});
        assert(!strcmp(vm.lastMission(),"TEST_001") && stat(147)==passes+1);
        exec({0x0d,3,I,20});
        exec({0x0c,3,I,5});
        exec({0x8c,5,G,0,0});
        assert(vm.globalFloat(0)==25);
        exec({0x0c,3,I,40});
        exec({0x8c,5,G,0,0});
        assert(vm.globalFloat(0)==100);
        exec({0x2e,4,I,48,I,12});
        exec({0x2e,4,I,48,I,20});
        exec({0x53,6,I,48,G,0,0});
        assert(vm.globalFloat(0)==12);
        exec({0x82,5,S,45,1,I,3});
        exec({0x82,5,S,45,1,I,4});
        run({0x52,6,S,45,1,G,0,0});
        assert(out()==3);
        exec({0x98,9,I,4});
        assert(stat(224)==4 && vm.missionHud().statId==224);
        exec({0x23,6,S,200,0,I,10});
        assert(stat(200)==10);
        exec({0x25,6,S,200,0,I,4});
        assert(stat(200)==6 && vm.missionHud().change==-4);
        exec({0x10,10,S,200,0,I,1});
        assert(stat(200)==7 && vm.missionHud().change==-4);
        exec({0x27,6,S,200,0,I,11});
        exec({0x27,6,S,200,0,I,2});
        assert(stat(200)==11);
        auto readFloat=[&] {
            exec({0x53,6,I,17,G,0,0});
            return vm.globalFloat(0);
        };
        exec({0x2a,6,I,17,G,44,0});
        assert(readFloat()==2.5f);
        exec({0x24,6,I,17,G,44,0});
        assert(readFloat()==5);
        exec({0x26,6,I,17,G,44,0});
        assert(readFloat()==2.5f && vm.missionHud().change==-2.5f);
        exec({0x1f,10,I,17,G,44,0});
        assert(readFloat()==5 && vm.missionHud().change==-2.5f);
        vm.setGlobalFloat(48,8);
        exec({0x28,6,I,17,G,48,0});
        exec({0x28,6,I,17,G,44,0});
        assert(readFloat()==8);
        exec({0x2a,6,I,22,G,48,0});
        assert(p.fitness.stamina==8);

        const int days=stat(134),day=view.clock.weekday;
        exec({0x8e,8});
        exec({0xd0,7,G,0,0});
        assert(out()==int(view.clock.weekday) && out()!=day && stat(134)==days+1);
        exec({0x35,8,G,0,0,G,4,0});
        assert(out()==int(view.clock.day) && vm.globalInt(4)==int(view.clock.month));
        auto* zone=pc_pop::scriptZone("GAN1");
        assert(zone);
        exec({0x6a,7,9,'G','A','N','1',0,0,0,0,S,44,1});
        exec({0x6b,7,9,'G','A','N','1',0,0,0,0,G,0,0});
        assert(out()==255 && zone->dealer==255);
        exec({0x74,8,9,'G','A','N','1',0,0,0,0,I,21});
        assert(zone->races==5);
        const auto& radar=pc_radar::traces();
        for (int op:{0x02a8,0x04ce,0x0570}) {
            exec({uint8_t(op),uint8_t(op>>8),G,32,0,G,36,0,G,40,0,I,3,G,0,0});
            assert(out()>0 && out()<=scm::ScriptRadar::Capacity);
            const auto& m=radar.slots[out()-1];
            assert(m.handle==3 && m.shortRange==(op!=0x02a8));
            assert((m.target==scm::ScriptRadar::Contact)==(op==0x0570));
        }
        exec({0xac,9,I,1});
        assert(radar.hideFrontend);
        exec({0xac,9,I,0});
        assert(!radar.hideFrontend);
        for (int i=0;i<32;++i) {
            exec({0x15,6,G,0,0,0x16,6,G,0,0});
            assert(out()>0);
            exec({0x1b,6,G,0,0});
        }
        run({0xb1,6,G,32,0,G,36,0,G,40,0,I,0,I,0,I,0,G,44,0,G,44,0,G,0,0});
        assert(exec({0xb3,6,G,0,0}));
        exec({0xb2,6,G,0,0});
        assert(!exec({0xb3,6,G,0,0}));
        vm.frenzy.status=scm::Vm::Frenzy::Running;
        vm.frenzy.ms=5000;
        vm.frenzy.remaining=5;
        exec({0xc2,9});
        assert(vm.frenzy.status==scm::Vm::Frenzy::Failed);

        exec({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,12,0});
        const int handle=vm.globalInt(12);
        assert(handle>0 && exec({0x6e,5,G,12,0}));
        auto& car=cars[handle-1];
        const auto& model=modelFor(car.type);
        car.order.driver=1;
        car.mission=3;
        exec({0xa9,0,G,12,0});
        assert(!car.mission);
        car.primaryColor=16;
        car.secondaryColor=96;
        exec({0xf3,3,G,12,0,G,0,0,G,4,0});
        assert(out()==16 && vm.globalInt(4)==96);
        exec({0xec,8,G,12,0,G,0,0});
        assert(out()==model.ide.car_class);
        assert(exec({0x69,9,G,12,0})==bool(model.handling.model_flags&8));
        assert(exec({0x6e,9,G,12,0})==bool(model.handling.handling_flags&0x02000000));
        assert(exec({0x6f,9,G,12,0})==bool(model.handling.handling_flags&0x04000000));
        exec({0x6d,9,G,12,0,I,0,G,0,0});
        assert(out()==-1);
        exec({0xcc,3,G,12,0,G,44,0,I,100});
        assert(exec({0xfc,6,G,12,0}) && !exec({0xce,3,G,12,0}));
        vm.update(120);
        assert(exec({0xce,3,G,12,0}));
        exec({0xcd,3,G,12,0});
        assert(!exec({0xfc,6,G,12,0}));
        assert(!exec({0x86,6,G,12,0}));
        exec({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,16,0});
        run({0x83,6,G,12,0,G,16,0,I,0,I,0,I,0,I,0,I,0,I,0});
        assert(exec({0x86,6,G,12,0}));
        run({0x84,6,G,12,0,I,0,I,0,I,0,I,0});
        assert(!exec({0x86,6,G,12,0}));
        exec({0xc8,1,I,0,I,8,I,255,I,0,G,20,0});
        assert(!vm.globalInt(20));
        exec({0xc8,1,G,12,0,I,8,I,255,I,0,G,20,0});
        assert(exec({0x6d,5,G,20,0}));
        exec({0xc0,3,G,20,0,G,0,0});
        assert(out()==handle);
        // CRunningScript::LocateCharCommand and area predicates. Query the
        // passenger immediately after moving the car, before an actor tick.
        pc_walk_resume(p.x,p.y,p.z);
        car.x=p.x; car.y=p.y; car.z=p.z;
        car.speed=car.lateral=car.vertical=0;
        auto stopped=[&](uint8_t ref) { return exec({0xa0,2,G,ref,0}); };
        vm.setGlobalInt(24,1);
        assert(stopped(24) && stopped(20) && exec({0xc1,1,G,12,0}));
        p.speed=.3f;
        assert(!stopped(24));
        p.speed=0;
        for (int motion:{PC_LAUNCH,PC_JUMP,PC_LAND,PC_PLANT}) {
            pc_actor_tick(motion,0);
            assert(!stopped(24));
        }
        pc_actor_tick(PC_IDLE,0);
        assert(stopped(24));
        car.lateral=.15f; car.vertical=.15f;
        assert(!stopped(20) && !exec({0xc1,1,G,12,0}));
        car.lateral=car.vertical=0;
        car.speed=-.2f;
        assert(!stopped(20));
        car.speed=0;
        assert(!exec({0xc1,1,I,0}) && !exec({0xa0,2,I,0}));
        run({0x9a,0,I,8,I,255,G,32,0,G,36,0,G,40,0,G,28,0});
        auto* walker=pc_ped::scriptActor(vm.globalInt(28));
        assert(walker);
        walker->speed=1;
        assert(!stopped(28));
        walker->frozen=true;
        assert(stopped(28));
        walker->frozen=false;
        walker->speed=0;
        walker->launch={0,0,1,true};
        assert(!stopped(28));
        run({0x9b,0,G,28,0});
        vm.setGlobalFloat(32,p.x);
        vm.setGlobalFloat(36,p.y);
        vm.setGlobalFloat(40,p.z);
        run({0x9b,2,S,0xf7,4,G,32,0,G,36,0,G,40,0,G,28,0});
        assert(vm.globalInt(28)>0);
        vm.setGlobalFloat(44,1);
        vm.setGlobalFloat(48,p.x-1);
        vm.setGlobalFloat(52,p.y-1);
        vm.setGlobalFloat(56,p.z+1);
        vm.setGlobalFloat(60,p.x+1);
        vm.setGlobalFloat(64,p.y+1);
        vm.setGlobalFloat(68,p.z-1);
        vm.setGlobalFloat(72,2);
        enum class Shape { Locate, Box, Angled };
        auto area=[&](int op,uint8_t subject,bool xyz,Shape shape) {
            const uint8_t lo=uint8_t(op),hi=uint8_t(op>>8);
            if (shape==Shape::Angled) {
                if (xyz) return exec({lo,hi,G,subject,0,G,48,0,G,52,0,G,56,0,G,60,0,G,52,0,G,68,0,G,72,0,I,0});
                return exec({lo,hi,G,subject,0,G,48,0,G,52,0,G,60,0,G,52,0,G,72,0,I,0});
            }
            const bool box=shape==Shape::Box;
            const uint8_t x=box?48:32,y=box?52:36,z=box?56:40,a=box?60:44,b=box?64:44,c=box?68:44;
            if (xyz) return exec({lo,hi,G,subject,0,G,x,0,G,y,0,G,z,0,G,a,0,G,b,0,G,c,0,I,0});
            return exec({lo,hi,G,subject,0,G,x,0,G,y,0,G,a,0,G,b,0,I,0});
        };
        auto relative=[&](int op,uint8_t subject,uint8_t target,bool xyz) {
            const uint8_t lo=uint8_t(op),hi=uint8_t(op>>8);
            if (xyz) return exec({lo,hi,G,subject,0,G,target,0,G,44,0,G,44,0,G,44,0,I,0});
            return exec({lo,hi,G,subject,0,G,target,0,G,44,0,G,44,0,I,0});
        };
        for (bool xyz:{false,true}) {
            for (int variant=0;variant<6;++variant) {
                for (uint8_t subject:{20,24}) {
                    const bool foot=subject==24;
                    const bool matches=variant%3==0 || (variant%3==1)==foot;
                    const int locate=(xyz?0xfe:0xec)+variant;
                    const int box=variant ? (xyz?0x1a5:0x1a0)+variant : (xyz?0xa4:0xa3);
                    const int angled=(xyz?0x5fc:0x5f6)+variant;
                    assert(area(locate,subject,xyz,Shape::Locate)==matches);
                    assert(area(box,subject,xyz,Shape::Box)==matches);
                    assert(area(angled,subject,xyz,Shape::Angled)==matches);
                    if (variant<3) {
                        assert(relative((xyz?0x104:0xf2)+variant,subject,24,xyz)==matches);
                        assert(relative((xyz?0x205:0x202)+variant,subject,12,xyz)==matches);
                        assert(relative((xyz?0x474:0x471)+variant,subject,28,xyz)==matches);
                    }
                    p.speed=car.speed=1;
                    assert(area(locate,subject,xyz,Shape::Locate)==(matches && variant<3));
                    assert(area(box,subject,xyz,Shape::Box)==(matches && variant<3));
                    assert(area(angled,subject,xyz,Shape::Angled)==(matches && variant<3));
                    p.speed=car.speed=0;
                }
            }
            assert(area(xyz?0xb1:0xb0,12,xyz,Shape::Box));
            assert(area(xyz?0x1af:0x1ad,12,xyz,Shape::Locate));
            for (bool moving:{false,true}) {
                car.lateral=moving ? .3f : 0.f;
                assert(area(xyz?0x1ac:0x1ab,12,xyz,Shape::Box)==!moving);
                assert(area(xyz?0x1b0:0x1ae,12,xyz,Shape::Locate)==!moving);
            }
            car.lateral=0;
            assert(area(xyz?0x4e6:0x4e5,28,xyz,Shape::Locate));
            assert(area(xyz?0x4ea:0x4e9,28,xyz,Shape::Box));
            assert(area(xyz?0x8e4:0x8e3,28,xyz,Shape::Angled));
            car.z=p.z+3;
            assert(area(xyz?0xa4:0xa3,20,xyz,Shape::Box)==!xyz);
            assert(relative(xyz?0x476:0x473,20,28,xyz)==!xyz);
            car.z=p.z;
        }
        run({8,1,G,28,0});
        assert(!area(0x4e5,28,false,Shape::Locate));
        run({0x9b,0,G,20,0});
        assert(!exec({0x6d,5,G,20,0}));
        // Verify offline SCM props through the renderer and collision provider.
        vm.setGlobalFloat(32,p.x+4);
        vm.setGlobalFloat(36,p.y);
        vm.setGlobalFloat(40,p.z+1);
        vm.setGlobalFloat(44,1);
        vm.setGlobalFloat(48,90);
        vm.setGlobalFloat(52,.5f);
        vm.setGlobalFloat(56,2);
        vm.setGlobalFloat(60,p.z+3);
        vm.setGlobalFloat(64,p.x+90);
        auto placement=[&](int model) -> const mp_placement* {
            int count=0;
            auto* entries=mp_placements(&count);
            for (int i=0;i<count;i++) if (entries[i].model==model) return &entries[i];
            return nullptr;
        };
        auto coordinates=[&] {
            exec({0xbb,1,G,28,0,G,0,0,G,4,0,G,8,0});
        };
        auto solid=[&] {
            const float a[]={p.x+4,p.y,p.z+4},b[]={p.x+4,p.y,p.z-1};
            col::Hit hit;
            for (int i=0;i<60;i++) {
                col::update(p.x,p.y,p.z);
                if (!col::nearPending()) break;
            }
            return col::castSegment(a,b,hit,false,true) && hit.object==vm.globalInt(28);
        };
        exec({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,28,0});
        assert(exec({0xca,3,G,28,0}) && exec({0xcc,9,G,28,0,S,0xc8,4}));
        assert(!exec({0xcc,9,G,28,0,S,0xc9,4}));
        auto* crate=placement(1224);
        assert(crate && crate->matrix[12]==p.x+4 && crate->matrix[13]==p.z+1);
        updateScript(1);
        assert(solid());
        exec({8,1,G,28,0});
        exec({7,1,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,28,0});
        coordinates();
        assert(vm.globalFloat(8)>p.z+1);
        const float baseOffset=vm.globalFloat(8)-(p.z+1);
        exec({8,1,G,28,0});
        updateScript(1);
        float ground;
        assert(pc_scm::groundZ(p.x+4,p.y,p.z+1,ground));
        vm.setGlobalFloat(40,-1000);
        exec({7,1,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,28,0});
        coordinates();
        assert(fabsf(vm.globalFloat(8)-ground-baseOffset)<.001f);
        vm.setGlobalFloat(40,p.z+1);
        exec({0xbc,1,G,28,0,G,32,0,G,36,0,G,40,0});
        exec({0x82,3,G,28,0,I,0});
        assert(!solid());
        exec({0x82,3,G,28,0,I,1});
        updateScript(1);
        assert(solid());
        exec({0x50,7,G,28,0,I,0});
        assert(!placement(1224) && solid());
        exec({0x50,7,G,28,0,I,1});
        exec({0x66,5,G,28,0,I,3});
        assert(!placement(1224) && !solid());
        exec({0x66,5,G,28,0,I,0});
        exec({0x77,1,G,28,0,G,48,0});
        exec({0x76,1,G,28,0,G,0,0});
        assert(fabsf(vm.globalFloat(0)-90)<.001f);
        exec({0,4,G,28,0,G,44,0,I,0,I,0,G,0,0,G,4,0,G,8,0});
        assert(fabsf(vm.globalFloat(4)-p.y-1)<.001f);
        exec({0xc4,7,G,28,0,I,0,I,0,I,0,G,44,0});
        exec({0xc3,7,G,28,0,G,0,0,G,4,0,G,8,0,G,16,0});
        assert(vm.globalFloat(16)==1 && placement(1224)->matrix[0]==1);
        exec({0x5c,3,G,28,0,G,12,0,I,0,I,0,G,44,0});
        coordinates();
        assert(vm.globalFloat(0)==car.x && vm.globalFloat(8)==car.z+1);
        run({0x81,6,G,28,0,G,12,0,I,0,I,0,I,0,I,0,I,0,I,0});
        assert(exec({0x85,6,G,28,0}));
        run({0x82,6,G,28,0,I,0,I,0,I,0,I,0});
        assert(!exec({0x85,6,G,28,0}));
        exec({0xbc,1,G,28,0,G,32,0,G,36,0,G,60,0});
        exec({0xe9,8,G,28,0,I,1});
        run({0x66,8,G,32,0,G,36,0,G,60,0,G,44,0,G,0,0});
        assert(out()==vm.globalInt(28));
        exec({0x92,3,G,28,0,I,1});
        assert(exec({0x5b,9,G,28,0}));
        exec({0x81,3,G,28,0,G,44,0,I,0,I,0});
        exec({0x8c,3,G,28,0,G,44,0,I,0,I,0});
        exec({0x9f,5,G,28,0,G,0,0,G,4,0,G,8,0});
        assert(vm.globalFloat(0)==2);
        exec({0xa8,5,G,28,0,G,0,0});
        assert(vm.globalFloat(0)==2);
        exec({0xa2,5,G,28,0,I,0,I,0,G,48,0});
        exec({0xa1,5,G,28,0,I,0,I,0,G,48,0});
        exec({0xa6,5,G,28,0,G,0,0,G,4,0,G,8,0});
        assert(vm.globalFloat(8)==180);
        exec({0x50,5,G,28,0,I,1});
        updateScript(100);
        coordinates();
        assert(vm.globalFloat(0)==p.x+4 && vm.globalFloat(8)==p.z+3);
        exec({0x50,5,G,28,0,I,0});
        run({0xd9,4,G,28,0,I,1});
        exec({0xf7,7,G,28,0,I,0});
        exec({0x1f,7,G,28,0,S,0x20,3});
        updateScript(100);
        coordinates();
        assert(vm.globalFloat(0)>p.x+4.15f && vm.globalFloat(8)<p.z+3);
        assert(placement(1224)->matrix[0]<.99f);
        for (int i=0;i<15;i++) updateScript(100);
        assert(exec({0xda,4,G,28,0}));
        exec({0x1e,7,G,28,0,G,0,0});
        assert(out()==800);
        exec({0x92,3,G,28,0,I,0});
        assert(!exec({0x5b,9,G,28,0}));
        exec({0xf7,7,G,28,0,I,1});
        assert(!scm_host::objectContact(vm.globalInt(28),0,8,0,0));
        exec({0x1e,7,G,28,0,G,0,0});
        assert(out()==720);
        assert(run({0xff,8,G,28,0,I,scm::Rammed}));
        exec({0,9,G,28,0});
        assert(!run({0xff,8,G,28,0,I,scm::Rammed}));
        exec({0x23,7,G,28,0,I,1});
        exec({0x1e,7,G,28,0,G,0,0});
        assert(!out() && !placement(1224));
        exec({8,1,G,28,0});
        assert(!exec({0xca,3,G,28,0}));

        // A fast prop must contact with its leading face before its centre
        // crosses the stationary crate. Test above the floor to isolate the side.
        exec({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,60,0,G,16,0});
        updateScript(1);
        for (int i=0;i<60;++i) {
            col::update(p.x,p.y,p.z);
            if (!col::nearPending()) break;
        }
        exec({0x07,9,G,16,0,G,0,0});
        assert(vm.globalFloat(0)==250);
        exec({0x09,9,G,16,0,G,0,0});
        assert(vm.globalFloat(0)==250);
        // The centre line misses the crate, but an outer COL sphere hits it.
        const auto& hull=modelFor(car.type).body;
        Car from=car,to=car;
        float right=0;
        for (unsigned i=0;i<hull.count;++i) right=fmaxf(right,hull.spheres[i].x+hull.spheres[i].r);
        from.x=to.x=p.x+4-right+.05f;
        from.y=p.y-5; to.y=p.y+5;
        from.z=to.z=p.z+3;
        from.heading=to.heading=from.pitch=to.pitch=from.roll=to.roll=0;
        from.noCollision=to.noCollision=false;
        const float rayA[]={from.x,from.y,from.z},rayB[]={to.x,to.y,to.z};
        col::Hit hullHit;
        assert(!col::castSegment(rayA,rayB,hullHit));
        assert(sweepWorldHull(from,to,hullHit) && hullHit.object==vm.globalInt(16));
        to.noCollision=true;
        assert(!sweepWorldHull(from,to,hullHit));
        vm.setGlobalFloat(68,p.x+1);
        exec({0x9b,2,S,0xc8,4,G,68,0,G,36,0,G,60,0,G,28,0});
        exec({0xd9,4,G,28,0,I,1});
        vm.setGlobalFloat(72,50);
        exec({0x81,3,G,28,0,G,72,0,I,0,I,0});
        updateScript(100);
        coordinates();
        assert(exec({0xda,4,G,28,0}));
        assert(vm.globalFloat(0)<p.x+3.5f);
        exec({8,1,G,28,0});

        const auto savedWalker=p;
        const float platformX=p.x+4, platformY=p.y;
        col::Hit top;
        assert(col::groundAt(platformX+.1f,platformY,p.z+5,p.z+2,top));
        assert(top.object==vm.globalInt(16));
        pc_walk_resume(platformX+.1f,platformY,top.z);
        pc_actions idle{};
        pc_walk_move(&view,&idle,0,0,1.f/60);
        vm.setGlobalFloat(68,platformX+1);
        exec({0xbc,1,G,16,0,G,68,0,G,36,0,G,60,0});
        exec({0x77,1,G,16,0,G,48,0});
        updateScript(1);
        pc_walk_move(&view,&idle,0,0,1.f/60);
        assert(fabsf(p.x-(platformX+1))<.05f && fabsf(p.y-(platformY+.1f))<.05f);
        assert(fabsf(p.z-top.z)<.05f);
        exec({8,1,G,16,0});
        p=savedWalker;
        pc_walk_resume(p.x,p.y,p.z);
        puts("SCM prop side sweep and translating/rotating support OK");

        // Two approaching dynamic crates must exchange momentum before
        // either centre crosses the other, with each contact recorded.
        vm.setGlobalFloat(68,p.x+1);
        exec({0x9b,2,S,0xc8,4,G,68,0,G,36,0,G,60,0,G,28,0});
        exec({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,60,0,G,16,0});
        updateScript(1);
        for (int i=0;i<60;++i) {
            col::update(p.x,p.y,p.z);
            if (!col::nearPending()) break;
        }
        exec({0xd9,4,G,28,0,I,1});
        exec({0xd9,4,G,16,0,I,1});
        vm.setGlobalFloat(72,20);
        exec({0x81,3,G,28,0,G,72,0,I,0,I,0});
        vm.setGlobalFloat(72,-20);
        exec({0x81,3,G,16,0,G,72,0,I,0,I,0});
        updateScript(100);
        assert(exec({0xda,4,G,28,0}) && exec({0xda,4,G,16,0}));
        coordinates();
        const float left=vm.globalFloat(0);
        exec({0xbb,1,G,16,0,G,0,0,G,4,0,G,8,0});
        assert(left<p.x+2.5f && vm.globalFloat(0)>p.x+2.5f);
        exec({0x9f,5,G,28,0,G,0,0,G,4,0,G,8,0});
        const float rebound=vm.globalFloat(0);
        exec({0x9f,5,G,16,0,G,0,0,G,4,0,G,8,0});
        assert(rebound<0 && vm.globalFloat(0)>0 && fabsf(rebound+vm.globalFloat(0))<.1f);
        exec({8,1,G,28,0});
        exec({8,1,G,16,0});

        // Glancing contacts must generate angular motion and conserve the
        // two-body linear momentum. A larger SCM turn mass reduces spin.
        assert(fabsf(bodyFriction(63,0)-bodyFriction(0))<.001f &&
               fabsf(bodyFriction(0,63)-bodyFriction(63,0))<.001f &&
               bodyFriction(0,63)>bodyFriction(63,63));
        auto glance=[&](float inertia) {
            vm.setGlobalFloat(68,p.x+1);
            vm.setGlobalFloat(72,p.z+6);
            vm.setGlobalFloat(76,p.y+.25f);
            exec({0x9b,2,S,0xc8,4,G,68,0,G,36,0,G,72,0,G,28,0});
            exec({0x9b,2,S,0xc8,4,G,32,0,G,76,0,G,72,0,G,16,0});
            updateScript(1);
            for (int i=0;i<60;++i) {
                col::update(p.x,p.y,p.z);
                if (!col::nearPending()) break;
            }
            vm.setGlobalFloat(76,inertia);
            exec({0x08,9,G,28,0,G,76,0});
            exec({0x08,9,G,16,0,G,76,0});
            exec({0x09,9,G,28,0,G,0,0});
            assert(vm.globalFloat(0)==inertia);
            vm.setGlobalFloat(80,2);
            exec({0x06,9,G,28,0,G,80,0});
            exec({0x07,9,G,28,0,G,0,0});
            assert(vm.globalFloat(0)==2);
            exec({0x06,9,G,16,0,G,44,0});
            exec({0x07,9,G,16,0,G,0,0});
            assert(vm.globalFloat(0)==1);
            exec({0xd9,4,G,28,0,I,1});
            exec({0xd9,4,G,16,0,I,1});
            vm.setGlobalFloat(80,20); vm.setGlobalFloat(84,-1);
            exec({0x81,3,G,28,0,G,80,0,G,84,0,I,0});
            vm.setGlobalFloat(80,-20); vm.setGlobalFloat(84,1);
            exec({0x81,3,G,16,0,G,80,0,G,84,0,I,0});
            updateScript(100);
            assert(exec({0xda,4,G,28,0}) && exec({0xda,4,G,16,0}));
            exec({0x9f,5,G,28,0,G,0,0,G,4,0,G,8,0});
            const float vx=vm.globalFloat(0),vy=vm.globalFloat(4);
            exec({0x9f,5,G,16,0,G,0,0,G,4,0,G,8,0});
            const float drag=powf(.99f,5);
            assert(fabsf(2*vx+vm.globalFloat(0)-20*drag)<.1f && fabsf(2*vy+vm.globalFloat(4)+drag)<.1f);
            exec({0xa6,5,G,28,0,G,0,0,G,4,0,G,8,0});
            const float spin=fabsf(vm.globalFloat(8));
            exec({8,1,G,28,0});
            exec({8,1,G,16,0});
            return spin;
        };
        const float lightSpin=glance(1),heavySpin=glance(100);
        printf("SCM glancing impact: turn mass 1 = %.3f deg/s, 100 = %.3f deg/s\n",lightSpin,heavySpin);
        assert(lightSpin>1 && heavySpin>0 && lightSpin>heavySpin);

        // Three bodies in a row: both outer contacts close in the same
        // frame. The iterative contact pass must not duplicate momentum.
        vm.setGlobalFloat(68,p.x+1); vm.setGlobalFloat(72,p.z+6);
        vm.setGlobalFloat(76,p.x+2.5f);
        exec({0x9b,2,S,0xc8,4,G,68,0,G,36,0,G,72,0,G,28,0});
        exec({0x9b,2,S,0xc8,4,G,76,0,G,36,0,G,72,0,G,88,0});
        exec({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,72,0,G,16,0});
        updateScript(1);
        for (int i=0;i<60;++i) {
            col::update(p.x,p.y,p.z);
            if (!col::nearPending()) break;
        }
        for (uint8_t ref:{28,88,16}) {
            exec({0xd9,4,G,ref,0,I,1});
            exec({0x92,3,G,ref,0,I,1});
        }
        vm.setGlobalFloat(80,15);
        exec({0x81,3,G,28,0,G,80,0,I,0,I,0});
        vm.setGlobalFloat(80,-15);
        exec({0x81,3,G,16,0,G,80,0,I,0,I,0});
        updateScript(100);
        float momentum=0,previous=-1.e6f;
        for (uint8_t ref:{28,88,16}) {
            assert(exec({0xda,4,G,ref,0}));
            exec({0xbb,1,G,ref,0,G,0,0,G,4,0,G,8,0});
            assert(vm.globalFloat(0)>previous);
            previous=vm.globalFloat(0);
            exec({0x9f,5,G,ref,0,G,0,0,G,4,0,G,8,0});
            momentum+=vm.globalFloat(0);
            exec({8,1,G,ref,0});
        }
        assert(fabsf(momentum)<.1f);
        puts("SCM three-body contact momentum OK");

        // An actual VM tick moves a floor beneath a ped and a parked car.
        vm.setGlobalFloat(68,p.x+4);
        vm.setGlobalFloat(72,p.z+7);
        exec({0x9b,2,S,0x17,0x0c,G,68,0,G,36,0,G,72,0,G,16,0});
        updateScript(1);
        for (int i=0;i<60;++i) {
            col::update(p.x,p.y,p.z);
            if (!col::nearPending()) break;
        }
        col::Hit platform;
        assert(col::groundAt(p.x+4,p.y,p.z+15,p.z+4,platform) && platform.object==vm.globalInt(16));
        const int rider=pc_ped::createScript(4,-1,p.x+4,p.y,platform.z);
        assert(rider>1);
        auto& passenger=*pc_ped::scriptActor(rider);
        const auto savedPlatformCar=car;
        car.x=p.x+4; car.y=p.y; car.z=platform.z+modelFor(car.type).rideHeight;
        car.heading=car.pitch=car.roll=car.vertical=0;
        car.contacts=15;
        const uint8_t translate[]={0xbc,1,G,16,0,G,32,0,G,36,0,G,76,0,0x4e,0};
        vm.setGlobalFloat(76,p.z+8);
        memcpy(code,translate,sizeof translate);
        assert(vm.startThread(0,0,"PLATFORM")>=0);
        updateScript(16);
        assert(fabsf(passenger.z-platform.z-1)<.05f);
        assert(fabsf(car.z-(platform.z+modelFor(car.type).rideHeight+1))<.05f);
        // A freely moving, collision-enabled platform must also carry riders.
        exec({0x81,3,G,16,0,G,44,0,I,0,I,0});
        const float pedestrianX=passenger.x,vehicleX=car.x;
        updateScript(100);
        exec({0xbb,1,G,16,0,G,0,0,G,4,0,G,8,0});
        const float moved=vm.globalFloat(0)-(p.x+4);
        assert(moved>.05f && fabsf(passenger.x-pedestrianX-moved)<.02f && fabsf(car.x-vehicleX-moved)<.02f);
        car=savedPlatformCar;
        pc_ped::removeScript(rider,false);
        exec({8,1,G,16,0});
        puts("Dynamic prop pair and SCM pedestrian/vehicle support OK");

        // An object hoist picks up only explicitly enabled loads.
        exec({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,60,0,G,28,0});
        exec({0x9b,2,S,0xc9,4,G,32,0,G,36,0,G,40,0,G,16,0});
        exec({0x97,7,G,28,0,G,56,0});
        exec({0x96,7,G,28,0,G,0,0});
        assert(vm.globalFloat(0)==2);
        exec({0x16,9,G,16,0,I,1});
        vm.update(50);
        exec({0x98,7,G,28,0,G,0,0,G,4,0,G,8,0});
        assert(vm.globalInt(8)==vm.globalInt(16));
        exec({0x99,7,G,28,0});
        assert(!exec({0x85,6,G,16,0}));
        exec({8,1,G,16,0});
        run({0x5a,7,G,28,0,9,'r','u','n','_','c','i','v','i',9,'p','e','d',0,0,0,0,0,G,44,0,I,0,I,1});
        assert(exec({0x37,8,G,28,0,9,'r','u','n','_','c','i','v','i'}));
        exec({0x3a,8,G,28,0,9,'r','u','n','_','c','i','v','i',G,52,0});
        exec({0x39,8,G,28,0,9,'r','u','n','_','c','i','v','i',G,0,0});
        assert(fabsf(vm.globalFloat(0)-.5f)<.001f);
        exec({0xbc,1,G,28,0,G,64,0,G,36,0,G,40,0});
        exec({0x50,7,G,28,0,I,0});
        exec({0xc4,1,G,28,0});
        exec({0xc7,1,G,28,0});
        vm.update(5001);
        assert(exec({0xca,3,G,28,0}));
        exec({0xc4,1,G,28,0});
        vm.update(5001);
        assert(!exec({0xca,3,G,28,0}));

        // Half a day at each rate, then a new payout only after re-entry.
        const int cash=p.money;
        run({0xa6,4,G,32,0,G,36,0,G,40,0,S,0xe8,3,I,100,G,28,0});
        view.clock.minutes_passed+=720;
        exec({0x4a,9,G,28,0,S,200,0});
        view.clock.minutes_passed+=720;
        updateScript(1);
        assert(placement(1274));
        p.x+=4;
        updateScript(1);
        assert(p.money==cash+150);
        view.clock.minutes_passed+=1440;
        updateScript(1);
        assert(p.money==cash+150);
        p.x-=4;
        updateScript(1);
        p.x+=4;
        updateScript(1);
        assert(p.money==cash+350);
        p.x-=4;
        // VehicleHost. Exercise the live car pool through SCM bytecode.
        assert(exec({0x37,1,G,12,0,S,0xec,1}));
        exec({0x41,4,G,12,0,G,0,0});
        assert(out()==492);
        exec({0xe1,9,S,0xec,1,G,0,0});
        assert(out()>0 && out()==model.handling.value);
        exec({0x7d,9,G,12,0,G,0,0});
        assert(out()==8);
        exec({0x84,4,I,0,G,0,0});
        assert(!out());
        {
            const int previous=selected;
            const auto home=p;
            const auto parked=car;
            assert(!exec({0x41,2,I,0}) && !exec({0x22,1,I,0}));
            run({0x15,7,I,0,G,12,0});
            assert(exec({0x41,2,I,0}) && car.occupied);
            exec({0x84,4,I,0,G,0,0});
            assert(out()==handle);
            pc_actions buttons{};
            pc_play_move(&view,&buttons,SA_INPUT_HORN,0,0,0);
            assert(exec({0x22,1,I,0}));
            pc_play_move(&view,&buttons,0,0,0,0);
            assert(!exec({0x22,1,I,0}));
            run({0xdb,4});
            assert(!exec({0x41,2,I,0}) && !car.occupied && car.exists);
            assert(fabsf(p.x-home.x)<.01f && fabsf(p.y-home.y)<.01f);
            selected=previous;
            car=parked;
            p=home;
        }
        car.speed=10;
        exec({0x74,5,G,12,0,I,1});
        assert(car.frozen && car.skipStreaming && !car.speed && !exec({0xf1,4,G,12,0}));
        exec({0x87,5,G,12,0,I,1});
        assert(!car.skipStreaming && car.frozen);
        exec({0x19,5,G,12,0,I,0});
        assert(!car.frozen);
        exec({0x40,8,G,12,0,I,1});
        assert(car.area==1);
        exec({0x40,8,G,12,0,I,0});
        exec({0xb0,9,G,12,0,I,0});
        assert(car.ignoreEntry);
        exec({0xb0,9,G,12,0,I,1});
        assert(!car.ignoreEntry);
        exec({0x66,4,G,12,0,I,1});
        assert(car.lane.mode==scm::LanePolicy::Fast);
        exec({0x14,7,G,12,0,I,1});
        exec({0x3b,7,G,12,0,I,1});
        assert(car.lane.mode==scm::LanePolicy::Slow && car.lane.scale(true)<0);
        exec({0x28,4,G,12,0,I,1});
        exec({0xbd,4,G,12,0,I,1});
        exec({0xe0,4,G,12,0,I,15});
        exec({0x8b,4,G,12,0,I,42});
        assert(car.convoy && car.avoidTransitions && car.directDistance==15);
        assert(car.routeRandom.seeded && car.routeRandom.state==42);
        vm.setGlobalFloat(32,p.x);
        vm.setGlobalFloat(36,p.y+40);
        vm.setGlobalFloat(40,p.z);
        vm.setGlobalFloat(44,1);
        vm.setGlobalFloat(48,30);
        vm.setGlobalFloat(52,.5f);
        car.x=p.x; car.y=p.y; car.z=p.z;
        exec({0x9f,3,G,12,0,G,32,0,G,36,0});
        assert(fabsf(car.heading)<.001f);
        exec({7,4,G,12,0,I,0,G,44,0,I,0,G,0,0,G,4,0,G,8,0});
        assert(fabsf(vm.globalFloat(4)-car.y-1)<.001f);
        exec({0x31,7,G,12,0,G,48,0});
        exec({0xbe,6,G,12,0,G,0,0});
        assert(fabsf(vm.globalFloat(0)-30)<.001f);
        exec({0xc5,7,G,12,0,G,0,0,G,4,0,G,8,0,G,24,0});
        exec({0xc6,7,G,12,0,G,4,0,G,0,0,G,8,0,G,24,0});
        exec({0x7d,7,G,12,0,G,0,0});
        assert(fabsf(vm.globalFloat(0)-30)<.001f);
        exec({0x3f,8,G,12,0,G,0,0});
        assert(fabsf(vm.globalFloat(0)-.8660254f)<.001f);
        exec({0xc6,7,G,12,0,I,0,I,0,I,0,G,44,0});
        exec({0xff,7,G,12,0,I,1});
        assert(exec({3,8,G,12,0}));
        exec({0xf5,7,G,12,0,G,44,0,I,0,G,52,0,I,0});
        assert(car.mods.lift[0]==255 && car.mods.lift[2]==128);
        exec({0xfe,9,G,12,0});
        assert(!car.mods.lift[0] && !car.mods.lift[2]);
        exec({0xa4,8,G,12,0,G,52,0});
        exec({0x8d,9,G,12,0,G,0,0});
        assert(vm.globalFloat(0)==.5f);
        run({0x29,1,G,12,0,I,8,I,255,G,20,0});
        assert(vm.globalInt(20)>1);
        exec({0xa7,0,G,12,0,G,32,0,G,36,0,G,40,0});
        assert(car.order.driver==vm.globalInt(20) && car.order.opcode==0xa7);
        exec({0xc2,2,G,12,0,G,32,0,G,36,0,G,40,0});
        assert(car.order.opcode==0x2c2);
        exec({4,7,G,12,0,G,32,0,G,36,0,G,40,0});
        assert(car.order.opcode==0x704 && car.style==2);
        exec({0x77,4,G,12,0,I,1,S,0xe8,3});
        assert(car.temporary.ticks==60);
        exec({0x77,4,G,12,0,I,0,I,0});
        exec({0x8b,6,G,12,0});
        assert(pc_ped::ordered(vm.globalInt(20),0x05cd));
        run({0x9b,0,G,20,0});
        car.stopOrder();
        car.coast=0;
        exec({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,72,0});
        assert(vm.globalInt(72)>0);
        auto& other=cars[vm.globalInt(72)-1];
        assert(!exec({0xcb,9,G,12,0,G,72,0}));
        other.x=car.x=p.x+20;
        other.y=car.y+.5f;
        assert(exec({0xcb,9,G,12,0,G,72,0}));
        other.y=car.y+5;
        exec({0x87,9,G,12,0,G,0,0});
        assert(out()==vm.globalInt(72));
        exec({0x83,6,G,72,0,G,12,0,I,0,I,0,G,44,0,I,0,I,0,I,0});
        assert(exec({0x86,6,G,72,0}) && fabsf(other.z-car.z-1)<.001f);
        exec({0x84,6,G,72,0,I,0,I,0,G,44,0,I,0});
        assert(!exec({0x86,6,G,72,0}) && fabsf(other.speed-1)<.001f);
        exec({0xc3,1,G,72,0});
        assert(other.released && other.exists);
        exec({0xa6,0,G,72,0});
        exec({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,28,0});
        assert(!exec({0x97,8,G,12,0,G,28,0}));
        car.x=p.x; car.y=p.y+40;
        assert(exec({0x97,8,G,12,0,G,28,0}));
        exec({8,1,G,28,0});
        car.y=p.y+5;
        car.z=p.z+2;
        run({0x9d,7});
        exec({0x98,8,I,1,I,0,I,1});
        exec({0xa5,8,G,12,0,I,1});
        vm.update(50);
        assert(exec({0x86,6,G,12,0}));
        exec({0x9f,7});
        assert(!exec({0x86,6,G,12,0}));
        exec({0xa5,8,G,12,0,I,0});
        // Asynchronous requests and playback against the stock carrec.img.
        exec({0xc0,7,I,1});
        for (int i=0;i<100 && !run({0xc1,7,I,1});i++) updateScript(1);
        assert(exec({0xc1,7,I,1}));
        exec({0xeb,5,G,12,0,I,1});
        assert(exec({0x0e,6,G,12,0}) && car.playback);
        exec({0xed,5,G,12,0});
        float startX=car.x,startY=car.y;
        updateScript(300);
        assert(car.x==startX && car.y==startY && car.speed==0);
        exec({0xee,5,G,12,0});
        updateScript(1500);
        assert(hypotf(car.x-startX,car.y-startY)>.1f);
        exec({0xec,5,G,12,0});
        assert(!exec({0x0e,6,G,12,0}));
        exec({0xeb,5,G,12,0,I,1});
        exec({0xc5,6,G,12,0});
        assert(!car.playback && hypotf(car.x-startX,car.y-startY)>.1f);
        exec({0x73,8,I,1});
        assert(!exec({0xc1,7,I,1}));
        // CGarage uses the name in the original IPL. Check travel time,
        // service eligibility, target ownership and one-shot notification.
        constexpr uint8_t T=scm::PARAM_SHORT_STR;
        exec({0xb9,2,T,'c','j','s','a','f','e',0,0});
        exec({0x60,3,T,'c','j','s','a','f','e',0,0});
        updateScript(900);
        assert(exec({0xb1,3,T,'c','j','s','a','f','e',0,0}));
        exec({0x99,2,T,'c','j','s','a','f','e',0,0});
        updateScript(400);
        assert(!exec({0xb0,3,T,'c','j','s','a','f','e',0,0}));
        updateScript(500);
        assert(exec({0xb0,3,T,'c','j','s','a','f','e',0,0}));
        exec({0x61,3,T,'c','j','s','a','f','e',0,0});
        updateScript(900);
        assert(exec({0xb1,3,T,'c','j','s','a','f','e',0,0}));
        exec({0xfa,2,T,'c','j','s','a','f','e',0,0,I,5});
        exec({0x3a,9,T,'c','j','s','a','f','e',0,0,I,0});
        exec({0x1b,2,T,'c','j','s','a','f','e',0,0,G,12,0});
        const int oldSelected=selected,oldMoney=p.money;
        selected=handle-1;
        car.occupied=true;
        car.x=2505; car.y=-1696; car.z=13;
        car.speed=car.vertical=car.lateral=0;
        car.health=600;
        exec({0x94,2,G,12,0,I,0});
        updateScript(1600);
        assert(car.health==600);
        exec({0x94,2,G,12,0,I,1});
        exec({0x14,10,I,1});
        updateScript(1600);
        assert(car.health==600);
        exec({0x14,10,I,0});
        exec({0x35,3,I,1});
        run({0x0d,1,I,0,I,3});
        updateScript(1600);
        assert(!p.wantedLevel && pc_scm::suspendedStars()==3);
        exec({0x35,3,I,0});
        assert(car.health==1000 && p.money==oldMoney && exec({0x15,10,G,12,0}));
        assert(!exec({0x15,10,G,12,0}));
        car.occupied=false;
        selected=oldSelected;
        run({0x0d,1,I,0,I,3});
        exec({0xd4,9});
        assert(!p.wantedLevel && pc_scm::suspendedStars()==3);
        pc_street::report(pc_street::Crime::Wreck,-900);
        updateScript(2000);
        assert(p.wantedLevel>=3 && !pc_scm::suspendedStars());
        exec({0xd4,9});
        updateScript(19999);
        assert(pc_scm::suspendedStars());
        updateScript(1);
        assert(!pc_scm::suspendedStars() && !p.wantedLevel);
        exec({0x4b,1,G,32,0,G,36,0,G,40,0,I,0,S,0xec,1,I,7,I,8,I,1,I,0,I,0,I,0,I,0,G,72,0});
        exec({0xe2,9,G,32,0,G,36,0,G,40,0,I,0,S,0xec,1,I,7,I,8,I,1,I,0,I,0,I,0,I,0,
              T,'T','E','S','T',0,0,0,0,G,76,0});
        assert(vm.globalInt(72)>0 && vm.globalInt(76)!=vm.globalInt(72));
        exec({0x4c,1,G,76,0,I,1});
        updateScript(600);
        bool parked=false;
        for (auto& c:cars) if (c.exists && c.primaryColor==7 && c.secondaryColor==8 && c.y==p.y+40)
            parked=!strcmp(c.plate.text,"TEST");
        assert(parked);
        exec({0xa6,0,G,12,0});
        assert(!exec({0x6e,5,G,12,0}));
        {
            int models[Capacity]={538,570,487,520,473};
            for (int n=0;n<400;n++) {
                bool ready=true;
                for (int id:models) if (id && !onlineType(id)) ready=false;
                if (ready) break;
                streamOnline(view.world,models,0);
            }
            for (int id:models) assert(!id || onlineType(id));
            auto point=[&](float x,float y,float z) {
                vm.setGlobalFloat(32,x);
                vm.setGlobalFloat(36,y);
                vm.setGlobalFloat(40,z);
            };
            auto spawn=[&](int id)->Car& {
                exec({0xa5,0,S,uint8_t(id),uint8_t(id>>8),G,32,0,G,36,0,G,40,0,G,12,0});
                assert(vm.globalInt(12)>0);
                return cars[vm.globalInt(12)-1];
            };
            point(2555.46f,2292.25f,2.27664f);
            auto train=[&] {
                exec({0xd8,6,I,1,G,32,0,G,36,0,G,40,0,I,1,G,12,0});
                assert(vm.globalInt(12)>0);
            };
            train();
            auto& engine=cars[vm.globalInt(12)-1];
            exec({0x8a,7,G,12,0,I,1,G,16,0});
            exec({0xde,6,G,12,0,G,28,0});
            assert(vm.globalInt(16)>0 && vm.globalInt(28)>0 && vm.globalInt(16)!=vm.globalInt(28));
            vm.setGlobalFloat(44,-5);
            exec({0xdc,6,G,12,0,G,44,0});
            assert(!exec({0xe3,9,G,12,0}));
            vm.setGlobalFloat(44,8);
            exec({0xdd,6,G,12,0,G,44,0});
            float x=engine.x,y=engine.y;
            updateScript(200);
            assert(hypotf(engine.x-x,engine.y-y)>.1f);
            exec({0xc7,7,G,12,0,G,32,0,G,36,0,G,40,0});
            assert(hypotf(engine.x-x,engine.y-y)<.1f);
            exec({0xdc,6,G,12,0,G,44,0});
            assert(exec({0xe3,9,G,12,0}));
            exec({0xcf,9,G,12,0,I,1});
            exec({6,10,G,12,0});
            exec({7,10,G,12,0});
            assert(hypotf(engine.x-x,engine.y-y)>10 && !engine.speed);
            exec({0xcf,9,G,12,0,I,0});
            assert(!exec({0x81,9,G,12,0}));
            vm.setGlobalFloat(44,50);
            exec({0xdc,6,G,12,0,G,44,0});
            exec({0xdd,6,G,12,0,G,44,0});
            for (int i=0;i<500 && !run({0x81,9,G,12,0});i++) updateScript(250);
            assert(exec({0x81,9,G,12,0}));
            exec({0xbd,7,G,12,0});
            assert(!engine.exists && !run({0x6e,5,G,16,0}) && !run({0x6e,5,G,28,0}));
            train();
            exec({0xbe,7,G,12,0});
            updateScript(100);
            assert(!run({0x6e,5,G,12,0}));

            point(p.x,p.y,p.z+50);
            auto& plane=spawn(520);
            exec({0x45,7,G,12,0});
            auto gear=[&] {
                exec({0x1f,9,G,12,0,G,0,0});
                return vm.globalFloat(0);
            };
            assert(plane.speed>=25 && gear()==1);
            exec({0xe6,8,G,12,0,I,0});
            point(p.x,p.y+200,p.z+60);
            vm.setGlobalFloat(44,40);
            vm.setGlobalFloat(48,80);
            vm.setGlobalFloat(52,90);
            y=plane.y;
            exec({0xd2,4,G,12,0,G,32,0,G,36,0,G,40,0,G,44,0,G,48,0});
            updateScript(100);
            assert(gear()>0 && gear()<1 && plane.y>y);
            exec({0x0f,7,G,12,0,G,52,0,G,44,0,G,48,0});
            for (int i=0;i<16;i++) updateScript(100);
            assert(gear()==0);
            exec({0x10,7,G,12,0,I,1,I,0,G,44,0});
            updateScript(100);
            assert(plane.scriptMotion);
            exec({0xa6,0,G,12,0});

            point(p.x+10,p.y,p.z+20);
            auto& heli=spawn(487);
            exec({0xd0,4,G,12,0,G,52,0});
            assert(fabsf(heli.heading)>1);
            exec({0xd1,4,G,12,0});
            exec({0xdf,4,G,12,0,I,1});
            exec({0x53,8,G,12,0,I,2});
            exec({0xbb,7,G,12,0,I,100});
            exec({0x88,7,G,12,0,I,1});
            exec({0x8b,7,G,12,0,G,0,0,G,4,0,G,8,0});
            assert(out()==-1 && vm.globalInt(4)==-1 && vm.globalInt(8)==-1);
            const int source=vm.globalInt(12);
            point(heli.x,heli.y,heli.z-6);
            spawn(492);
            const int cargo=vm.globalInt(12);
            exec({0xa5,8,G,12,0,I,1});
            vm.setGlobalInt(12,source);
            vm.update(50);
            exec({0x8b,7,G,12,0,G,0,0,G,4,0,G,8,0});
            assert(vm.globalInt(4)==cargo);
            exec({0x89,7,G,12,0});
            exec({0x8b,7,G,12,0,G,0,0,G,4,0,G,8,0});
            assert(vm.globalInt(4)==-1);
            vm.setGlobalInt(16,cargo);
            exec({0xa6,0,G,16,0});
            exec({0x88,7,G,12,0,I,0});
            point(p.x+30,p.y+60,p.z+40);
            y=heli.y;
            exec({0xa2,4,G,12,0,G,32,0,G,36,0,G,40,0,G,44,0,G,48,0});
            updateScript(200);
            assert(heli.y>y);
            for (uint8_t op:{0x26,0x27}) {
                exec({op,7,G,12,0,I,1,I,0,G,44,0});
                updateScript(100);
                assert(heli.scriptMotion);
            }
            exec({0x80,7,G,12,0,I,1,I,0,G,44,0,G,48,0});
            updateScript(100);
            point(heli.x,heli.y,p.z);
            exec({0x43,7,G,12,0,G,32,0,G,36,0,G,40,0,I,0,I,0});
            updateScript(200);
            exec({0x64,5,G,12,0});
            for (int i=0;i<60 && heli.health>0;i++) updateScript(100);
            assert(heli.health<=0);
            exec({0xa6,0,G,12,0});

            point(780,-2220,0);
            auto& boat=spawn(473);
            point(780,-2200,0);
            vm.setGlobalFloat(44,10);
            exec({0xdb,2,G,12,0,G,44,0});
            exec({0xd3,2,G,12,0,G,32,0,G,36,0,G,40,0});
            y=boat.y;
            exec({0x23,3,G,12,0,I,1});
            updateScript(200);
            assert(boat.y==y && !boat.speed);
            exec({0x23,3,G,12,0,I,0});
            updateScript(200);
            assert(boat.y>y);
            exec({0xd4,2,G,12,0});
            assert(!boat.speed && !boat.scriptMotion);
            exec({0xa6,0,G,12,0});
        }
        {
            // Exercise character queries against the resident pedestrian and vehicle pools.
            auto point=[&](float x,float y,float z) {
                vm.setGlobalFloat(32,x);
                vm.setGlobalFloat(36,y);
                vm.setGlobalFloat(40,z);
            };
            point(p.x+5,p.y+5,p.z+20);
            run({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,12,0});
            const int vehicle=vm.globalInt(12);
            assert(vehicle>0);
            exec({0x60,5,G,12,0,G,28,0});
            const int actor=vm.globalInt(28);
            auto* npc=pc_ped::scriptActor(actor);
            assert(npc && npc->car==vehicle && npc->seat==-1);
            {
                // Vehicle impact and drive-by shots have distinct damage sources.
                // Model 22 takes exactly 100% bullet damage. Model -1 picks
                // a random pedestrian whose defence can change the result.
                run({0x9a,0,I,4,I,22,G,32,0,G,36,0,G,40,0,G,16,0});
                const int victim=vm.globalInt(16);
                auto* target=pc_ped::scriptActor(victim);
                assert(target && !target->car && pc_ped::defencePercent(target->model)==100);
                const int initial=target->health;
                for (int cause:{int(scm::Rammed),int(scm::RunOver)}) {
                    pc_ped::scriptHit(victim,1,false,cause,actor);
                    assert(exec({0x1b,5,G,16,0,G,12,0}));
                    assert(!exec({0x1b,5,G,16,0,I,0}));
                    assert(run({0x1a,5,G,16,0,G,28,0}));
                    run({0x4e,5,G,16,0});
                    assert(!exec({0x1b,5,G,16,0,G,12,0}));
                }
                assert(target->health==initial-2);
                pc_ped::board(victim,vehicle,-1);
                assert(target->car==vehicle);
                exec({0x4a,5,G,16,0,I,0});
                pc_ped::scriptHit(victim,5,false,22,actor);
                assert(target->health==initial-2 && !run({0x1a,5,G,16,0,G,28,0}));
                pc_ped::scriptHit(victim,1,false,scm::Blast,actor);
                assert(target->health==initial-3);
                exec({0x4a,5,G,16,0,I,1});
                pc_ped::scriptHit(victim,5,false,22,actor);
                assert(target->health==initial-8 && run({0x1a,5,G,16,0,G,28,0}));
                assert(!exec({0x1b,5,G,16,0,G,12,0}));
                exec({0x4a,5,G,16,0,I,0});
                run({0xc9,9,G,16,0,G,12,0});
                assert(!target->car);
                pc_ped::scriptHit(victim,1,false,22,actor);
                assert(target->health==initial-9);
                run({0x9b,0,G,16,0});
            }
            vm.setGlobalInt(44,npc->model);
            assert(exec({0xf2,2,G,28,0,G,44,0}));
            assert(exec({0xdd,0,G,28,0,S,0xec,1}));
            assert(exec({0xdf,0,G,28,0}) && exec({0x49,4,G,28,0}));
            assert(exec({0x48,4,G,28,0,G,12,0}) && !exec({0x4b,4,G,28,0}));
            exec({0x11,8,G,28,0,G,0,0});
            assert(out()==vehicle);
            const float x=npc->x,y=npc->y,z=npc->z;
            exec({0xc9,9,G,28,0,G,12,0});
            assert(npc->x==x && npc->y==y && npc->z==z && !npc->car);
            assert(exec({0x4b,4,G,28,0}) && !exec({0xdf,0,G,28,0}));
            auto& body=cars[vehicle-1];
            npc->x=body.x; npc->y=body.y; npc->z=body.z-.5f;
            assert(exec({0x47,5,G,28,0,G,12,0}) && exec({0x5d,9,G,28,0}));
            body.noCollision=true;
            assert(!exec({0x47,5,G,28,0,G,12,0}));
            body.noCollision=false;
            npc->x+=5;
            run({0xcb,5,G,28,0,G,12,0,I,255});
            assert(exec({0xde,9,G,28,0}) && !exec({0x49,4,G,28,0}));
            exec({0x11,8,G,28,0,G,0,0});
            assert(out()==vehicle);
            exec({0x92,7,G,28,0});
            assert(!exec({0xde,9,G,28,0}));
            int fleet[Capacity]={522,473,487,520,596,420,538};
            for (int i=0;i<400;i++) {
                bool ready=true;
                for (int model:fleet) if (model && !onlineType(model)) ready=false;
                if (ready) break;
                streamOnline(view.world,fleet,0);
            }
            const int queries[]={0x047a,0x04a7,0x04a9,0x04ab,0x056c,0x0602,0x09ae};
            for (int i=0;i<7;i++) {
                assert(onlineType(fleet[i]));
                body.type=onlineType(fleet[i]);
                pc_ped::board(actor,vehicle,-2);
                assert(exec({uint8_t(queries[i]),uint8_t(queries[i]>>8),G,28,0}));
                assert(exec({0xc8,4,G,28,0})==(i==2 || i==3));
                exec({0x62,3,G,28,0,G,32,0,G,36,0,G,40,0});
                assert(!npc->car && npc->x==vm.globalFloat(32) && npc->z==vm.globalFloat(40));
            }
            run({0xa6,0,G,12,0});
            exec({0x88,5,G,28,0,I,0});
            assert(npc->skipCollision && !exec({0xf0,4,G,28,0}));
            exec({0x88,5,G,28,0,I,1});
            assert(!npc->skipCollision && exec({0xf0,4,G,28,0})==col::nearPending());
            exec({0x50,3,G,28,0,I,1});
            assert(npc->holdPosition);
            exec({0x50,3,G,28,0,I,0});
            assert(!npc->holdPosition);
            npc->heading=0;
            vm.setGlobalFloat(44,2);
            exec({0xc4,4,G,28,0,I,0,G,44,0,I,0,G,0,0,G,4,0,G,8,0});
            assert(fabsf(vm.globalFloat(4)-npc->y-2)<.01f);
            run({0x9a,0,I,4,I,255,G,32,0,G,36,0,G,40,0,G,16,0});
            auto* other=pc_ped::scriptActor(vm.globalInt(16));
            assert(other && other!=npc && exec({0x1b,10,G,28,0,G,16,0}));
            other->y+=3;
            assert(!exec({0x1b,10,G,28,0,G,16,0}));
            assert(exec({0x64,3,G,28,0,G,16,0}) && exec({0xed,9,G,28,0,G,16,0}));
            other->y-=6;
            assert(!exec({0xed,9,G,28,0,G,16,0}));
            run({0xbf,5,G,28,0,G,16,0,I,255});
            vm.update(16);
            assert(npc->look.yaw!=0);
            exec({0x47,6,G,28,0});
            assert(!npc->look.yaw && !npc->look.pitch);
            exec({9,10,G,28,0,I,1});
            assert(vm.ambientSpeechMuted(actor));
            exec({9,10,G,28,0,I,0});
            assert(!vm.ambientSpeechMuted(actor));
            exec({0x67,9,G,28,0,I,100});
            assert(mp_game::animationCommand(actor,0x062e,nullptr,0x0967)==1);
            exec({0x68,9,G,28,0});
            assert(mp_game::animationCommand(actor,0x062e,nullptr,0x0967)!=1);
            run({0x15,6,G,24,0,0xba,5,I,255,I,100,0x16,6,G,24,0});
            exec({0x18,6,G,28,0,G,24,0});
            auto sequenceStatus=[&] {
                exec({0x2e,6,G,28,0,S,0x18,6,G,0,0});
                return out();
            };
            assert(sequenceStatus()==1 && pc_ped::ordered(actor,0x05BA));
            exec({0x87,6,G,28,0});
            assert(sequenceStatus()==7 && !pc_ped::ordered(actor,0x05BA));
            run({0x1b,6,G,24,0});
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,12,0});
            assert(exec({0x79,1,G,28,0,G,12,0}) && exec({0x3b,2,G,28,0,G,12,0}));
            run({0xc9,7,G,28,0,G,12,0});
            vm.update(50);
            assert(exec({0x37,7,G,28,0,G,12,0}));
            run({0x0b,7,G,28,0,I,1});
            assert(!exec({0x37,7,G,28,0,G,12,0}));
            run({8,1,G,12,0});
            run({0x1d,6,G,32,0,G,36,0,G,40,0,I,0,G,44,0,I,0,G,24,0});
            assert(vm.globalInt(24)>0);
            run({0x4c,7,G,28,0,G,24,0});
            assert(exec({0x42,6,G,28,0,G,24,0}));
            run({0x1e,6,G,24,0});
            assert(!exec({0x42,6,G,28,0,G,24,0}));
            assert(!exec({0xc5,9,G,28,0}));
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,12,0});
            run({0xa0,8,G,28,0,G,44,0,S,0xc8,4,G,32,0,G,36,0,G,40,0,T,'S','H','O','P',0,0,0,0});
            vm.update(16);
            assert(exec({0xc5,9,G,28,0}));
            run({8,1,G,12,0});
            assert(!exec({0xc5,9,G,28,0}));
            assert(!exec({0x4f,7,G,28,0,I,255}));
            run({0x23,2,G,28,0,I,80});
            exec({0x0e,8,G,28,0,G,0,0});
            assert(out()==9 && exec({0x4f,7,G,28,0,I,9}));
            // INTRO2 controls individual branches. Walk through the real IPL
            // boxes and return from a shared interior to the original store.
            {
                const auto before=p;
                const auto car=current();
                current().occupied=false;
                current().stage=Stage::Free;
                auto walk=[&](float x,float y,float z) {
                    pc_walk_resume(x,y,z);
                    updateScript(16);
                };
                point(2070.86f,-1793.84f,12.661f);
                vm.setGlobalFloat(44,2.f);
                auto shop=[&](uint8_t on) { exec({0xfb,7,T,'B','A','R','B','E','R','S',0,I,on}); };
                auto barber=[&] { walk(2070.86f,-1793.84f,12.661f); };
                vm.setGlobalFloat(48,411.5f);
                vm.setGlobalFloat(52,-15.f);
                vm.setGlobalFloat(56,1001.f);
                run({0x8a,1,G,48,0,G,52,0,G,56,0,G,60,0,0x8b,1,G,60,0,I,3});
                assert(vm.globalInt(60)>0);
                exec({0xdc,8,G,60,0,G,32,0,G,36,0,G,44,0});
                const auto& icon=radar.slots[vm.globalInt(60)-1];
                float mx,my,mz;
                assert(pc_scm::markerPosition(icon,mx,my,&mz));
                assert(hypotf(mx-2070.86f,my+1793.84f)<.01f && fabsf(mz-12.661f)<.01f);
                shop(0);
                barber();
                assert(!world::area());
                shop(1);
                exec({0xe7,8,I,1});
                barber();
                assert(!world::area());
                exec({0xe7,8,I,0});
                exec({0xb4,9,G,32,0,G,36,0,G,44,0,S,128,0,I,1});
                barber();
                assert(!world::area());
                exec({0xb4,9,G,32,0,G,36,0,G,44,0,S,128,0,I,0});
                walk(2071.9f,-1793.84f,12.661f);
                assert(!world::area());
                barber();
                assert(world::area()==2 && hypotf(p.x-411.626f,p.y+21.4333f)<.01f);
                assert(pc_scm::markerPosition(icon,mx,my,&mz) && mx==411.5f && my==-15 && mz==1001);
                assert(pc_scm::markerPosition(icon,mx,my) && mx==411.5f && my==-15);
                updateScript(16);
                shop(0);
                walk(411.626f,-23.3333f,1000.8f);
                assert(!world::area() && hypotf(p.x-2074,p.y+1793.94f)<.01f);
                assert(pc_scm::markerPosition(icon,mx,my) && fabsf(mx-2070.86f)<.01f);
                shop(1);
                updateScript(16);
                walk(2105.32f,-1806.49f,12.6941f);
                assert(world::area()==5 && hypotf(p.x-372.352f,p.y+131.651f)<.01f);
                updateScript(16);
                assert(!pc_scm::markerPosition(icon,mx,my,&mz));
                run({0x64,1,G,60,0});
                walk(372.352f,-133.551f,1000.45f);
                assert(!world::area() && hypotf(p.x-2103.46f,p.y+1806.59f)<.01f);
                pc_walk_restart(&view,before.x,before.y,before.z,before.heading);
                updateScript(16);
                current()=car;
                p=before;
            }
            point(2309.62f,-1643.63f,13.8385f);
            exec({0xad,8,G,28,0,G,32,0,G,36,0,G,44,0});
            exec({0x4c,9,G,28,0,G,0,0,G,4,0,G,8,0,G,12,0});
            assert(fabsf(vm.globalFloat(0)-2309.62f)<.01f);
            exec({0x4b,9,G,28,0,G,0,0});
            assert(out()==0x32726162); // bar2
            assert(npc->area==11);
            point(501.981f,-67.7502f,997.835f);
            run({0xad,8,G,28,0,G,32,0,G,36,0,G,44,0});
            assert(!npc->area);
            exec({0xc2,1,G,16,0});
            exec({0x4f,3,G,28,0});
            assert(pc_ped::lookup(actor) && !npc->holdPosition);
            run({0x9b,0,G,28,0,0x9b,0,G,16,0});
        }
        {
            // Exercise task dispatch with real script residents and a driver.
            vm.setGlobalFloat(32,p.x); vm.setGlobalFloat(36,p.y); vm.setGlobalFloat(40,p.z);
            vm.setGlobalFloat(44,2); vm.setGlobalFloat(48,8);
            run({0x9a,0,I,4,I,255,G,32,0,G,36,0,G,40,0,G,28,0});
            run({0x9a,0,I,4,I,255,G,32,0,G,36,0,G,40,0,G,16,0});
            const int h=vm.globalInt(28);
            auto* a=pc_ped::scriptActor(h);
            auto* b=pc_ped::scriptActor(vm.globalInt(16));
            assert(a && b && a!=b);
            for (uint8_t flag:{1,0}) {
                exec({0x70,7,G,28,0,I,flag});
                assert(pc_ped::combatRules(h)->priority==bool(flag));
                assert(!pc_ped::combatRules(vm.globalInt(16))->priority);
            }
            const float x=a->x,y=a->y,z=a->z;
            b->x=x+4; b->y=y;
            vm.setGlobalFloat(32,x+6);
            auto clearTask=[&]() {
                run({0x92,7,G,28,0});
                a->x=x; a->y=y; a->z=z;
            };
            for (uint8_t low:{0xd3,0xf5}) {
                exec({low,5,G,28,0,G,32,0,G,36,0,G,40,0,I,4,I,100});
                pc_ped::tick(false);
                assert(pc_ped::ordered(h,0x500+low) && (x!=a->x || y!=a->y));
                for (int i=0;i<6;i++) pc_ped::tick(false);
                assert(!pc_ped::ordered(h,0x500+low));
                clearTask();
            }
            exec({0x2e,10,G,28,0,G,32,0,G,36,0,G,40,0,I,4,I,255,G,44,0});
            assert(pc_ped::ordered(h,0x0A2E));
            a->x=x+5;
            pc_ped::tick(false);
            assert(!pc_ped::ordered(h,0x0A2E));
            clearTask();
            exec({0xd4,5,G,28,0,I,0});
            assert(fabsf(a->heading)<.01f);
            exec({0x39,6,G,28,0,G,16,0});
            assert(sinf(a->heading)<-.99f);
            exec({0xba,6,G,28,0,G,32,0,G,36,0,G,40,0});
            assert(sinf(a->heading)<-.99f);
            exec({0xb9,5,G,28,0,I,100});
            auto taskStatus=[&](int op) {
                exec({0x2e,6,G,28,0,S,uint8_t(op),uint8_t(op>>8),G,0,0});
                return out();
            };
            assert(taskStatus(0x05B9)==1 && taskStatus(-1)==1);
            vm.update(101);
            assert(taskStatus(0x05B9)==7 && taskStatus(-1)==7);
            // INTRO2 watches SMOKE_RYD at .785 and EAT_VOMIT_P at .463.
            // Use real clips and a two-object chain on the smoking hand.
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,20,0,
                 0x9b,2,S,0xc9,4,G,32,0,G,36,0,G,40,0,G,24,0});
            assert(vm.globalInt(20)>0 && vm.globalInt(24)>0);
            vm.setGlobalFloat(52,.04f);
            vm.setGlobalFloat(56,.1f);
            vm.setGlobalFloat(60,-.02f);
            exec({0x0a,7,G,28,0,G,20,0,G,52,0,G,56,0,G,60,0,I,5,I,16,
                  14,4,'N','U','L','L',14,4,'N','U','L','L',I,255});
            assert(run({0x37,7,G,28,0,G,20,0}));
            run({5,6,G,28,0,14,9,'S','M','O','K','E','_','R','Y','D',
                 14,4,'S','H','O','P',G,44,0,I,1,I,0,I,0,I,0,I,255});
            auto stepPose=[&]() {
                pc_ped::streamScripts(view.world);
                mp_game::stepScripts(.05f);
                vm.update(50);
            };
            auto hand=[&](uint8_t object,float (&v)[3]) {
                run({0xbb,1,G,object,0,G,0,0,G,4,0,G,8,0});
                for (int k=0;k<3;k++) v[k]=vm.globalFloat(k*4);
            };
            stepPose();
            assert(exec({0x11,6,G,28,0,14,9,'s','m','o','k','e','_','r','y','d'}));
            float firstHand[3],parentPos[3],childPos[3];
            hand(20,firstHand);
            for (int i=0;i<400;i++) {
                exec({0x13,6,G,28,0,14,9,'S','M','O','K','E','_','R','Y','D',G,0,0});
                if (vm.globalFloat(0)>=.785f) break;
                stepPose();
            }
            assert(vm.globalFloat(0)>=.785f && vm.globalFloat(0)<=1);
            exec({0x9a,6,G,24,0,G,20,0,I,0,I,0,I,0,I,0,I,0,I,0});
            // A reverse edge would create a cycle and must leave the hand intact.
            exec({0x9a,6,G,20,0,G,24,0,I,0,I,0,I,0,I,0,I,0,I,0});
            assert(run({0x37,7,G,28,0,G,20,0}));
            float travel=0;
            for (int i=0;i<140;i++) {
                stepPose();
                hand(20,parentPos);
                hand(24,childPos);
                for (int k=0;k<3;k++) {
                    assert(fabsf(parentPos[k]-childPos[k])<.001f);
                    travel=fmaxf(travel,fabsf(parentPos[k]-firstHand[k]));
                }
            }
            assert(travel>.03f);
            exec({0x0b,7,G,28,0,I,1});
            assert(!run({0x37,7,G,28,0,G,20,0}));
            a->x+=3;
            hand(20,childPos);
            assert(fabsf(childPos[0]-parentPos[0])<.001f);
            run({8,1,G,24,0,8,1,G,20,0});
            clearTask();
            exec({0x12,8,I,1,14,11,'E','A','T','_','V','O','M','I','T','_','P',
                  14,4,'F','O','O','D',G,44,0,I,0,I,0,I,0,I,0,I,255});
            stepPose();
            assert(exec({0x11,6,I,1,14,11,'E','A','T','_','V','O','M','I','T','_','P'}));
            run({5,6,I,1,14,9,'W','A','L','K','_','C','I','V','I',
                 14,3,'P','E','D',G,44,0,I,1,I,1,I,1,I,0,I,255});
            exec({0x2e,6,I,1,S,5,6,G,0,0});
            assert(out()==2);
            bool crossed=false;
            for (int i=0;i<400;i++) {
                stepPose();
                exec({0x13,6,I,1,14,11,'E','A','T','_','V','O','M','I','T','_','P',G,0,0});
                crossed|=vm.globalFloat(0)>=.463f;
                if (mp_game::animationCommand(1,0x0611,"walk_civi",0)) break;
            }
            assert(crossed && mp_game::animationCommand(1,0x0611,"walk_civi",0));
            exec({0x92,7,I,1});
            // Ryder shopkeeper. Finish a walk, fire uphill, then stop and
            // release both sequence handles while the child is running.
            auto savedWeapons=a->weapons;
            a->weapons.give(25,8);
            vm.setGlobalFloat(52,z+4);
            run({0x15,6,G,20,0,0xd3,5,I,255,G,32,0,G,36,0,G,40,0,I,6,I,100,
                 0x68,6,I,255,G,32,0,G,36,0,G,52,0,S,232,3,0x16,6,G,20,0,
                 0x15,6,G,24,0,0x18,6,I,255,G,20,0,0xba,5,I,255,I,100,0x16,6,G,24,0});
            exec({0x18,6,G,28,0,G,24,0});
            run({0x1b,6,G,20,0,0x1b,6,G,24,0});
            assert(taskStatus(0x05D3)==1 && taskStatus(0x0668)==7);
            vm.update(101);
            assert(taskStatus(0x0668)==1 && taskStatus(0x0618)==1);
            for (int i=0;i<60;i++) pc_ped::tick(false);
            assert(a->aiming && a->aimPitch<0 && a->aimBlend>0 && a->weapons.ammo(25)<8);
            pc_ped::tick(false);
            vm.update(16);
            assert(taskStatus(0x0668)==7 && taskStatus(0x05BA)==1);
            vm.update(101);
            assert(taskStatus(0x0618)==7);
            exec({0x68,6,G,28,0,G,32,0,G,36,0,G,52,0,I,255});
            assert(taskStatus(-1)==1);
            exec({0x92,7,G,28,0});
            assert(taskStatus(-1)==7 && !a->aiming && !a->aimBlend);
            a->weapons=savedWeapons;
            clearTask();
            // 0687 releases the task first and blends the outgoing pose.
            // 0792 also discards the rendered clip before the next frame.
            for (bool immediate : {false,true}) {
                run({5,6,G,28,0,14,9,'W','A','L','K','_','C','I','V','I',
                     14,3,'P','E','D',G,44,0,I,1,I,1,I,1,I,0,I,255});
                for (int i=0;i<12;i++) {
                    pc_ped::streamScripts(view.world);
                    mp_game::stepScripts(.05f);
                }
                auto visible=[&]{ return mp_game::animationCommand(h,0x0611,"walk_civi",0)!=0; };
                assert(visible() && taskStatus(0x0605)==1);
                if (immediate) exec({0x92,7,G,28,0});
                else exec({0x87,6,G,28,0});
                assert(taskStatus(0x0605)==7 && visible()==!immediate);
                mp_game::stepScripts(.05f);
                assert(!visible());
                mp_game::stepScripts(.2f);
            }
            // A frozen final frame must not block the following task.
            run({0x15,6,G,24,0,5,6,I,255,14,9,'W','A','L','K','_','C','I','V','I',
                 14,3,'P','E','D',G,44,0,I,0,I,1,I,1,I,1,I,255,
                 0xba,5,I,255,I,100,0x16,6,G,24,0,0x18,6,G,28,0,G,24,0});
            for (int i=0;i<120 && !pc_ped::ordered(h,0x05BA);i++) {
                pc_ped::streamScripts(view.world);
                mp_game::stepScripts(.05f);
                vm.update(50);
            }
            assert(pc_ped::ordered(h,0x05BA));
            run({0x1b,6,G,24,0});
            clearTask();
            run({0x15,6,G,24,0,0xb9,5,I,255,I,100,0xba,5,I,255,I,100,0x16,6,G,24,0,
                 0x18,6,G,28,0,G,24,0});
            vm.update(50);
            assert(!pc_ped::ordered(h,0x05BA));
            vm.update(51);
            assert(pc_ped::ordered(h,0x05BA));
            clearTask();
            run({0x1b,6,G,24,0});
            exec({0xba,5,G,28,0,I,100});
            pc_ped::tick(false);
            assert(pc_ped::ordered(h,0x05BA) && !a->speed);
            assert(exec({0x11,6,G,28,0,14,11,'I','D','L','E','_','s','t','a','n','c','e'}));
            exec({0x13,6,G,28,0,14,11,'I','D','L','E','_','s','t','a','n','c','e',G,0,0});
            assert(vm.globalFloat(0)>=0 && vm.globalFloat(0)<=1);
            clearTask();
            a->heading=0;
            exec({0xbf,5,G,28,0,G,16,0,I,100});
            assert(a->look.yaw!=0);
            run({0x15,6,G,24,0,0x47,6,I,255,0x16,6,G,24,0});
            assert(a->look.yaw!=0);
            exec({0x18,6,G,28,0,G,24,0});
            assert(!a->look.yaw);
            run({0x1b,6,G,24,0});
            exec({0xbf,5,G,28,0,G,16,0,I,100});
            vm.update(101);
            assert(!a->look.yaw);
            vm.update(16);
            clearTask();
            exec({0x88,6,G,28,0,I,0,I,0,I,0});
            exec({0xde,5,G,28,0});
            assert(pc_ped::ordered(h,0x05DE));
            exec({0x38,6,G,28,0,I,1});
            assert(!pc_ped::ordered(h,0x05DE));
            exec({0x38,6,G,28,0,I,0});
            for (uint8_t low:{0xda,0xdc}) {
                exec({low,5,G,28,0,G,32,0,G,36,0,G,40,0,G,48,0,I,255});
                pc_ped::tick(false);
                assert(pc_ped::ordered(h,0x500+low) && a->x<x);
                clearTask();
            }
            exec({0xdb,5,G,28,0,G,16,0,G,48,0,I,255});
            pc_ped::tick(false);
            assert(a->x<x);
            clearTask();
            exec({0x51,7,G,28,0,G,16,0,G,48,0,I,255,I,0,I,0,I,0,G,44,0});
            assert(pc_ped::ordered(h,0x0751));
            clearTask();
            exec({0xd9,5,G,28,0,G,16,0,I,255,G,44,0});
            pc_ped::tick(false);
            assert(a->x>x);
            clearTask();
            exec({0xa8,6,G,28,0,G,16,0,I,255,G,44,0,I,0});
            assert(pc_ped::ordered(h,0x06A8));
            clearTask();
            for (uint8_t low:{0x50,0x59}) {
                exec({low,8,G,28,0,G,16,0});
                pc_ped::tick(false);
                assert(pc_ped::ordered(h,0x800+low) && a->x>x);
                clearTask();
            }
            exec({0x73,6,G,28,0,G,44,0,I,0,I,100});
            assert(a->recovering());
            clearTask();
            for (int i=0;i<240 && a->recovering();i++) pc_ped::tick(false);
            assert(!a->recovering());
            auto playing=[&](int actor,int task) {
                return mp_game::animationCommand(actor,0x062e,nullptr,task)==1;
            };
            b->x=x+1; b->y=y; b->z=z;
            exec({0x77,6,G,28,0,G,16,0,I,1,I,0});
            vm.update(16);
            assert(playing(h,0x0677) && playing(vm.globalInt(16),0x0677));
            clearTask();
            exec({0x23,8,G,28,0,G,16,0,G,44,0,I,0});
            animstore::serviceScriptBlocks();
            vm.update(16);
            assert(playing(h,0x0823) && playing(vm.globalInt(16),0x0823));
            clearTask();
            for (uint8_t low:{0xc3,0xc7,0xc8}) {
                exec({low,5,G,28,0});
                vm.update(16);
                assert(playing(h,low==0xb0 ? 0x06B0 : 0x0500+low));
                clearTask();
            }
            for (uint8_t low:{0xbd,0xc4,0xc5,0xb0}) {
                exec({low,uint8_t(low==0xb0 ? 6 : 5),G,28,0,I,100});
                vm.update(16);
                assert(playing(h,low==0xb0 ? 0x06B0 : 0x0500+low));
                clearTask();
            }
            a->x=780; a->y=-2220; a->z=-.5f;
            vm.setGlobalFloat(52,783); vm.setGlobalFloat(56,-2220);
            exec({0xe1,7,G,28,0,G,52,0,G,56,0,I,0});
            vm.update(16);
            assert(a->x>780);
            clearTask();
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,12,0});
            exec({0xe2,6,G,28,0,G,12,0,I,255,G,44,0});
            assert(pc_ped::ordered(h,0x06E2));
            clearTask();
            run({8,1,G,12,0});
            run({0x1d,6,G,32,0,G,36,0,G,40,0,I,0,G,44,0,I,0,G,24,0});
            exec({0x4c,7,G,28,0,G,24,0});
            assert(pc_ped::ordered(h,0x074C));
            a->x=x+6;
            vm.update(16);
            assert(run({0x42,6,G,28,0,G,24,0}));
            run({0x1e,6,G,24,0});
            clearTask();
            run({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,12,0});
            const int car=vm.globalInt(12);
            assert(car>0);
            auto& vehicle=cars[car-1];
            exec({0x72,7,G,28,0,G,12,0,I,255,G,44,0});
            pc_ped::tick(false);
            assert(pc_ped::ordered(h,0x0772) && a->x>x);
            clearTask();
            pc_ped::board(h,car,-2);
            assert(a->car==car && a->seat==-1);
            vm.setGlobalFloat(32,x+25);
            exec({0xd1,5,G,28,0,G,12,0,G,32,0,G,36,0,G,40,0,G,48,0,I,0,I,255,I,2});
            assert(vehicle.order.driver==h && vehicle.order.x==x+25 && vehicle.style==2);
            exec({0xc7,6,G,28,0,G,12,0,I,1,I,100});
            assert(vehicle.temporary.ticks);
            run({0x92,7,G,28,0});
            assert(!vehicle.temporary.ticks && !vehicle.order.driver);
            exec({0xd2,5,G,28,0,G,12,0,G,48,0,I,1});
            assert(vehicle.order.driver==h && vehicle.mission==1 && vehicle.style==1);
            const std::initializer_list<uint8_t> route={0xd6,5,0xd7,5,G,32,0,G,36,0,G,40,0};
            exec({0xbb,6,G,28,0,G,12,0,G,48,0},route);
            assert(vehicle.order.driver==h && vehicle.order.x==x+25);
            vm.setGlobalFloat(32,x+30);
            exec({0xe7,7,G,28,0,G,12,0,G,48,0,I,1,S,0xec,1,I,3},route);
            assert(vehicle.order.driver==h && vehicle.order.x==x+30 && vehicle.style==3);
            run({0x92,7,G,28,0});
            exec({0x33,6,G,28,0});
            assert(pc_ped::ordered(h,0x05CD));
            for (int i=0;i<65;i++) pc_ped::tick(false);
            assert(!a->car);
            pc_ped::board(h,car,-2);
            exec({0x22,6,G,28,0,G,12,0});
            assert(!a->car);
            pc_ped::board(h,car,-2);
            exec({0xcf,5,G,28,0,G,12,0,G,32,0,G,36,0,G,40,0});
            assert(pc_ped::ordered(h,0x05CF));
            for (int i=0;i<65;i++) pc_ped::tick(false);
            assert(!a->car && pc_ped::ordered(h,0x05CF));
            run({0xa6,0,G,12,0});
            run({0x9b,0,G,28,0,0x9b,0,G,16,0});
        }
        {
            auto point=[&](float x,float y,float z) {
                vm.setGlobalFloat(32,x); vm.setGlobalFloat(36,y); vm.setGlobalFloat(40,z);
            };
            // CTrain::RemoveMissionTrains must not collect a released consist.
            point(2555.46f,2292.25f,2.27664f);
            auto train=[&]() -> Car& {
                run({0xd8,6,I,1,G,32,0,G,36,0,G,40,0,I,1,G,12,0});
                assert(vm.globalInt(12)>0);
                return cars[vm.globalInt(12)-1];
            };
            auto& released=train();
            exec({0xda,6});
            exec({0xd9,6});
            assert(released.exists);
            exec({0xdb,6});
            assert(!released.exists);
            auto& mission=train();
            exec({0xd9,6});
            assert(!mission.exists);

            point(2309.62f,-1643.63f,13.8385f);
            vm.setGlobalFloat(44,2);
            run({0x9a,0,I,4,I,255,G,32,0,G,36,0,G,40,0,G,28,0});
            auto* a=pc_ped::scriptActor(vm.globalInt(28));
            assert(a && !a->entrance);
            auto enabled=[&]() { return pc_scm::entranceEnabled(vm.globalFloat(32),vm.globalFloat(36)); };
            assert(enabled());
            exec({0xe7,8,I,1});
            assert(!enabled());
            exec({0xe7,8,I,0});
            exec({0x8e,9,T,'b','A','r','2',0,0,0,0,S,0,64,I,0});
            assert(!enabled());
            exec({0x8e,9,T,'B','A','R','2',0,0,0,0,S,0,64,I,1});
            assert(enabled());
            exec({0xfb,7,9,'B','A','R','2',0,0,0,0,I,0});
            assert(!enabled());
            exec({0xb4,9,G,32,0,G,36,0,G,44,0,S,0,64,I,1});
            assert(enabled());
            exec({0xe7,8,I,1});
            run({0xad,8,G,28,0,G,32,0,G,36,0,G,44,0});
            assert(a->entrance);
            int targetArea=a->area;
            assert(targetArea==11 && !world::area());
            a->area=0; a->entrance=0;
            run({0x31,6,I,0,G,28,0});
            exec({0x64,8,G,32,0,G,36,0,G,44,0,I,0});
            run({0xad,8,I,1,G,32,0,G,36,0,G,44,0});
            assert(world::area()==targetArea && !a->area);
            world::setArea(0);
            exec({0x64,8,G,32,0,G,36,0,G,44,0,I,1});
            run({0xad,8,I,1,G,32,0,G,36,0,G,44,0});
            assert(a->area==targetArea && a->entrance && a->z==p.z);
            exec({0x64,8,G,32,0,G,36,0,G,44,0,I,0});
            point(501.981f,-67.7502f,997.835f);
            run({0xad,8,I,1,G,32,0,G,36,0,G,44,0});
            assert(!world::area() && !a->area && !a->entrance);
            exec({0xe7,8,I,0});
            run({0x9b,0,G,28,0});
            assert(pc_scm::audioZone(823,3,1004)==24);
            exec({0x17,9,9,'o','t','b',0,0,0,0,0,I,0});
            assert(pc_scm::audioZone(823,3,1004)!=24);
            exec({0x17,9,9,'O','T','B',0,0,0,0,0,I,1});
            assert(pc_scm::audioZone(823,3,1004)==24);

            point(p.x,p.y,p.z);
            exec({0x94,9,G,32,0,G,36,0,G,40,0});
            pc_ped::tick(false);
            assert(pc_ped::wanderBlocked(p.x,p.y,p.z));
            run({0x95,9});
            run({6,6,G,32,0,G,36,0,G,32,0,G,36,0});
            assert(vm.rules().pathRequest.contains(p.x,p.y));
            run({7,6});
            assert(!vm.rules().pathRequest.active);
            assert(!pc_ped::wanderBlocked(p.x,p.y,p.z));
            point(p.x+8,p.y+8,p.z);
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,12,0});
            auto smashed=[&]() { return exec({0xf0,7,G,32,0,G,36,0,G,40,0,G,44,0,S,0xc8,4}); };
            auto damaged=[&]() { return exec({0x16,7,G,32,0,G,36,0,G,40,0,G,44,0,S,0xc8,4,I,1,I,1}); };
            assert(!smashed() && !damaged());
            run({0x1f,7,G,12,0,I,0});
            assert(smashed() && damaged());
            run({8,1,G,12,0});

            float origin[]={p.x,p.y,p.z+6};
            point(p.x-3,p.y-3,p.z+3);
            vm.setGlobalFloat(48,p.x+3); vm.setGlobalFloat(52,p.y+3); vm.setGlobalFloat(56,p.z+9);
            auto projectile=[&]() { return exec({0xee,2,G,32,0,G,36,0,G,40,0,G,48,0,G,52,0,G,56,0}); };
            assert(!projectile());
            pc_heavy::fire(1,35,origin,0,0);
            assert(projectile());
            pc_heavy::clear();
            assert(!projectile());

            point(p.x,p.y,p.z+6);
            run({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,12,0});
            assert(vm.globalInt(12)>0);
            auto& c=cars[vm.globalInt(12)-1];
            vm.setGlobalFloat(44,4);
            vm.setGlobalFloat(48,p.x-4); vm.setGlobalFloat(52,p.y-4); vm.setGlobalFloat(56,p.z+2);
            auto fires=[&]() {
                exec({0xc3,6,G,32,0,G,36,0,G,40,0,G,44,0,G,0,0});
                int n=out();
                vm.setGlobalFloat(64,p.x+4); vm.setGlobalFloat(68,p.y+4); vm.setGlobalFloat(72,p.z+10);
                exec({0x86,7,G,48,0,G,52,0,G,56,0,G,64,0,G,68,0,G,72,0,G,0,0});
                assert(n==out());
                return n;
            };
            assert(fires()==0);
            c.health=100;
            assert(fires()==1);
            exec({0x25,3,G,12,0,G,24,0});
            assert(fires()==1);
            auto extinguish=[&]() { exec({0x80,9,G,32,0,G,36,0,G,40,0,G,44,0}); };
            c.burnTicks=55;
            extinguish();
            assert(!fires() && c.health==250 && !c.burnTicks && run({0xd0,2,G,24,0}));
            run({0xd1,2,G,24,0});
            {
                auto ignite=[&](int n) {
                    vm.setGlobalInt(60,n);
                    exec({0xcf,2,G,32,0,G,36,0,G,40,0,G,60,0,I,1,G,24,0});
                    assert(run({0x73,9,G,24,0}));
                };
                exec({0x28,8,I,0});
                ignite(3);
                exec({0x28,8,I,3});
                vm.update(1500);
                assert(fires()==1);
                extinguish();
                run({0xd1,2,G,24,0});
                // A failed spread probe must not leave a child in mid-air.
                point(p.x,p.y,p.z+40);
                ignite(1);
                vm.update(30000);
                for (const auto& child:vm.effects.slots)
                    assert(child.kind!=scm::WorldEffects::Fire || !child.depth);
                run({0xd1,2,G,24,0});
                for (int n=0;n<12;n++) col::update(p.x,p.y,p.z);
                col::Hit floor;
                assert(col::groundAt(p.x,p.y,p.z+3,p.z-3,floor));
                point(p.x,p.y,floor.z+.25f);
                exec({0x5d,5,I,0,I,1});
                const scm::FireRegion box{p.x,p.y,floor.z,5,0,0,true};
                float firstX=0,firstY=0;
                int firstTime=0;
                bool variedTime=false,variedPosition=false;
                auto countFires=[&]() { return vm.effects.count(box,world::area()); };
                for (int attempt=0;attempt<4;++attempt) {
                    ignite(1);
                    int elapsed=0;
                    while (countFires()==1 && elapsed<60000) {
                        vm.update(20);
                        elapsed+=20;
                    }
                    assert(countFires()==2);
                    for (const auto& child:vm.effects.slots) {
                        if (!child.playing || child.kind!=scm::WorldEffects::Fire || !child.depth) continue;
                        assert(child.depth==1 && !child.spread && child.scriptedFire() && !child.handle);
                        assert(child.remaining>=19980 && child.remaining<26000);
                        assert(fabsf(child.x-p.x)<=3 && fabsf(child.y-p.y)<=3);
                        col::Hit surface;
                        assert(col::groundAt(child.x,child.y,floor.z+1.25f,floor.z-9.75f,surface));
                        assert(fabsf(child.z-surface.z)<.01f);
                        if (!attempt) { firstX=child.x; firstY=child.y; firstTime=elapsed; }
                        variedTime|=elapsed!=firstTime;
                        variedPosition|=child.x!=firstX && child.y!=firstY;
                    }
                    if (attempt<3) { run({0x1a,3}); assert(!countFires()); }
                }
                assert(variedPosition && variedTime);
                // The parent can start multiple fires without consuming a generation.
                for (int n=0;n<60 && countFires()<3;n++) vm.update(500);
                assert(countFires()>=3);
                run({0xd1,2,G,24,0});
                int children=countFires();
                exec({0x86,9});
                run({0x1a,3});
                assert(children>=2 && countFires()==children);
                vm.update(26000);
                assert(!countFires());

                // Fill the last five slots explicitly after the spread reserve kicks in.
                ignite(1);
                int parent=vm.globalInt(24);
                for (int n=0;n<9;n++) ignite(0);
                for (int n=0;n<60 && countFires()==10;n++) vm.update(500);
                assert(countFires()==11);
                for (int n=0;n<10;n++) vm.update(1000);
                assert(countFires()==11);
                for (int n=0;n<5;n++) ignite(0);
                vm.update(1000);
                assert(countFires()==16 && vm.effects.find(parent,true)->playing);
                assert(!vm.effects.start(p.x,p.y,p.z,world::area(),1,1));
                run({0x1a,3});
                assert(!countFires());

                // A script parent can absorb nearby ordinary flames, never another
                // script handle. Test the seven-second strength steps after release.
                for (int n=0;n<10;n++) ignite(0);
                exec({0x86,9});
                ignite(1);
                auto* survivor=vm.effects.find(vm.globalInt(24),true);
                ignite(0);
                for (int n=0;n<149 && survivor->size<3;n++) vm.update(20);
                assert(survivor->size==3 && survivor->remaining>=6980);
                assert(run({0x73,9,G,24,0}));
                // Isolate the merged flame for an exact lifetime check.
                for (auto& f:vm.effects.slots)
                    if (f.kind==scm::WorldEffects::Fire && &f!=survivor) f={};
                survivor->spread=0;
                exec({0x86,9});
                assert(!survivor->handle && survivor->remaining);
                vm.update(survivor->remaining);
                assert(survivor->size==2 && survivor->remaining==7000);
                vm.update(13999);
                assert(survivor->size==1 && survivor->remaining==1);
                vm.update(1);
                assert(!countFires());

                // 0828 limits depth independently for every branch, including
                // when a new limit is selected after the parent was created.
                exec({0x28,8,I,2});
                ignite(3);
                exec({0x28,8,I,3});
                for (int n=0;n<45;n++) vm.update(1000);
                int grandchildren=0;
                for (const auto& f:vm.effects.slots) if (f.scriptChild) {
                    assert(f.generations==2 && f.depth<=2);
                    if (f.depth==2) { assert(!f.spread); ++grandchildren; }
                }
                assert(grandchildren>0);
                run({0x1a,3});
                for (const auto& f:vm.effects.slots) assert(!f.scriptedFire());
                point(p.x,p.y,p.z+6);

                run({0x9a,0,I,4,S,255,0,G,32,0,G,36,0,G,40,0,G,28,0});
                int actor=vm.globalInt(28);
                auto* npc=pc_ped::scriptActor(actor);
                assert(npc && npc->model==255);
                int hp=npc->health;
                assert(pc_ped::defencePercent(255)==150 && pc_ped::defencePercent(7)==110);
                npc->armour=20;
                exec({0x26,3,G,28,0,G,24,0});
                npc->x+=10;
                vm.update(499);
                extinguish();
                assert(npc->health==hp && npc->armour==2 && vm.effects.attached(actor)->x==npc->x);
                vm.update(501);
                assert(npc->health==hp-17 && !npc->armour);
                npc->rules|=scm::EntityRules::Fire;
                vm.update(500);
                assert(npc->health==hp-17);
                run({0x9b,0,G,28,0});
                assert(run({0xd0,2,G,24,0}));
                run({0xd1,2,G,24,0});

                run({0x9a,0,I,4,I,7,G,32,0,G,36,0,G,40,0,G,28,0});
                npc=pc_ped::scriptActor(vm.globalInt(28));
                assert(npc && npc->model==7);
                hp=npc->health;
                exec({0x26,3,G,28,0,G,24,0});
                vm.update(2000);
                assert(npc->health==hp-55);
                run({0x9b,0,G,28,0});
                run({0xd1,2,G,24,0});

                point(p.x,p.y,p.z);
                const float initial=p.health,armour=p.armour;
                p.armour=0;
                ignite(0);
                ignite(0);
                pc_ped::scriptHit(1,10,false,18,0);
                pc_ped::scriptHit(1,10,false,37,0);
                vm.update(500);
                assert(p.health==initial && !vm.effects.attached(1));
                exec({0x5d,5,I,0,I,0});
                vm.update(500);
                assert(p.health==initial-4 && vm.effects.attached(1));
                run({0x1a,3});
                vm.update(3500);
                assert(p.health==initial-33);
                exec({0x5d,5,I,0,I,1});
                vm.update(100);
                assert(!vm.effects.attached(1) && p.health==initial-33);
                exec({0x5d,5,I,0,I,0});
                pc_ped::scriptHit(1,1,false,37,0);
                pc_ped::scriptHit(1,1,false,18,0);
                assert(p.health==initial-35);
                p.health=initial;
                p.armour=100;
                ignite(0);
                vm.update(1);
                run({0x1a,3});
                vm.update(6998);
                assert(vm.effects.attached(1) && vm.effects.attached(1)->remaining==1);
                vm.update(1);
                assert(!vm.effects.attached(1) && p.armour==43 && p.health==initial);
                exec({0x26,3,I,1,G,24,0});
                exec({0x5d,5,I,0,I,1});
                vm.update(1000);
                assert(p.armour==43 && vm.effects.attached(1));
                extinguish();
                assert(!vm.effects.attached(1));
                exec({0x5d,5,I,0,I,0});
                run({0x1a,3});
                p.armour=armour;
                point(p.x+60,p.y,p.z+6);
                run({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,28,0});
                int car=vm.globalInt(28);
                assert(car>0);
                exec({0x25,3,G,28,0,G,24,0});
                auto& body=cars[car-1];
                body.x+=3;
                body.heading=1.1f;
                vm.update(4999);
                const auto& lamp=modelFor(body.type).lamps[0];
                assert(lamp[1]>0);
                float lx,ly,lz;
                deckPoint(body,lamp,lx,ly,lz);
                auto* flame=vm.effects.attached(-car);
                assert(flame && fabsf(flame->x-lx)<.001f && fabsf(flame->y-ly)<.001f &&
                       fabsf(flame->z-lz-.15f)<.001f);
                run({0xf5,6,G,24,0,G,64,0,G,68,0,G,72,0});
                assert(vm.globalFloat(64)==flame->x && vm.globalFloat(68)==flame->y && vm.globalFloat(72)==flame->z);
                vm.update(1);
                assert(body.health==1000 && vm.effects.attached(-car));
                exec({0x86,9});
                vm.update(1000);
                assert(body.health==940);
                vm.update(2500);
                assert(body.health==820 && !vm.effects.attached(-car));
                run({0xa6,0,G,28,0});
                run({0x1a,3});
                pc_heavy::clear();
                vm.setGlobalFloat(44,2);
                point(p.x,p.y,p.z+6);
            }
            c.health=1000;
            auto clear=[&]() { exec({0x95,3,G,32,0,G,36,0,G,40,0,G,44,0,I,1}); };
            clear();
            assert(c.exists);
            run({0xa6,0,G,12,0});
            auto parked=[&]() {
                int count=0;
                for (auto& car:cars) if (car.exists && car.released && hypotf(car.x-p.x,car.y-p.y)<2) ++count;
                return count;
            };
            assert(!parked());
            for (int i=0;i<2;i++) exec({0xc5,3,G,32,0,G,36,0,G,40,0,I,0});
            assert(parked()==1);
            clear();
            assert(!parked());
            point(p.x,p.y,p.z);
            assert(!exec({0x5a,8,S,0xec,1,G,32,0,G,36,0,G,40,0}));
            assert(exec({0x5a,8,S,0x54,2,G,32,0,G,36,0,G,40,0}));
            vm.setGlobalFloat(44,110);
            clear();
        }
        {
            using R=scm::ScriptRadar;
            vm.setGlobalFloat(32,2309.62f);
            vm.setGlobalFloat(36,-1643.63f);
            vm.setGlobalFloat(40,13.8385f);
            vm.setGlobalFloat(44,2.f);
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,12,0});
            exec({0x88,1,G,12,0,G,16,0});
            assert(vm.globalInt(16)>0);
            const auto& m=radar.slots[vm.globalInt(16)-1];
            assert(m.target==R::Object && m.handle==vm.globalInt(12));
            run({0xbc,1,G,12,0,G,44,0,G,44,0,G,40,0});
            updateScript(1);
            assert(m.x==2 && m.y==2);
            exec({0xdc,8,G,16,0,G,32,0,G,36,0,G,44,0});
            float x,y;
            assert(m.entry>=0 && pc_scm::markerPosition(m,x,y));
            assert(fabsf(x-2309.62f)<.01f && fabsf(y+1643.63f)<.01f);
            exec({0xdc,8,G,16,0,I,0,I,0,G,44,0});
            assert(m.entry==-1 && pc_scm::markerPosition(m,x,y) && x==2 && y==2);
            run({8,1,G,12,0});
            assert(m.target==R::Free);
            exec({0x88,1,I,0,G,16,0});
            assert(!vm.globalInt(16));

            run({0xb1,6,G,32,0,G,36,0,G,40,0,I,0,I,0,I,0,G,44,0,G,44,0,G,12,0});
            exec({0xc4,6,G,12,0,G,16,0});
            assert(vm.globalInt(16)>0);
            const auto& light=radar.slots[vm.globalInt(16)-1];
            assert(light.target==R::Searchlight && light.x==vm.globalFloat(32));
            run({0xb2,6,G,12,0});
            vm.update(16);
            assert(light.target==R::Free);

            const auto& h=vm.missionHud();
            exec({0x4c,5,T,'A','M','B','U','L','A','E',0});
            assert(pc_scm::messageText("ALEVEL"));
            exec({0xba,0,T,'G','A','N',0,0,0,0,0,I,100,I,1});
            assert(h.big.active() && h.big.style==1);
            exec({0xbb,0,T,'G','A','N',0,0,0,0,0,I,100,I,1});
            exec({0xbb,0,T,'S','T','A','R',0,0,0,0,I,100,I,1});
            assert(!strcmp(h.small.key,"GAN"));
            exec({0xd5,3,T,'G','A','N',0,0,0,0,0});
            assert(!strcmp(h.small.key,"STAR") && h.big.active());
            exec({0xbc,0,T,'G','A','N',0,0,0,0,0,I,100,I,1});
            assert(!strcmp(h.small.key,"GAN"));
            exec({0xeb,3});
            assert(!h.small.active() && h.big.active());
            exec({0xd6,3,T,'G','A','N',0,0,0,0,0});
            assert(!h.big.active());
            exec({0xe3,1,T,'A','L','E','V','E','L',0,0,I,42,I,100,I,2});
            assert(h.big.count==1 && h.big.numbers[0]==42);
            exec({0x0e,10,I,1});
            assert(h.big.active());
            exec({0x0e,10,I,2});
            assert(!h.big.active());
            exec({0xe5,1,T,'A','L','E','V','E','L',0,0,I,23,I,100,I,1});
            assert(h.small.count==1 && h.small.numbers[0]==23);
            exec({0xbe,0},{0xba,0,T,'G','A','N',0,0,0,0,0,I,100,I,3});
            assert(!h.small.active() && !h.big.active());
            assert(exec({0x2a,10,T,'g','a','n',0,0,0,0,0},{0xe5,3,T,'G','A','N',0,0,0,0,0}));
            assert(!exec({0x2a,10,T,'G','A','N',0,0,0,0,0},{0xe6,3}));
            exec({0x4c,5,T,0,0,0,0,0,0,0,0});
            assert(!pc_scm::messageText("ALEVEL"));

            vm.setGlobalFloat(40,64);
            auto& q=pc_scm::scriptSprites();
            unsigned textures[scm::SpriteCommands::Slots+1]{};
            auto upload=[&] { preview::scriptTextures(view.world,q,textures); };
            exec({0x8f,3,I,1,T,'c','h','i','t',0,0,0,0},
                 {0x90,3,T,'L','D','_','B','E','A','T',0});
            assert(q.dirty && !q.count && q.bindings[0].preload);
            upload();
            const unsigned original=textures[1];
            assert(glIsTexture(original) && !q.dirty);
            exec({0x8f,3,I,65,T,'C','H','I','T',0,0,0,0});
            upload();
            assert(textures[65]==original);
            exec({0x8d,3,I,1,G,32,0,G,36,0,G,40,0,G,40,0,I,50,I,100,I,80,I,40});
            assert(q.count==1 && q.draws[0].slot==1 && q.draws[0].width==64 && q.draws[0].colour.a==40);
            assert(!strcmp(q.bindings[0].dictionary,"ld_beat") && !strcmp(q.bindings[0].name,"CHIT"));
            exec({0x8f,3,I,1,T,'U','P',0,0,0,0,0,0});
            exec({0x8f,3,I,2,T,'M','I','S','S','I','N','G',0});
            upload();
            const unsigned other=textures[1];
            assert(q.dirty && other!=original && glIsTexture(other) && textures[65]==original);
            upload();
            assert(!q.dirty && !textures[2]);
            exec({0x91,3});
            assert(!q.count && !q.bindings[0].name[0] && !q.current[0]);
            upload();
            assert(!textures[1] && !textures[65] && !glIsTexture(original) && !glIsTexture(other));
        }
        {
            auto request=[&] { exec({0xed,4,T,'D','A','N','C','I','N','G',0}); };
            auto loaded=[&] { return exec({0xee,4,T,'d','a','n','c','i','n','g',0}); };
            auto remove=[&] { exec({0xef,4,T,'D','a','n','c','i','n','g',0}); };
            assert(!loaded());
            request();
            assert(!loaded() && animstore::scriptBlockPending("dancing"));
            remove();
            assert(!loaded() && !animstore::scriptBlockPending("dancing"));
            request();
            request();
            for (int i=0;i<16 && !loaded();i++) updateScript(16);
            assert(loaded());
            auto* clip=animstore::acquire(animstore::scriptBlock("dancing"),"bd_clap");
            assert(clip);
            remove();
            assert(!loaded());
            animstore::release(clip);
            exec({0xed,4,T,'M','I','S','S','I','N','G',0});
            for (int i=0;i<16 && animstore::scriptBlockPending("missing");i++) updateScript(16);
            assert(!animstore::scriptBlockPending("missing"));
            assert(!exec({0xee,4,T,'M','I','S','S','I','N','G',0}));
        }
        {
            using pc_audio::scriptVoice;
            assert(audio::enabled() && aebank::available());
            auto drain=[&] {
                while (!aebank::idle()) aebank::service(2000);
                vm.update(16);
            };
            exec({0xcf,3,I,1,S,0xd1,7}); // SCRIPT 2001
            drain();
            assert(exec({0xd0,3,I,1}) && !exec({0xd2,3,I,1}));
            exec({0xd1,3,I,1});
            assert(scriptVoice(1) && !scriptVoice(1)->loop && scriptVoice(1)->p.bank==147);
            vm.setGlobalFloat(32,p.x+1); vm.setGlobalFloat(36,p.y); vm.setGlobalFloat(40,p.z);
            exec({0xd7,3,I,1,G,32,0,G,36,0,G,40,0});
            assert(scriptVoice(1)->p.x==p.x+1 && !(scriptVoice(1)->p.flags&aesound::SOUND_FRONT_END));
            exec({0x49,9,I,1,I,1});
            assert(scriptVoice(1)->p.x==p.x);
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,12,0});
            exec({0x7c,9,I,1,G,12,0});
            assert(scriptVoice(1)->p.x==vm.globalFloat(32));
            vm.setGlobalFloat(32,p.x+3);
            run({0xbc,1,G,12,0,G,32,0,G,36,0,G,40,0});
            vm.update(16);
            assert(scriptVoice(1)->p.x==p.x+3);
            run({8,1,G,12,0});
            vm.setGlobalFloat(32,p.x+7);
            run({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,16,0});
            exec({0x16,10,I,1,G,16,0});
            run({0xaa,0,G,16,0,G,48,0,G,52,0,G,56,0});
            assert(vm.globalInt(16)>0 && scriptVoice(1)->p.x==vm.globalFloat(48));
            run({0xa6,0,G,16,0});
            exec({0x0d,4,I,1});
            assert(!scriptVoice(1) && exec({0xd2,3,I,1}));
            exec({0xcf,3,I,2,S,0x1f,7}); // Whole bank 1823
            drain();
            assert(exec({0xd0,3,I,2}) && aebank::bankReady(345));
            exec({0x0d,4,I,2});
            assert(!exec({0xd0,3,I,5}) && exec({0xd2,3,I,5}));

            vm.setGlobalFloat(32,p.x+1);
            run({0x9a,0,I,8,I,255,G,32,0,G,36,0,G,40,0,G,28,0});
            const auto& chat=vm.conversation();
            exec({0x17,7,G,28,0});
            assert(chat.building && chat.actor==vm.globalInt(28) && chat.actor>0);
            run({0x18,10,T,'G','A','N',0,0,0,0,0,T,'Y','E','S',0,0,0,0,0,T,'N','O',0,0,0,0,0,0,
                 S,0xd1,7,S,0xd1,7,S,0xd1,7,0x19,7});
            vm.update(16);
            assert(chat.choosing() && chat.captions && scriptVoice(0));
            assert(run({0x1a,7,G,28,0,T,'G','A','N',0,0,0,0,0}));
            exec({0x9c,8,G,28,0,I,0});
            assert(!chat.enabled && !scriptVoice(0));
            exec({0x9c,8,G,28,0,I,1});
            vm.update(16);
            assert(chat.choosing() && scriptVoice(0));
            pc_sample_pad(SA_INPUT_RIGHT,0,0,0,0,0);
            vm.update(16);
            pc_sample_pad(0,0,0,0,0,0);
            assert(chat.stage==scm::Conversation::Reply && !strcmp(chat.key(),"NO"));
            exec({0xed,8,I,1});
            assert(chat.actor==vm.globalInt(28));
            exec({0xed,8,G,28,0});
            assert(!chat.actor && !scriptVoice(0));
            run({0x17,7,G,28,0,0x18,10,T,'G','A','N',0,0,0,0,0,T,'Y','E','S',0,0,0,0,0,T,'N','O',0,0,0,0,0,0,
                 S,0xd1,7,S,0xd1,7,S,0xd1,7,0x47,10});
            vm.update(16);
            assert(chat.choosing() && !chat.captions && scriptVoice(0));
            run({0xed,8,G,28,0});
            run({0x9b,0,G,28,0});

            // Cache turnover must preserve a sample held by another slot.
            exec({0xcf,3,I,3,S,0xd1,7});
            drain();
            const int resident=aebank::find(147,1,false);
            const unsigned evictions=aebank::stats().evictions;
            for (int id=2;id<74;id++) {
                aebank::missionSample(147,id);
                drain();
            }
            assert(aebank::stats().evictions>evictions && aebank::sample(resident));
            exec({0xd1,3,I,3});
            assert(scriptVoice(3) && scriptVoice(3)->entry==resident);
            exec({0x0d,4,I,3});

            exec({0x94,3,I,2});
            pc_audio::update(view,0);
            const bool checkMusic=getenv("PC_TEST_MISSION_STREAMS");
            if (checkMusic) assert(pc_audio::missionTrack()==2);
            run({0x52,9,I,0,0x53,9,G,0,0});
            assert(out()==2);
            run({0x54,9});
            exec({0x91,9,I,1});
            assert(pc_audio::beatPaused());
            pc_audio::update(view,0);
            if (checkMusic) {
                assert(pc_audio::missionTrack()==180 && pc_audio::beatStatus()==3);
                int ms,type,index;
                pc_audio::beatProximity(0,ms,type,index);
                assert(index==0 && ms>=0);
                // Consume real converted streams faster than wall time.
                for (int track:{1,2,180}) {
                    pc_audio::RideClock clock{};
            for (unsigned n=1;n<=200;n++) clock.step(40,n*45);
            assert(abs(int(clock.elapsed)-9000)<=24);
            for (unsigned n=1;n<=200;n++) clock.step(50,9000+n*45);
            assert(abs(int(clock.elapsed)-18000)<=24);
            assert(clock.step(50,0)==50);
            pc_audio::MissionStream pcm;
                    pcm.command(track,track==180 ? "game:/audio/streams/beats.dsst" : "game:/audio/streams/aa.dsst");
                    pcm.service();
                    assert(pcm.track()==track);
                    pcm.pause(true);
                    float silent[256]{};
                    pcm.mix(silent,128);
                    for (float v:silent) assert(!v);
                    assert(!pcm.elapsedMs());
                    pcm.pause(false);
                    float peak=0;
                    for (int n=0;n<15000 && !pcm.finished();n++) {
                        pcm.service();
                        float samples[4096]{};
                        pcm.mix(samples,2048);
                        for (float v:samples) peak=fmaxf(peak,fabsf(v));
                    }
                    assert(pcm.finished() && pcm.elapsedMs()>100 && peak>.001f && peak<=1);
                    fprintf(stderr,"SCM stream %d ended at %u ms, peak %.4f\n",track,pcm.elapsedMs(),peak);
                    pcm.close();
                }
            }
            exec({0x91,9,I,0});
            assert(!pc_audio::beatPaused());
            exec({0x55,9});
            assert(!pc_audio::beatStatus() && pc_audio::missionTrack()!=180);
        }
        auto matchesModel=[&](int op,int model) {
            return exec({uint8_t(op),uint8_t(op>>8),S,uint8_t(model),uint8_t(model>>8)});
        };
        for (int id:{0,7,411,1224}) assert(matchesModel(0x0488,id));
        assert(!matchesModel(0x0488,-1));
        assert(matchesModel(0x081e,430) && !matchesModel(0x081e,411));
        assert(matchesModel(0x081f,520) && !matchesModel(0x081f,425));
        assert(matchesModel(0x0820,425) && !matchesModel(0x0820,520));
        assert(matchesModel(0x0a01,411) && !matchesModel(0x0a01,481));
        exec({0x3c,2,I,1,T,'S','W','E','E','T',0,0,0});
        assert(!exec({0x3d,2,I,1}));
        for (int i=0;i<16 && !pc_ped::specialLoaded(1);i++) pc_ped::streamScripts(view.world);
        assert(exec({0x3d,2,I,1}));
        vm.setGlobalFloat(32,2495.f); vm.setGlobalFloat(36,-1664.f); vm.setGlobalFloat(40,13.34f);
        run({0x9a,0,I,4,S,34,1,G,32,0,G,36,0,G,40,0,G,28,0});
        int specialActor=vm.globalInt(28);
        assert(pc_ped::lookup(specialActor));
        int oldSkin=pc_ped::cachedSkin(290);
        exec({0x3c,2,I,1,T,'R','Y','D','E','R',0,0,0});
        assert(!exec({0x3d,2,I,1}));
        for (int i=0;i<16 && !pc_ped::specialLoaded(1);i++) pc_ped::streamScripts(view.world);
        assert(exec({0x3d,2,I,1}) && oldSkin!=pc_ped::cachedSkin(290));
        assert(pc_ped::lookup(specialActor));
        run({0x9b,0,G,28,0});
        exec({0x96,2,I,1});
        assert(!exec({0x3d,2,I,1}));
        vm.setGlobalFloat(32,2309.62f); vm.setGlobalFloat(36,-1643.63f);
        vm.setGlobalFloat(40,13.83f); vm.setGlobalFloat(44,90.f);
        auto loads=col::stats().loads;
        exec({0xe4,4,G,32,0,G,36,0});
        updateScript(16);
        assert(col::stats().loads>loads);
        auto loadDestination=[&](int op,bool cancel) {
            uint8_t bytes[]={uint8_t(op),uint8_t(op>>8),G,32,0,G,36,0,G,40,0,G,44,0,0x4e,0};
            if (op==0x03cb) { bytes[11]=0x4e; bytes[12]=0; }
            memcpy(code+160,bytes,sizeof bytes);
            auto before=vm.stats().stubbedOpcodes;
            int t=vm.startThread(160,0,"KSCENE");
            vm.update(0);
            assert(t>=0 && vm.thread(t)->active && vm.thread(t)->sceneTicket);
            float x,y;
            assert(pc_scene_scan(&x,&y) && x==vm.globalFloat(32) && y==vm.globalFloat(36));
            if (cancel) {
                vm.terminateByName("KSCENE");
                assert(!pc_scene_scan(&x,&y));
                return;
            }
            pc_world_draw(&view,640,360);
            int ids[PC_SCENE_MODELS];
            assert(pc_scene_models(ids)>0);
            for (int i=0;i<40 && vm.thread(t)->active;i++) {
                updateScript(16);
                pc_world_draw(&view,640,360);
            }
            assert(!vm.thread(t)->active && !vm.thread(t)->faulted && before==vm.stats().stubbedOpcodes);
            printf("HOST %04X\n",op);
        };
        loadDestination(0x03cb,true);
        loadDestination(0x03cb,false);
        loadDestination(0x0a0b,false);
        {
            pc_scm::cutsceneInput(false);
            pc_scm::cutsceneInput(true);
            assert(run({0xd0,8}));
            pc_scm::cutsceneInput(true);
            assert(!run({0xd0,8}));
            pc_scm::cutsceneInput(false);
            const auto originalYaw=view.yaw,originalPitch=view.pitch;
            exec({0x73,3});
            assert(cosf(view.yaw+p.heading)>.999f);
            exec({0xc8,3});
            assert(cosf(view.yaw+p.heading)<-.999f);
            view.yaw=originalYaw;
            view.pitch=originalPitch;
            pc_walk_camera(&view,0,0,0);
            auto requestShot=[&]() {
                exec({0xe4,2,T,'P','R','O','L','O','G','1',0});
                assert(!exec({0xb9,6}) && !exec({0x6a,5}));
                for (int i=0;i<20 && !run({0xb9,6});i++) updateScript(16);
                assert(exec({0xb9,6}));
            };
            requestShot();
            run({0xd1,8,G,32,0,G,36,0,G,40,0});
            assert(fabsf(vm.globalFloat(32)+1833.64f)<.001f);
            exec({0xe7,2});
            assert(!exec({0xe7,9,I,0}));
            assert(!exec({0xe9,2}) && !pc_scm::controlEnabled());
            scm::CameraView shot{};
            assert(pc_scm::cameraView(shot) && fabsf(shot.eye[0]+1832.268f)<.01f);
            assert(fabsf(shot.fov-51.774f)<.001f && fabsf(shot.eye[2]-1060.518f)<.01f);
            updateScript(400);
            exec({0xe8,2,G,0,0});
            assert(out()==400 && !exec({0x6a,5}));
            pc_actions controls{};
            pc_play_move(&view,&controls,SA_INPUT_JUMP,0,0,.016f);
            assert(exec({0xe9,2}) && exec({0x6a,5}));
            exec({0xea,2});
            assert(!exec({0xb9,6}) && !exec({0x6a,5}));
            pc_scm::cutsceneInput(false);
            requestShot();
            exec({0xe7,2});
            updateScript(22332);
            assert(!exec({0xe9,2}));
            updateScript(16);
            exec({0xe8,2,G,0,0});
            assert(out()==22333 && exec({0xe9,2}) && !exec({0x6a,5}));
            exec({0xea,2});
            exec({0xe4,2,T,'M','I','S','S','I','N','G',0});
            exec({0xe7,2});
            for (int i=0;i<8;i++) updateScript(16);
            assert(exec({0xb9,6}) && exec({0xe9,2}) && !exec({0x6a,5}));
            exec({0xea,2});
        }
        {
            run({0xb4,1,I,0,I,0});
            assert(!exec({0xe7,9,I,0}));
            run({0xb4,1,I,0,I,1});
            assert(exec({0xe7,9,I,0}));
            assert(exec({0x4c,10})==bool(pc_mouse_inverted()));
            assert(exec({0,5,I,0,I,0,T,'V','e','s','t',0,0,0,0}));
            exec({0x93,7});
            exec({0x7b,8,I,0,T,'b','l','u','e',0,0,0,0,T,'s','h','i','r','t',0,0,0,I,0});
            assert(exec({0,5,I,0,I,0,T,'S','H','I','R','T',0,0,0}));
            assert(!exec({0,5,I,0,I,0,T,'b','l','u','e',0,0,0,0}));
            vm.setGlobalInt(32,scm::Clothes::key("tshirtwhite"));
            vm.setGlobalInt(36,scm::Clothes::key("tshirt"));
            exec({0x84,7,I,0,G,32,0,G,36,0,I,0});
            exec({0xf7,8,I,0,I,0,G,0,0,G,4,0});
            assert(out()==vm.globalInt(32) && vm.globalInt(4)==vm.globalInt(36));
            exec({0x0d,7,I,0});
            while (!pc_actor_dress_step()) {}
            assert(pc_actor_texture_key(0)==scm::Clothes::key("tshirtwhite"));
            exec({0x94,7});
            while (!pc_actor_dress_step()) {}
            assert(pc_actor_texture_key(0)==scm::Clothes::key("vest"));
            assert(exec({0,5,I,0,I,0,T,'v','e','s','t',0,0,0,0}));
            // The earlier vehicle fixtures park cars across both sight lines.
            bool disabled[pc_car::Capacity];
            for (int i=0;i<pc_car::Capacity;i++) {
                disabled[i]=cars[i].noCollision;
                cars[i].noCollision=true;
            }
            auto saved=*pc_weapons::inventory(1);
            run({0xb2,1,I,1,I,22,I,60,0xb9,1,I,1,I,22});
            pc_actions aim{};
            aim.aim=aim.free_aim=1;
            float yaw=0,pitch=0,eye[3];
            pc_weapons::beginFrame(aim,1.f/60);
            for (int n=0;n<30;n++) pc_weapons::tick(aim,yaw,pitch);
            pc_weapons::aimEye(yaw,pitch,eye);
            vm.setGlobalFloat(32,eye[0]);
            vm.setGlobalFloat(36,eye[1]+7);
            vm.setGlobalFloat(40,eye[2]);
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,28,0});
            run({0x5d,3,G,28,0,I,1});
            for (int n=0;n<10;n++) col::update(p.x,p.y,p.z);
            assert(exec({0x58,4,I,0,G,28,0}));
            vm.setGlobalFloat(36,eye[1]+4);
            run({0x9b,2,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,16,0});
            for (int n=0;n<10;n++) col::update(p.x,p.y,p.z);
            assert(!exec({0x58,4,I,0,G,28,0}));
            run({8,1,G,16,0});
            col::update(p.x,p.y,p.z);
            assert(exec({0x58,4,I,0,G,28,0}));
            run({0x5d,3,G,28,0,I,0});
            assert(!exec({0x58,4,I,0,G,28,0}));
            run({8,1,G,28,0});
            col::update(p.x,p.y,p.z);
            exec({0x3b,10,I,0});
            pitch=1.f;
            aim.attack=1;
            pc_weapons::beginFrame(aim,1.f/60);
            for (int n=0;n<30;n++) pc_weapons::tick(aim,yaw,pitch);
            assert(vm.rules().lastBuilding>=0);
            int building=view.world.models[vm.rules().lastBuilding].id;
            exec({0x3b,10,I,1});
            assert(exec({0x3a,10,I,0,S,uint8_t(building),uint8_t(building>>8)}));
            assert(!exec({0x3a,10,I,1,S,uint8_t(building),uint8_t(building>>8)}));
            exec({0x3b,10,I,0});
            assert(vm.rules().lastBuilding==-1);
            assert(!exec({0x3a,10,I,0,S,uint8_t(building),uint8_t(building>>8)}));
            for (int i=0;i<pc_car::Capacity;i++) cars[i].noCollision=disabled[i];
            *pc_weapons::inventory(1)=saved;
            pc_weapons::tick({},yaw,pitch);
        }
        {
            // A full script sphere pool must not claim a racing checkpoint slot.
            vm.setGlobalFloat(32,p.x);
            vm.setGlobalFloat(36,p.y);
            vm.setGlobalFloat(40,p.z);
            vm.setGlobalFloat(44,2.f);
            auto add=[&] {
                exec({0xbc,3,G,32,0,G,36,0,G,40,0,G,44,0,G,0,0});
                return out();
            };
            auto remove=[&](int h) {
                vm.setGlobalInt(4,h);
                exec({0xbd,3,G,4,0});
            };
            int ids[16];
            for (int& h:ids) { h=add(); assert(h>0); }
            assert(!add());
            run({0xd5,6,I,1,G,32,0,G,36,0,G,40,0,G,32,0,G,36,0,G,40,0,G,44,0,G,8,0});
            assert(vm.globalInt(8)>0);
            remove(vm.globalInt(8));
            assert(!add());
            run({0xd6,6,G,8,0});
            const int stale=ids[5];
            remove(stale);
            ids[5]=add();
            assert(ids[5]>0 && ids[5]!=stale);
            remove(stale);
            assert(!add());
            for (int h:ids) remove(h);
            vm.setGlobalFloat(44,-1.f);
            assert(!add());
        }
        {
            constexpr uint8_t label=scm::PARAM_GLOBAL_SHORT_STR;
            run({0x5e,7,T,'F','D','p','i','z','a',0,0,0x60,7,I,0,G,4,0});
            exec({0x61,7,G,4,0,G,0,0});
            assert(out()==2);
            exec({0x8c,7,G,4,0,label,8,0});
            const int32_t name[]={vm.globalInt(8),vm.globalInt(12)};
            assert(!memcmp(name,"PIZLOW",7));
            run({0xc8,8,G,4,0,I,37});
            exec({0x61,7,G,4,0,G,0,0});
            assert(out()==37);
            run({0xc9,8,G,4,0,0x7c,8});
            exec({0x8c,7,G,4,0,label,8,0});
            assert(!vm.globalInt(8) && !vm.globalInt(12));
            run({0x5d,7,T,'c','l','o','t','h','e','s',0});
            vm.setGlobalInt(4,scm::Clothes::key("tshirtilovels"));
            exec({0x83,7,G,4,0,I,0,G,0,0});
            assert(uint32_t(out())==scm::Clothes::key("tshirt"));
            exec({0x83,7,G,4,0,I,1,G,0,0});
            assert(!out());
            run({0x5d,7,T,0,0,0,0,0,0,0,0});
        }
        {
            // Keep the children asleep while the parent test replaces its own bytecode.
            const uint8_t child[]={0xa4,3,T,'P','o','r','t',0,0,0,0,1,0,S,0,64,0x4e,0};
            memcpy(code+384,child,sizeof child);
            vm.setGlobalInt(8,12345);
            exec({0x4f,0,S,128,1,I,42,G,8,0,0});
            exec({0xd7,0,S,128,1});
            int children=0;
            for (int i=0;i<scm::MAX_THREADS;i++) {
                const auto& thread=*vm.thread(i);
                if (!thread.active || strcmp(thread.name,"port")) continue;
                assert(!thread.isMission && !thread.faulted);
                assert(thread.locals[0].i==(children ? 0 : 42));
                assert(thread.locals[1].i==(children ? 0 : 12345));
                children++;
            }
            assert(children==2);
            exec({0x59,4,T,'P','O','R','T',0,0,0,0});
            for (int i=0;i<scm::MAX_THREADS;i++)
                assert(!vm.thread(i)->active || strcmp(vm.thread(i)->name,"port"));
        }
        {
            auto total=[&] {
                exec({0x06,8,I,0,G,0,0});
                return out();
            };
            auto count=[&](int modelId) {
                vm.setGlobalInt(4,modelId);
                exec({0x98,2,I,0,G,4,0,G,0,0});
                return out();
            };
            exec({0x97,2,I,0});
            assert(!total());
            vm.setGlobalFloat(32,p.x+60);
            vm.setGlobalFloat(36,p.y);
            vm.setGlobalFloat(40,p.z);
            auto spawnVictim=[&] {
                run({0x9a,0,I,4,I,255,G,32,0,G,36,0,G,40,0,G,28,0});
                int h=vm.globalInt(28);
                auto* victim=pc_ped::scriptActor(h);
                assert(victim && victim->health>0);
                return h;
            };
            auto status=[&]{run({0xfa,1,G,0,0});return out();};
            run({0xf9,1,9,0,0,0,0,0,0,0,0,I,22,I,255,I,1,I,255,I,255,I,255,I,255,I,0});
            assert(status()==1);
            const int victim=spawnVictim();
            const int skin=pc_ped::scriptActor(victim)->model;
            pc_ped::scriptHit(victim,1,false,22);
            assert(!total());
            pc_ped::scriptHit(victim,500,false,22);
            pc_ped::scriptHit(victim,500,false,22);
            assert(count(skin)==1 && total()==1 && status()==2);
            run({0x9b,0,G,28,0});
            const int rival=spawnVictim();
            run({0x9a,0,I,4,I,255,G,32,0,G,36,0,G,40,0,G,16,0});
            const int bystander=vm.globalInt(16);
            assert(bystander && bystander!=rival);
            pc_ped::scriptHit(bystander,500,false,22,rival);
            assert(!pc_ped::scriptActor(bystander)->health && total()==1);
            run({0x51,8,G,28,0,S,244,1,I,0});
            assert(!pc_ped::scriptActor(rival)->health && total()==1);
            run({0x9b,0,G,28,0,0x9b,0,G,16,0});
            // CDarkel shares the same 800 model counters for cars and peds.
            run({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,12,0});
            const int id=vm.globalInt(12);
            assert(id>0);
            auto& wreck=cars[id-1];
            run({0xf9,1,9,0,0,0,0,0,0,0,0,I,255,I,255,I,2,I,254,I,255,I,255,I,255,I,0});
            wreck.playerDamage=true;
            pc_car::explode(wreck);
            pc_car::explode(wreck);
            assert(status()==1 && vm.frenzy.remaining==1);
            vm.finishFrenzy(scm::Vm::Frenzy::Failed);
            assert(total()==2 && count(492)==1 && count(skin)==1);
            run({0xa6,0,G,12,0});
            exec({0x97,2,I,1});
            assert(total()==2 && !count(-1) && !count(800));
            exec({0x97,2,I,0});
            assert(!total() && !count(492) && !count(skin));
        }
        assert(vm.openScriptImg("game/data/script/script.img"));
        for (uint8_t cmd:{15,16}) {
            exec({0xa9,8,I,0});
            assert(vm.isStreamedScriptLoaded(0));
            exec({cmd,9,I,0});
            assert(!vm.isStreamedScriptLoaded(0));
        }
        exec({0x13,9,I,2,I,37,0});
        bool started=false;
        for (int i=0;i<scm::MAX_THREADS;i++) {
            const auto* th=vm.thread(i);
            if (!th->active || th->streamSlot<0) continue;
            assert(th->locals[0].i==37);
            started=true;
            vm.terminateByName(th->name);
        }
        assert(started);
        vm.unloadStreamedScript(2);
        exec({0x13,9,S,255,127,I,37,0,4,0,G,0,0,I,42});
        assert(vm.globalInt(0)==42);
        // File-backed MAIN uses declaration order, unlike the raw buffer above.
        assert(vm.openFile("game/data/script/main.scm"));
        assert(vm.openScriptImg("game/data/script/script.img"));
        scm::Param scratch[1]{};
        vm.attachEvents(code,sizeof code,scratch,1);
        for (uint8_t cmd:{15,16}) {
            const uint8_t job[]={0xa9,8,I,7,0x13,9,I,7,0,cmd,9,I,7,0x4e,0};
            memcpy(code,job,sizeof job);
            assert(vm.startEvent(0,"launch")>=0);
            vm.update(0,4);
            assert(vm.isStreamedScriptLoaded(7));
            assert(vm.thread(1)->active && !strcmp(vm.thread(1)->name,"arcade"));
            vm.terminateByName("arcade");
            assert(!vm.isStreamedScriptLoaded(7));
        }
        // Duplicate names depend on the previous IDE hit. Positive and
        // negative references must share one pin until the last owner exits.
        for (const auto& binding : {std::pair<int,int>{213,10252},{258,14548},{259,14552},{260,16708}}) {
            const int neg=-binding.first, id=binding.second;
            const uint8_t req[]={0x47,2,S,uint8_t(neg),uint8_t(unsigned(neg)>>8),1,0,I,100,0x4e,0,
                                 0x47,2,S,uint8_t(id),uint8_t(id>>8),1,0,I,100,0x4e,0};
            memcpy(code,req,sizeof req);
            assert(vm.startEvent(0,"neg")>=0 && vm.startEvent(11,"pos")>=0);
            vm.update(0);
            vm.update(0);
            int pins[PC_SCRIPT_MODELS];
            assert(pc_script_models(pins)==1 && pins[0]==id);
            vm.terminateByName("pos");
            assert(pc_script_models(pins)==1 && pins[0]==id);
            vm.terminateByName("neg");
            assert(!pc_script_models(pins));
        }
        // Minimal SA header with one mission at 256. A WAIT keeps the child
        // observable before it finishes and restores mission-scoped settings.
        memset(code,0,sizeof code);
        auto segment=[&](int off,int next,int type) {
            code[off]=2; code[off+2]=1; code[off+3]=uint8_t(next);
            code[off+7]=uint8_t(type);
        };
        segment(0,128,'s'); segment(128,140,0); segment(140,168,1);
        code[149]=1; code[152]=32; code[156]=1; code[160]=16; code[165]=1;
        segment(168,184,2); segment(184,196,3); segment(196,212,4);
        const uint8_t mission[]={
            0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,68,0,
            0x9a,0,I,4,I,255,G,32,0,G,36,0,G,40,0,G,72,0,
            0x9a,0,I,4,I,255,G,32,0,G,36,0,G,40,0,G,76,0,
            7,1,S,0xc8,4,G,32,0,G,36,0,G,40,0,G,84,0,
            1,0,I,5,4,0,G,64,0,I,42,0xd8,0,0x4e,0};
        memcpy(code+256,mission,sizeof mission);
        assert(vm.openBuffer(code,sizeof code,0,true));
        exec({0xe7,8,I,1});
        assert(!pc_scm::entranceEnabled(2309.62f,-1643.63f));
        vm.setGlobalFloat(32,p.x);
        vm.setGlobalFloat(36,p.y);
        vm.setGlobalFloat(40,p.z);
        run({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,80,0});
        exec({0x17,4,I,0});
        vm.update(0);
        const int missionCar=vm.globalInt(68), actor=vm.globalInt(72), kept=vm.globalInt(76), freeCar=vm.globalInt(80);
        assert(!vm.globalInt(64) && missionCar>0 && freeCar>0 && actor>1 && kept>1);
        assert(cars[missionCar-1].missionOwned && pc_ped::lookup(actor)->missionOwned);
        assert(pc_ped::lookup(kept)->missionOwned && run({0xca,3,G,84,0}));
        exec({0xc5,1,G,76,0});
        assert(!cars[freeCar-1].missionOwned && !pc_ped::lookup(kept)->missionOwned);
        vm.update(6);
        assert(vm.globalInt(64)==42 && pc_scm::entranceEnabled(2309.62f,-1643.63f));
        assert(cars[missionCar-1].released && !cars[missionCar-1].missionOwned && !cars[freeCar-1].released);
        assert(!pc_ped::lookup(actor) && pc_ped::lookup(kept) && !run({0xca,3,G,84,0}));
        run({0x9b,0,G,76,0,0xa6,0,G,68,0,0xa6,0,G,80,0});
        exec({0xe7,8,I,1});
        exec({0xd8,0});
        assert(pc_scm::entranceEnabled(2309.62f,-1643.63f));
        assert(vm.openBuffer(code,sizeof code,128));
        {
            mp_open(nullptr);
            assert(mp_visible());
            mp_close();
            assert(run({0xfa,9}) && !run({0xfa,9}));
            run({0xb7,3,I,0});
            assert(!pc_process_world());
            pc_actions move{};
            move.world_x=1;
            float x=p.x;
            pc_play_move(&view,&move,SA_INPUT_RIGHT,0,0,.05f);
            assert(p.x==x);
            run({0xb7,3,I,1});
            assert(pc_process_world());
            run({0x34,4});
            assert(!run({0x36,4}));
            run({0x35,4});
            assert(run({0x36,4}));
            assert(run({0xb1,8,I,1,0x9d,9}));
            assert(!run({0xb1,8,I,0,0x9d,9}));
            run({0x4b,6,9,'S','M','O','K','E',0,0,0,I,0,I,0,I,0,I,0,G,0,0,0x4c,6,G,0,0});
            int old=out();
            assert(old && vm.effects.find(old,false)->playing);
            run({0x76,9,G,0,0});
            assert(!vm.effects.find(old,false));
            vm.setGlobalFloat(32,2495); vm.setGlobalFloat(36,-1659.5f); vm.setGlobalFloat(40,13.13f);
            run({0xa5,0,S,0xec,1,G,32,0,G,36,0,G,40,0,G,12,0,0x6a,3,I,1,G,12,0});
            assert(current().occupied);
            run({0xad,9,I,3,0x39,10,G,0,0});
            assert(out()==3);
            vm.setGlobalFloat(44,15);
            run({0xef,9,S,0xec,1,G,44,0,G,44,0,G,44,0});
            orbitCamera(view);
            assert(fabsf(view.pitch-.2618f)<.001f);
            run({0xf0,9});
            assert(!vm.rules().presentation.tweak.model);
            vm.setGlobalFloat(32,2455);
            run({0x35,10,G,32,0,G,36,0,G,40,0,I,0,G,12,0});
            pc_sample_pad(SA_INPUT_AIM|SA_INPUT_RIGHT,0,0,0,0,0);
            vm.update(16);
            pc_sample_pad(0,0,0,0,0,0);
            assert(vm.tripBusy());
            for (int i=0;i<600 && vm.tripBusy();++i) updateScript(17);
            assert(run({0x36,10}) && !run({0x36,10}));
            assert(current().x==2455 && current().speed==0);
        }
        puts("PC host review OK");
        return;
    }
    if (getenv("PC_TEST_STREAM_PORT")) {
        while (!pc_peds_step(&view)) {}
        run({0xaf,3,I,0});
        assert(!pc_ambient_streaming());
        pc_world_draw(&view,640,360);
        assert(!view.mesh_reads && view.read_limit);
        assert(!pc_police::callFoot(0,0,0));
        auto request=[&](int model,bool expected) {
            uint8_t lo=uint8_t(model),hi=uint8_t(model>>8);
            const uint8_t script[]={0x47,2,S,lo,hi,0x8b,3,0x48,2,S,lo,hi,
                                    0x49,2,S,lo,hi,0x4e,0};
            memcpy(code,script,sizeof script);
            int t=vm.startThread(0,0,"MODELS");
            assert(t>=0);
            vm.update(0);
            assert(vm.thread(t)->active);
            for (int i=0;i<80 && vm.thread(t)->active;++i) {
                streamTraffic(view.world,view.low_end);
                pc_ped::streamScripts(view.world);
                if (model>611) pc_world_draw(&view,640,360);
                vm.update(0);
            }
            assert(!vm.thread(t)->faulted && !vm.thread(t)->active);
            assert(vm.thread(t)->condResult==expected);
            int ids[PC_SCRIPT_MODELS];
            assert(!pc_script_models(ids));
        };
        assert(!run({0x48,2,S,0x9b,1}));
        request(411,true);
        assert(onlineType(411)>=ModelCount);
        int skin=9;
        while (skin<74 && pc_ped::cachedSkin(skin)>=0) ++skin;
        assert(skin<74);
        request(skin,true);
        assert(pc_ped::cachedSkin(skin)>=0);
        // Two owners of one model. The first releases it explicitly while
        // the second retains it until its thread exits.
        const uint8_t owners[]={
            0x47,2,S,0x9b,1,0x8b,3,0x49,2,S,0x9b,1,1,0,I,30,0x4e,0,
            0x47,2,S,0x9b,1,1,0,I,10,0x4e,0};
        memcpy(code,owners,sizeof owners);
        int first=vm.startThread(0,0,"FIRST");
        int second=vm.startThread(18,0,"SECOND");
        assert(first>=0 && second>=0);
        vm.update(0);
        vm.update(0);
        int ids[PC_SCRIPT_MODELS];
        assert(pc_script_models(ids)==1 && ids[0]==411);
        vm.update(10);
        assert(!vm.thread(second)->active && !vm.thread(second)->faulted);
        assert(vm.thread(first)->active && !pc_script_models(ids));
        vm.update(20);
        assert(!vm.thread(first)->active && !vm.thread(first)->faulted);
        request(1224,true);
        request(32000,false);
        run({0xaf,3,I,1});
        assert(pc_ambient_streaming());
        pc_world_draw(&view,640,360);
        assert(view.mesh_reads);
        run({0x0d,1,I,0,I,3});
        assert(pc_police::wanted());
        run({0xd0,6,I,0});
        assert(!pc_police::wanted() && !vm.rules().pursuitHeli(3));
        assert(!pc_police::callFoot(0,0,0) && !pc_police::dispatch({}));
        run({0xd0,6,I,1});
        assert(pc_police::wanted() && p.wantedLevel==3 && vm.rules().pursuitHeli(3));
        // The arrest path must use the same script restart pool as the VM.
        const float x=p.x, y=p.y, z=p.z;
        vm.setGlobalFloat(32,x+2); vm.setGlobalFloat(36,y);
        vm.setGlobalFloat(40,z); vm.setGlobalFloat(44,90);
        vm.setGlobalFloat(48,x+5); vm.setGlobalFloat(52,12);
        run({0x6d,1,G,32,0,G,36,0,G,40,0,G,44,0,I,0});
        pc_police::release();
        assert(p.x==x+2 && p.y==y && fabsf(p.heading-1.5707963f)<.0001f);
        run({0xe0,8,G,48,0,G,36,0,G,40,0,G,52,0,G,44,0});
        pc_police::release();
        assert(p.x==x+5 && p.y==y);
        puts("SCM model requests, streaming, emergency dispatch and police restarts OK");
        return;
    }
    if (getenv("PC_TEST_SCM_MENU")) {
        while (!pc_hud_step(&view)) {}
        constexpr uint8_t T=scm::PARAM_SHORT_STR;
        vm.setGlobalFloat(32,100); vm.setGlobalFloat(36,160);
        vm.setGlobalFloat(40,440); vm.setGlobalFloat(44,1);
        vm.setGlobalFloat(48,2);
        run({0xd4,8,T,'S','t','a','t','s',0,0,0,G,32,0,G,36,0,G,40,0,I,2,I,1,I,1,I,1,G,0,0});
        assert(pc_script_panel());
        run({0xdb,8,G,0,0,I,0,T,'I','t','e','m',0,0,0,0,
             T,'H','e','a','l','t','h',0,0,T,'A','r','m','o','u','r',0,0,
             T,'A','m','m','o',0,0,0,0,
             T,0,0,0,0,0,0,0,0,T,0,0,0,0,0,0,0,0,T,0,0,0,0,0,0,0,0,
             T,0,0,0,0,0,0,0,0,T,0,0,0,0,0,0,0,0,T,0,0,0,0,0,0,0,0,
             T,0,0,0,0,0,0,0,0,T,0,0,0,0,0,0,0,0,T,0,0,0,0,0,0,0,0});
        run({0xd6,8,G,0,0,I,1,I,2,0xdb,9,G,0,0,I,1,I,110,
             0xee,8,G,0,0,I,1,I,0,T,'~','1','~','%',0,0,0,0,I,75,
             0xef,8,G,0,0,I,1,I,2,T,'~','1','~','/','~','1','~',0,I,12,I,42,
             0xd9,8,G,0,0,I,1,I,0,0x23,10,G,0,0,I,2,I,1});
        const auto* panel=vm.activePanel();
        const auto& c=panel->columns[1];
        assert(c.align==2 && c.width==110 && panel->marked(2) && !panel->enabled(1));
        assert(c.cells[0].count==1 && c.cells[0].numbers[0]==75);
        assert(c.cells[2].count==2 && c.cells[2].numbers[1]==42);
        pc_sample_pad(SA_INPUT_DOWN,0,0,0,0,0);
        run({0xd7,8,G,0,0,G,4,0});
        assert(vm.globalInt(4)==2);
        pc_sample_pad(SA_INPUT_PRIMARY,0,0,0,0,0);
        run({0xd8,8,G,0,0,G,8,0});
        assert(vm.globalInt(8)==2);
        pc_sample_pad(0,0,0,0,0,0);
        run({0xf0,3,I,1,0x3f,3,G,48,0,G,44,0,0x3e,3,G,36,0,G,32,0,T,'G','A','N',0,0,0,0,0});
        const auto& text=vm.textCommands();
        assert(text.count==1 && text.lines[0].style.width==2 && text.lines[0].style.height==1);
        // Inspect the rendered selection and script glyphs on either a
        // widescreen or 4:3 framebuffer, in the same 640x480 reference space.
        auto pixel=[](int x,int y) {
            const float scale=fminf(captureWidth/640.f,captureHeight/480.f);
            uint8_t rgb[4]{};
            glReadPixels(int(captureWidth*.5f+(x-320)*scale),int(captureHeight*.5f+(240-y)*scale),
                         1,1,GL_RGB,GL_UNSIGNED_BYTE,rgb);
            return (rgb[0]<<16)|(rgb[1]<<8)|rgb[2];
        };
        capture("scm-menu",true);
        assert(pixel(320,310)==0x305172);
        // The glyph atlas has tinted, antialiased white texels.
        int bright=0;
        for (int y=102;y<119;y+=2) for (int x=165;x<370;x+=4) {
            const int rgb=pixel(x,y);
            if ((rgb>>16)>220 && ((rgb>>8)&255)>220 && (rgb&255)>220) ++bright;
        }
        assert(bright>15);
        vm.update(16);
        assert(!text.count);
        run({0x64,9,T,'P','a','i','n','t',0,0,0,G,32,0,G,32,0,G,40,0,I,1,I,1,I,1,I,0,G,12,0});
        assert(vm.activePanel()->grid && vm.activePanel()!=panel);
        pc_sample_pad(0,0,0,1,0,0);
        vm.update(16);
        assert(vm.activePanel()->selected==16 && panel->selected==2);
        pc_sample_pad(0,0,0,0,0,0);
        run({0x23,10,G,12,0,I,96,I,1,0xd9,8,G,12,0,I,80,I,0,
             0x22,10,G,12,0,I,1,I,0,I,16,0x22,10,G,12,0,I,1,I,1,I,96,
             0x22,10,G,12,0,I,1,I,0,I,80,0x22,10,G,12,0,I,1,I,1,I,127});
        assert(vm.activePanel()->marked(96) && !vm.activePanel()->enabled(80));
        assert(cars[0].primaryColor==16 && cars[0].secondaryColor==96);
        capture("scm-grid",true);
        assert(pixel(102,405)==0xf4bb43 && pixel(114,365)==0x0e1722);
        assert(pixel(115,205)!=pixel(145,205));
        run({0xda,8,G,12,0});
        assert(vm.activePanel()==panel);
        run({0xda,8,G,0,0,0xf0,3,I,0});
        assert(!pc_script_panel() && !text.enabled);
        assert(run({0x85,4}));
        // COnscreenTimer counters, GXT help and full-frame fades.
        vm.setGlobalInt(64,65000);
        vm.setGlobalInt(68,50);
        run({0xc3,3,G,64,0,I,0,T,'G','A','N',0,0,0,0,0,
             0xf7,4,G,68,0,I,1,I,2,T,'G','A','N',0,0,0,0,0,
             0xe5,3,T,'G','A','N',0,0,0,0,0});
        capture("scm-mission-hud",true);
        assert(pixel(540,203)==0xdb4132 && pixel(604,203)==0);
        auto ink=[&](int left,int top,int right,int bottom) {
            int count=0;
            for (int x=left;x<right;x+=2) for (int y=top;y<bottom;y+=2)
                count+=(pixel(x,y)&0xe0e0e0)==0xe0e0e0;
            return count;
        };
        assert(ink(20,22,140,42)>2 && ink(526,135,618,154)>2);
        run({0x96,3,I,1});
        vm.update(250);
        assert(vm.globalInt(64)==65000);
        run({0x96,3,I,0});
        vm.update(250);
        assert(vm.globalInt(64)==64750);
        run({0x4f,1,G,64,0,0x51,1,G,68,0,0xe6,3,
             0x69,1,I,50,I,81,I,113,0x6a,1,I,100,I,0});
        assert(!vm.missionHud().timer.ref && !vm.missionHud().counters[2].ref && !vm.missionHud().help.active());
        assert(run({0x6b,1}));
        vm.update(100);
        assert(!run({0x6b,1}));
        capture("scm-fade",true);
        assert(pixel(1,1)==0x325171 && pixel(620,460)==0x325171);
        run({0x6a,1,I,0,I,1});
        vm.setGlobalFloat(32,160); vm.setGlobalFloat(36,240); vm.setGlobalFloat(40,80);
        run({0x90,3,T,'L','D','_','B','E','A','T',0,0x8f,3,I,1,T,'C','H','I','T',0,0,0,0,
             0x8d,3,I,1,G,32,0,G,36,0,G,40,0,G,40,0,S,255,0,I,0,I,0,S,255,0,
             0xba,0,T,'G','A','N',0,0,0,0,0,I,100,I,2,
             0xbc,0,T,'G','A','N',0,0,0,0,0,I,100,I,1});
        capture("scm-prints",true);
        assert(!pc_scm::scriptSprites().draws[0].pending);
        int glyphs=0;
        for (int y=410;y<444;y+=2) for (int x=265;x<375;x+=2)
            glyphs+=pixel(x,y)==0xdddddd; // Tinted font atlas
        assert(glyphs>5);
        int red=0,gold=0;
        for (int x=125;x<195;x+=2) for (int y=205;y<275;y+=2) {
            const int rgb=pixel(x,y);
            red+=(rgb>>16)>100 && !(rgb&65535);
            gold+=pixel(x+160,y)==0xeebf66;
        }
        assert(red>5 && gold>5);
        vm.update(101);
        assert(!vm.missionHud().small.active() && !vm.missionHud().big.active());
        pc_hud_close();
        pc_vehicle_close(&view);
        puts("SCM text, menu columns, pad, stacked panels and vehicle paint grid OK");
        return;
    }
    if (getenv("PC_TEST_GROUPS")) {
        while (!pc_peds_step(&view)) {}
        const int actor=pc_ped::createScript(8,-1,p.x,p.y+4,p.z);
        assert(actor>1 && actor<128);
        const auto h=uint8_t(actor);
        auto* npc=pc_ped::scriptActor(h);
        auto press=[](bool call) { pc_group_input(call,!call,0); pc_group_input(0,0,0); };
        auto followers=[&] { run({0x6d,4,I,1,G,0,0}); return vm.globalInt(0); };
        auto limit=[&] { run({0x56,9,G,4,0}); return vm.globalInt(4); };
        vm.setGlobalFloat(32,60);
        run({0x2a,6,I,64,G,32,0});
        assert(limit()==3);
        run({0xf4,8,I,0});
        press(true);
        assert(!followers() && !limit());
        run({0xf4,8,I,1,0xb4,7,I,0,I,0});
        press(true);
        assert(!followers() && limit()==1);
        run({0xb4,7,I,0,I,1});
        press(true);
        assert(followers()==1 && pc_ped::canDismiss(h));
        press(false);
        pc_ped::tick(false);
        assert(npc->speed==0);
        press(false);
        assert(!followers());
        press(true);
        assert(followers()==1);
        press(false);
        run({0xcb,7,I,h,I,0});
        pc_ped::tick(false);
        assert(npc->speed>0);
        run({0x31,10,I,0,I,1});
        press(true);
        pc_ped::tick(false);
        assert(npc->speed==0);
        run({0xcb,7,I,h,I,1,0x20,10,I,0,I,1});
        press(false);
        pc_ped::tick(false);
        assert(npc->speed>0);
        current().occupied=true;
        run({0x40,9,I,0,I,0});
        pc_ped::tick(false);
        assert(!pc_ped::ordered(h,0x05ca));
        run({0x40,9,I,0,I,1});
        pc_ped::tick(false);
        assert(pc_ped::ordered(h,0x05ca));
        current().occupied=false;
        pc_ped::tick(false);
        assert(!pc_ped::ordered(h,0x05ca));
        auto& car=current();
        float seat[3];
        seatPoint(modelFor(car.type),1,seat);
        const float side=modelFor(car.type).doorSide(1)*1.65f;
        npc->x=car.x+side*cosf(car.heading)-seat[1]*sinf(car.heading);
        npc->y=car.y+side*sinf(car.heading)+seat[1]*cosf(car.heading);
        npc->z=p.z;
        car.occupied=true;
        for (int i=0;i<65;i++) pc_ped::tick(false);
        assert(npc->car==selected+1 && npc->seat==0);
        car.occupied=false;
        for (int i=0;i<65;i++) pc_ped::tick(false);
        assert(!npc->car);
        npc->y=p.y+4;
        vm.setGlobalFloat(32,1);
        run({0xf0,6,I,0,G,32,0,0x7f,8,I,h,I,1,0xdd,9,I,7});
        pc_ped::tick(false);
        assert(followers()==1 && !pc_ped::canDismiss(h));
        run({0x7f,8,I,h,I,0});
        pc_ped::tick(false);
        assert(!followers());
        run({0x31,6,I,0,I,h});
        assert(followers()==1 && !pc_ped::canDismiss(h));
        run({0xdd,9,I,7});
        assert(followers()==1);
        pc_ped::removeScript(h,false);
        assert(!vm.groups().entries[0].size());
        const int replacement=pc_ped::createScript(8,-1,p.x,p.y+3,p.z);
        assert(replacement==actor);
        press(true);
        assert(followers()==1);
        run({0xdd,9,I,7});
        assert(!followers() && pc_ped::lookup(replacement));
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("SCM recruitment, group orders and passenger tasks OK");
        return;
    }
    if (getenv("PC_TEST_SCM_PORT")) {
        while (!pc_peds_step(&view)) {}
        auto& c=cars[0];
        auto& paths=vm.rules().traffic.paths;
        peddata::PathNode node{};
        auto switched=[&](bool cars,bool original) {
            node.pad=original ? (cars ? int(peddata::ROAD_SWITCHED_OFF) : int(peddata::PATHNODE_SWITCHED_OFF)) : 0;
            paths.apply(node,cars);
            return node.flags!=0;
        };
        auto box=[&](uint8_t lo,uint8_t hi) {
            vm.setGlobalFloat(32,1); vm.setGlobalFloat(36,-1);
            run({lo,hi,G,32,0,G,32,0,G,32,0,G,36,0,G,36,0,G,36,0});
        };
        box(0xe8,1);
        assert(switched(true,false) && !switched(false,false));
        box(0x2b,2);
        assert(switched(false,false));
        box(0xe7,1); box(0x2a,2);
        assert(!switched(true,true) && !switched(false,true));
        box(0x1d,9); box(0x1e,9);
        for (bool graph:{false,true}) assert(switched(graph,true) && !switched(graph,false));
        c.roll=0; c.pitch=0;
        assert(run({0x0d,2,I,1}));
        c.roll=3.14f;
        assert(!run({0x0d,2,I,1}) && !run({0x0d,2,I,0}));
        c.roll=0;
        run({0x9c,3,I,1,I,1,0xab,3,I,1,I,1});
        assert((c.rules&scm::EntityRules::Watertight) && c.collisionScale()==.5f);
        run({0x9c,3,I,1,I,0,0xab,3,I,1,I,0});
        assert(!(c.rules&scm::EntityRules::Watertight) && c.collisionScale()==1);
        vm.setGlobalFloat(32,1);
        run({0x2f,7,I,1,G,32,0,S,100,0,I,1,I,0,I,0,I,1});
        assert(run({0xfc,6,I,1}));
        const float oldX=c.x,oldY=c.y;
        // Grove Street's cul-de-sac is closed to ambient traffic in NODES.
        vm.setGlobalFloat(48,c.x-35); vm.setGlobalFloat(52,c.y-35); vm.setGlobalFloat(56,c.z-4);
        vm.setGlobalFloat(60,c.x+35); vm.setGlobalFloat(64,c.y+35); vm.setGlobalFloat(68,c.z+4);
        run({0xe8,1,G,48,0,G,52,0,G,56,0,G,60,0,G,64,0,G,68,0});
        vm.update(150);
        assert(c.x==oldX && c.y==oldY);
        run({0xe7,1,G,48,0,G,52,0,G,56,0,G,60,0,G,64,0,G,68,0});
        vm.update(1000);
        assert(hypotf(c.x-oldX,c.y-oldY)>1);
        run({0xcd,3,I,1});
        assert(!run({0xfc,6,I,1}));
        const int actor=pc_ped::createScript(4,-1,p.x+2,p.y,p.z);
        assert(actor>1 && actor<128);
        const auto h=uint8_t(actor);
        auto* npc=pc_ped::scriptActor(h);
        run({0x0a,6,I,1,G,0,0,0x0b,6,I,h,G,0,0});
        assert(vm.globalInt(0)>0);
        vm.setGlobalFloat(32,100);
        run({8,7,G,0,0,I,9,9,7,G,0,0,I,9,S,0xb0,4,G,32,0,G,32,0,G,32,0,G,32,0,I,0,I,1});
        assert(pc_ped::decisionTask(h,1,9)==1200);
        run({8,7,G,0,0,I,9});
        assert(pc_ped::decisionTask(h,1,9)==200);
        vm.setGlobalFloat(32,6);
        run({0x4e,7,I,h,G,32,0,I,2,0x46,9,I,h,I,1,0xb6,9,I,h,I,1,0xd2,9,I,0});
        auto& combat=*pc_ped::combatRules(h);
        assert(combat.informCustom && combat.informCount==2 && combat.informRadius==6);
        assert(combat.wanted && combat.upperOnly && !vm.rules().ambientCrime);
        run({0xb6,9,I,h,I,0,0xd2,9,I,1});
        assert(!combat.wanted && vm.rules().ambientCrime);
        vm.setGlobalFloat(32,npc->x); vm.setGlobalFloat(36,npc->y+3); vm.setGlobalFloat(40,npc->z);
        run({0xd6,5,0xd7,5,G,32,0,G,36,0,G,40,0,0xd8,5,I,h,I,4,I,0,0xd6,5});
        assert(pc_ped::ordered(h,0x05d8));
        const float initial=npc->y;
        pc_ped::setHealth(h,80);
        assert(npc->health==80 && npc->upperHit && pc_ped::ordered(h,0x05d8));
        for (int i=0;i<20;++i) { pc_ped::tick(false); vm.update(16); }
        assert(npc->y>initial+.1f);
        pc_ped::board(h,1,-2);
        run({0xa8,0,I,1});
        assert(c.mission==1 && c.order.driver==actor);
        vm.setGlobalFloat(32,p.x-2); vm.setGlobalFloat(36,p.y+12); vm.setGlobalFloat(40,p.z);
        vm.setGlobalFloat(44,p.x+2);
        run({0xc0,4,G,32,0,G,36,0,G,40,0,G,44,0,G,36,0,G,40,0,I,1});
        assert(vm.roadblocks().count==1);
        updateScript(16);
        auto blocks=[] { int n=0; for (auto& car:cars) if (car.exists && car.scriptBlock) ++n; return n; };
        assert(blocks()==1);
        updateScript(16);
        assert(blocks()==1);
        run({0xc1,4});
        updateScript(16);
        assert(!blocks());
        vm.setGlobalFloat(48,p.y-2); vm.setGlobalFloat(52,p.y+3);
        run({0xf8,4,I,4,G,32,0,G,48,0,G,44,0,G,36,0,G,32,0,G,36,0,G,44,0,G,52,0,G,32,0,G,36,0,G,44,0,G,52,0});
        assert(vm.events.pieceCount==1 && vm.events.pieces[0].foot());
        vm.update(200);
        assert(!vm.events.pieces[0].cooldown);
        run({0x0d,1,I,0,I,1});
        vm.update(200);
        assert(vm.events.pieces[0].cooldown);
        int sent=0;
        for (auto& officer:pc_police::patrols) if (officer.approachTicks) {
            ++sent;
            assert(officer.chasing && fabsf(officer.approachY-p.y-3)<.13f);
        }
        assert(sent==1);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("SCM portable traffic, NPC orders, decisions and events OK");
        return;
    }
    if (getenv("PC_TEST_FALL_TASK")) {
        pc_actions idle{};
        auto tick=[&] { pc_walk_move(&view,&idle,0,0,1.f/60); };
        auto status=[&] {
            run({0x2e,6,I,1,S,0xbb,5,G,80,0});
            return vm.globalInt(80);
        };
        for (uint8_t front : {0,1}) {
            run({0xbb,5,I,1,I,front,S,0xf4,1});
            assert(status()==1 && player::isDown());
            const int down=front ? PC_KNOCKDOWN : PC_FALL_BACK;
            int hold=0;
            for (int i=0;i<240 && pc_actor_motion()==down;i++) {
                if (pc_actor_phase()>=1) hold++;
                tick();
            }
            assert(hold>=30 && pc_actor_motion()==(front ? PC_GETUP_FRONT : PC_GETUP));
            assert(status()==1);
            for (int i=0;i<240 && player::isDown();i++) tick();
            assert(status()==7 && !player::isDown());
        }
        run({0xbb,5,I,1,I,1,I,255});
        for (int i=0;i<300;i++) tick();
        assert(status()==1 && player::isDown());
        run({0x92,7,I,1});
        assert(status()==7 && !player::isDown());
        puts("05BB both directions, timer, 062E and 0792 OK");
        return;
    }
    if (getenv("PC_TEST_GROUND")) {
        for (uint8_t mask=1;mask<=6;mask++) {
            code[0]=0x6f; code[1]=1; code[2]=I; code[3]=mask;
            unsigned at=4;
            for (float v:{p.x,p.y+1.5f,p.z+.4f,.75f,1.f}) {
                code[at++]=F;
                memcpy(code+at,&v,sizeof v);
                at+=sizeof v;
            }
            for (uint8_t v:{100,70,60,50}) {
                code[at++]=I;
                code[at++]=v;
            }
            code[at++]=0x4e; code[at]=0;
            int tid=vm.startThread(0,0,"SHADOW");
            assert(tid>=0);
            vm.update(16);
            assert(!vm.thread(tid)->faulted && vm.effects.shadowCount==1);
            const auto& sh=vm.effects.shadows[0];
            assert(sh.texture==mask && sh.alpha==100 && sh.angle==.75f);
            char name[32];
            snprintf(name,sizeof name,"shadow-%u",unsigned(mask));
            capture(name);
            assert(pc_ground::texture(pc_ground::Mask(mask)));
            vm.update(16);
            assert(!vm.effects.shadowCount);
        }
        fprintf(stderr,"DRAW_SHADOW masks and frame reset OK\n");
        return;
    }
    if (getenv("PC_TEST_ROUNDS")) {
        auto line=[&](unsigned opcode,float x,float y,float z) {
            unsigned at=0;
            code[at++]=uint8_t(opcode);
            code[at++]=uint8_t(opcode>>8);
            for (float f:{x,y-2,z,x,y+2,z}) {
                code[at++]=F;
                memcpy(code+at,&f,sizeof f);
                at+=sizeof f;
            }
            if (opcode==0x06bc) { code[at++]=I; code[at++]=17; }
            code[at++]=0x4e; code[at++]=0;
            int id=vm.startThread(0,0,"PCROUND");
            assert(id>=0);
            vm.update(0);
            assert(!vm.thread(id)->faulted && !vm.thread(id)->active);
        };
        run({3,0,S,244,1});
        auto& fx=vm.presentation();
        assert(fx.duration==500 && fabsf(fx.amplitude-.5f)<.001f);
        vm.update(200);
        run({3,0,I,100});
        assert(fx.shakeMs==300 && fx.duration==500);
        run({3,0,S,144,1});
        assert(fx.shakeMs==400 && fx.duration==400);
        vm.update(400);
        assert(!fx.shakeMs);
        line(0x058a,p.x,p.y,p.z+1);
        assert(vm.effects.puffs[0].life==120 && vm.effects.puffs[1].life==120);
        vm.update(120);
        assert(!vm.effects.puffs[0].life);
        p.health=100; p.armour=0;
        line(0x06bc,p.x,p.y,p.z+.93f);
        assert(p.health==83 && pc_heavy::activeShots()==1);
        run({0xab,2,I,1,I,1,I,0,I,0,I,0,I,0});
        line(0x06bc,p.x,p.y,p.z+.93f);
        assert(p.health==83);
        auto& c=current();
        line(0x06bc,c.x,c.y,c.z);
        assert(c.health==983);
        c.rules|=scm::EntityRules::Bullet;
        line(0x06bc,c.x,c.y,c.z);
        assert(c.health==983);
        const float a[]={p.x,p.y,p.z+1},b[]={p.x,p.y,p.z-1};
        for (int i=0;i<45;i++) pc_heavy::shot(22,a,b,0);
        assert(pc_heavy::activeShots()==32);
        for (int i=0;i<72;i++) pc_heavy::update(1.f/60);
        assert(!pc_heavy::activeShots());
        assert(audio::enabled());
        // Release the voices requested by the 45-round saturation test.
        aesound::cancelEvent(ae::AE_BULLET_HIT,aesound::OWNER_PED);
        particles::enabled=false;
        pc_audio::update(view,0);
        for (unsigned kind:{1u,2u}) {
            auto before=aesound::stats().started;
            int voices=aesound::playing(ae::AE_BULLET_HIT,aesound::OWNER_PED);
            const float point[]={a[0],a[1]+1,a[2]};
            pc_heavy::shot(22,a,point,kind);
            assert(aesound::playing(ae::AE_BULLET_HIT,aesound::OWNER_PED)==voices+1);
            pc_audio::update(view,0);
            assert(aesound::stats().started>before && !pc_heavy::activeShots());
        }
        particles::enabled=true;
        puts("SCM 0003/058A/06BC shake, hits, proofs, audio and round lifetime OK");
        return;
    }
    if (getenv("PC_TEST_ACCURACY_RULES")) {
        while (!pc_peds_step(&view)) {}
        int h=pc_police::create(p.x,p.y-10,p.z);
        assert(h>1 && h<128);
        auto* rules=pc_ped::combatRules(h);
        assert(rules && !rules->accuracy);
        run({0xe2,2,I,uint8_t(h),I,0});
        assert(rules->accuracy==1);
        run({0xe2,2,I,uint8_t(h),I,100});
        assert(rules->accuracy==101);
        p.health=100; p.armour=0;
        run({0x51,8,I,1,I,25,I,1});
        assert(p.health==75);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("SCM 02E2 accuracy and unscaled 0851 damage OK");
        return;
    }
    if (getenv("PC_TEST_CRITICAL_RULES")) {
        while (!pc_peds_step(&view)) {}
        int h=pc_ped::createScript(4,-1,p.x+2,p.y,p.z);
        assert(h>1 && h<128);
        const auto* actor=pc_ped::lookup(h);
        run({0x46,4,I,uint8_t(h),I,0});
        assert(actor->rules&scm::EntityRules::NoCritical);
        run({0x46,4,I,uint8_t(h),I,1});
        assert(!(actor->rules&scm::EntityRules::NoCritical));
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("SCM 0446 critical hit protection OK");
        return;
    }
    if (getenv("PC_TEST_JACK")) {
        while (!pc_peds_step(&view)) {}
        auto& c=current();
        auto seat=[&](int slot) {
            int h=pc_ped::createScript(4,-1,p.x+2,p.y,p.z);
            assert(h>1 && h<128);
            pc_ped::board(h,1,slot);
            assert(pc_ped::lookup(h)->car==1);
            return uint8_t(h);
        };
        const auto driver=seat(-2),passenger=seat(0);
        auto& d=*pc_ped::scriptActor(driver);
        const auto before=d;
        pc_walk_resume(c.x,c.y-1.9f,p.z);
        run({0x9e,3,I,driver,I,1});
        assert(!pc_vehicle_near());
        run({0x9e,3,I,driver,I,0,0x26,5,I,driver,I,1});
        assert(!pc_vehicle_near());
        run({0x26,5,I,driver,I,0,0x26,5,I,passenger,I,1});
        auto frame=[&](bool use=false) {
            pc_actions a{};
            a.interact=use;
            pc_play_move(&view,&a,0,0,0,1.f/60);
        };
        for (int attempt=0;attempt<2;attempt++) {
            assert(pc_vehicle_near());
            frame(true);
            for(int n=0;n<300 && c.stage==Stage::Approach;n++) frame();
            assert(c.stage==Stage::Open);
            if (!attempt) run({0x9e,3,I,driver,I,1});
            for(int n=0;n<200 && c.stage==Stage::Open;n++) frame();
            if (!attempt) {
                assert(c.stage==Stage::Free && !c.occupied && d.car==1);
                run({0x9e,3,I,driver,I,0});
            }
        }
        assert(c.stage==Stage::Pull && d.motion==pc_ped::Pulled && !d.car);
        assert(d.health==before.health && d.model==before.model);
        for(int n=0;n<400 && !c.occupied;n++) frame();
        assert(c.occupied && pc_ped::lookup(passenger)->car==1);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("SCM driver protection, takeover and passenger retention OK");
        return;
    }
    if (getenv("PC_TEST_BIKE")) {
        assert(handling::braking(-.1f,.5f) && handling::braking(.1f,-.5f));
        assert(!handling::braking(-1,.49f) && !handling::braking(1,-.49f));
        assert(!handling::braking(1,1) && !handling::braking(-1,-1));
        assert(fabsf(handling::steer(.004f,0,.02f)-.0032f)<.000001f);
        auto& rider=current();
        const auto initial=rider;
        int ids[Capacity]={481,522};
        for (int slot=0;slot<2;slot++) {
            int model=ids[slot];
            for (int i=0;i<100 && modelFor(onlineType(model)).ide.id!=model;i++)
                streamOnline(view.world,ids,slot);
            rider=initial;
            rider.type=onlineType(model);
            auto& m=modelFor(rider.type);
            assert(m.ide.id==model && m.bike());
            // GTA SA 1.0 dry tarmac, front wheel down. Check the original
            // 50 Hz form independently of the solver's m/s conversion.
            const float lock=35.f*handling::Rad;
            const float v=16.f/50;
            const float traction=(model==481 ? 1.6f : 1.8f)*.004f*.25f;
            const float cap=asinf(4.5f*.6f*traction*4/(v*v));
            for (int sign:{-1,1}) {
                assert(fabsf(bikeWheelAngle(m,sign,16,0,true,1)-sign*cap)<.00001f);
                assert(fabsf(bikeWheelAngle(m,sign,16,sign*.2f,true,1)-sign*2*cap)<.00001f);
                assert(fabsf(bikeWheelAngle(m,sign,16,0,false,1)-sign*lock)<.00001f);
                assert(fabsf(bikeWheelAngle(m,sign,-4,0,true,1)-sign*lock)<.00001f);
            }
            rider.occupied=true;
            rider.z=initial.groundZ+m.rideHeight;
            assert(settle(rider) && rider.contacts==5);
            const auto base=rider;
            auto steer=[&](unsigned keys,int frames) {
                for (int i=0;i<frames;i++) {
                    specialStep(rider,keys);
                    pc_scm::sampleStunt(true);
                }
            };
            for (int sign:{-1,1}) {
                for (float speed:{7.f,14.f,20.f}) {
                    rider=base;
                    rider.speed=speed;
                    const unsigned key=sign>0 ? SA_INPUT_LEFT : SA_INPUT_RIGHT;
                    steer(key,12);
                    const float early=sign*remainderf(rider.heading-base.heading,6.2831853f);
                    steer(key,8);
                    const float angle=sign*remainderf(rider.heading-base.heading,6.2831853f);
                    assert(rider.contacts==5 && rider.speed>speed*.7f);
                    assert(early>.09f && angle>.24f && angle<.75f);
                    const auto corner=rider;
                    steer(0,40);
                    const float residual=fabsf(rider.yawRate);
                    rider=corner;
                    int reverse=0;
                    while (rider.yawRate*sign>=0 && reverse<30) {
                        steer(sign>0 ? SA_INPUT_RIGHT : SA_INPUT_LEFT,1);
                        ++reverse;
                    }
                    assert(residual<.01f && reverse>0 && reverse<=12);
                    fprintf(stderr,"Corner %d %d %.0f m/s: %.2f / %.2f deg, speed %.2f, residual %.4f, reversal %d ticks\n",
                            model,sign,speed,early*57.29578f,angle*57.29578f,corner.speed,residual,reverse);
                }
                rider=base;
                rider.speed=7;
                steer(sign>0 ? SA_INPUT_LEFT : SA_INPUT_RIGHT,20);
                checkTurn(base,rider,sign,model);
                assert(rider.roll*sign<-.1f);
                const float full=sign*rider.steer;
                for (float axis:{.25f,.5f}) {
                    rider=base;
                    rider.speed=7;
                    for (int i=0;i<20;i++) specialStep(rider,0,sign*axis);
                    checkTurn(base,rider,sign,model);
                    assert(fabsf(sign*rider.steer/full-axis*axis)<.01f);
                }
                rider=base;
                rider.speed=16;
                steer(sign>0 ? SA_INPUT_LEFT : SA_INPUT_RIGHT,20);
                assert(sign*rider.steer>0 && sign*rider.steer<full*.5f);
                steer(0,40);
                assert(sign*rider.rawSteer>0 && sign*rider.rawSteer<.001f);
                assert(fabsf(rider.steer)<.000001f);
            }
            // Reuse the same road patch to exclude walls, traffic and ledges
            // from a sustained turn. Keep all velocity and tyre state intact.
            for (bool brake:{false,true}) {
                rider=base;
                rider.speed=20;
                for (int tick=0;tick<180;tick++) {
                    rider.x=base.x; rider.y=base.y; rider.heading=base.heading;
                    specialStep(rider,SA_INPUT_LEFT|(brake ? SA_INPUT_JUMP : SA_INPUT_UP));
                    assert(fabsf(rider.yawRate)<5 && fabsf(rider.lateral)<5);
                }
                if (brake) assert(fabsf(rider.speed)+fabsf(rider.lateral)+fabsf(rider.yawRate)<.01f);
                else assert(rider.speed>15 && rider.yawRate>0 && rider.roll<0);
            }
            rider=base;
            rider.contacts=4;
            rider.speed=7;
            specialStep(rider,SA_INPUT_LEFT);
            assert(rider.yawRate==0 && rider.lateral==0);
            rider=base;
            rider.speed=6;
            steer(SA_INPUT_UP|SA_INPUT_NOSE_UP,38);
            fprintf(stderr,"Bike %d base %.2f wheelie %.3f mask %d lift %.2f\n",
                    model,m.wheelbase,rider.pitch,rider.contacts,rider.z-base.z);
            assert(rider.contacts==4 && rider.z>base.z+.05f && run({0xf1,7,I,0}));
            assert(!run({0xd0,9,I,1}));
            rider.speed=16;
            steer(SA_INPUT_DOWN|SA_INPUT_NOSE_DOWN,32);
            fprintf(stderr,"Stoppie %.3f mask %d\n",rider.pitch,rider.contacts);
            assert(rider.contacts==1 && run({0xf2,7,I,0}));
            if (model==481) {
                rider=base;
                const float slow[]={0,0,-4.9f},fast[]={0,0,-12.f};
                passengerImpact(rider,slow);
                assert(!rider.knockOffSpeed);
                passengerImpact(rider,fast);
                assert(rider.knockOffSpeed);
            }
            // Hold the speed and ground patch constant to isolate axle balance.
            for (bool front:{false,true}) {
                rider=base;
                int ticks=0;
                while (!rider.knockOffSpeed && ticks<90) {
                    rider.speed=10;
                    rider.x=base.x; rider.y=base.y;
                    specialStep(rider,front ? SA_INPUT_DOWN|SA_INPUT_NOSE_DOWN : SA_INPUT_UP|SA_INPUT_NOSE_UP);
                    ++ticks;
                }
                fprintf(stderr,"Bike %d %s fall at %d ticks\n",model,front ? "stoppie" : "wheelie",ticks);
                assert(ticks>36 && ticks<60 && rider.knockOffSpeed);
            }
            rider=base;
            rider.speed=15;
            const auto beforeJump=p;
            pc_actions dismount{};
            dismount.interact=1;
            for (int frame=1;frame<=22;frame++) {
                pc_play_move(&view,&dismount,0,0,0,1.f/60);
                dismount.interact=0;
                if (frame==11) assert(p.z>base.groundZ+.3f);
            }
            const float dx=rider.x-p.x,dy=rider.y-p.y;
            assert(!rider.occupied && rider.coast && player::isDown());
            assert(-dx*sinf(rider.heading)+dy*cosf(rider.heading)>-m.wheel[2][1]);
            assert(fabsf(dx*cosf(rider.heading)+dy*sinf(rider.heading))<.05f);
            const float x=rider.x,y=rider.y;
            for (int i=0;i<12;i++) coastStep(rider);
            fprintf(stderr,"Bike %d rear jump, coasting %.2f m\n",model,hypotf(rider.x-x,rider.y-y));
            assert(hypotf(rider.x-x,rider.y-y)>2 && fabsf(rider.roll)<.4f);
            pc_walk_resume(beforeJump.x,beforeJump.y,beforeJump.z);
            p=beforeJump;
            rider=base;
            assert(run({0xd0,9,I,1}));
        }
        auto& target=cars[1];
        assert(&rider!=&target);
        const auto base=rider;
        while (!pc_peds_step(&view)) {}
        int actor=pc_ped::createScript(4,-1,p.x+2,p.y,p.z);
        assert(actor>1 && actor<128);
        pc_ped::board(actor,1,0);
        auto* npc=pc_ped::scriptActor(actor);
        assert(npc && npc->car==1);
        run({0x29,6,S,229,0,S,232,3,0x52,6,S,229,0,G,80,0});
        assert(vm.globalInt(80)==1000 && pc_scm::bikeSkill()==1);
        run({0x29,6,S,229,0,I,0});
        for (int mask:{3,2,1,0}) {
            const bool protect=mask!=0;
            const auto hp=p.health;
            const int passengerHP=npc->health;
            run({0xc6,8,I,uint8_t(actor),I,uint8_t(mask>>1)});
            run({0xc6,8,I,1,I,uint8_t(mask&1)});
            rider=base;
            rider.speed=22;
            target=initial;
            target.x-=5;
            pc_actions neutral{};
            for (int i=0;i<12 && rider.occupied && !target.coast;i++)
                pc_play_move(&view,&neutral,0,0,0,1.f/60);
            fprintf(stderr,"Bike crash protection mask %d mounted %d target %.2f\n",mask,rider.occupied,target.speed);
            assert(target.coast && rider.occupied==bool(protect));
            assert(npc->stayOnBike==bool(mask&2) && npc->car==int(protect));
            if (protect) assert(p.health==hp && npc->health==passengerHP);
            else {
                assert(npc->launch.active && npc->bikeFall);
                assert(p.health<hp && npc->health<passengerHP);
                assert(npc->event.current(0)==8);
                for (int h:{1,actor}) {
                    assert(run({0x1b,5,I,uint8_t(h),I,1}));
                    assert(run({0x1d,3,I,uint8_t(h),I,scm::Fall}));
                }
            }
        }
        assert(pc_actor_motion()==PC_ROLLOUT_L || pc_actor_motion()==PC_ROLLOUT_R);
        assert(!rider.damaged && rider.coast);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("Bike lean, wheel contacts, crash and SCM protection OK");
        return;
    }
    if (getenv("PC_TEST_IMMERSION")) {
        // 018C controls the same helicopter gate as network sound 1000/1001.
        run({0x8c,1,I,0,I,0,I,0,S,0xe8,3});
        assert(pc_scm::rules().muteHelis);
        run({0x8c,1,I,0,I,0,I,0,S,0xe9,3});
        assert(!pc_scm::rules().muteHelis);
        auto& c=current();
        uint8_t handle=selected+1;
        assert(!run({0xbf,2,I,handle}) && !run({0xbf,2,I,0}));
        c.x=780; c.y=-2220; c.roll=c.pitch=0;
        c.occupied=true;
        for (int id:{492,522,473,539,447}) {
            int ids[Capacity]={id};
            for (int i=0;i<60 && id!=492 && !onlineType(id);i++) streamOnline(view.world,ids,0);
            c.type=onlineType(id);
            const auto& model=modelFor(c.type);
            assert(model.ide.id==id);
            const float lo=model.body.lower[2],hi=model.body.upper[2];
            assert(hi>lo);
            assert(model.body.bound_radius>.1f && model.body.bound_radius<100);
            c.z=-lo+.1f;
            assert(!run({0xbf,2,I,handle}));
            c.z=-hi-.5f;
            assert(run({0xbf,2,I,handle}));
            if (id==492 || id==522) {
                assert(waterState(c)==WaterState::Drowning);
                const bool bike=id==522;
                assert(model.handling.submerged==(bike ? 103 : 70));
                c.contacts=bike ? 5 : 15;
                const float threshold=bike ? .8f/1.05f : .7f;
                c.z=-lo-threshold*(hi-lo);
                c.z+=.01f;
                assert(waterState(c)==WaterState::Touching);
                c.contacts=0;
                assert(waterState(c)==WaterState::Drowning);
                c.contacts=bike ? 5 : 15;
                c.z-=.02f;
                assert(waterState(c)==WaterState::Drowning);
                fprintf(stderr,"Model %d drowning depth %.3f m\n",id,lo+threshold*(hi-lo));
            } else if (id==447) {
                // Sea Sparrow floats at 5% immersion. At triple the
                // supporting buoyancy its amphibious exemption ends.
                assert(model.handling.submerged==5 && waterState(c)==WaterState::Drowning);
                const float bottom=lo*.85f,height=-1.1f*lo-bottom;
                c.z=-bottom-.1f*height;
                assert(waterState(c)==WaterState::Touching);
                c.z=-bottom-.16f*height;
                assert(waterState(c)==WaterState::Drowning);
            } else assert(waterState(c)==WaterState::Touching);
        }
        for (int id:{473,487,593}) {
            int ids[Capacity]={id};
            for (int i=0;i<60 && !onlineType(id);i++) streamOnline(view.world,ids,0);
            c=Car{};
            c.exists=c.occupied=true;
            c.type=onlineType(id);
            const auto& m=modelFor(c.type);
            assert(m.ide.id==id);
            c.x=780; c.y=-2220; c.z=80;
            run({0x25,8,I,handle});
            assert(c.rotorRPM==(id==473 ? 0 : 1));
            run({0x42,7,I,handle,F,0,0,0,63});
            assert(c.scriptThrottle==(id==593 ? .5f : -1.f));
            if (id==473) {
                c.z=.08f;
                c.health=200;
                for (int j=0;j<120;j++) specialStep(c,0);
                assert(fabsf(c.flooding-.5f)<.001f && c.z<0 && c.engineOn());
                for (int j=0;j<240;j++) specialStep(c,0);
                assert(!c.engineOn() && waterState(c)==WaterState::Drowning);
                assert(run({0xbf,2,I,handle}));
                repair(c);
                assert(!c.flooding && c.engineOn());
            } else if (id==487) {
                fprintf(stderr,"Rotor hub %.2f radius %.2f\n",m.rotorHub[2],m.rotorRadius);
                assert(m.rotorRadius>2 && m.rotorRadius<12);
                for (int j=0;j<60;j++) specialStep(c,0);
                assert(fabsf(c.z-80)<.01f);
                c.health=200;
                for (int j=0;j<120;j++) specialStep(c,SA_INPUT_UP);
                assert(!c.rotorRPM && c.vertical<0 && c.z<80);
                repair(c);
                c.x=p.x; c.y=p.y; c.z=p.z+1.5f;
                c.roll=1.4f;
                c.vertical=0;
                c.rotorRPM=1;
                specialStep(c,0);
                assert(c.rotorCooldown && c.health==700 && c.rotorRPM<.6f);
                specialStep(c,0);
                assert(c.health==700);
                repair(c);
                assert(!c.rotorCooldown && c.rotorLimit()==1);
            } else {
                c.occupied=false;
                specialStep(c,0);
                assert(c.speed>0);
                c.speed=40;
                c.pitch=1.1f;
                specialStep(c,SA_INPUT_NOSE_UP);
                assert(c.pitchRate<0 && c.vertical<0);
            }
        }
        puts("02BF, 0742, 0825, immersion, sinking, rotor failure and stall OK");
        return;
    }
    if (getenv("PC_TEST_FIGHT_RULES")) {
        run({0xfe,7,I,1,I,6,I,2});
        assert(pc_fight::active()==2 && vm.rules().playerCombat.moves==2);
        pc_actions attack{};
        attack.attack=1;
        for (int i=0;i<12;i++) pc_walk_move(&view,&attack,0,0,1.f/60);
        assert(pc_actor_motion()==PC_PUNCH2);
        run({0xfe,7,I,1,I,5,I,5});
        for (int i=0;i<38;i++) pc_walk_move(&view,&attack,0,0,1.f/60);
        assert(pc_actor_motion()==PC_PUNCH3 && pc_fight::active()==1);
        run({0xfe,7,I,1,I,4,I,0});
        assert(pc_fight::active()==0);
        while (!pc_peds_step(&view)) {}
        auto fighter=[&](float side,uint8_t rate) {
            int h=pc_ped::createScript(4,-1,p.x+side,p.y,p.z);
            assert(h>1 && h<128);
            run({0xdd,7,I,uint8_t(h),I,rate});
            assert(pc_ped::combatRules(h)->rate==rate+1);
            pc_ped::attack(h,1);
            return h;
        };
        const int slow=fighter(-1,0),fast=fighter(1,100);
        // The first swing starts after 100..500 ticks at rate 0 and
        // 15..74 at rate 100, independent of the random sample.
        bool swung=false;
        for (int n=0;n<80;n++) {
            pc_ped::tick(false);
            assert(pc_ped::lookup(slow)->motion!=pc_ped::Counter);
            swung|=pc_ped::lookup(fast)->motion==pc_ped::Counter;
        }
        assert(swung);
        pc_peds_close(&view);
        puts("SCM 07DD melee cadence and 07FE style and move masks OK");
        return;
    }
    {
        const auto old=current();
        assert(old.exists && !old.occupied);
        if (getenv("PC_TEST_HEAVY")) {
            while (!pc_peds_step(&view)) {}
            int h=pc_ped::createScript(4,-1,p.x+2,p.y,p.z);
            assert(h>1);
            vm.setGlobalFloat(16,3);
            vm.setGlobalFloat(20,0);
            vm.setGlobalFloat(24,5);
            run({0x3c,8,I,uint8_t(h),G,16,0,G,20,0,G,24,0,0x3d,8,I,uint8_t(h),G,28,0,G,32,0,G,36,0});
            assert(vm.globalFloat(28)==3 && vm.globalFloat(36)==5);
            pc_ped::tick(false);
            assert(pc_ped::lookup(h)->z>p.z);
            pc_ped::removeScript(h,false);
        }
        vm.setGlobalFloat(16,2); vm.setGlobalFloat(20,-3); vm.setGlobalFloat(24,4);
        run({0x3c,8,I,1,G,16,0,G,20,0,G,24,0,0x3d,8,I,1,G,28,0,G,32,0,G,36,0});
        assert(fabsf(vm.globalFloat(28)-2)<.001f && fabsf(vm.globalFloat(32)+3)<.001f && vm.globalFloat(36)==4);
        pc_walk_resume(p.x,p.y,p.z);
        current().pitch=current().roll=0;
        run({0xdb,7,I,uint8_t(selected+1),G,16,0,G,20,0,G,24,0});
        assert(fabsf(current().pitchRate-2)<.001f && fabsf(current().rollRate+3)<.001f && current().yawRate==4);
        run({0xda,7,I,uint8_t(selected+1),G,16,0,G,20,0,G,24,0});
        assert(fabsf(current().pitchRate-4)<.001f && current().yawRate==8);
        current()=old;
        vm.setGlobalFloat(16,old.x+5); vm.setGlobalFloat(20,old.y); vm.setGlobalFloat(24,old.z+3);
        run({0x8c,8,I,uint8_t(selected+1),G,16,0,G,20,0,G,24,0});
        assert(current().x==old.x+5 && current().z==old.z+3 && !current().supported);
        current().occupied=true;
        vm.setGlobalFloat(24,old.z);
        run({0x72,9,I,1,G,16,0,G,20,0,G,24,0});
        assert(current().z==old.z && p.z==old.z);
        current()=old;
        vm.setGlobalFloat(16,2495); vm.setGlobalFloat(20,-1664); vm.setGlobalFloat(24,13.24f);
        run({0x72,9,I,1,G,16,0,G,20,0,G,24,0});
        assert(fabsf(p.z-12.34f)<.001f);
    }
    if (getenv("PC_TEST_SCRIPT_ACTORS")) {
        while (!pc_peds_step(&view)) {}
        while (!pc_hud_step(&view)) {}
        vm.setGlobalFloat(16,p.x+1.6f);
        vm.setGlobalFloat(20,p.y+3);
        vm.setGlobalFloat(24,p.z);
        vm.setGlobalFloat(28,4);
        run({0x9a,0,I,4,S,29,1,G,16,0,G,20,0,G,24,0,G,32,0});
        int h=vm.globalInt(32);
        const auto* a=pc_ped::lookup(h);
        assert(a && a->model==285 && pc_ped::actorType(h)==4);
        run({0xab,2,G,32,0,I,1,I,1,I,1,I,1,I,1,0xd7,4,G,32,0,I,1});
        assert(a->frozen && !a->skipCollision && (a->rules&scm::EntityRules::Proofs)==31);
        for (int cause:{22,37,16,int(scm::RunOver),0}) pc_ped::scriptHit(h,10,false,cause);
        assert(a->health==100);
        run({0x75,5,G,32,0,I,1,5,6,G,32,0,14,9,'W','A','L','K','_','C','I','V','I',
             14,3,'P','E','D',G,28,0,I,1,I,1,I,1,I,0,I,255});
        assert(a->skipCollision && a->frozen);
        for (int k=0;k<30;k++) {
            pc_ped::streamScripts(view.world);
            mp_game::stepScripts(1.f/60);
            pc_ped::tick(view.low_end);
        }
        assert(mp_game::animationCommand(h,0x0611,"walk_civi",0));
        assert(mp_game::animationCommand(h,0x0613,"walk_civi",0)>0);
        assert(a->x==vm.globalFloat(16) && a->y==vm.globalFloat(20));
        capture("script-actor",true);
        run({0x75,5,G,32,0,I,0});
        assert(!a->frozen && !a->skipCollision);
        run({0x9b,0,G,32,0});
        assert(!pc_ped::lookup(h) && !mp_game::animationCommand(h,0x0611,"walk_civi",0));
        fprintf(stderr,"SCM actor lifecycle, proof masks, freeze and animation OK\n");
        return;
    }
    run({0xbb,4,I,3,0x7e,7,G,4,0,0xe8,9,I,1,G,8,0});
    assert(vm.globalInt(4)==3 && vm.globalInt(8)==3);
    run({0x60,8,I,1,I,6,0xbb,4,I,99,0x7e,7,G,4,0});
    assert(vm.globalInt(4)==6);
    run({0xbb,4,I,0});
    assert(world::area()==0);
    run({0xa3,2,I,1});
    assert(mp_game::widescreen() && !vm.rules().canPause());
    run({0xa3,2,I,0});
    assert(!mp_game::widescreen() && mp_game::showClock());
    run({0x2c,7,I,0,0x6a,9,I,0});
    assert(!vm.rules().copsOnBikes && !vm.rules().pursuitHeli(4));
    run({0x2c,7,I,1,0x6a,9,I,1});
    assert(vm.rules().copsOnBikes && vm.rules().pursuitHeli(3));
    if (getenv("PC_TEST_RIOT_SIGNALS")) {
        run({0xc8,6,I,1});
        assert(vm.rules().riots && veh::riotTraffic(vm.rules().riots,2495,-1664,12));
        assert(!veh::riotTraffic(vm.rules().riots,2000,1300,12));
        run({0xc8,6,I,0});
        assert(!vm.rules().riots);
        puts("SCM 06C8 local riot traffic and reset OK");
        return;
    }
    if (getenv("PC_TEST_WANTED_RULES")) {
        using namespace pc_street;
        using namespace wanted_rules;
        constexpr unsigned thresholds[]={50,180,550,1200,2400,4600};
        for (int i=0;i<6;i++) {
            assert(stars(thresholds[i]-1)==i && stars(thresholds[i])==i+1 && stars(thresholds[i]+1)==i+1);
            assert(stars(preset(i+1))==i+1 && stars(limit(i+1))==i+1);
            assert(stars(score(0,Crime::Wreck,1000,false,i))==i);
        }
        assert(stars(UINT32_MAX)==6 && preset(-1)==0 && preset(7,0)==0);
        assert(decay(1,1,true)==0 && decay(200,1,true,true)==200 && decay(200,1,true)==198);
        constexpr unsigned values[]={0,5,45,30,80,35,100,18,80,20,80,25,70,15,2,0,400};
        for (unsigned i=0;i<sizeof(values)/sizeof(*values);++i) assert(score(0,Crime(i))==values[i]);
        for (int model:{497,520}) {
            const auto crime=wreck(model,true);
            assert(radius(crime)==60 && score(0,crime)==400 && score(0,crime,1,true)==133);
            assert(score(0,crime,1,false,1)==115);
        }
        for (int model:{464,465,501}) assert(wreck(model,true)==Crime::Wreck);
        assert(radius(wreck(596,false))==30 && score(0,wreck(596,false))==70);
        assert(score(0,Crime::Assault,.5f)==2 && score(0,Crime::Shooting,1,true)==10);
        assert(detect(15,Crime::Theft,true)==70 && detect(80,Crime::ShootCop,false)==200);
        assert(detect(80,Crime::ShootCop,false,1)==80);
        Queue<60> queue;
        unsigned total=0;
        auto apply=[&](const wanted_rules::Report& e){ total=score(total,e.type); };
        const uint32_t start=UINT32_MAX-15;
        queue.add(start,Crime::Shooting,2,false,false,apply);
        queue.update(start+30,apply);
        assert(!total);
        queue.update(start+31,apply);
        queue.add(start+600,Crime::Shooting,2,false,true,apply);
        assert(total==30);
        queue.update(start+601,apply);
        queue.add(start+602,Crime::Shooting,2,false,true,apply);
        assert(total==60);
        run({0xf0,1,I,3,0x0d,1,I,0,I,6,0x0f,5,G,80,0,0xc0,1,I,0,G,84,0});
        assert(vm.globalInt(80)==3 && vm.globalInt(84)==3);
        assert(run({0x0e,1,I,0,I,1,0x0f,1,I,0,I,2}));
        run({0x10,1,I,0,0xc7,3,F,0,0,0,0x40});
        report(Crime::Shooting,2);
        updateScript(500);
        assert(!p.wantedLevel);
        updateScript(1);
        assert(p.wantedLevel==1);
        run({0xf7,1,I,0,I,1});
        assert(!pc_police::wanted());
        run({0xf7,1,I,0,I,0});
        assert(pc_police::wanted());
        run({0x10,1,I,0,0xc7,3,F,0,0,0x80,0x3f});
        for (int i=0;i<40;i++) report(Crime::Assault,2);
        updateScript(501);
        assert(!p.wantedLevel);
        report(Crime::Shooting,3);
        report(Crime::Shooting,4,true);
        updateScript(501);
        assert(!p.wantedLevel);
        report(Crime::Shooting,5);
        run({0x10,1,I,0});
        updateScript(600);
        assert(!p.wantedLevel);
        report(Crime::ShootCop,pc_police::Officer);
        assert(p.wantedLevel==2);
        run({0x10,1,I,0,0x9e,9,I,0});
        assert(!vm.rules().randomCops);
        run({0x9e,9,I,1});
        assert(vm.rules().randomCops);
        run({0x0d,1,I,0,I,1});
        auto& witness=cars[1];
        witness={};
        witness.exists=witness.traffic=true;
        witness.type=pc_police::Cruiser;
        witness.x=p.x; witness.y=p.y; witness.z=p.z+10;
        assert(pc_police::nearby());
        updateScript(30000);
        assert(p.wantedLevel==1);
        witness.traffic=false;
        updateScript(1);
        assert(p.wantedLevel==1);
        updateScript(21000);
        assert(!p.wantedLevel);
        puts("SCM wanted cap, multiplier, ignore, crime queue, immediate response and ambient patrol switch OK");
        return;
    }
    if (getenv("PC_TEST_HEAVY")) {
        auto& car=current();
        car.exists=true;
        car.noCollision=false;
        car.health=1000;
        car.heading=0;
        car.x=p.x; car.y=p.y+11; car.z=p.z+.7f;
        float yaw=0,pitch=.04f;
        auto step=[](int frames) { while (frames--) pc_heavy::update(1.f/60); };
        auto shoot=[&](uint8_t type) {
            for (int n=0;n<100;n++) pc_weapons::tick({},yaw,pitch);
            run({0xb2,1,I,1,I,type,I,10,0xb9,1,I,1,I,type});
            assert(run({0x91,4,I,1,I,type}));
            pc_actions input{};
            input.attack=1;
            pc_weapons::beginFrame(input,0);
            pc_weapons::tick(input,yaw,pitch);
            fprintf(stderr,"Heavy test type %d equipped %d clip %d fired %d hp %d\n",type,p.weaponType,p.weapon.clip,p.fired,int(car.health));
            assert(p.fired && p.weaponType==type);
        };
        shoot(35);
        assert(car.health==1000);
        step(20);
        assert(car.health<1000);
        car.health=1000;
        car.rules=scm::EntityRules::Explosion;
        shoot(35);
        step(20);
        assert(car.health==1000);
        car.rules=0;
        car.x+=2.8f;
        shoot(36);
        step(24);
        assert(car.health<1000);
        car.health=1000;
        car.x=p.x; car.y=p.y+3;
        car.rules=scm::EntityRules::Fire;
        shoot(37);
        assert(car.health==1000);
        car.rules=0;
        step(10);
        for (int i=0;i<6;i++) pc_weapons::tick({},yaw,pitch);
        shoot(37);
        assert(car.health<1000);
        car.health=1000;
        car.y=p.y+7;
        shoot(39);
        assert(pc_weapons::inventory(1)->has(40));
        step(90);
        assert(car.health==1000);
        car.x+=15; car.heading=1;
        step(3);
        run({0xb9,1,I,1,I,40});
        pc_actions det{};
        det.attack=1;
        pc_weapons::tick(det,yaw,pitch);
        assert(car.health<1000 && p.weaponType==40);
        assert(run({0x56,3,I,0,F,0,0,0,0,F,0,0,0xfa,0xc4,F,0,0,0,0,
                    F,0,0x80,0x3b,0x45,F,0,0,0,0,F,0,0,0xc8,0x42}));
        car.health=1000;
        assert(vm.effects.addCharge(car.x,car.y,car.z,-1,0));
        run({0xd9,9});
        assert(!car.health && !vm.effects.charges[0].active);
        car.x=car.y=car.z=0;
        for (uint16_t op:{0x020c,0x0565,0x0948}) {
            car.health=1000;
            if (op==0x0948) run({0x48,9,F,0,0,0,0,F,0,0,0,0,F,0,0,0,0,I,2,F,0,0,0,0});
            else run({uint8_t(op),uint8_t(op>>8),F,0,0,0,0,F,0,0,0,0,F,0,0,0,0,I,2});
            assert(!car.health);
        }
        run({0xab,6,I,1,I,1});
        assert(vm.rules().playerCombat.hideWeapon);
        run({0xab,6,I,1,I,0});
        assert(!vm.rules().playerCombat.hideWeapon);
        puts("Heavy weapons, SCM grants, proof flags, vehicle attachment and detonation OK");
        return;
    }
    if (getenv("PC_TEST_PARA")) {
        pc_actions input{};
        auto step=[&](int n) { while (n--) pc_walk_move(&view,&input,0,0,1.f/60); };
        assert(run({0xb2,1,I,1,I,46,I,1,0x91,4,I,1,I,46}));
        run({0x70,4,I,1,G,80,0});
        assert(vm.globalInt(80)==46);
        const float ground=p.z,hp=p.health;
        pc_walk_resume(p.x,p.y,ground+32);
        step(38);
        run({0x19,8,I,1,G,80,0});
        fprintf(stderr,"Freefall motion %d altitude %.2f z %.2f\n",pc_actor_motion(),vm.globalFloat(80),p.z);
        assert(vm.globalFloat(80)>25 && run({0x18,8,I,1}) && pc_actor_motion()==PC_SKYDIVE);
        capture("freefall");
        input.jump=1;
        step(1);
        input={};
        assert(pc_actor_motion()==PC_PARA_OPEN);
        for (int i=0;i<240 && pc_actor_motion()==PC_PARA_OPEN;i++) step(1);
        assert(pc_actor_motion()==PC_PARA_FLOAT);
        capture("canopy");
        input.world_x=1;
        step(12);
        assert(pc_actor_motion()==PC_PARA_RIGHT);
        input={};
        for (int i=0;i<850 && player::inAir();i++) step(1);
        assert(!run({0x18,8,I,1}) && !run({0x91,4,I,1,I,46}) && p.health==hp);
        assert(pc_actor_motion()==PC_PARA_LAND);
        pc_walk_resume(2495,-1664,ground+20);
        step(45);
        input.attack=1;
        step(1);
        assert(pc_actor_motion()==PC_SKYDIVE);
        input={};
        step(100);
        assert(p.health<hp);
        step(160);
        p.health=hp;
        pc_walk_resume(2495,-1664,ground+20);
        run({0xb2,1,I,1,I,46,I,1});
        step(81);
        input.jump=1;
        step(1);
        assert(pc_actor_motion()==PC_PARA_OPEN);
        input={};
        step(40);
        assert(p.health<hp && !pc_weapons::inventory(1)->has(46));
        puts("SCM 01B2/0491/0470/0818/0819, freefall, deploy, steer, landing and late opening OK");
        return;
    }
    if (getenv("PC_TEST_JET")) {
        assert(!run({0x0c,10,I,0}));
        assert(run({0xa7,7,I,1,0x0c,10,I,0}));
        pc_actions flight{};
        auto fly=[&](unsigned buttons,int frames) {
            for (int i=0;i<frames;i++) pc_play_move(&view,&flight,buttons,0,0,1.f/60);
        };
        const float ground=p.z;
        fly(SA_INPUT_JUMP,60);
        assert(p.z>ground+3 && pc_actor_motion()==PC_JETPACK);
        if (getenv("PC_TEST_AUDIO")) {
            assert(audio::enabled() && aesound::playing(-1,aesound::OWNER_PED)==2);
            for (int id:{aebank::find(138,26,false),aebank::find(143,10,false)})
                assert(aebank::sample(id) && aebank::sample(id)->loopStart>=0);
        }
        fly(0,50);
        const float hover=p.z;
        fly(0,30);
        assert(fabsf(hover-p.z)<.05f);
        flight.interact=1;
        fly(0,1);
        assert(pc_jetpack::active());
        flight.interact=0;
        run({0xb2,1,I,1,I,22,I,40,0xb9,1,I,1,I,22});
        flight.attack=flight.aim=1;
        fly(0,1);
        assert(p.fired && pc_weapons::inventory(1)->ammo(22)==39);
        capture("jet");
        run({0xb2,1,I,1,I,30,I,50,0xb9,1,I,1,I,30});
        fly(0,30);
        assert(!p.fired && pc_weapons::inventory(1)->ammo(30)==50);
        flight={};
        fly(SA_INPUT_SECONDARY,120);
        assert(fabsf(p.z-ground)<.2f);
        flight.interact=1;
        fly(0,1);
        assert(!aesound::playing(-1,aesound::OWNER_PED));
        assert(!run({0x0c,10,I,0}));
        run({0x01,5,I,0,I,1,0xb2,1,I,1,I,28,I,60,0xb9,1,I,1,I,30,0xa7,7,I,1});
        flight={};
        fly(0,2);
        assert(p.weaponType==28);
        run({0x87,6,I,1});
        fly(0,2);
        assert(p.weaponType==30);
        while (!pc_peds_step(&view)) {}
        pc_ped::tick(false);
        auto* npc=pc_ped::scriptActor(2);
        assert(npc);
        npc->x=p.x+1; npc->y=p.y; npc->z=ground+3;
        auto status=[&](uint8_t actor,int command=0x07a7) {
            run({0x2e,6,I,actor,S,uint8_t(command),uint8_t(command>>8),G,80,0});
            return vm.globalInt(80);
        };
        run({0xa7,7,I,2});
        assert(status(2)==1 && status(2,-1)==1);
        for (int i=0;i<30;i++) pc_ped::tick(false);
        assert(npc->motion==pc_ped::Jetpack && npc->special==2 && npc->z<ground+3 && npc->z>ground+2);
        npc->heading=0;
        view.z+=1.8f;
        capture("jet-npc");
        view.z-=1.8f;
        run({0xb9,5,I,2,I,20});
        assert(status(2)==7);
        for (int i=0;i<45;i++) pc_ped::tick(false);
        assert(!npc->special && npc->motion!=pc_ped::Jetpack && npc->z<ground+1);
        for (uint8_t op:{0x87,0x92}) {
            run({0xa7,7,I,2});
            pc_ped::tick(false);
            assert(npc->special==2);
            run({op,uint8_t(op==0x87 ? 6 : 7),I,2});
            assert(!npc->special && status(2)==7);
        }
        run({0xa7,7,I,2});
        pc_ped::tick(false);
        pc_ped::setHealth(2,0);
        assert(!npc->special && status(2)==7);
        run({0xa7,7,I,2});
        assert(status(2)==7);
        puts("Jetpack pickup, flight, weapons, NPC thrust, status, replacement, clear and death OK");
        return;
    }
    if (getenv("PC_TEST_PICKUPS")) {
        vm.setGlobalFloat(80,p.x); vm.setGlobalFloat(84,p.y); vm.setGlobalFloat(88,p.z+.5f);
        vm.setGlobalFloat(112,2.f);
        auto gate=[&](int type) {
            run({0xd5,6,I,uint8_t(type),G,80,0,G,84,0,G,88,0,G,80,0,G,84,0,G,88,0,G,112,0,G,116,0});
            return vm.globalInt(116);
        };
        assert(!gate(9));
        int handles[32];
        for (int i=0;i<32;i++) assert((handles[i]=gate(i%9))>0);
        assert(!gate(1));
        vm.setGlobalInt(120,handles[3]);
        run({0xf3,7,G,120,0,G,80,0,G,84,0,G,88,0,0x96,9,G,120,0,G,112,0,0xd6,6,G,120,0});
        int replacement=gate(4);
        assert(replacement && replacement!=handles[3]);
        run({0xd6,6,G,120,0});
        assert(!gate(1)); // Deleting a stale handle cannot free its replacement.
        handles[3]=replacement;
        for (int h:handles) {
            vm.setGlobalInt(120,h);
            run({0xd6,6,G,120,0});
        }
        auto locate=[&] {
            return run({0xfe,0,I,1,G,80,0,G,84,0,G,88,0,G,112,0,G,112,0,G,112,0,I,1});
        };
        assert(locate());
        vm.setGlobalFloat(88,p.z+8);
        assert(!locate());
        vm.setGlobalFloat(88,p.z+.5f);
        puts("SCM checkpoint capacity, stale handles, movement, heading and 3D location OK");
        p.health=p.maxHealth-10;
        assert(run({0x13,2,S,216,4,I,2,G,80,0,G,84,0,G,88,0,G,92,0, 0xd1,9,G,92,0}));
        assert(run({0x5b,6,G,92,0,G,96,0,G,100,0,G,104,0, 0x8c,4,G,96,0,G,100,0,G,104,0}));
        assert(vm.globalFloat(96)==p.x && vm.globalFloat(100)==p.y && vm.globalFloat(104)==p.z+.5f);
        assert(!run({0xda,9,G,80,0,G,84,0,G,88,0}));
        assert(run({0xdc,3,G,92,0,G,108,0, 0x5c,7,G,108,0}));
        int count=0;
        auto* objects=mp_placements(&count);
        assert(count==1 && objects[0].model==1240);
        updateScript(16);
        assert(p.health==p.maxHealth && run({0x14,2,G,92,0}));
        assert(!run({0x5c,7,G,108,0}));
        mp_placements(&count);
        assert(!count);
        p.x+=4;
        updateScript(31000);
        p.x-=4;
        assert(!run({0x14,2,G,92,0}));
        assert(!run({0x15,2,G,92,0,0xd1,9,G,92,0}));
        p.armour=0;
        run({0x13,2,S,218,4,I,3,G,80,0,G,84,0,G,88,0,G,92,0});
        updateScript(16);
        assert(p.armour==p.maxArmour && run({0x14,2,G,92,0}));
        run({0x2b,3,S,90,1,I,3,I,27,G,80,0,G,84,0,G,88,0,G,92,0});
        updateScript(16); updateScript(16);
        assert(run({0x1a,4,I,1,I,22,G,96,0,0x14,2,G,92,0}) && vm.globalInt(96)==27);
        int cash=p.money;
        assert(run({0xe1,2,G,80,0,G,84,0,G,88,0,I,50,I,1,G,92,0,0xda,9,G,80,0,G,84,0,G,88,0}));
        updateScript(16); updateScript(16);
        assert(p.money==cash+50 && run({0x14,2,G,92,0}));
        assert(!run({0xda,9,G,80,0,G,84,0,G,88,0}));
        puts("SCM health, armour, ammo, money, radar, street respawn and removal OK");
        return;
    }
    assert(run({0xeb,4,I,1,I,1, 0x97,5,I,1}));
    assert(!run({0x56,8,I,1,I,0, 0xeb,4,I,1,I,1, 0x97,5,I,1}));
    run({0x56,8,I,1,I,1, 0x2a,8,I,0,I,0});
    pc_actions crouch{};
    crouch.duck=1;
    pc_walk_move(&view,&crouch,0,0,1.f/60);
    assert(!player::isCrouching());
    run({0x2a,8,I,0,I,1});
    assert(!run({0x29,10,I,0}));
    assert(!run({0x65,9,I,1}));
    run({0x66,9,I,1,G,80,0});
    assert(!vm.globalInt(80));
    if (getenv("PC_TEST_DEATH")) {
        run({0x23,2,I,1,I,0});
        assert(run({0x17,1,I,0}) && run({0x18,1,I,1}));
        run({0x23,2,I,1,I,100});
        assert(!run({0x17,1,I,0}) && !run({0x18,1,I,1}));
        run({0x6e,1,F,0,0,128,63,F,0,0,0,64,F,0,0,64,64,F,0,0,180,66});
        scm::RestartPoint point;
        assert(vm.restarts().choose(false,0,0,0,3,point));
        assert(point.x==1 && point.y==2 && point.z==3 && fabsf(point.heading-1.5707963f)<.001f);
        assert(!vm.restarts().overrideNext);
        puts("SCM 0223 0117 0118 016E OK");
        return;
    }
    if (getenv("PC_TEST_CAMERA")) {
        auto& car=cars[0];
        car.heading=0;
        auto shot=[&]() {
            mp_camera saved;
            assert(mp_fixed_view(&view,&saved));
            mp_camera camera{view.x,view.y,view.z,view.yaw,view.pitch};
            mp_restore_view(&view,&saved);
            return camera;
        };
        run({0xb4,1,I,0,I,0, 0x58,1,I,1,I,3,I,2});
        assert(!pc_scm::controlEnabled());
        auto first=shot();
        assert(fabsf(first.y-car.y+7)<.01f);
        car.x+=1;
        assert(fabsf(shot().x-first.x-1)<.01f);
        // 015F stages a fixed eye at (1,2,3) for mode 15.
        run({0x5f,1,F,0,0,0x80,0x3f,F,0,0,0,0x40,F,0,0,0x40,0x40,I,0,I,0,I,0,
             0x58,1,I,1,I,15,I,2});
        auto fixed=shot();
        assert(fixed.x==1 && fixed.y==2 && fixed.z==3);
        run({0x59,1,I,1,I,4,I,2});
        assert(fabsf(shot().z-p.z-1.8f)<.01f);
        run({0x5a,1});
        assert(fabsf(shot().z-p.z-1.8f)<.01f);
        for (int i=0;i<6;i++) vm.update(100);
        mp_camera saved;
        assert(!mp_fixed_view(&view,&saved));
        run({0x58,1,I,1,I,3,I,2,0xeb,2,0xb4,1,I,0,I,1});
        assert(pc_scm::controlEnabled() && !mp_fixed_view(&view,&saved));
        run({0x25,10,F,0,0,0x80,0xbe,F,0,0,0,0});
        assert(fabsf(view.pitch-.25f)<.001f && fabsf(view.yaw+1.5707963f)<.001f);
        // Sample the same projection as both renderers, including roll and
        // shake. The unmodified camera must remain available to gameplay.
        auto lens=[&](bool active=true) {
            mp_camera original;
            mp_lens result{};
            assert(!!mp_render_view(&view,&original,&result)==active);
            if (active) mp_restore_view(&view,&original);
            return result;
        };
        auto near=[](float a,float b) { return fabsf(a-b)<.0001f; };
        vm.setGlobalFloat(32,1); vm.setGlobalFloat(36,5);
        vm.setGlobalFloat(40,60); vm.setGlobalFloat(44,120);
        run({0x5f,1,I,0,I,0,I,0,G,32,0,I,0,I,0,
             0x60,1,I,0,G,36,0,I,0,I,2});
        assert(near(lens().roll,45) && near(lens().halfHeight,.7f));
        run({0x36,9,I,0,I,0,I,0,G,36,0,I,0,I,0,I,100,I,0,
             0x20,9,I,0,G,36,0,I,0,G,36,0,G,36,0,I,0,I,100,I,1,
             0x22,9,G,40,0,G,44,0,I,100,I,0,
             0x2f,9,I,1,0x30,9,I,1,0x31,9,I,1});
        assert(run({0x33,9}) && run({0x34,9}));
        vm.update(25);
        assert(near(shot().x,1.25f));
        run({0x8d,6,G,48,0,G,52,0,G,56,0,0x8e,6,G,60,0,G,64,0,G,68,0,1,8,G,72,0});
        assert(near(vm.globalFloat(48),1.25f) && near(vm.globalFloat(60),.78125f));
        assert(near(vm.globalFloat(64),5) && near(vm.globalFloat(72),75));
        assert(near(lens().yaw,atan2f(.78125f-1.25f,5)));
        assert(near(lens().halfHeight,.75f*tanf(75*.00872664626f)));
        vm.update(75);
        assert(!run({0x33,9}) && !run({0x34,9}));
        vm.update(16);
        assert(near(shot().x,5) && near(lens().yaw,0) && near(lens().halfHeight,1.2990381f));
        for (uint8_t pattern=0;pattern<4;pattern++) {
            run({0x9c,9,I,pattern,G,44,0,G,32,0});
            vm.update(30);
            float yaw=0,pitch=0,roll=45;
            scm::cameraShake(pattern,30,120,1,yaw,pitch,roll);
            auto shaken=lens();
            assert(near(shaken.yaw,yaw) && near(shaken.pitch,pitch) && near(shaken.roll,roll));
            assert(near(lens().yaw,yaw) && near(shot().yaw,0));
            vm.update(90);
            assert(near(lens().yaw,0) && near(lens().roll,45));
        }
        run({0x25,9});
        assert(near(shot().x,0) && near(lens().halfHeight,.7f));
        run({0xeb,2});
        assert(!lens(false).halfHeight);
        run({0x22,9,G,40,0,G,44,0,I,0,I,0});
        assert(near(lens().halfHeight,1.2990381f));
        vm.update(1);
        assert(!lens(false).halfHeight);
        run({0x34,8,G,32,0,I,0});
        assert(near(lens(false).yaw,view.yaw+.35f));
        for (int i=0;i<3;i++) vm.update(100);
        assert(near(lens(false).yaw,view.yaw));
        pc_visibility::View bounds{};
        bounds.begin(0,0,0,0,0,.5f,2,100,false,90);
        assert(bounds.distanceSquared(0,10,8,0)>0 && bounds.distanceSquared(8,10,0,0)<0);
        puts("SCM fixed camera, motion, tracking, FOV, persistence, shake and roll OK");
        puts("SCM 0158 0159 015A 02EB 01B4 0A25 OK");
        return;
    }
    if (getenv("PC_TEST_WRECK")) {
        auto& c=cars[0];
        assert(c.exists && run({0x85,1,I,1,I,50}) && !run({0x19,1,I,1}));
        run({0x0b,2,I,1,0x27,2,I,1,G,32,0});
        assert(!vm.globalInt(32) && c.wreckTicks && run({0x19,1,I,1}) && !run({0x85,1,I,1,I,0}));
        stepDamage();
        unsigned remaining=c.wreckTicks;
        run({0x0b,2,I,1});
        assert(c.wreckTicks==remaining);
        run({0x24,2,I,1,S,0xe8,3});
        assert(c.health==1000 && !c.wreckTicks && !run({0x19,1,I,1}));
        puts("SCM 0119 0185 020B 0224 0227 wreck and repair OK");
        return;
    }
    if (getenv("PC_TEST_TUNING")) {
        run({6,5,S,0xec,1,I,1,I,3,0xa5,0,S,0xec,1,I,0,I,0,I,0,G,32,0});
        int h=vm.globalInt(32);
        assert(h>0 && h<=Capacity && cars[h-1].extras==0x8a && !vm.extras().model);
        run({0xa6,0,G,32,0});
        assert(!cars[h-1].exists);
        int models[Capacity]={560};
        for (int i=0;i<160 && !onlineType(560);i++) streamOnline(view.world,models,0);
        auto& c=current();
        c.type=onlineType(560);
        assert(modelFor(c.type).ide.id==560);
        c.occupied=true;
        // Request and poll spoiler 1138, then install it through the VM.
        run({0xe9,6,S,0x72,4});
        streamTuning(view.world); // 06E9 alone queues the mesh, 06EA only observes.
        assert(run({0xea,6,S,0x72,4}));
        run({0xe5,6,I,1,I,2,G,32,0,0xe6,6,S,0x72,4,G,36,0,0xe7,6,I,1,S,0x72,4,G,40,0});
        assert(vm.globalInt(32)>=1000 && vm.globalInt(36)==2 && vm.globalInt(40)>0 && c.mods.fitted[2]==139);
        run({0xeb,6,S,0x72,4});
        assert(!run({0xea,6,S,0x72,4}));
        run({0xec,6,I,1,G,32,0,0xed,6,I,1,I,0,0x29,2,I,1,I,3,I,6});
        assert(vm.globalInt(32)>=2 && c.primaryColor==3 && c.secondaryColor==6);
        streamTuning(view.world);
        run({0x88,9,I,1,G,32,0,0x6b,9,0xe8,6,I,1,S,0x72,4,0xed,6,I,1,I,255,0x29,2,I,1,I,1,I,1});
        assert(!vm.globalInt(32) && !c.mods.fitted[2] && c.paintjob==-1);
        run({0x6c,9});
        assert(c.mods.fitted[2]==139 && c.paintjob==0 && c.primaryColor==3 && c.secondaryColor==6);
        run({0xe7,6,I,1,S,0xf2,3,G,32,0,0xe7,6,I,1,S,0x3f,4,G,36,0});
        assert(c.mods.boostTicks==600 && c.mods.hydraulics());
        pc_actions idle{};
        auto step=[&](unsigned keys) { pc_play_move(&view,&idle,keys,0,0,1.f/60); };
        for (int i=0;i<25;i++) step(0);
        const float base=c.z;
        for (int i=0;i<45;i++) step(SA_INPUT_HORN);
        assert(c.mods.lift[0]==240 && c.z>base+.08f);
        step(0);
        for (int i=0;i<25;i++) step(SA_INPUT_HORN);
        assert(c.mods.lift[0]==0);
        step(SA_INPUT_UP|SA_INPUT_PRIMARY);
        assert(c.boosting && c.mods.boostTicks==599);
        step(SA_INPUT_UP);
        assert(!c.boosting && c.mods.boostTicks==599);
        puts("SCM tuning, paint snapshots, nitrous and hydraulic suspension OK");
        return;
    }
    if (getenv("PC_TEST_SURF")) {
        auto& car=cars[0];
        assert(car.exists);
        car.pitch=.24f; car.roll=-.18f; car.heading=1.57f;
        float offset[3],rx,ry,rz;
        deckOffset(1,offset,car.x+.5f,car.y+1,car.z+2);
        deckPoint(car,offset,rx,ry,rz);
        assert(fabsf(rx-car.x-.5f)<.001f && fabsf(ry-car.y-1)<.001f && fabsf(rz-car.z-2)<.001f);
        car.pitch=car.roll=car.heading=0;
        const auto& model=modelFor(car.type);
        pc_walk_resume(car.x,car.y,car.z+model.roofZ+.4f);
        auto frame=[&](pc_actions a) { pc_walk_move(&view,&a,0,0,1.f/60); };
        for (int i=0;i<60 && !surfCar();i++) frame({});
        assert(surfCar()==1 && !run({0x32,10,I,1}));
        float old=p.x;
        car.x+=.35f;
        frame({});
        assert(fabsf(p.x-old-.35f)<.005f && surfCar()==1);
        pc_actions hop{}; hop.jump=1;
        frame(hop);
        assert(!surfCar());
        pc_walk_resume(car.x,car.y-3.2f,12.34f);
        for (int i=0;i<30;i++) frame({});
        hop.world_y=1;
        frame(hop);
        hop.jump=0;
        for (int i=0;i<42 && !surfCar();i++) frame(hop);
        assert(surfCar()==1);
        auto& inv=*pc_weapons::inventory(1);
        inv.give(24,37);
        pc_weapons::changed(1,24,true);
        for (int op:{0x0464,0x06a7}) {
            car.heading=0;
            if (op==0x0464)
                run({0x64,4,I,1,I,1,F,0,0,0,0x3f,F,0,0,0,0,F,0,0,0x80,0x3f,I,0,F,0,0,0,0,I,22});
            else {
                int ids[pc_car::Capacity]={522};
                for (int i=0;i<60 && !onlineType(522);i++) streamOnline(view.world,ids,0);
                car.type=onlineType(522);
                assert(modelFor(car.type).bike());
                run({0xa7,6,I,1,I,1,F,0,0,0,0x3f,F,0,0,0,0,F,0,0,0x80,0x3f,I,0,F,0,0,0,0,F,0,0,0x70,0x41,I,22});
            }
            assert(pc_scm::mountedCar()==1 && inv.selected==22 && inv.ammo(22)==30000);
            pc_weapon_cycle(1);
            assert(p.weaponType==22);
            assert(run({0x33,10,I,1,G,80,0,0x32,10,I,1}) && vm.globalInt(80)==1);
            assert(fabsf(p.x-car.x-.5f)<.01f);
            // 0887 facing forward, +/-30 degrees. Clamp a 90 degree aim.
            assert(run({0x87,8,I,1,I,0,F,0,0,0xf0,0x41,0x32,10,I,1}));
            view.yaw=-1.5707963f;
            view.pitch=.7f;
            pc_actions shot{};
            shot.free_aim=shot.aim=shot.attack=1;
            frame(shot);
            assert(fabsf(view.yaw+.5235988f)<.001f);
            assert(fabsf(view.pitch-(op==0x06a7 ? .2617994f : .7f))<.001f);
            assert(p.fired && inv.ammo(22)==29999);
            car.heading=1.5707963f;
            vm.update(16);
            assert(fabsf(p.y-car.y-.5f)<.01f);
            assert(!run({0x65,4,I,1,0x33,10,I,1,G,80,0,0x32,10,I,1}));
            assert(!vm.globalInt(80) && !pc_scm::mountedCar());
            assert(inv.selected==24 && inv.ammo(24)==37 && !inv.has(22));
        }
        while (!pc_peds_step(&view)) {}
        pc_ped::tick(false);
        auto* npc=pc_ped::scriptActor(2);
        assert(npc);
        npc->weapons.give(24,15);
        run({0xa7,6,I,2,I,1,F,0,0,0,0,F,0,0,0,0,F,0,0,0x80,0x3f,I,0,F,0,0,0,0,F,0,0,0x70,0x41,I,22});
        assert(pc_scm::mountedCar(2)==1 && npc->weapons.selected==22);
        pc_ped::tick(false);
        assert(fabsf(npc->z-car.z-1)<.01f && !npc->speed);
        run({0x65,4,I,2});
        assert(!pc_scm::mountedCar(2) && npc->weapons.selected==24 && npc->weapons.ammo(24)==15);
        puts("Free deck travel, jump and SCM 0464/06A7/0887/0465/0A32/0A33 OK");
        return;
    }
    if (getenv("PC_TEST_WATER_RULES")) {
        pc_walk_resume(2504.6484f,-1646.25f,12.6015f);
        player::g.heading=.78539816f;
        col::resetScene();
        for (int i=0;i<100;i++) {
            col::update(p.x,p.y,p.z);
            if (!col::nearPending()) break;
        }
        assert(run({0x8f,7,I,1,I,1,0x29,10,I,0}));
        pc_actions idle{};
        for (int i=0;i<112;i++) pc_walk_move(&view,&idle,0,0,1.f/60);
        assert(!run({0x29,10,I,0}) && fabsf(p.z-14.2134f)<.1f);
        puts("SCM climb task and status OK");
        auto drop=[&](float height,bool proof) {
            pc_walk_resume(2495,-1664,12.34f+height);
            col::resetScene();
            for (int i=0;i<100;i++) {
                col::update(p.x,p.y,p.z);
                if (!col::nearPending()) break;
            }
            run({0xab,2,I,1,I,0,I,0,I,0,I,uint8_t(proof),I,0});
            p.health=100;
            pc_scm::setPlayerArmour(35);
            bool fall=false,down=false,rise=false,collapse=false;
            for (int i=0;i<440;i++) {
                pc_walk_move(&view,&idle,0,0,1.f/60);
                if (i==20) assert(run({0x18,8,I,1}) && !run({0xad,4,I,1}));
                const int motion=pc_actor_motion();
                fall|=motion==PC_FALL;
                down|=motion==PC_KNOCKDOWN;
                rise|=motion==PC_GETUP;
                collapse|=motion==PC_COLLAPSE;
            }
            fprintf(stderr,"Drop %.1f hp %.1f fall %d collapse %d down %d rise %d\n",height,p.health,fall,collapse,down,rise);
            assert(!run({0x18,8,I,1}) && !player::isDown() && p.armour==35);
            assert(fall && (height>10 ? down && rise : collapse));
            assert(proof ? p.health==100 : p.health<100);
            assert(run({0x1d,3,I,1,I,54})==!proof);
        };
        drop(6,true);
        drop(6,false);
        drop(13,false);
        pc_scm::setPlayerArmour(0);
        p.health=100;
        puts("Fall, collision proof, armour bypass, damage cause and recovery OK");
        pc_walk_resume(780,-2220,0);
        col::resetScene();
        pc_actions swim{};
        auto step=[&](int count) { while (count--) pc_walk_move(&view,&swim,0,0,1.f/60); };
        step(90);
        assert(run({0xad,4,I,1}) && run({0x65,9,I,1}));
        vm.setGlobalFloat(80,.5f);
        run({0x28,10,I,1,G,80,0});
        swim.world_y=1;
        step(12);
        run({0x66,9,I,1,G,84,0});
        assert(vm.globalInt(84)==1 && fabsf(p.speed-1.4f)<.05f);
        swim.attack=1;
        step(1);
        swim={};
        step(75);
        run({0x66,9,I,1,G,84,0,0xd8,4,I,1,I,0});
        assert(vm.globalInt(84)==4);
        p.breath=0;
        float hp=p.health;
        step(12);
        assert(p.health==hp);
        run({0xd8,4,I,1,I,1});
        step(12);
        assert(p.health<hp);
        puts("SCM water, dive, swim speed and drowning rules OK");
        return;
    }
    run({0x1a,8,I,1,I,2});
    assert(pc_weapons::twin(22) && !pc_weapons::twin(24));
    run({0x1a,8,I,1,I,1});
    assert(!pc_weapons::twin(22));
    // Verify real weapon commands on the same host used by pickup events.
    assert(run({0xb2,1,I,1,I,22,I,40, 0xb9,1,I,1,I,0, 0x91,4,I,1,I,22}));
    assert(!p.weaponType);
    assert(run({0xb9,1,I,1,I,22, 0x14,1,I,1,I,22,I,5, 0x70,4,I,1,G,80,0,
                0x1a,4,I,1,I,22,G,84,0, 0xd8,2,I,1,I,22}));
    assert(vm.globalInt(80)==22 && vm.globalInt(84)==45 && p.weapon.clip==17);
    run({0x7b,1,I,1,I,22,I,9, 0xb8,4,I,1,I,2,G,80,0,G,84,0,G,88,0});
    assert(vm.globalInt(80)==22 && vm.globalInt(84)==9 && vm.globalInt(88)==346 && p.weapon.clip==9);
    assert(!run({0x55,5,I,1,I,22, 0x91,4,I,1,I,22}));
    run({0x63,5,I,0,I,35, 0x31,3,I,0,I,1});
    assert(p.weaponType==28 && p.weapon.total==35 && vm.rules().playerCombat.fastReload);
    run({0x31,3,I,0,I,0, 0x8f,4,I,1});
    assert(!p.weaponType && !p.weapon.total && !vm.rules().playerCombat.fastReload);
    pc_weapon_toggle();
    assert(run({0x91,4,I,1,I,24}));
    run({0x7b,1,I,1,I,24,I,3, 0xb9,1,I,1,I,24});
    assert(p.weapon.clip==3 && p.weapon.total==3);
    run({0xb9,1,I,1,I,22, 0x1a,4,I,1,I,24,G,84,0});
    assert(p.weapon.total==500 && vm.globalInt(84)==3);
    assert(!run({0x55,5,I,1,I,24, 0x91,4,I,1,I,24}));
    assert(!run({0x8f,4,I,1, 0x91,4,I,1,I,31}));
    pc_weapon_cycle(1);
    assert(!p.weaponType);
    pc_weapon_toggle();
    p.fired=true;
    assert(run({0xe0,2,I,1}));
    vm.setGlobalFloat(80,p.x-1); vm.setGlobalFloat(84,p.y-1);
    vm.setGlobalFloat(88,p.x+1); vm.setGlobalFloat(92,p.y+1);
    assert(run({0xd6,2,I,1,G,80,0,G,84,0,G,88,0,G,92,0,I,0}));
    p.fired=false;
    assert(!run({0xe0,2,I,1}));
    // Round trip SCM character transforms on the actual desktop host.
    const auto originalPlayer=p;
    vm.setGlobalFloat(80,p.x+2);
    vm.setGlobalFloat(84,p.y-1);
    vm.setGlobalFloat(88,p.z);
    vm.setGlobalFloat(92,-90);
    for (int op:{0x00a1,0x0972,0x08c7,0x09bc}) {
        run({uint8_t(op),uint8_t(op>>8),I,1,G,80,0,G,84,0,G,88,0,
             0x73,1,I,1,G,92,0,0xa0,0,I,1,G,100,0,G,104,0,G,108,0,0x72,1,I,1,G,112,0});
        float lift=(op==0x0972 || op==0x09bc) ? .9f : 0.f;
        assert(vm.globalFloat(100)==vm.globalFloat(80) && vm.globalFloat(104)==vm.globalFloat(84));
        assert(fabsf(vm.globalFloat(108)+lift-vm.globalFloat(88))<.001f);
        assert(fabsf(vm.globalFloat(112)-270)<.001f);
    }
    pc_walk_restart(&view,originalPlayer.x,originalPlayer.y,originalPlayer.z,originalPlayer.heading);
    if (getenv("PC_TEST_PARTS")) {
        auto& car=current();
        assert(car.exists && !car.damaged && !car.burst);
        view.x=car.x-5; view.y=car.y-5; view.z=car.z+1.8f;
        view.yaw=.78539816f; view.pitch=.23f;
        capture("intact");
        run({0x0a,2,I,1,I,2,0xb3,9,I,1,G,92,0,0x97,3,I,1,I,1,0x19,9,I,1,I,1});
        assert(vm.globalInt(92)==2 && !car.access.canEnter(true) && car.signal() && car.headlights());
        run({0x7f,6,I,1,I,1,0x18,9,I,1,I,0});
        assert(!car.headlights() && !car.engineOn());
        run({0x7f,6,I,1,I,2,0x37,10,I,1});
        assert(!car.headlights());
        run({0x37,10,I,0});
        assert(car.headlights());
        run({0x7f,6,I,1,I,0,0x19,9,I,1,I,0,0x97,3,I,1,I,0,0x0a,2,I,1,I,1});
        assert(!car.signal() && !car.headlights() && car.access.canEnter(true));
        run({0x3f,5,I,1,I,0,0xfe,4,I,1,I,6});
        assert(!run({0x96,4,I,1,I,6}));
        run({0x3f,5,I,1,I,1,0xfe,4,I,1,I,4});
        assert(car.burst==5 && run({0x96,4,I,1,I,0}) && !run({0x96,4,I,1,I,1}));
        run({0x99,6,I,1,I,2});
        assert(car.burst==1);
        run({0x52,8,I,1,I,0,0x3c,7,I,1,I,2,0x97,6,I,1,I,5,I,1});
        assert(!run({0xc9,3,I,1}));
        run({0x52,8,I,1,I,1,0x3c,7,I,1,I,2,0x30,7,I,1,I,5});
        assert(run({0xbb,9,I,1,I,2}) && car.damaged==(LeftFront|Front));
        run({0xe1,4,I,1,0x57,6,I,1,I,0,0xa6,8,I,1,I,2,F,0,0,0,0x3f,0x5f,9,I,1,I,2,G,92,0});
        assert(vm.globalInt(92)==0x3f000000 && run({0xa7,8,I,1,I,1}));
        capture("hinges");
        run({8,5,I,1,0x89,6,I,1,I,2,I,1,0x97,6,I,1,I,5,I,1});
        assert(car.missing==(Front|LeftFront) && !car.doors[1] && run({0xa7,8,I,1,I,2}));
        for (int i=0;i<18;i++) stepDamage();
        capture("debris");
        run({0x8a,6,I,1,I,2,0x98,6,I,1,I,5});
        assert(!car.missing && !car.damaged && car.health==1000 && car.burst==1);
        run({0x5e,9,I,1,I,3,I,3,F,0,0,0,0x3f});
        assert(car.doors[3]==.5f && (car.freeDoors&8) && (car.damaged&RightFront));
        run({0x24,2,I,1,S,250,0});
        assert(!run({0x95,4,I,1}));
        run({0x24,2,I,1,S,249,0});
        assert(run({0x95,4,I,1}));
        for (int i=0;i<299;i++) stepDamage();
        assert(car.health==249);
        capture("burning");
        stepDamage();
        assert(!car.health && run({0x95,4,I,1}));
        for (int i=0;i<1200;i++) stepDamage();
        assert(!run({0x95,4,I,1}));
        run({0x30,10,I,1});
        assert(car.health==1000 && !car.burst && !car.freeDoors && !car.damaged && !car.doors[3]);
        capture("fixed");
        pc_vehicle_close(&view);
        puts("SCM tyres, panel and door damage, removal, hinges, fire and repairs OK");
        return;
    }
    // Real SCM toggles must affect both participants, not just the driver.
    {
        auto& a=current();
        auto& b=cars[1];
        const auto start=a,saved=b;
        auto collide=[&](bool heavy) {
            a=start; b=start; b.x-=5;
            a.speed=18;
            run({0xec,1,I,1,I,uint8_t(heavy),0xa3,6,I,1,G,100,0});
            assert(vm.globalFloat(100)==modelFor(a.type).handling.mass);
            assert(contact(a,a));
            const float factor=heavy ? 2 : 1;
            assert(fabsf(factor*a.speed+b.speed-factor*18)<.001f);
            assert(a.dent(Front)>0 && b.dent(Rear)>0);
            return b.speed;
        };
        const float normal=collide(false),heavy=collide(true);
        fprintf(stderr,"18 m/s rear-end: target %.3f normal %.3f heavy\n",normal,heavy);
        assert(heavy>normal+1);
        run({0x98,6,I,1,I,5});
        assert(!a.dent(Front) && !(a.damaged&Front));
        run({0x30,10,I,2});
        assert(!b.dent(Rear) && !b.damaged);
        a=start; b=start; b.x-=5; a.speed=12;
        run({0x9a,9,I,2,I,0});
        assert(!overlaps(a,a) && !contact(a,a) && b.health==1000);
        run({0x9a,9,I,2,I,1,0x9a,9,I,1,I,0});
        assert(!contact(a,a) && !a.contacts);
        a.vertical=3;
        freeMotion(a);
        assert(fabsf(a.x-start.x+.2f)<.001f && fabsf(a.z-start.z-.05f)<.001f);
        run({0x9a,9,I,1,I,1});
        run({0x4f,5,I,2});
        assert(!run({0x1d,5,I,2,I,1}));
        assert(contact(a,a) && b.health<1000);
        assert(run({0x1d,5,I,2,I,1}));
        assert(!contact(a,a));
        a=start; b=saved;
    }
    {
        auto& car=current();
        const auto saved=car;
        car.roll=3.14159265f;
        assert(run({0xf4,1,I,1}));
        run({0x90,1,I,1});
        vm.update(2000);
        assert(!run({0x8f,1,I,1}));
        vm.update(1);
        assert(run({0x8f,1,I,1}));
        car.roll=0;
        vm.update(1);
        assert(!run({0xf4,1,I,1}) && !run({0x8f,1,I,1}));
        car.roll=3.14159265f;
        run({0x91,1,I,1,0xed,3,I,1,I,1});
        vm.update(2100);
        assert(!run({0x8f,1,I,1}));
        for (int i=0;i<60;i++) stepDamage();
        assert(car.health==saved.health);
        run({0xed,3,I,1,I,0});
        for (int i=0;i<60;i++) stepDamage();
        assert(car.health==saved.health-200);
        car.occupied=true;
        for (int i=0;i<60;i++) stepDamage();
        assert(car.health==saved.health-200);
        car=saved;
    }
    // 07D5 works in world coordinates even on a rotated, moving car.
    {
        auto& car=current();
        const auto saved=car;
        const auto& m=modelFor(car.type).handling;
        car.heading=1.57079633f;
        car.speed=3; car.lateral=car.vertical=car.pitchRate=car.rollRate=car.yawRate=0;
        car.coast=0;
        auto force=[&](float y,float z,float xOffset) {
            vm.setGlobalFloat(80,y); vm.setGlobalFloat(84,z); vm.setGlobalFloat(88,xOffset);
            run({0xd5,7,I,1,F,0,0,0,0,G,80,0,G,84,0,G,88,0,F,0,0,0,0,F,0,0,0,0,
                 0xa2,6,I,1,G,100,0,G,104,0,G,108,0});
        };
        force(m.mass*.1f,0,0);
        assert(fabsf(vm.globalFloat(100)+3)<.001f && fabsf(vm.globalFloat(104)-5)<.001f);
        assert(!car.yawRate && car.coast);
        force(m.mass*.02f,m.mass*.02f,1);
        assert(fabsf(car.yawRate-m.mass/m.turn_mass)<.001f);
        assert(fabsf(car.pitchRate+m.mass/m.turn_mass)<.001f && fabsf(vm.globalFloat(108)-1)<.001f);
        force(m.mass*20,0,100);
        assert(fabsf(vm.globalFloat(104)-106)<.001f && car.yawRate==25);
        car=saved;
    }
    // Position, heading, scalar speed and the world-space velocity vector.
    const auto original=current();
    vm.setGlobalFloat(80,original.x+1);
    vm.setGlobalFloat(84,original.y-2);
    vm.setGlobalFloat(88,original.z+.5f);
    vm.setGlobalFloat(92,-90);
    run({0xab,0,I,1,G,80,0,G,84,0,G,88,0,0xaa,0,I,1,G,100,0,G,104,0,G,108,0,
         0x75,1,I,1,G,92,0,0x74,1,I,1,G,112,0});
    for (int i:{80,84,88}) assert(vm.globalFloat(i)==vm.globalFloat(i+20));
    assert(fabsf(vm.globalFloat(112)-270)<.001f);
    current().speed=12; current().lateral=5;
    auto velocity=[&]() {
        run({0xe3,2,I,1,G,100,0,0xa2,6,I,1,G,104,0,G,108,0,G,112,0});
        assert(vm.globalFloat(112)==0);
    };
    velocity();
    assert(fabsf(vm.globalFloat(100)-13)<.001f && fabsf(vm.globalFloat(108)+5)<.001f);
    vm.setGlobalFloat(92,-18);
    run({0xba,4,I,1,G,92,0});
    velocity();
    assert(vm.globalFloat(100)==18 && fabsf(vm.globalFloat(104)+18)<.001f && fabsf(vm.globalFloat(108))<.001f);
    vm.setGlobalFloat(92,0);
    run({0x75,1,I,1,G,92,0});
    velocity();
    assert(fabsf(current().heading)<.001f && fabsf(vm.globalFloat(104)+18)<.001f &&
           fabsf(vm.globalFloat(108))<.001f);
    current()=original;
    auto move=[](pc_actions input) {
        pc_play_move(&view,&input,SA_INPUT_UP,0,0,1.f/60);
    };
    view.clock={23,58,31,12,7,123};
    view.clock_fraction=.5f;
    run({0x53,2,0x8e,8,0xc0,0,I,8,I,30});
    assert(view.clock.day==1 && view.clock.month==1 && view.clock.weekday==1 && view.clock.hour==8);
    run({0x54,2});
    assert(view.clock.day==31 && view.clock.month==12 && view.clock.weekday==7 &&
           view.clock.hour==23 && view.clock.minute==58 && view.clock_fraction==.5f);
    // GET_TIME_OF_DAY and GET_MINUTES_TO_TIME_OF_DAY across midnight.
    run({0xbf,0,G,100,0,G,104,0,0xc1,0,I,0,I,3,G,108,0});
    assert(vm.globalInt(100)==23 && vm.globalInt(104)==58 && vm.globalInt(108)==5);
    run({0xb6,1,I,8});
    assert(weather::g.oldType==8 && weather::g.newType==8);
    run({0xb5,1,I,4});
    assert(weather::g.forcedType==4 && weather::g.newType==8);
    pc_environment env;
    pc_environment_update(&view.clock,.5f,p.x,p.y,p.z,view.view_range,&env);
    run({0xc0,0,I,0,I,0});
    pc_environment_update(&view.clock,0,p.x,p.y,p.z,view.view_range,&env);
    assert(weather::g.oldType==8 && weather::g.newType==4);
    run({0x54,2,0xb7,1});
    assert(weather::g.forcedType==weather::UNDEFINED);
    run({0xb6,1,I,19,0x15,9});
    assert(weather::g.forcedType==weather::UNDEFINED && weather::g.region==weather::findRegion(p.x,p.y));

    auto skyColour=[&]() {
        pc_environment_update(&view.clock,0,p.x,p.y,p.z,view.view_range,&env);
        return (env.top[0]<<16)|(env.top[1]<<8)|env.top[2];
    };
    int ordinary=skyColour();
    run({0xf9,4,I,0,I,0});
    assert(skyColour()!=ordinary);
    run({0xfa,4,I,1});
    vm.update(500);
    assert(pc_scm::rules().presentation.extraColour.weight==500);
    vm.update(500);
    assert(skyColour()==ordinary);
    run({0xeb,1,F,0,0,0,0,0xde,3,F,0,0,0,0});
    int result;
    do result=pc_peds_step(&view); while (!result);
    assert(result==1);
    for (int i=0;i<45;i++) { trafficStep(false); pc_ped::tick(false); }
    assert(!pc_ped::lookup(2));
    for (const auto& c:cars) assert(!c.traffic);
    // Ganton is a type 7 zone in the original MAIN initialization.
    run({0xd3,8,G,100,0,0x42,8,I,0,G,104,0});
    assert(vm.globalInt(100)==7 && vm.globalInt(104)==1);
    run({0x6d,7,9,'G','A','N','1',0,0,0,0,I,1,G,108,0,0xe2,8,G,112,0});
    assert(vm.globalInt(108)==25 && vm.globalInt(112)>0 && vm.globalInt(112)<100);
    run({0x6c,7,9,'G','A','N','1',0,0,0,0,I,0,I,40,0x6d,7,9,'G','A','N','1',0,0,0,0,I,0,G,108,0});
    assert(vm.globalInt(108)==40 && !pc_pop::currentZone()->grove());
    run({0xea,8,I,0});
    assert(!vm.rules().war.random);
    run({0xea,8,I,1,0x83,9,I,1});
    assert(vm.rules().war.gangsOnly());
    run({0x83,9,I,0});
    assert(run({0x83,5,I,0,9,'G','A','N',0,0,0,0,0}));
    run({0x67,7,9,'G','A','N','1',0,0,0,0,I,0,0xd3,8,G,100,0});
    assert(vm.globalInt(100)==0 && pc_pop::typeAt(2480,-1800)==7);
    run({0xb7,9,9,'G','A','N','1',0,0,0,0,I,1});
    assert(pc_pop::noCops(p.x,p.y) && !pc_pop::noCops(2480,-1800));
    run({0xb7,9,9,'G','A','N','1',0,0,0,0,I,0});
    assert(!pc_pop::noCops(p.x,p.y));
    auto saved=view.clock;
    view.clock.weekday=4;
    run({0xc0,0,I,0,I,0});
    assert(pc_pop::current()->maxPeds==3);
    run({0xc0,0,I,12,I,0});
    assert(pc_pop::current()->maxPeds==20 && pc_pop::limit(false)==0);
    view.clock.weekday=7;
    assert(pc_pop::current()->maxPeds==10);
    run({0xca,8,0xd3,8,G,100,0});
    assert(vm.globalInt(100)==7 && pc_pop::currentZone()->grove());
    view.clock=saved;
    run({0x32,7,S,0xec,1,0x32,7,S,0xaa,1,0x32,7,S,0x91,1,0xeb,1,F,0,0,0x80,0x3f});
    for (int i=0;i<60;i++) trafficStep(false);
    for (const auto& c:cars) assert(!c.traffic);
    run({0x33,7,S,0xaa,1});
    for (int i=0;i<100;i++) trafficStep(false);
    int count=0;
    for (const auto& c:cars) if (c.traffic) {
        assert(modelFor(c.type).ide.id==426);
        ++count;
    }
    assert(count>0);
    run({0x34,7,0xde,3,F,0,0,0,0x3f});
    assert(!vm.rules().traffic.blocked(492) && vm.rules().pedLimit(7,15)==4);
    pc_peds_close(&view);
    p.wantedLevel=1;
    run({0xd0,6,I,0});
    assert(!pc_police::wanted());
    run({0xd0,6,I,1});
    assert(pc_police::wanted());
    p.wantedLevel=0;
    assert(!run({0x75,9,I,1}));
    current().type=pc_police::Cruiser;
    assert(run({0x75,9,I,1}));
    current().type=0;

    pc_actions input{};
    input.world_y=1; input.sprint=input.jump=input.interact=1;
    const float y=p.y,z=p.z;
    assert(!run({0xb4,1,I,0,I,0,0xe7,9,I,0}));
    for (int i=0;i<6;i++) move(input);
    assert(p.y==y && fabsf(p.z-z)<.02f && current().stage==Stage::Free);
    assert(run({0xb4,1,I,0,I,1,0xaf,6,I,0,I,1,0xcc,7,I,0,I,0,1,9,I,0,I,0,0xe7,9,I,0}));
    move(input);
    assert(p.y>y && p.speed<5 && fabsf(p.z-z)<.02f && current().stage==Stage::Free);
    run({0xaf,6,I,0,I,0,0xcc,7,I,0,I,1,1,9,I,0,I,1});
    input.jump=input.interact=0;
    move(input);
    assert(p.speed>7);

    run({0x5e,5,I,0,I,25,0x5f,5,I,0,I,50,0x45,9,I,0,G,92,0,
         0x51,8,I,1,I,75,I,1,0xdd,4,I,1,G,96,0});
    assert(p.health==125 && p.maxHealth==125 && p.maxArmour==150);
    assert(vm.globalInt(92)==150 && vm.globalInt(96)==75);
    run({0x5f,3,I,1,I,15,0x51,8,I,1,I,10,I,0});
    assert(p.armour==90 && p.health==115);
    while (!pc_hud_step(&view)) {}
    run({0x26,8,I,0,0xb9,9,I,0,0xba,9,I,0});
    assert(!vm.visibility().hud && !vm.visibility().cars && !vm.visibility().zones);
    run({0x26,8,I,1,0xba,9,I,1,0xe7,3,I,scm::HudVisibility::Armour});
    assert(vm.visibility().hidden()==scm::HudVisibility::Armour);
    vm.update(2000);
    assert(vm.visibility().hidden()==scm::HudVisibility::None);
    pc_hud_draw(&view,640,360,1.f);
    capture("rules-zone",true);
    auto armourPixel=[]() {
        unsigned char px[4];
        glReadPixels(535,284,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
        return px[0]>200 && px[1]>200 && px[2]>200;
    };
    assert(armourPixel());
    run({0x26,8,I,0});
    capture("rules-hidden",true);
    assert(!armourPixel());
    run({0x26,8,I,1});
    assert(p.zoneName && strcmp((const char*)p.zoneName,"MISSING"));
    current().occupied=true;
    run({0xb9,9,I,1});
    pc_hud_draw(&view,640,360,1.f);
    capture("rules-car",true);
    assert(p.vehicleName && !strcmp((const char*)p.vehicleName,"Greenwood"));
    run({0x51,8,I,1,I,100,I,1});
    assert(!p.armour && p.health==105);

    // Use separate live blips so changes to one cannot affect another.
    run({0x86,1,I,1,G,100,0,0x87,1,I,1,G,104,0});
    const auto& radar=pc_radar::traces();
    auto marker=[&](int offset) -> const scm::ScriptRadar::Marker& {
        int h=vm.globalInt(offset);
        assert(h>0 && h<=scm::ScriptRadar::Capacity);
        return radar.slots[h-1];
    };
    assert(marker(100).target==scm::ScriptRadar::Car && marker(104).target==scm::ScriptRadar::Char);
    run({0xe0,7,G,104,0,I,1});
    assert(marker(104).tint().g>marker(104).tint().r && !marker(100).friendly);
    run({0x65,1,G,104,0,I,2,0xe0,7,G,104,0,I,0,0x68,1,G,104,0,I,3});
    assert(marker(104).colour==2 && !marker(104).friendly && marker(104).radius==3);
    run({0x64,1,G,100,0,0x64,1,G,104,0});
    assert(!run({0x5c,7,G,104,0}));

    // Aim horizontally at an isolated red ring above the rooftops.
    view.yaw=view.pitch=0;
    view.x=p.x; view.y=p.y; view.z=p.z+100;
    vm.setGlobalFloat(100,view.x);
    vm.setGlobalFloat(104,view.y+5);
    vm.setGlobalFloat(108,view.z-.6f);
    run({0x8a,1,G,100,0,G,104,0,G,108,0,G,112,0,0x65,1,G,112,0,I,0});
    assert(run({0x5c,7,G,112,0}));
    for (uint8_t mode=0;mode<4;mode++) {
        run({0x8b,1,G,112,0,I,mode});
        assert(radar.visible(marker(112))==bool(mode&2));
        pc_world_draw(&view,640,360);
        unsigned char px[4];
        glReadPixels(320,180,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
        assert((px[0]>px[1]+50)==bool(mode&1));
        assert(glGetError()==GL_NO_ERROR);
    }
    run({0x64,1,G,112,0});
    assert(!run({0x5c,7,G,112,0}));
    current()=original;
    current().occupied=true;
    current().speed=5;
    run({0x21,2,I,0,I,1});
    pc_actions idle{};
    for (int i=0;i<60;i++) pc_play_move(&view,&idle,SA_INPUT_UP,0,0,1.f/60);
    assert(current().speed==0);
    run({0x21,2,I,0,I,0});
    assert(run({0xd0,9,I,1}) && !run({0xf3,1,I,1}));
    // 0423 belongs to the traffic controller. A player taking the wheel
    // keeps normal traction even if the scripted AI factor is zero.
    auto traction=[&](float factor) {
        vm.setGlobalFloat(100,factor);
        run({0x23,4,I,1,G,100,0});
        Car ai=current();
        ai.occupied=false;
        ai.traffic=true;
        ai.speed=10;
        ai.heading=0;
        return ai;
    };
    auto ice=traction(0),half=traction(.5f),normal=traction(1),high=traction(12);
    assert(high.aiTraction==8 && traction(-1).aiTraction==0);
    steerTraffic(ice,20,1,false);
    steerTraffic(half,20,1,false);
    steerTraffic(normal,20,1,false);
    assert(ice.speed==10 && !ice.heading);
    assert(fabsf((half.speed-10)*2-(normal.speed-10))<.00001f);
    assert(half.heading>0 && half.heading<normal.heading);
    steerTraffic(high,10,1,true);
    assert(fabsf(high.heading-2*10.f/60*.32f)<.00001f);
    half=traction(.5f);
    steerTraffic(half,0,-1,true);
    assert(fabsf(half.speed-9.91f)<.0001f && half.heading<0);
    traction(1);
    const auto parked=current();
    auto launch=[&](float factor) {
        current()=parked;
        traction(factor);
        for (int i=0;i<10;i++) pc_play_move(&view,&idle,SA_INPUT_UP,0,0,1.f/60);
        return current().speed;
    };
    float lowGrip=launch(0),fullGrip=launch(1);
    assert(lowGrip>0 && fabsf(lowGrip-fullGrip)<.0001f);
    auto driveFor=[&](unsigned held,int ticks) {
        for (int i=0;i<ticks;i++) pc_play_move(&view,&idle,held,0,0,1.f/60);
    };
    // Exercise the actual SCM host, including a restart attempt while broken.
    current()=parked;
    run({0x18,9,I,1,I,0});
    driveFor(SA_INPUT_UP,12);
    assert(!current().engineOn() && !current().power && fabsf(current().speed)<.01f);
    run({0x18,9,I,1,I,1});
    driveFor(SA_INPUT_UP,18);
    const float runningSpeed=current().speed;
    assert(current().engineOn() && runningSpeed>.5f);
    run({0x1d,8,I,1,I,1,0x18,9,I,1,I,1});
    driveFor(SA_INPUT_UP,3);
    assert(!current().engineOn() && current().speed>0 && current().speed<runningSpeed);
    run({0x1d,8,I,1,I,0});
    assert(current().engineOn());
    run({0x1d,8,I,1,I,1,0x30,10,I,1});
    assert(current().engineOn() && !current().mods.engineBroken);
    auto dragTrial=[&](float multiplier) {
        current()=parked;
        current().z+=6;
        current().speed=25;
        current().vertical=5;
        vm.setGlobalFloat(100,multiplier);
        run({0x8b,8,I,1,G,100,0});
        driveFor(0,12);
        return current();
    };
    auto freeFall=dragTrial(0),regular=dragTrial(1),strong=dragTrial(4);
    fprintf(stderr,"088B: zero %.5f normal %.5f strong %.5f m/s\n",
            freeFall.speed,regular.speed,strong.speed);
    assert(fabsf(freeFall.speed-25)<.001f && fabsf(freeFall.vertical-1)<.001f);
    assert(strong.speed<regular.speed && regular.speed<freeFall.speed);
    assert(strong.vertical<regular.vertical && regular.vertical<freeFall.vertical);
    current()=parked;
    // 09E9 is restricted to NPC cars. The charge survives a stop, an
    // engine cut and a gear change, and expires after 60 boosted ticks.
    run({0xe9,9,I,1});
    assert(!current().mods.boostTicks);
    current().occupied=false;
    current().traffic=true;
    current().speed=10;
    run({0xe9,9,I,1,0x18,9,I,1,I,0});
    steerTraffic(current(),30,0,false);
    assert(current().speed<10 && current().mods.boostTicks==60);
    run({0x18,9,I,1,I,1});
    steerTraffic(current(),0,0,false);
    assert(current().mods.boostTicks==60);
    const float start=current().speed;
    for (int i=0;i<60;i++) steerTraffic(current(),30,0,false);
    const float boosted=current().speed;
    assert(!current().mods.boostTicks && current().gear>=2);
    assert(fabsf(boosted-start-60*.09f)<.001f);
    steerTraffic(current(),30,0,false);
    assert(fabsf(current().speed-boosted-.045f)<.0001f);
    current()=parked;
    // 07EE should paint all grounded tyres without manufacturing slip.
    driveFor(0,60);
    assert(!tyres::volume() && !tyres::smokeCount());
    skid::clear();
    current().speed=8;
    driveFor(0,4);
    assert(!skid::active());
    run({0xee,7,I,1,I,1});
    assert(current().mods.forceSkids);
    driveFor(0,16);
    fprintf(stderr,"forced marks %d smoke %d gain %.5f speed %.3f sliding %d contacts %d\n",skid::active(),tyres::smokeCount(),tyres::volume(),current().speed,current().sliding,current().contacts);
    assert(skid::active()==4 && !tyres::smokeCount() && !tyres::volume());
    capture("forced-skids");
    assert(skid::drawnPolys()>=4);
    skid::clear();
    current().z+=4;
    float rate=current().wheelRate[0];
    driveFor(SA_INPUT_UP,5);
    assert(!current().contacts && !skid::active() && !tyres::volume());
    assert(current().wheelRate[0]<rate && current().wheelRate[0]>0);
    assert(current().wheelRate[2]>current().wheelRate[0]);
    run({0xee,7,I,1,I,0});
    assert(!current().mods.forceSkids);
    current()=parked;
    current().speed=14;
    driveFor(SA_INPUT_JUMP|SA_INPUT_LEFT,20);
    assert((current().locked&12)==12 && !current().wheelRate[2] && !current().wheelRate[3]);
    assert(skid::active()>=2 && tyres::volume()>.1f && tyres::smokeCount());
    capture("handbrake");
    current()=parked;
    driveFor(0,60);
    assert(!tyres::volume() && !tyres::smokeCount());
    driveFor(SA_INPUT_UP|SA_INPUT_DOWN,25);
    assert(tyres::volume()>.1f && tyres::smokeCount());
    capture("burnout");
    current()=parked;
    skid::clear();
    driveFor(0,60);
    current()=parked;
    // A short vertical drop must not transmit any engine force in flight.
    const float road=current().z;
    current().z+=.85f;
    pc_play_move(&view,&idle,SA_INPUT_UP,0,0,1.f/60);
    assert(current().speed==0 && current().vertical<0);
    assert(!run({0xd0,9,I,1}) && run({0xf3,1,I,1}));
    run({0xa2,6,I,1,G,100,0,G,104,0,G,108,0});
    assert(vm.globalFloat(108)<0);
    float low=current().z;
    for (int i=0;i<240;i++) {
        pc_play_move(&view,&idle,0,0,0,1.f/60);
        low=fminf(low,current().z);
        for (float t:current().travel)
            assert(t>=float(modelFor(0).handling.suspension[4]) && t<=float(modelFor(0).handling.suspension[3]));
    }
    assert(low<road-.03f && fabsf(current().z-road)<.02f && fabsf(current().vertical)<.01f);
    assert(run({0xd0,9,I,1}) && !run({0xf3,1,I,1}));
    assert(modelFor(0).body.count==19);
    // A longer jump must carry horizontal momentum beyond the spring probe.
    auto resetCar=[&](float height) {
        current()=original;
        current().occupied=true;
        current().z+=height;
    };
    auto tick=[&]() { pc_play_move(&view,&idle,0,0,0,1.f/60); };
    // Bottom out just one axle. The other end must keep descending.
    for (int axle:{0,2}) {
        resetCar(0);
        auto& car=current();
        const auto& m=modelFor(car.type);
        const auto& wheel=m.wheel[axle];
        const float radius=.5f*(axle ? m.ide.wheel_rear : m.ide.wheel_front);
        car.pitch=axle ? .23f : -.23f;
        car.roll=0;
        car.vertical=-6;
        car.z=original.z-m.rideHeight-wheel[1]*sinf(car.pitch)-
              (wheel[2]+m.handling.suspension[3]-radius+.025f)*cosf(car.pitch);
        tick();
        fprintf(stderr,"Landing axle %d: mask %u vz %.3f pitch rate %.3f roll rate %.3f\n",
                axle,unsigned(car.contacts),car.vertical,car.pitchRate,car.rollRate);
        assert(car.contacts==(axle ? 12 : 3));
        assert(car.vertical<-.5f && car.vertical>-6);
        assert((axle ? -1 : 1)*car.pitchRate>.5f);
        assert(fabsf(car.rollRate)<.2f);
        assert(!run({0xf3,1,I,1}));
        for (int i=0;i<180;i++) tick();
        assert(car.contacts==15 && fabsf(car.vertical)<.05f && fabsf(car.pitchRate)<.05f);
    }
    resetCar(6);
    current().speed=4;
    for (int i=0;i<30;i++) tick();
    assert(current().vertical< -9 && current().z>road+3 && run({0xf3,1,I,1}));
    for (int i=0;i<180;i++) tick();
    assert(current().x<original.x-3 && run({0xd0,9,I,1}) && !run({0xf3,1,I,1}));
    // Combined pitch and roll rotate about a fixed world axis in free
    // flight. With no horizontal impulse the centre of mass stays put.
    resetCar(6);
    current().rollRate=5;
    current().pitchRate=4;
    current().yawRate=2;
    auto centre=[](const Car& c,float& x,float& y) {
        const auto& com=modelFor(c.type).handling.com;
        float side=com[0]*cosf(c.roll)+com[2]*sinf(c.roll);
        float fwd=com[1]*cosf(c.pitch)+(com[0]*sinf(c.roll)-com[2]*cosf(c.roll))*sinf(c.pitch);
        x=c.x+side*cosf(c.heading)-fwd*sinf(c.heading);
        y=c.y+side*sinf(c.heading)+fwd*cosf(c.heading);
    };
    float x0,y0,x1,y1;
    centre(current(),x0,y0);
    for (int i=0;i<24;i++) tick();
    centre(current(),x1,y1);
    assert(hypotf(x1-x0,y1-y0)<.005f);
    assert(fabsf(hypotf(current().pitchRate,current().rollRate)-sqrtf(41)*powf(.99f,24))<.001f);
    // 02F8/02F9 return the horizontal components of the 3D forward axis.
    for (float pitch:{0.f,1.57079633f,3.14159265f}) {
        current().heading=.78539816f;
        current().pitch=pitch;
        run({0xf8,2,I,1,G,100,0,0xf9,2,I,1,G,104,0});
        assert(fabsf(vm.globalFloat(100)+.70710678f*cosf(pitch))<.0001f);
        assert(fabsf(vm.globalFloat(104)-.70710678f*cosf(pitch))<.0001f);
    }
    // Crossing vertical pitch must not reverse the camera or yaw axis.
    resetCar(6);
    current().pitch=1.54f;
    current().pitchRate=5;
    tick();
    assert(current().pitch>1.57f && fabsf(current().heading-original.heading)<.001f);
    // On its side the car must not receive drive torque from dangling wheels.
    resetCar(.5f);
    current().roll=1.45f;
    pc_play_move(&view,&idle,SA_INPUT_UP,0,0,1.f/60);
    assert(!current().contacts && fabsf(current().speed)<.001f);
    resetCar(6);
    current().rollRate=10.5f;
    bool inverted=false, upright=false;
    for (int i=0;i<60;i++) {
        tick();
        float up=cosf(current().roll)*cosf(current().pitch);
        if (up<-.95f) inverted=true;
        if (inverted && up>.95f) upright=true;
    }
    assert(inverted && upright);
    resetCar(1);
    current().roll=3.14159265f;
    for (int i=0;i<180;i++) tick();
    fprintf(stderr,"Roof %.3f roll %.3f vertical %.3f support %d wheels %d\n",
            current().z,current().roll,current().vertical,current().supported,current().contacts);
    assert(current().supported && cosf(current().roll)<-.8f && fabsf(current().z-road)<1);
    assert(!run({0xd0,9,I,1}) && !run({0xf3,1,I,1}));
    pc_actions getOut{};
    getOut.interact=1;
    pc_play_move(&view,&getOut,0,0,0,1.f/60);
    assert(!current().occupied && current().stage==Stage::Free && cosf(current().roll)<-.8f);
    Car traffic=original;
    traffic.traffic=true;
    Car turning=traffic;
    turning.speed=7;
    turning.heading+=.03f;
    assert(trafficSuspension(turning,traffic));
    assert(turning.rollRate>0 && turning.pitchRate>0 && turning.contacts==15);
    pc_hud_close();
    pc_vehicle_close(&view);
    puts("PC weather, clock, traffic, control, armour and HUD opcodes OK");
}

static void crowdRender() {
    // Keep outbound traffic local and independent of the user's server.
    int sink=socket(AF_INET,SOCK_DGRAM,0);
    sockaddr_in address{};
    address.sin_family=AF_INET;
    address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    socklen_t size=sizeof address;
    assert(sink>=0 && bind(sink,reinterpret_cast<sockaddr*>(&address),size)==0);
    assert(getsockname(sink,reinterpret_cast<sockaddr*>(&address),&size)==0);
    assert(mp::udp().open("127.0.0.1",ntohs(address.sin_port)));
    mp_open(nullptr);
    auto& g=const_cast<mp::Session&>(mp_game::radarSession());
    g.phase=mp::Phase::Playing;
    g.id=0;
    const float ground=player::g.z;
    g.spawn={player::g.x,player::g.y,ground+.9f,0};
    auto send=shortRpc(g);
    pc_actions input{};
    unsigned now=0;
    if (getenv("PC_TEST_MP_COVER")) {
        // Rotation crosses zero while a barrier crosses the shot ray.
        struct Sample { scm::ObjectPose pose; uint32_t stamp; };
        Sample track[mp::HitHistory::Capacity]{};
        track[0].stamp=10;
        track[1].stamp=70;
        track[0].pose.rotate(0,0,350);
        track[1].pose.rotate(0,0,10);
        track[1].pose.pos[0]=3;
        scm::ObjectPose gate{};
        auto crossing=[&]() {
            return mp::coverAt(track,2,2,100,{40,true},gate,mp::blendProp<scm::ObjectPose>);
        };
        assert(crossing() && fabsf(gate.pos[0]-1.5f)<.001f && fabsf(gate.basis[0][0]-1)<.001f);
        track[1].pose.rotate(0,0,100);
        assert(!crossing());
        track[1].pose.rotate(0,0,10);
        track[1].pose.pos[0]=40;
        assert(!crossing());
        auto& vm=pc_scm::runtime();
        static uint8_t code[128]{};
        assert(vm.openBuffer(code,sizeof code,64));
        constexpr uint8_t I=scm::PARAM_INT8,S=scm::PARAM_INT16;
        auto run=[&](std::initializer_list<uint8_t> bytes) {
            memcpy(code,bytes.begin(),bytes.size());
            code[bytes.size()]=0x4e;
            code[bytes.size()+1]=0;
            int thread=vm.startThread(0,0,"MPHIT");
            assert(thread>=0);
            vm.update(0);
            assert(!vm.thread(thread)->faulted && !vm.thread(thread)->active);
            return vm.thread(thread)->condResult;
        };
        vm.damage.setCause(scm::Parent::Char,1,25);
        mp_tick(now+=16,&view);
        assert(!run({0x1d,3,I,1,I,25}));
        uint8_t peer[28]={231,3,7,7}; // player 999, SCM handle 2000
        send(32,peer,sizeof peer,1);
        assert(g.findRemote(999));
        g.team=7;
        g.impact(999,0,22,9,6);
        assert(!run({0x1d,3,I,1,I,22}));
        g.team=255;
        g.impact(999,0,22,9,6);
        assert(run({0x1d,3,I,1,I,22}) && run({0x1a,5,I,1,S,208,7}));
        run({0x4e,5,I,1});
        assert(!run({0x1a,5,I,1,S,208,7}) && run({0x1d,3,I,1,I,22}));
        g.impact(999,0,24,10,9);
        run({0x67,4,I,1});
        assert(!run({0x1d,3,I,1,I,24}) && run({0x1a,5,I,1,S,208,7}));
        vm.damage.record(scm::Parent::Car,1,scm::Parent::Char,2000);
        assert(run({0x1c,5,I,1,S,208,7}));
        vm.damage.setCause(scm::Parent::Car,1,24);
        run({0x4f,5,I,1});
        assert(!run({0x1c,5,I,1,S,208,7}) && run({0x1e,3,I,1,I,24}));
        vm.damage.record(scm::Parent::Car,1,scm::Parent::Char,2000);
        send(138,peer,3,2);
        assert(!run({0x1a,5,I,1,S,208,7}) && !run({0x1c,5,I,1,S,208,7}));
        mp_close();
        assert(run({0x1d,3,I,1,I,25}));
        close(sink);
        puts("Interpolated cover, online damage opcodes, team filtering and player quit OK");
        return;
    }
    if (getenv("PC_TEST_MP_PRIORITY")) {
        mp_tick(now+=16,&view);
        const int ids[]={1224,1230,1271,1225,1227,1231,1232,1238};
        for (int i=0;i<8;i++) {
            uint8_t item[40]={uint8_t(i+1),0,uint8_t(ids[i]),uint8_t(ids[i]>>8)};
            float pos[]={g.spawn.x,g.spawn.y+5.f+12.f*(7-i),ground+.5f};
            memcpy(item+6,pos,sizeof pos);
            memset(item+35,255,4);
            assert(g.scene.rpc(44,item,sizeof item,now));
        }
        view.read_limit=2;
        int tick=0;
        for (;tick<12;tick++) {
            mp_tick(now+=16,&view);
            pc_play_move(&view,&input,0,0,0,.016f);
            pc_world_draw(&view,640,360);
            glFinish();
            assert(view.mesh_reads<=view.read_limit);
            auto& slot=view.cache[view.model_hint[1238]];
            if (slot.id==1238 && slot.loaded>0) break;
        }
        fprintf(stderr,"Nearest object available on frame %d\n",tick+1);
        assert(tick==0 && glGetError()==GL_NO_ERROR);
        int count,first;
        const auto* plan=mp_render_plan(g.spawn.x,g.spawn.z,-g.spawn.y,100,&count,&first);
        assert(count==8 && first==7 && plan[first].place->model==1238);
        for (int i=0;i<count;i++) {
            assert(plan[i].place->model==ids[i] && plan[i].next==i-1);
            assert(g.scene.findSlot(i+1)==i);
        }
        mp_close();
        close(sink);
        return;
    }
    int previous=0;
    for (int count : {50,100,200}) {
        for (int i=previous+1;i<=count;i++) {
            uint8_t peer[28]={uint8_t(i),0,255,7};
            float pos[]={g.spawn.x+float((i-1)%12)-5.5f,g.spawn.y+5.f+1.5f*((i-1)/12),g.spawn.z,180};
            memcpy(peer+7,pos,sizeof pos);
            send(32,peer,sizeof peer);
        }
        for (int i=previous/5+1;i<=count/5;i++) {
            uint8_t car[28]={uint8_t(i),0,155,1};
            float pos[]={g.spawn.x+(i%2 ? -9.f : 9.f),g.spawn.y+6.f*(i/2+1),ground+.65f};
            memcpy(car+6,pos,sizeof pos);
            float hp=1000;
            memcpy(car+24,&hp,4);
            send(164,car,sizeof car);
        }
        for (int i=previous*5+1;i<=count*5;i++) {
            uint8_t crate[40]={uint8_t(i),uint8_t(i>>8),200,4};
            float pos[]={g.spawn.x+float(i%40)*3-60,g.spawn.y+35.f+3*(i/40),ground+.5f};
            memcpy(crate+6,pos,sizeof pos);
            memset(crate+35,255,4);
            assert(g.scene.rpc(44,crate,sizeof crate,now));
        }
        previous=count;
        uint64_t frames[40]{};
        for (int n=-20;n<40;n++) {
            auto start=SDL_GetPerformanceCounter();
            mp_tick(now+=16,&view);
            assert(mp_playing());
            pc_play_move(&view,&input,0,0,0,.016f);
            pc_world_draw(&view,640,360);
            pc_hud_draw(&view,640,360,.016f);
            glFinish();
            if (n>=0) frames[n]=SDL_GetPerformanceCounter()-start;
        }
        int active=0,cars=0,objects=0;
        for (auto& r:g.peers) active+=r.id>=0;
        for (auto& v:g.cars) cars+=v.id!=0;
        for (auto& o:g.scene.objects) objects+=o.id>=0;
        assert(active==std::min(count,int(mp::Session::MaxRemote)));
        assert(cars==std::min(count/5,int(mp::Session::MaxCars)));
        assert(objects==std::min(count*5,int(mp::Scene::Capacity)));
        assert(pc_visibility::vehicles.full+pc_visibility::vehicles.low>0);
        auto stats3d=pc_visibility::crowd;
        fprintf(stderr,"Avatars detailed=%u distant=%u skinned=%u reused=%u tags=%u suppressed=%u\n",
                stats3d.detailed,stats3d.distant,stats3d.skinned,stats3d.reused,stats3d.tags,stats3d.suppressed);
        assert(stats3d.tags && stats3d.suppressed && stats3d.detailed && stats3d.reused);
        readFrame(count==50 ? "crowd50" : count==100 ? "crowd100" : "crowd200");
        double total=0;
        for (auto f:frames) total+=f;
        std::sort(frames,frames+40);
        rusage stats{};
        assert(!getrusage(RUSAGE_SELF,&stats));
        double freq=SDL_GetPerformanceFrequency();
        fprintf(stderr,"Crowd %d, active %d players, %d cars, %d objects: %.1f FPS, p95 %.2f ms, peak RSS %ld KiB\n",
                count,active,cars,objects,40*freq/total,frames[37]*1000./freq,stats.ru_maxrss);
    }
    // Move the camera back without changing the server's active handles.
    view.y=player::g.y-33;
    view.z=player::g.z+38;
    view.pitch=.70f;
    pc_world_draw(&view,640,360);
    auto far=pc_visibility::crowd;
    fprintf(stderr,"Far avatars=%u triangles saved=%u\n",far.distant,far.saved);
    assert(far.distant && far.saved && g.findRemote(1));
    readFrame("crowd-far");
    mp_close();
    close(sink);
}

static void driveTest() {
    int result;
    do result=pc_vehicle_step(&view); while (!result);
    assert(result==1);
    if (getenv("PC_TEST_CAMPAIGN_LOAD")) {
        while (!pc_peds_step(&view)) {}
        while (!pc_hud_step(&view)) {}
        auto& vm=pc_scm::runtime();
        assert(!pc_scm::startingStory() && player::g.money==350);
        assert(pc_actor_texture_key(0)==scm::Clothes::key("tshirtwhite"));
        assert(pc_actor_texture_key(1)==scm::Clothes::key("highfade"));
        if (getenv("PC_TEST_MISMATCH")) {
            assert(vm.header().fileSize!=3079599 && !vm.missionFlagOffset());
            assert(!checkpoints::write(1));
            puts("Different MAIN rejected, player state preserved");
            return;
        }
        assert(vm.missionFlagOffset()==1636 && vm.globalInt(1792));
        assert(vm.thread(1)->active && vm.thread(1)->ip!=vm.header().mainEntry);
        assert(vm.events.jumpCount==70 && !vm.campaignBusy());
        assert(!strcmp(vm.lastMission(),"INTRO_1") && vm.missionsPassed()==1);
        assert(vm.missionRespect()==3 && vm.progressMade()==1);
        pc_actions idle{};
        for (int i=0;i<160;i++) pc_play_move(&view,&idle,0,0,0,.05f);
        for (int k=0;k<scm::MAX_THREADS;k++) assert(!vm.thread(k)->faulted);
        assert(vm.thread(1)->active && !vm.stats().unknownOpcodes);
        assert(vm.missionsPassed()==1 && !vm.campaignBusy() && pc_scm::controlEnabled());
        if (getenv("PC_TEST_TAG_SAVE") || getenv("PC_TEST_TAG_RESTORE")) {
            auto tags=vm.tags();
            for (int i=0;i<100;i++) {
                assert(tags.alpha[i]==(getenv("PC_TEST_TAG_RESTORE") ? (i*17)%256 : 0));
                tags.alpha[i]=(i*17)%256;
            }
            vm.restoreTags(tags);
        }
        assert(checkpoints::write(2));
        puts("MAIN resumed, rewards and wardrobe preserved");
        if (getenv("PC_TEST_RYDER")) {
            // Keep MAIN running after the INTRO1 reload. Shorten travel and
            // dialogue, but let INTRO2 handle objectives, payments and rewards.
            scm::Clothes initial{};
            initial.init(false);
            vm.restoreOutfit(initial);
            auto advance=[&](int ticks,bool interact=false) {
                pc_actions action{};
                action.interact=interact;
                for (int i=0;i<ticks;i++) {
                    const bool skip=pc_scm::cutscenePlaying() && i%30==0;
                    pc_play_move(&view,&action,skip ? SA_INPUT_JUMP : 0,0,0,.05f);
                    action.interact=0;
                    float sx,sy;
                    if (pc_scene_scan(&sx,&sy) || i%30==0) pc_world_draw(&view,640,360);
                    if (i%40==0) aesound::cancelOwner(aesound::OWNER_SPEECH);
                }
            };
            auto driveTo=[&](float x,float y,float z) {
                auto& car=pc_car::current();
                assert(car.occupied);
                car.x=x; car.y=y; car.z=z;
            };
            pc_walk_resume(2495.33f,-1690.75f,13.78f);
            pc_car::updateScript(16);
            advance(150);
            pc_walk_resume(2496.f,-1698.f,1013.75f);
            advance(50);
            pc_walk_resume(2496.05f,-1692.73f,1013.75f);
            pc_car::updateScript(16);
            // Wait for Sweet. MOB_LA1 must resolve the cellphone model and
            // release the mission flag before the Ryder marker can fire.
            advance(230);
            assert(pc_phone_prompt() && !strcmp(vm.missionHud().help.key,"ANSWER"));
            pc_walk_restart(&view,2459.55f,-1687.75f,13.56f,0);
            advance(20);
            pc_sample_pad(SA_INPUT_WALK,0,0,0,0,0);
            advance(9);
            pc_sample_pad(0,0,0,0,0,0);
            advance(60);
            assert(!pc_phone_prompt() && !strncmp(vm.missionHud().small.key,"MSWE10",6));
            advance(850);
            const int picador=vm.globalInt(548);
            const auto* ryder=pc_ped::lookup(vm.globalInt(528));
            assert(vm.campaignBusy() && ryder && ryder->car==picador);
            assert(pc_car::scriptBoard(picador,0,-1,true));
            advance(90);
            driveTo(2077.84f,-1792.59f,12.94f);
            advance(240);
            pc_car::scriptLeave(true);
            advance(140);
            pc_walk_resume(2070.86f,-1793.84f,12.661f);
            advance(80);
            assert(world::area()==2 && vm.barber().actor);
            advance(1,true);
            assert(!vm.globalInt(2704) && player::g.money==350);
            pc_walk_resume(413.64f,-19.94f,1000.81f);
            advance(99);
            advance(1,true);
            advance(49,true);
            assert(vm.globalInt(2704)==1 && player::g.highFade && player::g.money==200);
            pc_walk_resume(411.626f,-23.3333f,1000.8f);
            advance(750);
            assert(!world::area() && !vm.barber().branch && vm.globalInt(352)==1);
            pc_walk_resume(2105.32f,-1806.49f,12.6941f);
            advance(100);
            assert(world::area()==5);
            player::g.health=40;
            pc_walk_resume(372.9f,-118.8f,1000.57f);
            advance(100);
            advance(1,true);
            assert(vm.globalInt(352)==3 && player::g.money==190 && player::g.health==80);
            advance(659);
            assert(!world::area() && pc_scm::controlEnabled());
            assert(pc_car::scriptBoard(picador,0,-1,true));
            advance(340);
            driveTo(2473.88f,-1692.81f,13.23f);
            advance(1000);
            assert(!strcmp(vm.lastMission(),"INTRO_2") && vm.missionsPassed()==2);
            assert(vm.missionRespect()==6 && pc_scm::controlEnabled());
            assert(!vm.stats().unknownOpcodes && !vm.barber().branch);
            for (int i=0;i<scm::MAX_THREADS;i++) assert(!vm.thread(i)->faulted);
            puts("Ryder passed after MAIN reload, haircut and pizza paid once");
            if (getenv("PC_TEST_SWEET1")) {
                // Answer the follow-up call, then walk to Sweet's current MAIN marker.
                advance(50);
                pc_sample_pad(SA_INPUT_WALK,0,0,0,0,0);
                advance(10);
                pc_sample_pad(0,0,0,0,0,0);
                advance(640);
                pc_walk_restart(&view,vm.globalFloat(1848),vm.globalFloat(1852),vm.globalFloat(1856)+1,0);
                advance(700);
                const int greenwood=vm.globalInt(544);
                assert(player::g.weaponType==41 && pc_car::scriptBoard(greenwood,0,-1,true));
                advance(150);
                driveTo(2089.01f,-1649.08f,13.3f);
                advance(600);
                assert(vm.tagProgress(2102.2f,-1648.76f,13.59f)==100);
                auto paint=[&](float x,float y,float z,float dx,float dy) {
                    pc_walk_resume(x+dx,y+dy,z+.1f);
                    advance(20);
                    if (!pc_scm::controlEnabled()) advance(150); // Ballas camera
                    assert(pc_scm::controlEnabled() && !vm.tagProgress(x,y,z));
                    pc_actions spray{};
                    spray.attack=spray.aim=spray.free_aim=1;
                    int ammo=player::g.weapon.total;
                    for (int i=0;i<180;i++) {
                        float yaw=atan2f(x-player::g.x,y-player::g.y);
                        float pitch=atan2f(player::g.z+1.25f-z,2.f);
                        pc_weapons::tick(spray,yaw,pitch);
                    }
                    assert(player::g.weapon.total<ammo && vm.tagProgress(x,y,z)==100);
                };
                paint(2066.43f,-1652.48f,14.28f,2,0);
                advance(80);
                paint(2046.41f,-1635.84f,13.59f,-2,0);
                advance(270);
                assert(pc_car::scriptBoard(greenwood,0,-1,true));
                advance(300);
                driveTo(2338.74f,-1500.31f,23.52f);
                advance(500);
                pc_car::scriptLeave(true);
                advance(150);
                paint(2353.54f,-1508.21f,24.75f,-2,0);
                advance(150);
                paint(2394.10f,-1468.37f,24.78f,0,-2);
                advance(5);
                pc_walk_resume(2374.f,-1534.1f,24.f);
                advance(35);
                paint(2399.41f,-1552.03f,28.75f,0,2);
                advance(760);
                assert(pc_car::scriptBoard(greenwood,0,-1,true));
                advance(250);
                driveTo(2504.74f,-1672.45f,13.15f);
                advance(650);
                assert(!strcmp(vm.lastMission(),"SWEET_1") && vm.missionsPassed()==3);
                assert(vm.missionRespect()==9 && vm.progressMade()==3 && player::g.money==390);
                assert(pc_scm::controlEnabled() && !vm.stats().unknownOpcodes);
                for (int i=0;i<scm::MAX_THREADS;i++) assert(!vm.thread(i)->faulted);
                puts("Tagging Up Turf passed with Sweet's demonstration and five player tags");
            }
        }
        return;
    }
    if (getenv("PC_TEST_MAIN")) {
        while (!pc_peds_step(&view)) {}
        while (!pc_hud_step(&view)) {}
        auto& vm=pc_scm::runtime();
        assert(vm.header().fileSize==3079599 && vm.header().scriptImgEntries);
        assert(vm.thread(1)->ip==vm.header().mainEntry);
        assert(pc_vehicle_state().model==492);
        // A local objective and the Greenwood query must never overwrite MAIN.
        int saved=vm.globalInt(20);
        assert(pc_radar::objective(2495,-1664,13));
        pc_actions idle{};
        bool initial=false,second=false,intro=false,stadium=false,advanced=false;
        assert(pc_scm::startingStory());
        const bool sound=getenv("PC_TEST_MISSION_STREAMS");
        if (sound) {
            pc_audio::MissionStream pcm;
            pcm.command(706,"game:/audio/streams/cutscene.dsst");
            float voice=0,ring=0;
            for (int n=0;n<900;n++) {
                pcm.service();
                float samples[960]{};
                pcm.mix(samples,480);
                for (float v:samples) {
                    if (n>=160 && n<566) voice=fmaxf(voice,fabsf(v));
                    if (n>=722 && n<861) ring=fmaxf(ring,fabsf(v));
                }
            }
            fprintf(stderr,"PROLOG1 voice %.3f ring %.3f time %d ms\n",voice,ring,int(pcm.elapsedMs()));
            assert(voice>.01f && ring>.01f && pcm.elapsedMs()>=8999 && pcm.elapsedMs()<=9000);
            pcm.command(184,"game:/audio/streams/beats.dsst");
            unsigned audible=0;
            for (int n=0;n<7700;n++) {
                pcm.service();
                float samples[960]{};
                pcm.mix(samples,480);
                for (float v:samples) if (fabsf(v)>.01f) { ++audible; break; }
            }
            fprintf(stderr,"INTRO ride audio %u ms, %u audible blocks\n",pcm.elapsedMs(),audible);
            assert(pcm.elapsedMs()>76000 && pcm.elapsedMs()<77000 && audible>1000);
            pcm.close();
        }
        const int times[]={125,445,810,1120,125,445,765};
        unsigned shot=0;
        const bool fullRide=getenv("PC_TEST_INTRO_RIDE");
        const bool checkBike=fullRide || getenv("PC_TEST_INTRO_BMX");
        bool ejected=false,walked=false;
        bool firstLine=false,lastLine=false;
        float eyeX=0,eyeY=0;
        int cuts=0;
        const auto startupLandings=audio::stats().landings;
        bool mounted=false;
        for (int i=0;i<(fullRide ? 4800 : checkBike ? 3200 : 1600) && (shot<7 || checkBike);i++) {
            // Skip the scripted drive after both camera scenes have played.
            const bool waitingForIntro=pc_scm::startingStory();
            pc_play_move(&view,&idle,checkBike && !fullRide && i==2340 ? SA_INPUT_JUMP : 0,0,0,.05f);
            if (sound && fullRide && pc_audio::missionTrack()==184) {
                assert(pc_audio::beatStatus()==3);
                const char* key=vm.missionHud().small.key;
                firstLine|=!strcmp(key,"PRO@24");
                lastLine|=!strcmp(key,"PRO@46");
                scm::CameraView cam{};
                if (pc_scm::cameraView(cam)) {
                    if (hypotf(cam.eye[0]-eyeX,cam.eye[1]-eyeY)>10.f) ++cuts;
                    eyeX=cam.eye[0];
                    eyeY=cam.eye[1];
                }
            }
            if (waitingForIntro) assert(audio::stats().landings==startupLandings);
            if (fullRide && !pc_car::current().occupied && !pc_scm::controlEnabled()) {
                if (!ejected && (pc_actor_motion()==PC_ROLLOUT_L || pc_actor_motion()==PC_ROLLOUT_R)) {
                    const auto& cruiser=pc_car::current();
                    assert(pc_car::modelFor(cruiser.type).ide.id==596);
                    assert(cruiser.primaryColor==0 && cruiser.secondaryColor==1);
                    ejected=true;
                    capture("intro-eject",true);
                }
                if (ejected && !walked && pc_actor_motion()==PC_WALK) {
                    walked=true;
                    capture("intro-walk",true);
                }
            }
            if (checkBike && pc_scm::controlEnabled() && vm.missionHud().help.active() &&
                !strcmp(vm.missionHud().help.key,"HELPMO")) {
                for (auto& bike:pc_car::cars) {
                    if (!bike.exists || pc_car::modelFor(bike.type).ide.id!=481 ||
                        hypotf(bike.x-player::g.x,bike.y-player::g.y)>10) continue;
                    col::Hit floor{};
                    assert(col::groundAt(bike.x,bike.y,bike.z+1,bike.z-2,floor));
                    const float height=pc_car::modelFor(bike.type).rideHeight;
                    assert(fabsf(bike.z-floor.z-height)<.08f);
                    if (fullRide) {
                        assert(ejected && walked);
                        assert(hypotf(player::g.x-2239.33f,player::g.y+1261.94f)<.6f);
                    }
                    if (sound && fullRide) assert(firstLine && lastLine && cuts>=6);
                    assert(pc_audio::missionTrack()!=184);
                    capture("intro-bike",true);
                    for (int j=0;j<80;j++) {
                        float dx=bike.x-cosf(bike.heading)-player::g.x;
                        float dy=bike.y-sinf(bike.heading)-player::g.y;
                        float distance=hypotf(dx,dy);
                        if (distance<.25f) break;
                        pc_actions run{};
                        run.world_x=dx/distance;
                        run.world_y=dy/distance;
                        pc_play_move(&view,&run,0,0,0,.05f);
                    }
                    for (int j=0;j<10;j++) pc_play_move(&view,&idle,0,0,0,.05f);
                    assert(pc_vehicle_near());
                    pc_actions use{};
                    use.interact=1;
                    pc_play_move(&view,&use,0,0,0,.05f);
                    for (int j=0;j<75;j++) pc_play_move(&view,&idle,0,0,0,.05f);
                    // INTRO can still display the previous prompt during the mount.
                    auto pedalHint=[&] {
                        const auto& help=vm.missionHud().help;
                        return help.active() && !strcmp(help.key,"INTRO2F");
                    };
                    for (int j=0;j<180 && !pedalHint();j++) pc_play_move(&view,&idle,0,0,0,.05f);
                    assert(bike.occupied && &pc_car::current()==&bike && pedalHint());
                    capture("intro-mounted",true);
                    float phase=0;
                    const float startX=bike.x,startY=bike.y;
                    bool hint=false;
                    for (int j=0;j<140;j++) {
                        pc_play_move(&view,&idle,j<80 ? SA_INPUT_UP : 0,0,0,.05f);
                        if (j==20 || j==25) {
                            assert(pc_actor_query(0x0611,"BMX_pedal"));
                            const float t=pc_actor_query(0x0613,"BMX_pedal");
                            if (j==25) assert(t!=phase);
                            phase=t;
                            capture(j==20 ? "pedal1" : "pedal2",true);
                        }
                        hint|=!strcmp(vm.missionHud().help.key,"HELP42");
                    }
                    assert(hint && hypotf(bike.x-startX,bike.y-startY)>15);
                    const auto& map=pc_radar::traces();
                    bool home=false;
                    for (const auto& m:map.slots) {
                        if (m.target==scm::ScriptRadar::Contact && m.handle==15 &&
                            hypotf(m.x-2495.2f,m.y+1687.f)<1)
                            home=map.visible(m) && map.worldMarker(m,map.area);
                        assert(m.target!=scm::ScriptRadar::Car || m.handle!=&bike-pc_car::cars+1);
                    }
                    // MAIN's unmatched arcade SWITCH must not start mission 3.
                    assert(home && !map.onMission && !vm.globalInt(1636));
                    assert(!vm.campaignBusy() && pc_scm::controlEnabled());
                    assert(player::g.money==350 && !vm.missionsPassed() && !vm.lastMission()[0]);
                    capture("intro-route",true);
                    for (int j=0;j<260;j++) pc_play_move(&view,&idle,0,0,0,.05f);
                    assert(pc_car::exitCar());
                    for (int j=0;j<80;j++) pc_play_move(&view,&idle,0,0,0,.05f);
                    assert(!bike.occupied);
                    // Jump the long middle leg in the test only. INTROST owns the arrival.
                    pc_walk_restart(&view,2495.2f,-1678.f,13.5f,3.14159f);
                    bool grove=false;
                    for (int j=0;j<240;j++) {
                        pc_play_move(&view,&idle,0,0,0,.05f);
                        grove|=!strcmp(vm.missionHud().small.key,"VO_AF");
                    }
                    fprintf(stderr,"INTRO shots %d, Grove %d flag %d\n",cuts,grove,vm.globalInt(216));
                    assert(grove);
                    capture("intro-grove",true);
                    if (getenv("PC_TEST_BIG_SMOKE")) {
                        bool house=false,funeral=false,drove=false,restored=false;
                        unsigned voiceTime[4]{};
                        for (int tick=0;tick<6400 && !restored;tick++) {
                            pc_actions go{};
                            if (tick<70 && player::g.y>-1686.8f) go.world_y=-1;
                            const int track=pc_scm::cutsceneTrack();
                            int frame=0;
                            float anchor[3];
                            bool skip=false;
                            if ((track==703 || track==704) && pc_scm::prologuePose(anchor,frame)) {
                                assert(!pc_scm::controlEnabled());
                                assert(world::area()==(track==703 ? 3 : 0));
                                bool& seen=track==703 ? house : funeral;
                                if (!seen && frame>=(fullRide ? 1800 : 60)) {
                                    if (sound) assert(pc_audio::missionTrack()==track);
                                    if (track==704) assert(house && drove);
                                    capture(track==703 ? "intro-house" : "intro-funeral",true);
                                    seen=true;
                                    skip=!fullRide;
                                }
                            }
                            pc_play_move(&view,&go,skip ? SA_INPUT_JUMP : 0,0,0,.05f);
                            // The dummy sound device runs in wall time. End speech after
                            // its decoded duration in the accelerated simulation.
                            for (int k=0;k<4;k++) {
                                auto* voice=pc_audio::scriptVoice(k+1);
                                if (!voice) voiceTime[k]=0;
                                else if ((voiceTime[k]+=50)>=voice->lengthMs) {
                                    const_cast<aesound::Sound*>(voice)->stop();
                                    voiceTime[k]=0;
                                }
                            }
                            const auto& car=pc_car::current();
                            if (house && !funeral && car.occupied && car.x<2490 && car.x>2300 &&
                                pc_car::modelFor(car.type).ide.id==404) drove=true;
                            if (funeral && pc_scm::controlEnabled() &&
                                !strcmp(vm.missionHud().small.key,"INTRO2E")) {
                                for (auto& b:pc_car::cars)
                                    if (b.exists && pc_car::modelFor(b.type).ide.id==481 &&
                                        hypotf(b.x-player::g.x,b.y-player::g.y)<4) restored=true;
                            }
                        }
                        fprintf(stderr,"INTRO1 house=%d drive=%d funeral=%d bikes=%d\n",
                                house,drove,funeral,restored);
                        assert(house && drove && funeral && restored && !world::area());
                        capture("intro-return",true);
                        if (getenv("PC_TEST_ESCAPE")) {
                            const scm::Thread* intro=nullptr;
                            for (int k=0;k<scm::MAX_THREADS;k++) {
                                const auto* t=vm.thread(k);
                                if (t->active && !strcmp(t->name,"intro1")) intro=t;
                            }
                            assert(intro && pc_car::scriptBoard(intro->locals[37].i,0,-1,true));
                            // Stock INTRO1 switches leaders after the first stop.
                            // Follow the live rider in the test, leaving NPC orders and
                            // all mission flags, triggers and cutscenes to the script.
                            bool homeward=false;
                            for (int n=0;n<10500 && intro->active;n++) {
                                auto& b=pc_car::current();
                                if (pc_scm::controlEnabled() && b.occupied && n>100 && intro->ip<470000) {
                                    // A teleported follower must not pin another rider or
                                    // die from repeated hits while the test supplies no input.
                                    b.noCollision=true;
                                    player::g.health=player::g.maxHealth;
                                    homeward=intro->ip>466400;
                                    const int handle=intro->locals[homeward ? 77 : 78].i;
                                    assert(handle>0 && handle<=pc_car::Capacity);
                                    const auto& lead=pc_car::cars[handle-1];
                                    assert(lead.exists);
                                    b.x=lead.x+7*sinf(lead.heading);
                                    b.y=lead.y-7*cosf(lead.heading);
                                    b.z=lead.z;
                                    if (homeward && lead.x>2475) {
                                        b.x=2493.82f;
                                        b.y=-1669.91f;
                                        b.z=13;
                                    }
                                }
                                pc_play_move(&view,&idle,0,0,0,.05f);
                                if (!(n%50)) aesound::cancelOwner(aesound::OWNER_SPEECH);
                            }
                            fprintf(stderr,"INTRO1 home=%d active=%d ip=%u passed=%d key=%s respect=%d progress=%.1f title=%s\n",
                                    homeward,intro->active,intro->ip,vm.missionsPassed(),vm.lastMission(),
                                    vm.missionRespect(),vm.progressMade(),vm.missionHud().big.key);
                            assert(homeward && !intro->active && vm.globalInt(1792));
                            assert(!vm.campaignBusy() && !map.onMission && pc_scm::controlEnabled());
                            assert(!strcmp(vm.lastMission(),"INTRO_1") && vm.missionsPassed()==1);
                            assert(vm.missionRespect()==3 && vm.progressMade()==1 && player::g.money==350);
                            assert(!strcmp(vm.missionHud().big.key,"M_PASSR"));
                            for (const auto& car:pc_car::cars) assert(!car.exists || !car.missionOwned);
                            for (int h=2;h<pc_police::Officer+pc_police::Capacity;++h) {
                                auto* actor=pc_ped::lookup(h);
                                assert(!actor || !actor->missionOwned);
                            }
                            for (int n=0;n<110;++n) pc_play_move(&view,&idle,0,0,0,.05f);
                            assert(!vm.missionHud().big.active() && !vm.missionHud().statMs);
                            assert(vm.missionsPassed()==1 && vm.missionRespect()==3 && vm.progressMade()==1);
                            if (const char* folder=getenv("PC_TEST_CAMPAIGN_SAVE")) {
                                checkpoints::directory(folder);
                                if (pc_car::current().occupied) {
                                    assert(!checkpoints::write(1));
                                    pc_car::scriptLeave(true);
                                    for (int j=0;j<100 && pc_car::current().occupied;j++)
                                        pc_play_move(&view,&idle,0,0,0,.05f);
                                }
                                assert(!pc_car::current().occupied);
                                auto outfit=vm.outfit();
                                outfit.parts[0]={scm::Clothes::key("tshirtwhite"),scm::Clothes::key("tshirt")};
                                outfit.parts[1].texture=scm::Clothes::key("highfade");
                                vm.restoreOutfit(outfit);
                                while (!pc_actor_dress_step()) {}
                                assert(pc_actor_texture_key(0)==outfit.parts[0].texture);
                                assert(pc_actor_texture_key(1)==outfit.parts[1].texture);
                                assert(checkpoints::write(1));
                            }
                            fprintf(stderr,"INTRO1 bike escape and mission completion OK\n");
                        }
                    }
                    mounted=true;
                    break;
                }
                if (mounted) break;
            }
            int tick;
            float anchor[3];
            if (shot<7 && pc_scm::prologuePose(anchor,tick) && tick>=times[shot] &&
                pc_scm::cutsceneTrack()==(shot<4 ? 706 : 708)) {
                assert(!pc_scm::startingStory());
                if (sound) assert(pc_audio::missionTrack()==pc_scm::cutsceneTrack());
                char file[24];
                snprintf(file,sizeof file,"prologue%u",++shot);
                capture(file,true);
            }
            if (!i) {
                assert(vm.globalInt(20)==saved && pc_radar::clearObjective());
                assert(vm.thread(1)->sceneTicket);
            }
            int ids[PC_SCRIPT_MODELS];
            unsigned count=pc_script_models(ids);
            float sx,sy;
            bool draw=pc_scene_scan(&sx,&sy);
            for (unsigned k=0;k<count;k++) {
                if (ids[k]==17511) stadium=true;
                if (ids[k]>=300 && (ids[k]<400 || ids[k]>611)) draw=true;
            }
            if (draw && (!stadium || i%4==0)) pc_world_draw(&view,640,360);
            for (int n=0;n<scm::MAX_THREADS;n++) {
                auto& t=*vm.thread(n);
                assert(!t.faulted);
                if (!t.active || !t.isMission) continue;
                if (!strcmp(t.name,"initial")) initial=true;
                if (!strcmp(t.name,"initil2")) second=true;
                if (!strcmp(t.name,"intro")) {
                    assert(t.baseIp==vm.missionOffset(2));
                    intro=true;
                    // Stock 1.0 INTRO advances past HAS_MODEL_LOADED -99.
                    advanced=advanced || (stadium && t.ip>275768);
                }
            }
        }
        fprintf(stderr,"MAIN ops=%u INITIAL=%d INITIL2=%d INTRO=%d stadium=%d advanced=%d jumps=%d unknown=%u\n",
                vm.stats().commandsExecuted,initial,second,intro,stadium,advanced,vm.events.jumpCount,vm.stats().unknownOpcodes);
        assert(!checkBike || mounted);
        assert(shot==7 && initial && second && intro && advanced && vm.events.jumpCount==70);
        assert(!vm.stats().unknownOpcodes && vm.stats().commandsExecuted>5000);
        assert(vm.thread(0)->active && vm.thread(1)->active);
        return;
    }
    if (getenv("PC_TEST_SAVE") || getenv("PC_TEST_RESTORE")) {
        while (!pc_peds_step(&view)) {}
        while (!pc_hud_step(&view)) {}
        auto& p=player::g;
        auto& vm=pc_scm::runtime();
        if (const char* dir=getenv("PC_TEST_SAVE")) {
            char scratch[900];
            int length=snprintf(scratch,sizeof scratch,"%s/checkpoints",dir);
            if (length<=0 || size_t(length)>=sizeof scratch) abort();
            if (mkdir(scratch,0700)!=0) abort();
            checkpoints::directory(scratch);
            assert(checkpoints::write(7));
            assert(checkpoints::load(7));
            p.money=12345; p.health=78; p.armour=34; p.fitness.stamina=412;
            p.heading=1.23f;
            view.clock.hour=18; view.clock.minute=42;
            vm.events.done[0]=5;
            auto clothes=vm.outfit();
            clothes.parts[2].texture=scm::Clothes::key("TEST");
            vm.restoreOutfit(clothes);
            scm::Inventory gear{};
            gear.give(22,123); gear.give(30,50000);
            pc_scm::applyGear(gear,true);
            assert(!checkpoints::write(-1) && !checkpoints::write(9));
            assert(!checkpoints::step(300000));
            assert(checkpoints::load(0));
            pc_request_save();
            assert(checkpoints::step(1) && pc_script_panel());
            capture("save-slots",true);
            assert(checkpoints::input(FRONT_OK) && !pc_script_panel());
            for (int i=2;i<=8;i++) assert(checkpoints::write(i));
            checkpoints::browse(true);
            assert(!checkpoints::input(FRONT_OK) && checkpoints::active());
            checkpoints::input(FRONT_BACK);
            assert(checkpoints::active());
            checkpoints::input(FRONT_BACK);
            assert(!checkpoints::active());
            char bad[1024];
            snprintf(bad,sizeof bad,"%s/sanopendreas_slot8.dat",scratch);
            FILE* f=fopen(bad,"r+b");
            assert(f && !fseek(f,25,SEEK_SET));
            int byte=fgetc(f);
            assert(byte>=0 && !fseek(f,25,SEEK_SET) && fputc(byte^1,f)!=EOF && !fclose(f));
            assert(!checkpoints::load(8));
            // A real VM buffer has script variables, unlike PCDRIVE.
            uint8_t script[128]={0x4e,0};
            assert(vm.openBuffer(script,sizeof script,64));
            vm.setGlobalInt(12,7654);
            assert(checkpoints::write(6));
            vm.setGlobalInt(12,0);
            vm.setGlobalInt(20,31);
            assert(checkpoints::load(6));
            checkpoints::startup();
            assert(vm.globalInt(12)==7654 && vm.globalInt(20)==0);
            vm.shutdown();
            puts("Save slots, overwrite cancellation, autosave and CRC rejection OK");
        } else {
            assert(p.money==12345 && p.health==78 && p.armour==34 && p.fitness.stamina==412);
            assert(fabsf(p.heading-1.23f)<.001f && view.clock.hour==18 && view.clock.minute==42);
            assert(vm.events.done[0]==5 && vm.outfit().parts[2].texture==scm::Clothes::key("TEST"));
            auto& gear=*pc_weapons::inventory(1);
            assert(gear.ammo(22)==123 && gear.ammo(30)==50000 && gear.selected==30);
            assert(vm.globalInt(20)==1 && pc_car::current().exists);
            puts("Load Game restored the checkpoint and preserved PCDRIVE handles");
        }
        return;
    }
    auto rollout=[&](unsigned* clock) {
        auto& car=pc_car::current();
        auto& p=player::g;
        const float health=p.health;
        car.occupied=true;
        car.speed=18;
        const float x=car.x,y=car.y;
        pc_actions exit{};
        exit.interact=1;
        pc_play_move(&view,&exit,0,0,0,1.f/60);
        const pc_actions idle{};
        for (int frame=1;frame<=5;frame++) {
            if (frame>1) {
                if (clock) { SDL_Delay(16); *clock+=16; mp_tick(*clock,&view); }
                pc_play_move(&view,&idle,0,0,0,1.f/60);
            }
            if (frame<5) assert(car.occupied && car.stage==pc_car::Stage::JumpOut);
        }
        assert(!car.occupied && car.coast && player::isDown());
        assert(pc_actor_motion()==PC_ROLLOUT_L || pc_actor_motion()==PC_ROLLOUT_R);
        assert(car.speed>15);
        const float startX=p.x,startY=p.y;
        bool stood=false;
        float distance[4]{};
        const float forwardX=-sinf(car.heading),forwardY=cosf(car.heading);
        for (int i=0;i<250;i++) {
            const float prevX=p.x,prevY=p.y;
            if (clock) { SDL_Delay(16); *clock+=16; mp_tick(*clock,&view); }
            pc_play_move(&view,&idle,0,0,0,1.f/60);
            if (pc_actor_motion()==PC_ROLLOUT_L || pc_actor_motion()==PC_ROLLOUT_R) {
                const int quarter=int(pc_actor_phase()*4);
                if (quarter<4) distance[quarter]+=(p.x-prevX)*forwardX+(p.y-prevY)*forwardY;
            }
            if (pc_actor_motion()==PC_GETUP_FRONT) stood=true;
            if (!player::isDown()) break;
        }
        fprintf(stderr,"Combat rollout forward by quarter %.2f %.2f %.2f %.2f m\n",
                distance[0],distance[1],distance[2],distance[3]);
        for (float d:distance) assert(d>.15f);
        assert(stood && !player::isDown() && !car.occupied && p.health==health);
        assert(hypotf(car.x-x,car.y-y)>1);
        // Original PED:CAR_ROLLOUT_LHS from key time 5 to 98 gives
        // (-3.203, 4.827) m. At 18 m/s the remaining speed shift adds 3.853 m.
        const float forward=(p.x-startX)*forwardX+(p.y-startY)*forwardY;
        const float side=(p.x-startX)*forwardY-(p.y-startY)*forwardX;
        fprintf(stderr,"Combat rollout displacement %.3f sideways, %.3f forward\n",side,forward);
        assert(fabsf(side+3.203f)<.08f && fabsf(forward-8.680f)<.08f);
        fprintf(stderr,"Combat rollout OK, health %.2f, car travel %.2f m\n",p.health,hypotf(car.x-x,car.y-y));
    };
    if (getenv("PC_TEST_CONVOY")) {
        using namespace pc_car;
        do result=pc_peds_step(&view); while (!result);
        assert(result==1);
        auto& vm=pc_scm::runtime();
        uint8_t code[128]{};
        assert(vm.openBuffer(code,sizeof code,128));
        auto run=[&](std::initializer_list<uint8_t> bytes) {
            assert(bytes.size()+2<=sizeof code);
            memcpy(code,bytes.begin(),bytes.size());
            code[bytes.size()]=0x4e; code[bytes.size()+1]=0;
            int t=vm.startThread(0,0,"CONVOY");
            assert(t>=0);
            vm.update(0);
            assert(!vm.thread(t)->faulted);
        };
        constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
        run({0xb2,9,I,1,G,100,0,G,104,0});
        int model=vm.globalInt(100),cls=vm.globalInt(104);
        assert(model>=400 && model<=611 && (cls==0 || cls==1 || cls==2 || cls==8));
        auto& c=cars[0];
        auto& lead=cars[1];
        c.heading=0;
        lead=c;
        lead.y+=17;
        int actor=pc_ped::createScript(4,-1,c.x,c.y,c.z);
        assert(actor>1);
        auto h=uint8_t(actor);
        vm.setGlobalFloat(80,9);
        run({0xe1,6,I,h,I,1,I,2,I,15,G,80,0,I,2});
        assert(c.order.driver==actor && c.order.target==2 && c.cruise==9 && c.style==2);
        assert(pc_ped::occupant(1,-1)==actor);
        const Car initial=c;
        for (uint8_t side=0;side<4;++side) {
            c=initial;
            run({uint8_t(0xf1+side),5,I,1,I,2});
            assert(c.mission==29+side && c.order.opcode==0x05f1+side);
            for (int i=0;i<60;++i) trafficStep(false);
            assert(c.y>initial.y+1);
            if (side<2) assert(side ? c.x>initial.x : c.x<initial.x);
        }
        c=initial;
        vm.setGlobalFloat(80,12);
        run({0xf8,7,I,1,I,2,G,80,0});
        assert(c.order.gap==12);
        run({0xf1,5,I,1,I,1,0xf2,5,I,1,I,99});
        assert(c.order.opcode==0x07f8);
        for (int i=0;i<240;++i) trafficStep(false);
        assert(c.y>initial.y+2 && fabsf(lead.y-c.y-12)<2.2f && !c.speed);
        lead.speed=3;
        const float stopped=c.y;
        for (int i=0;i<120;++i) {
            lead.y+=lead.speed/60;
            trafficStep(false);
        }
        assert(c.y>stopped+4 && fabsf(lead.y-c.y-12)<1);
        run({0xaf,0,I,1,I,17});
        assert(c.mission==17 && c.order.target==2);
        lead.health=0;
        trafficStep(false);
        assert(!c.order.driver && !c.speed);
        lead.health=1000;
        run({0xf3,5,I,1,I,2});
        assert(c.order.target==2);
        resetDamage(1);
        assert(!c.order.driver);
        run({0xf3,5,I,1,I,2,0xa9,0,I,1});
        assert(!c.order.driver);
        run({0xf3,5,I,1,I,2});
        pc_ped::clearPassengers(1);
        trafficStep(false);
        assert(!c.order.driver);
        fprintf(stderr,"SCM convoy, pursuit, follow gap and model %d class %d OK\n",model,cls);
        return;
    }
    if (getenv("PC_TEST_ROLLOUT")) { rollout(nullptr); return; }
    if (getenv("PC_TEST_STUNT_JUMP")) {
        auto& c=pc_car::current();
        auto& events=pc_scm::runtime().events;
        assert(events.jumpCount==70);
        events.jumpCount=1; // Keep one stock jump alongside the custom jump for the final bonus.
        float coords[]={c.x,c.y,c.z,1,1,1, c.x+10,c.y,c.z,1,1,1, c.x,c.y-4,c.z+2};
        assert(events.add(true,200,coords));
        c.occupied=true;
        const int cash=player::g.money;
        for (int attempt=0;attempt<2;attempt++) {
            c.x=coords[0];
            c.supported=false; c.contacts=0;
            c.speed=19;
            pc_car::updateScript(16);
            assert(!pc_scm::jumpActive());
            c.speed=21;
            pc_car::updateScript(16);
            scm::CameraView shot;
            assert(pc_scm::cameraView(shot));
            if (!attempt) assert(fabsf(shot.eye[1]-coords[13])<.07f && shot.target[0]==c.x);
            c.x=coords[6];
            pc_car::updateScript(120);
            c.contacts=15;
            pc_car::updateScript(299);
            assert(pc_scm::jumpActive());
            pc_car::updateScript(1);
            assert(!pc_scm::cameraView(shot) && player::g.money==cash+200);
        }
        assert(pc_scm::hudNotice());
        assert(events.done[0]==2);
        const auto& first=events.jumps[0];
        auto moveTo=[&](int offset) {
            c.x=first.xyz[offset]*.125f;
            c.y=first.xyz[offset+1]*.125f;
            c.z=first.xyz[offset+2]*.125f;
        };
        moveTo(0);
        c.contacts=0;
        pc_car::updateScript(16);
        assert(pc_scm::jumpActive());
        pc_car::updateScript(120);
        c.contacts=15;
        pc_car::updateScript(300);
        assert(events.done[0]==2 && !pc_scm::jumpActive());
        c.contacts=0;
        pc_car::updateScript(16);
        moveTo(6);
        pc_car::updateScript(120);
        c.contacts=15;
        pc_car::updateScript(300);
        assert(events.done[0]==3 && player::g.money==cash+10200);
        puts("70 stock SCM jumps, speed gate, camera, miss, replay and final reward OK");
        return;
    }
    if (getenv("PC_TEST_SKINS")) {
        while (!pc_peds_step(&view)) {}
        int missing=0;
        for (unsigned id=0;id<312;id++) {
            if (id==74) continue; // Unassigned in the stock skin table.
            pc_ped::requestSkins(view.world,&id,1);
            int slot=pc_ped::networkSkin(id,0);
            if (slot<0 || slot!=pc_ped::cachedSkin(id)) {
                fprintf(stderr,"Missing skin %u (slot %d)\n",id,slot);
                ++missing;
            }
        }
        fprintf(stderr,"Stock SA-MP skins loaded: %d/311\n",311-missing);
        assert(!missing);
        assert(pc_ped::cachedSkin(74)<0);
        pc_ped::clearSkins();
        const auto resident=mem::tagBytes(mem::TAG_MODEL);
        constexpr unsigned count=1+mp::Session::MaxRemote+mp::Session::MaxActors;
        unsigned ids[count]{},n=0;
        for (unsigned id=1;id<312 && n<count;id++)
            if (id!=74 && pc_ped::loadedSkin(id)<0) ids[n++]=id;
        assert(n==count);
        for (unsigned i=0;i<count;i++) pc_ped::requestSkins(view.world,ids,count);
        for (unsigned id:ids) assert(pc_ped::cachedSkin(id)>=pc_ped::Models);
        fprintf(stderr,"Simultaneous distinct extra skins: %u, model bytes: %u\n",
                count,unsigned(mem::tagBytes(mem::TAG_MODEL)-resident));
        pc_ped::clearSkins();
        assert(mem::tagBytes(mem::TAG_MODEL)==resident);
        for (unsigned id:ids) assert(pc_ped::cachedSkin(id)<0);
        pc_ped::requestSkins(view.world,ids,1);
        assert(pc_ped::cachedSkin(ids[0])>=pc_ped::Models);
        pc_peds_close(&view);
        assert(glGetError()==GL_NO_ERROR);
        return;
    }
    auto car=pc_vehicle_state();
    fprintf(stderr,"SCM car %d model %d at %.2f %.2f %.2f heading %.2f\n",
            car.handle,car.model,car.x,car.y,car.z,car.heading);
    assert(car.handle && car.model==492 && !car.occupied_handle && car.heading==90);
    if (getenv("PC_TEST_FOOTSTEPS")) {
        assert(audio::enabled());
        for (int mode:{PC_WALK,PC_RUN,PC_SPRINT}) {
            pc_walk_resume(2495,-1664,12.34f);
            const int duration=mode==PC_WALK ? 72 : mode==PC_RUN ? 44 : 32;
            pc_actions a{};
            pc_walk_move(&view,&a,0,0,1.f/60);
            a.world_x=1;
            a.walk=mode==PC_WALK;
            a.sprint=mode==PC_SPRINT;
            unsigned before=audio::stats().footsteps;
            for (int i=1;i<=duration;i++) {
                pc_walk_move(&view,&a,0,0,1.f/60);
                assert(pc_actor_motion()==mode);
                assert(fabsf(pc_actor_phase()-float(i%duration)/duration)<.001f);
                unsigned count=(15*i>=duration)+(30*i>=17*duration);
                assert(audio::stats().footsteps==before+count);
            }
            for (int i=0;i<10;i++) pc_walk_move(&view,&a,0,0,1.f/60);
            assert(audio::stats().footsteps==before+3);
            a={};
            pc_walk_move(&view,&a,0,0,.1f);
            assert(audio::stats().footsteps==before+3);
        }
        pc_vehicle_close(&view);
        puts("PED gait timing and foot contacts OK");
        return;
    }
    if (getenv("PC_TEST_MODELS")) {
        int ids[pc_car::Capacity]{};
        unsigned loaded=0;
        for (int id=400;id<=611;id++) {
            ids[0]=ids[1]=id;
            for (int i=0;i<60 && id!=492 && !pc_car::onlineType(id);i++)
                pc_car::streamOnline(view.world,ids,0);
            if (id==522 || id==446 || id==593 || id==487) {
                pc_car::Car c{};
                c.type=pc_car::onlineType(id);
                const auto& m=pc_car::modelFor(c.type);
                assert(m.ide.id==id && m.special[0]!=0);
                c.occupied=c.exists=true;
                c.x=2495; c.y=-1663.5f; c.z=60;
                unsigned keys=SA_INPUT_UP|SA_INPUT_LEFT;
                if (id==522) { c.z=12.4f+m.rideHeight; c.contacts=5; c.speed=6; }
                if (id==446) { c.x=780; c.y=-2220; c.z=-.25f; }
                if (id==593) { c.speed=40; keys|=SA_INPUT_NOSE_UP; }
                for (int j=0;j<48;j++) pc_car::specialStep(c,keys);
                fprintf(stderr,"Class %d speed %.2f height %.2f pitch %.2f roll %.2f heading %.2f\n",
                        id,c.speed,c.z,c.pitch,c.roll,c.heading);
                if (id==522) assert(c.roll<-.1f && c.heading>.05f && c.speed>6);
                if (id==446) assert(c.z>-.1f && c.z<.6f && c.speed>1 && c.heading>0);
                if (id==487) assert(c.z>61 && c.heading>0);
                if (id==593) {
                    assert(c.z>60 && c.roll>.1f && c.heading>0);
                    c.speed=c.vertical=0;
                    float initial=c.z;
                    for (int j=0;j<60;j++) pc_car::specialStep(c,0);
                    assert(c.z<initial-3);
                }
            }
            if (pc_car::onlineType(id) || id==492) ++loaded;
            else fprintf(stderr,"Failed vehicle %d\n",id);
        }
        pc_car::clearOnlineModels();
        fprintf(stderr,"Streamed %u/212 vehicle models\n",loaded);
        assert(loaded==212 && pc_car::onlineType(411)==0);
        pc_vehicle_close(&view);
        const auto closed=pc_car::vehicleTextureStats();
        assert(!closed.references && !closed.unique && !closed.readers);
        return;
    }
    if (getenv("PC_TEST_MP_PRIORITY")) {
        using namespace pc_car;
        int models[Capacity]{};
        const int fleet[]={411,560,522,451,541,415,429,439};
        auto loadFleet=[&]() {
            int ticks=0,first=0;
            uint64_t elapsed=0,slowest=0;
            for (int k=0;k<8;k++) models[2*k]=models[2*k+1]=fleet[k];
            while (true) {
                bool ready=true;
                for (int id:fleet) if (!onlineType(id)) ready=false;
                if (ready) break;
                auto start=SDL_GetPerformanceCounter();
                streamOnline(view.world,models,0);
                auto dt=SDL_GetPerformanceCounter()-start;
                elapsed+=dt;
                if (dt>slowest) slowest=dt;
                ++ticks;
                if (!first && onlineType(fleet[0])) first=ticks;
                assert(ticks<500);
            }
            double ms=1000./SDL_GetPerformanceFrequency();
            fprintf(stderr,"Fleet first=%d ready=%d work=%.2f ms max=%.2f ms\n",
                    first,ticks,elapsed*ms,slowest*ms);
            return ticks;
        };
        clearOnlineModels();
        const auto baseline=vehicleTextureStats();
        loadFleet();
        const auto full=vehicleTextureStats();
        fprintf(stderr,"Generic vehicle textures: %u references to %u uploads, %u readers\n",
                full.references,full.unique,full.readers);
        assert(full.references>full.unique && full.references>baseline.references && !full.readers);
        for (int n=0;n<4;n++) {
            models[0]=models[1]=0;
            for (int j=0;j<8;j++) streamOnline(view.world,models,-1);
            assert(loadFleet()==0);
            assert(vehicleTextureStats().references==full.references);
        }
        models[0]=models[1]=0;
        for (int i=0;i<61;i++) streamOnline(view.world,models,-1);
        assert(!onlineType(411) && onlineType(560));
        assert(vehicleTextureStats().references<full.references);
        clearOnlineModels();
        const auto drained=vehicleTextureStats();
        assert(drained.unique==baseline.unique && drained.references==baseline.references && !drained.readers);
        assert(!onlineType(411));
        while (!pc_peds_step(&view)) {}
        while (!pc_hud_step(&view)) {}
        crowdRender();
        return;
    }
    if (getenv("PC_TEST_MP_CROWD") || getenv("PC_TEST_MP_COVER")) {
        while (!pc_peds_step(&view)) {}
        while (!pc_hud_step(&view)) {}
        crowdRender();
        return;
    }
    if (getenv("PC_TEST_JOIN")) {
        do result=pc_peds_step(&view); while (!result);
        auto peds=view.draw_peds;
        auto before=player::g;
        auto offlineClock=view.clock;
        auto offlineWeather=weather::g.forcedType;
        auto vehicles=view.draw_vehicle;
        char path[]="/tmp/sanopendreas-join-XXXXXX";
        int fd=mkstemp(path);
        assert(fd>=0);
        close(fd);
        const char* spawnFlow=getenv("PC_TEST_MP_SPAWN");
        const char* account=getenv("PC_TEST_MP_ACCOUNT");
        const bool returning=account && !strcmp(account,"return");
        const char* pair=getenv("PC_TEST_MP_GAIT_PAIR");
        if (getenv("PC_TEST_MP_GAIT")) {
            FILE* cfg=fopen(path,"w");
            assert(cfg);
            fprintf(cfg,"127.0.0.1 17779 Gait%s\n",pair && !strcmp(pair,"2") ? "Two" : "One");
            fclose(cfg);
        } else if (account || getenv("PC_TEST_MP_ACTORS") || getenv("PC_TEST_MP_PHYSICS") || getenv("PC_TEST_MP_PLATFORM") || getenv("PC_TEST_MP_INTERIORS") || getenv("PC_TEST_MP_KEYS") || spawnFlow || getenv("PC_TEST_MP_RP") || getenv("PC_TEST_MP_AVATARS") || getenv("PC_TEST_MP_CAR") || getenv("PC_TEST_MP_UI") || getenv("PC_TEST_MP_WORLD") ||
            getenv("PC_TEST_MP_PICKUPS") || getenv("PC_TEST_MP_PREVIEW") || getenv("PC_TEST_MP_CHAT") || getenv("PC_TEST_MP_DEATH") || getenv("PC_TEST_MP_WATCH") || getenv("PC_TEST_MP_SURF")) {
            FILE* cfg=fopen(path,"w");
            assert(cfg);
            fprintf(cfg,"127.0.0.1 %d LocalDrive\n",account ? 18332 : getenv("PC_TEST_MP_KEYS") ? 18331 : spawnFlow ? 18330 : getenv("PC_TEST_MP_RP") ? 18329 : getenv("PC_TEST_MP_WORLD") ? 17778 : getenv("PC_TEST_MP_AVATARS") ? 17779 : 17777);
            fclose(cfg);
        }
        if (!getenv("PC_TEST_FRONTEND")) {
            mp_open(path); mp_keypress(MP_LEFT,1);
            mp_keypress(MP_DOWN,0);
            mp_keypress(MP_ACCEPT,0);
        }
        assert(mp_connecting());
        while (!pc_hud_step(&view)) {}
        const auto x=view.x,y=view.y,z=view.z,yaw=view.yaw,pitch=view.pitch;
        capture("connecting",true);
        assert(view.x==x && view.y==y && view.z==z && view.yaw==yaw && view.pitch==pitch);
        unsigned t=0;
        int loginStep=0;
        bool previewRemoval=false;
        unsigned deniedAt=0;
        auto spawnOpcode=[](bool request) {
            auto& vm=pc_scm::runtime();
            static uint8_t script[]={0x61,11,0x4e,0};
            script[0]=request ? 0xd0 : 0x61;
            assert(vm.openBuffer(script,sizeof script,128));
            int tid=vm.startThread(0,0,"SPAWNRPC");
            assert(tid>=0);
            vm.update(0);
            assert(!vm.thread(tid)->faulted);
            return vm.thread(tid)->condResult;
        };
        while (!mp_playing() && t<(spawnFlow ? 20000u : 8000u)) {
            SDL_Delay(10);t+=10;
            mp_tick(t,&view);
            if (mp_game::radarSession().phase==mp::Phase::Failed) {
                fprintf(stderr,"Join failed: %s\n",mp_game::radarSession().error);
                break;
            }
            if (spawnFlow) {
                const auto& g=mp_game::radarSession();
                if (loginStep==0 && g.phase==mp::Phase::ClassDenied && g.dialog.id==90) {
                    if (!deniedAt) {
                        deniedAt=t;
                        mp_camera saved;
                        assert(mp_connect_view(&view,&saved));
                        assert(fabsf(view.x-2488)<.01f && fabsf(view.z-21)<.01f);
                        mp_restore_view(&view,&saved);
                        capture("denied",true);
                    }
                    if (t-deniedAt<11000) continue;
                    mp_keypress(MP_ACCEPT,t);
                    mp_keypress(MP_RIGHT,t);
                    ++loginStep;
                } else if (loginStep==1 && g.phase==mp::Phase::Selecting && g.index==1) {
                    assert(g.spawn.skin==7 && !spawnOpcode(false));
                    spawnOpcode(true);
                    assert(g.phase==mp::Phase::Spawning);
                    ++loginStep;
                } else if (loginStep==2 && g.phase==mp::Phase::Selecting && g.dialog.id==91) {
                    mp_keypress(MP_ACCEPT,t);
                    ++loginStep;
                } else if (loginStep==3 && g.spectating && g.dialog.id==92) {
                    assert(!spawnOpcode(false));
                    capture("spectator",true);
                    mp_keypress(!strcmp(spawnFlow,"force") ? MP_BACK : MP_ACCEPT,t);
                    ++loginStep;
                }
                continue;
            }
            if (account) {
                const auto& d=mp_game::radarSession().dialog;
                if (d.id<0) continue;
                assert(!*mp_draft());
                if (loginStep<2) {
                    assert(mp_password());
                    if (!loginStep) assert(strstr(d.title,returning ? "Login" : "Register"));
                    else assert(strstr(d.title,returning ? "Retry" : "Confirm"));
                    mp_text(returning && !loginStep ? "nope" : "demo");
                    assert(!strcmp(mp_draft(),"****"));
                } else if (loginStep==2) {
                    assert(d.style==5 && d.rows==2 && d.row==0);
                    assert(strstr(d.body,returning ? "$275" : "$120"));
                    if (!returning) mp_keypress(MP_DOWN,t);
                    assert(strstr(d.line(d.row+1),"Chris Hill"));
                } else {
                    assert(loginStep==3 && d.style==0 && !*d.no && strstr(d.body,"Chris Hill"));
                    capture("account-confirm",true);
                    // A single server button spans both halves of the footer.
                    assert(mp_pointer(530,418,960,720,1) && d.id<0);
                    ++loginStep;
                    continue;
                }
                mp_keypress(MP_ACCEPT,t);
                ++loginStep;
                continue;
            }
            if (getenv("PC_TEST_MP_RP") && loginStep<6) {
                const auto& g=mp_game::radarSession();
                const auto& d=g.dialog;
                if (loginStep==0 && d.id==70) {
                    assert(mp_password() && !*mp_draft());
                    mp_text("wrong");
                    assert(!strcmp(mp_draft(),"*****"));
                    capture("rp-login",true);
                } else if (loginStep==1 && d.id==70) {
                    assert(mp_password() && !*mp_draft());
                    mp_text("{ABCDEF}demo");
                } else if (loginStep==2 && d.id==71) {
                    assert(d.rows==10 && !*mp_draft());
                    auto& vm=pc_scm::runtime();
                    constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
                    static uint8_t query[]={
                        0x4d,11,G,64,0, 0x4e,11,G,68,0, 0x54,11,G,72,0,
                        0x49,11,I,3, 0x48,11,G,76,0, 0x49,11,I,10,
                        0x48,11,G,80,0, 0x49,11,I,0, 0x4c,11,I,71, 0x4e,0
                    };
                    assert(vm.openBuffer(query,sizeof query,128));
                    int tid=vm.startThread(0,0,"RPLIST");
                    assert(tid>=0);
                    vm.update(0);
                    assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult);
                    assert(vm.globalInt(64)==5 && vm.globalInt(68)==71 && vm.globalInt(72)==10);
                    assert(vm.globalInt(76)==3 && vm.globalInt(80)==3 && d.row==0);
                    SDL_Event page{};
                    page.type=SDL_KEYDOWN;
                    page.key.keysym.sym=SDLK_PAGEDOWN;
                    assert(pc_mp_dialog_event(SDL_GL_GetCurrentWindow(),&page));
                    assert(d.row==8);
                    capture("rp-list",true);
                } else if (loginStep==3 && d.id==72) {
                    mp_keypress(MP_RIGHT,t);
                    capture("rp-rules",true);
                    assert(d.row>0);
                    auto& vm=pc_scm::runtime();
                    static uint8_t back[]={0x47,11,scm::PARAM_INT8,0,0x4e,0};
                    assert(vm.openBuffer(back,sizeof back,128));
                    int tid=vm.startThread(0,0,"RPBACK");
                    assert(tid>=0);
                    vm.update(0);
                    assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult && d.id<0);
                    ++loginStep;
                    continue;
                } else if (loginStep==4 && d.id==71) {
                    assert(d.row==0);
                    mp_keypress(MP_UP,t);
                    assert(d.row==9);
                } else if (loginStep==5 && g.selecting && g.focus>=0) {
                    capture("rp-confirm",true);
                } else continue;
                mp_keypress(MP_ACCEPT,t);
                ++loginStep;
                continue;
            }
            if (t==250 && mp_connecting()) capture("class",true);
            if (getenv("PC_TEST_CLASS_CAMERA") && t%250==0 && t<=750) {
                mp_camera saved;
                assert(mp_connect_view(&view,&saved));
                assert(fabsf(view.x-2488.2f)<.01f && fabsf(view.y+1664.f)<.01f &&
                       fabsf(view.z-13.65f)<.01f && fabsf(view.yaw-1.5707963f)<.01f);
                mp_restore_view(&view,&saved);
                if (t==500) {
                    assert(pc_ped::networkSkin(287,0)>=pc_ped::Models);
                    capture("class-army",true);
                }
                if (t<750) {
                    mp_keypress(t==250 ? MP_RIGHT : MP_LEFT,t);
                    continue;
                }
            }
            if (getenv("PC_TEST_MP_INTERIORS") && mp_game::radarSession().phase==mp::Phase::Selecting) {
                previewRemoval=mp_removed(1211,2495,-1660,13);
                if (!previewRemoval) continue;
                assert(!mp_removed(1212,2495,-1660,13));
            }
            if (t%250==0 && mp_connecting()) mp_keypress(MP_ACCEPT,t);
        }
        assert(!mp_connecting() && mp_playing() && !view.draw_vehicle && view.draw_peds && view.draw_peds!=peds);
        pc_actions controls{};
        for(int i=0;i<100;i++){
            SDL_Delay(10);t+=10;
            mp_tick(t,&view);
            pc_play_move(&view,&controls,0,0,0,.01f);
        }
        assert(mp_playing() && isfinite(player::g.z));
        if (!getenv("PC_TEST_MP_PICKUPS")) assert(player::g.health==100);
        fprintf(stderr,"Network spawn %.2f %.2f %.2f\n",player::g.x,player::g.y,player::g.z);
        assert(player::g.x!=before.x || player::g.y!=before.y);
        if (getenv("PC_TEST_MP_KEYS")) {
            const auto& session=mp_game::radarSession();
            auto poll=[&](int frames) {
                for (int i=0;i<frames;i++) {
                    SDL_Delay(12);
                    mp_tick(t+=12,&view);
                    if (!mp_modal() && !mp_typing()) pc_play_move(&view,&controls,0,0,0,.012f);
                }
            };
            pc_sample_pad(SA_INPUT_JUMP,0,-1,.5f,.25f,-.5f);
            auto& vm=pc_scm::runtime();
            constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
            static uint8_t query[]={
                0x94,4,I,0,G,64,0,G,68,0,G,72,0,G,76,0,
                0xe2,0,I,0,I,14,G,80,0,0xe1,0,I,0,I,14,0x4e,0
            };
            assert(vm.openBuffer(query,sizeof query,128));
            int tid=vm.startThread(0,0,"PAD");
            assert(tid>=0);
            vm.update(0);
            assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult);
            assert(vm.globalInt(64)==-128 && vm.globalInt(68)==64 &&
                   vm.globalInt(72)==32 && vm.globalInt(76)==-64 && vm.globalInt(80)==255);
            pc_sample_pad(0,0,0,0,0,0);
            poll(20);
            for (int mode=0;mode<3;mode++) {
                if (mode) {
                    mp_chat_open(); mp_text("/tests"); mp_chat_send();
                    poll(15);
                    assert(session.dialog.id==31);
                    for (int j=0;j<mode;j++) mp_keypress(MP_DOWN,t);
                    mp_keypress(MP_ACCEPT,t);
                    poll(50);
                    assert(session.riding && session.seat==unsigned(mode-1));
                }
                unsigned start=session.lines;
                unsigned key=pc_touch_key(40+80*mode,40,320,240);
                pc_sample_pad(0,key|PAD_ACTION|PAD_BEHIND|PAD_RIGHT,-1,.5f,0,0);
                pc_sample_pad(0,0,0,0,0,0);
                poll(30);
                char expect[96];
                snprintf(expect,sizeof expect,"KEYS state=%d mask=%u ud=64 lr=-128",mode+1,key+16897);
                bool pressed=false,released=false;
                for (unsigned i=start;i<session.lines;i++) {
                    auto text=session.history[i%mp::Session::History].text;
                    if (strstr(text,expect)) pressed=true;
                    if (pressed && strstr(text,"mask=0 ud=0 lr=0")) released=true;
                }
                assert(pressed && released);

                // While held, opening chat must release controls even in a car.
                start=session.lines;
                const unsigned held=mode ? SA_INPUT_HORN|SA_INPUT_JUMP : SA_INPUT_DUCK|SA_INPUT_WALK;
                pc_sample_pad(held,0,0,0,0,0);
                poll(15);
                mp_chat_open();
                poll(15);
                mp_chat_cancel();
                assert(session.lines==start+2);
                assert(strstr(session.history[start%mp::Session::History].text,
                              mode ? "mask=130 " : "mask=1026 "));
                assert(strstr(session.history[(start+1)%mp::Session::History].text,"mask=0 "));
            }
            fprintf(stderr,"Server key sync and SCM controls OK\n");
            mp_close();
            return;
        }
        if (spawnFlow) {
            const auto& g=mp_game::radarSession();
            assert(loginStep==4 && !g.spectating && !mp_modal() && spawnOpcode(false));
            assert(g.spawn.skin==23 && fabsf(player::g.x-2497)<.1f);
            fprintf(stderr,"Server spawn %s OK\n",spawnFlow);
            mp_close();
            return;
        }
        if (account) {
            const auto& g=mp_game::radarSession();
            assert(loginStep==4 && !mp_modal() && !*mp_draft());
            assert(g.spawn.skin==23 && fabsf(player::g.x-2497)<.1f);
            assert(g.money==(returning ? 275u : 120u));
            if (!returning) {
                mp_chat_open(); mp_text("/tests"); mp_chat_send();
                for (int i=0;i<200 && g.money!=275;i++) { SDL_Delay(10); mp_tick(t+=10,&view); }
                assert(g.money==275);
            }
            fprintf(stderr,"Roleplay %s skin %u cash %u OK\n",account,g.spawn.skin,g.money);
            mp_close();
            return;
        }
        if (getenv("PC_TEST_MP_RP")) {
            assert(loginStep==6 && !mp_modal() && !mp_typing() && !*mp_draft());
            fprintf(stderr,"Roleplay login and character selection OK\n");
            mp_close();
            return;
        }
        // Finish the server modal before testing chat input.
        if (getenv("PC_TEST_MP_UI")) {
            auto poll=[&]() {
                for (int i=0;i<40;i++) { SDL_Delay(10); mp_tick(t+=10,&view); }
            };
            assert(mp_modal() && !mp_typing());
            const int screens[][2]={{400,240},{960,544},{800,600},{1280,720},{1366,749},{1920,1080}};
            const auto& ui=mp_game::radarSession();
            for (auto& screen:screens) {
                float w=screen[0],h=screen[1],scale=fminf(w/960,h/720);
                // Header, first row and second row of the server's two-item list.
                assert(!mp_pointer(w/2,h/2-42*scale,w,h,1));
                assert(mp_pointer(w/2,h/2-6*scale,w,h,1) && ui.dialog.row==0);
                assert(mp_pointer(w/2,h/2+25*scale,w,h,1) && ui.dialog.row==1);
                assert(!mp_pointer(0,h/2,w,h,1));
                pc_mp_ui::DeathLayout feed(w/scale,h/scale,16);
                char name[28];
                const float span=feed.fit(name,"WWWWWWWWWWWWWWWWWWWWWWWW");
                assert(span<=feed.nameWidth+.01f && fabsf(span-pc_text_width(name,16,27))<.01f);
                assert(feed.center+feed.causeWidth/2+6+span<=w/scale-15);
                assert(feed.step>=feed.size*pc_mp_ui::GlyphHeight+2);
                assert(pc_mp_ui::chatSize(21,22)*pc_mp_ui::GlyphHeight+2<=22.01f);
            }
            capture("dialog",true);
            mp_keypress(MP_ACCEPT,t);
            poll();
            assert(mp_dialog_input());
            pc_mp_text_focus();
            for (char ch:"Tester!") if (ch) {
                SDL_Event key{},text{};
                key.type=SDL_KEYDOWN;
                key.key.keysym.sym=ch;
                text.type=SDL_TEXTINPUT;
                text.text.text[0]=ch;
                assert(SDL_PushEvent(&key)==1 && SDL_PushEvent(&text)==1);
                SDL_Event event;
                while (SDL_PollEvent(&event)) pc_mp_dialog_event(SDL_GL_GetCurrentWindow(),&event);
                assert(SDL_IsTextInputActive());
            }
            pc_mp_menu_key(SDLK_BACKSPACE);
            assert(!strcmp(mp_draft(),"Tester"));
            pc_mp_menu_key(SDLK_HOME);
            pc_mp_menu_key(SDLK_LEFT);
            pc_mp_menu_key(SDLK_RIGHT);
            pc_mp_menu_key(SDLK_DELETE);
            assert(!strcmp(mp_draft(),"Tster") && mp_chat_cursor()==1);
            mp_text("e");
            pc_mp_menu_key(SDLK_END);
            assert(!strcmp(mp_draft(),"Tester") && mp_chat_cursor()==6);
            capture("input",true);
            pc_mp_menu_key(SDLK_RETURN);
            assert(!SDL_IsTextInputActive());
            poll();
            assert(mp_dialog_input() && ui.dialog.id==44);
            mp_text("Draft");
            mp_keypress(MP_BACK,t);
            poll();
            assert(mp_modal() && !mp_typing());
            SDL_Event mouse{};
            mouse.type=SDL_MOUSEBUTTONDOWN;
            mouse.button.button=SDL_BUTTON_LEFT;
            auto* win=SDL_GL_GetCurrentWindow();
            assert(win && pc_mp_dialog_event(win,&mouse));
            poll();
            assert(mp_modal());
            for (auto& screen:screens) {
                float w=screen[0],h=screen[1];
                assert(mp_pointer(101*w/640,121*h/448,w,h,0));
                assert(ui.focus>=0 && !strcmp(ui.labels[ui.focus].text,"Select me"));
                assert(!mp_pointer(99*w/640,121*h/448,w,h,0));
                assert(!mp_pointer(201*w/640,121*h/448,w,h,0));
                assert(!mp_pointer(101*w/640,119*h/448,w,h,0));
                assert(!mp_pointer(101*w/640,120*h/448+21*w/640,w,h,0));
            }
            assert(mp_pointer(218,219,1366,749,0));
            assert(!mp_pointer(1360,100,1366,749,0));
            mouse.type=SDL_MOUSEMOTION;
            mouse.motion.x=110; mouse.motion.y=104;
            assert(pc_mp_dialog_event(win,&mouse));
            capture("selection",true);
            mouse.type=SDL_MOUSEBUTTONDOWN;
            mouse.button.button=SDL_BUTTON_LEFT;
            mouse.button.x=110; mouse.button.y=104;
            assert(pc_mp_dialog_event(win,&mouse));
            poll();
            assert(mp_selecting_labels());
            mouse.type=SDL_MOUSEBUTTONUP;
            assert(pc_mp_dialog_event(win,&mouse));
            poll();
            assert(mp_playing() && !mp_modal());
        }
        const unsigned savedPage=mp::text::page;
        for (unsigned cp : {1250u,1251u,1252u}) {
            mp::text::page=cp;
            mp_chat_open();
            mp_text(cp==1250 ? "Łódź" : cp==1251 ? "Привет" : "Grüße");
            const char* expected=cp==1250 ? "\xa3\xf3\x64\x9f" : cp==1251 ?
                "\xcf\xf0\xe8\xe2\xe5\xf2" : "Gr\xfc\xdf" "e";
            assert(!strcmp(mp_draft(),expected));
            pc_mp_menu_key(SDLK_LEFT);
            mp_text("!");
            assert(mp_draft()[strlen(expected)-1]=='!');
            mp_chat_delete();
            assert(!strcmp(mp_draft(),expected));
            mp_chat_cancel();
        }
        mp::text::page=savedPage;
        if (getenv("PC_TEST_CLIENT_CHAT")) {
            auto send=[](const char* line) {
                mp_chat_open();
                mp_text(line);
                mp_chat_send();
                assert(!mp_typing());
            };
            const auto& session=mp_game::radarSession();
            send("/FPSLIMIT 35");
            assert(mp_fps_limit()==35);
            send("/fpslimit 19");
            send("/fpslimit 60bad");
            assert(mp_fps_limit()==35);
            send("/pagesize 10");
            send("/fontsize 1");
            send("/timestamp");
            for (int i=1;i<=105;i++) {
                char message[64];
                snprintf(message,sizeof message,"Line %d: {6DEFBE}Chat history",i);
                mp_chat_notice(message);
            }
            const auto& newest=session.history[(session.lines-1)%mp::Session::History];
            assert(strlen(newest.timestamp)==11 && newest.count==1);
            mp_chat_scroll(-1);
            capture("scroll",true);
            mp_chat_scroll(1);
            send("/screenshot");
            capture("live",true);
            mp_capture_frame(captureWidth,captureHeight);
            mp_chat_toggle();
            capture("hidden",true);
            mp_chat_toggle();
            send("Test chat");
            send("/tests");
            mp_chat_open();
            mp_text("Unfinished");
            mp_chat_recall(-1);
            assert(!strcmp(mp_draft(),"Test chat"));
            mp_chat_recall(1);
            assert(!strcmp(mp_draft(),"Unfinished"));
            mp_chat_cancel();
            assert(!mp_quit_requested());
            send("/q");
            assert(mp_quit_requested());
            puts("Local commands, chat history, timestamp, screenshot and quit OK");
            return;
        }
        if (const char* role=getenv("PC_TEST_MP_MELEE")) {
            const bool attacker=!strcmp(role,"shooter");
            const auto& session=mp_game::radarSession();
            auto& p=player::g;
            view.yaw=p.heading=0;
            pc_walk_resume(2495,attacker ? -1663.5f : -1662.3f,p.z);
            mp_chat_open(); mp_text("/unarmed"); mp_chat_send();
            auto advance=[&] {
                SDL_Delay(17);
                mp_tick(t+=17,&view);
                pc_play_move(&view,&controls,0,0,0,1.f/60);
                assert(mp_playing());
            };
            // Both clients must have streamed each other before the first swing.
            bool ready=false;
            for (int i=0;i<1800 && !ready;i++) {
                advance();
                for (const auto& r:session.peers)
                    if (r.id==(attacker ? 0 : 1) && r.synced && !r.weapon && !p.weaponType) ready=true;
            }
            assert(ready && !p.weaponType);
            for (int i=0;i<45;i++) advance();
            bool fell=false,rose=false;
            for (int i=0;i<540;i++) {
                controls.attack=attacker && i<85;
                advance();
                int pose=pc_actor_motion();
                if (attacker) {
                    for (auto& r:session.peers) if (r.id==0) {
                        fell|=r.animation==1208;
                        rose|=fell && r.animation==1156;
                    }
                } else {
                    fell|=pose==PC_KNOCKDOWN;
                    rose|=fell && pose==PC_GETUP_FRONT;
                }
                if (rose && i>260 && !player::isDown()) break;
            }
            fprintf(stderr,"Combat melee %s fall %d rise %d hp %d\n",role,fell,rose,int(session.health));
            assert(fell && rose && !player::isDown());
            assert(session.health==(attacker ? 100 : 84));
            return;
        }
        if (const char* role=getenv("PC_TEST_MP_COMBAT")) {
            fprintf(stderr,"Combat lag mode %u\n",mp_game::radarSession().settings.lagComp);
            const bool shooter=!strcmp(role,"shooter");
            auto step=[&](int n) {
                while (n--) {
                    SDL_Delay(15);
                    mp_tick(t+=15,&view);
                    pc_play_move(&view,&controls,0,0,0,.015f);
                    col::update(player::g.x,player::g.y,player::g.z);
                }
                assert(mp_playing());
            };
            auto cover=[] {
                for (const auto& car:pc_car::cars) if (car.exists) return true;
                return false;
            };
            auto& p=player::g;
            if (!shooter) pc_walk_resume(2495,-1656.5f,p.z);
            int index=-1;
            for (int i=0;i<1500 && index<0;i++) {
                step(1);
                for (int j=0;j<mp_game::capacity();j++)
                    if (auto* peer=mp_game::actor(j); peer && fabsf(peer->y-p.y)>5) { index=j; break; }
            }
            assert(index>=0 && cover());
            if (getenv("PC_TEST_MP_VEHICLE_SHOTS")) {
                mp_chat_open(); mp_text("/vehicle_ready"); mp_chat_send();
                int slot=-1;
                for (int i=0;i<300 && slot<0;i++) {
                    step(1);
                    for (int j=0;j<pc_car::Capacity;j++) {
                        const auto& c=pc_car::cars[j];
                        if (c.exists && (shooter ? c.remoteDriver : c.occupied)) slot=j;
                    }
                }
                assert(slot>=0);
                auto& car=pc_car::cars[slot];
                step(40);
                if (shooter) {
                    const auto& hub=pc_car::modelFor(car.type).wheel[0];
                    for (bool wheel:{false,true}) {
                        float local[]={wheel ? hub[0] : 0.f,wheel ? hub[1] : 0.f,wheel ? hub[2]+car.travel[0] : 0.f};
                        mp::HitFrame({car.x,car.y,car.z,car.heading*57.29578f,0,car.pitch,car.roll}).world(local);
                        float end[]={car.x+local[0],car.y+local[1],car.z+local[2]};
                        float start[]={p.x,p.y,end[2]};
                        mp_game::fire(-1,22,start,end,slot+1);
                        step(35);
                    }
                }
                for (int i=0;i<200 && !car.burst;i++) step(1);
                step(15);
                fprintf(stderr,"Combat car HP %d tyre %d\n",int(car.health),int(car.burst));
                assert(car.health==992 && car.burst==1);
                step(40);
                return;
            }
            auto trace=[&](bool fire,float height,float lead=0.f) {
                auto* peer=mp_game::actor(index);
                assert(peer);
                const float a[]={p.x,p.y,p.z+height};
                float x=peer->x+lead-a[0],y=peer->y-a[1],z=peer->z+(peer->duck ? .65f : height)-a[2];
                float distance=sqrtf(x*x+y*y+z*z),depth=30;
                float yaw=atan2f(x,y),pitch=atan2f(-z,hypotf(x,y));
                int victim=pc_weapons::cameraTrace(a,yaw,pitch,depth,0);
                if (fire && victim==index+1) {
                    float b[]={a[0]+x*depth/distance,a[1]+y*depth/distance,a[2]+z*depth/distance};
                    mp_game::fire(index,22,a,b,0);
                }
                return victim;
            };
            if (shooter) {
                assert(p.weaponType==22);
                step(20);
                assert(trace(false,.65f)<0);
                const auto& session=mp_game::radarSession();
                mp_chat_open(); mp_text("/slide"); mp_chat_send();
                const mp::Scene::Object* crate=nullptr;
                for (int i=0;i<200 && !crate;i++) {
                    step(1);
                    for (const auto& o:session.scene.objects)
                        if (o.id>=0 && o.model==1271 && o.duration && o.pos[1]>-1660.5f) crate=&o;
                }
                assert(crate && session.dynamicCover);
                const auto then=t;
                const float oldY=crate->pos[1];
                step(15);
                assert(crate->pos[1]-oldY>.9f);
                auto blocked=[&](float y,mp::ImpactTime time) {
                    const float a[]={2488,y,13.5f},b[]={2490,y,13.5f};
                    return session.dynamicCover(a,b,0,0,t,time);
                };
                assert(blocked(oldY,{then,true}));
                assert(!blocked(crate->pos[1],{then,true}));
                assert(!blocked(oldY,{}));
                fprintf(stderr,"Combat moving crate verified at %u ms delay\n",unsigned(t-then));
                mp_chat_open(); mp_text("/clear"); mp_chat_send();
            }
            for (int i=0;i<350 && cover();i++) step(1);
            assert(!cover());
            if (shooter) {
                int phases=0,last=-30;
                float previousX=p.x;
                // The target renders every fifth step to sample hit poses. Allow
                // software rendering to reach the jump before timing out.
                for (int i=0;i<1500 && phases!=15;i++) {
                    step(1);
                    auto* peer=mp_game::actor(index);
                    assert(peer);
                    const bool moving=peer->x>previousX+.002f && peer->speed>.4f;
                    previousX=peer->x;
                    int phase=peer->duck ? 2 : peer->z>p.z+.45f ? 4 : moving ? 1 : i<50 ? 8 : 0;
                    if (!phase || (phase&phases) || i-last<24) continue;
                    if (phase==1 && peer->x<p.x+.8f) continue; // Wait for actual lateral travel.
                    capture("combat",true);
                    // The running head leads the root. Find its silhouette
                    // in the test only, then fire one normal camera ray.
                    float lead=0;
                    if (phase==1) {
                        float left=1,right=-1;
                        for (int k=-6;k<=10;k++) if (trace(false,1.66f,k*.05f)==index+1) {
                            left=fminf(left,k*.05f);
                            right=fmaxf(right,k*.05f);
                        }
                        if (left>right) continue;
                        lead=(left+right)*.5f;
                    }
                    if (trace(true,phase==1 ? 1.66f : 1.05f,lead)==index+1) {
                        phases|=phase;
                        last=i;
                        fprintf(stderr,"Combat hit phase %d at %.2f %.2f %.2f\n",phase,peer->x,peer->y,peer->z);
                    }
                }
                assert(phases==15);
                step(70);
                mp_chat_open(); mp_text("/drive"); mp_chat_send();
                for (int i=0;i<200 && !pc_car::current().occupied;i++) step(1);
                assert(pc_car::current().occupied);
                step(10);
                rollout(&t);
                step(20);
            } else {
                bool reacted=false;
                for (int i=-60;i<350;i++) {
                    controls={};
                    if (i>=0 && i<65) controls.world_x=1;
                    controls.duck=i==85 || i==165;
                    controls.jump=i==210;
                    step(1);
                    // Populate the receiving client's local hit history.
                    if (i%5==0) pc_world_draw(&view,captureWidth,captureHeight);
                    float weight=0;
                    auto part=mp_game::hitReaction(nullptr,weight);
                    if (part) {
                        assert(part>=3 && part<=9 && weight>0 && weight<=1);
                        // SCM 031D and the attacker query must see the same shot as RPC 115.
                        const auto& damage=pc_scm::runtime().damage;
                        assert(damage.matchesCause(scm::Parent::Char,1,22));
                        assert(damage.byChar(1,mp_game::actorHandle(index),nullptr));
                        reacted=true;
                    }
                }
                assert(reacted);
                fprintf(stderr,"Combat health %.2f\n",p.health);
                assert(p.health<100 && p.health>=67);
            }
            mp_close();
            return;
        }
        if (getenv("PC_TEST_CLASS_CAMERA")) assert(fabsf(player::g.x-2495.f)<.01f);
        if (getenv("PC_TEST_MP_STUNTS")) {
            const auto& g=mp_game::radarSession();
            auto poll=[&](int frames) {
                for (int i=0;i<frames;i++) {
                    SDL_Delay(16); t+=16;
                    mp_tick(t,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
                assert(mp_playing());
            };
            auto button=[&](int row) {
                mp_chat_open(); mp_text("/tests"); mp_chat_send(); poll(18);
                assert(g.selecting && mp_pointer(510,82+16.5f*row,640,448,1));
                poll(35);
            };
            auto demo=[&](int row) {
                mp_chat_open(); mp_text("/tests"); mp_chat_send(); poll(18);
                assert(g.selecting && mp_pointer(34,82+16.5f*row,640,448,1));
                poll(35);
                assert(!g.selecting);
            };
            if (getenv("PC_TEST_LEGACY_MENU")) {
                mp_chat_open(); mp_text("/tests"); mp_chat_send(); poll(18);
                assert(g.selecting && mp_pointer(34,60,640,448,1));
                poll(24);
                assert(mp_server_menu() && !g.selecting && g.menu()->columns==2);
                mp_scores(1);
                assert(!mp_scores_open() && g.menuRow==0 && !strcmp(g.menu()->header[1],"Status"));
                capture("garage-menu",true);
                assert(!mp_pointer(480,316,960,720,1) && g.menuRow==0);
                mp_keypress(MP_DOWN,t);
                assert(g.menuRow==2);
                mp_keypress(MP_DOWN,t);
                assert(g.menuRow==0);
                mp_keypress(MP_UP,t);
                assert(g.menuRow==2);
                mp_keypress(MP_ACCEPT,t);
                poll(24);
                assert(mp_server_menu() && g.menu()->columns==1 && g.menuRow==0);
                capture("options-menu",true);
                assert(mp_pointer(480,240,960,720,1));
                poll(24);
                assert(mp_server_menu() && g.menu()->columns==2);
                mp_keypress(MP_BACK,t);
                poll(24);
                assert(!mp_modal() && g.lines && !strcmp(g.history[(g.lines-1)%mp::Session::History].text,"Menu exit received."));
                if (getenv("PC_TEST_MP_SCORES")) {
                    assert(g.id==1 && !strcmp(g.nickname(0),"WatchTarget"));
                    mp_chat_open(); mp_text("/scoretest"); mp_chat_send(); poll(18);
                    mp_scores(1);
                    poll(205);
                    assert(mp_scores_open() && g.scores[1].points==-42 && g.scores[0].known);
                    // Player name ascending, then signed score descending.
                    assert(mp_pointer(200,90,640,360,1));
                    assert(mp_pointer(200,115,640,360,1));
                    assert(mp_pointer(390,90,640,360,1));
                    assert(mp_pointer(200,115,640,360,2) && mp_scores_open());
                    assert(mp_pointer(200,115,640,360,1));
                    assert(mp_pointer(200,115,640,360,2) && !mp_scores_open());
                    poll(15);
                    mp_scores(1);
                    poll(205);
                    assert(g.scores[1].points==-35);
                    mp_keypress(MP_DOWN,t);
                    mp_keypress(MP_DELETE,t);
                    mp_keypress(MP_DELETE,t);
                    mp_keypress(MP_ACCEPT,t);
                    assert(!mp_scores_open());
                    poll(20);
                }
                fprintf(stderr,"Legacy menus: click, blocked row, navigation, reopen and exit OK\n");
                return;
            }
            if (const char* role=getenv("PC_TEST_MP_KNIFE")) {
                bool attacker=!strcmp(role,"attacker");
                button(attacker ? 17 : 18);
                assert(g.team==0 && g.armour==50);
                view.yaw=0;
                if (attacker) {
                    assert(player::g.weaponType==4);
                    for (int i=0;i<400 && mp_game::knifeTarget(0)<0;i++) poll(1);
                    assert(mp_game::knifeTarget(0)>=0 && mp_game::knifeTarget(3.14f)<0);
                    pc_actions stab{};
                    stab.aim=stab.attack=1;
                    pc_play_move(&view,&stab,0,0,0,1.f/60);
                    poll(5);
                    assert(pc_actor_motion()==PC_STEALTH);
                    // Incoming damage must cancel the paired action before contact.
                    mp_game::heavyImpact(1,1,35,1);
                    poll(1);
                    assert(pc_actor_motion()==PC_HURT);
                    poll(24);
                    pc_play_move(&view,&stab,0,0,0,1.f/60);
                    poll(5);
                    assert(pc_actor_motion()==PC_STEALTH);
                    // Break contact before the lethal frame, then retry.
                    float previousX=player::g.x;
                    player::g.x+=4;
                    pc_play_move(&view,&controls,0,0,0,1.f/60);
                    assert(pc_actor_motion()!=PC_STEALTH);
                    player::g.x=previousX;
                    poll(14);
                    pc_play_move(&view,&stab,0,0,0,1.f/60);
                    poll(5);
                    assert(pc_actor_motion()==PC_STEALTH);
                    const char* clip="KILL_Knife_Player";
                    assert(mp_game::animationCommand(1,0x0611,clip,0));
                    assert(mp_game::animationCommand(1,0x0613,clip,0)>0);
                    assert(fabsf(mp_game::animationCommand(1,0x061a,clip,0)-160000.f/60)<1);
                    poll(180);
                    assert(!g.dead() && pc_actor_motion()!=PC_STEALTH);
                } else {
                    // The second process still has to load its world and
                    // stream in. Do not charge loading to the attack timer.
                    bool hit=false,streamed=false;
                    for (int i=0;i<1500 && !streamed;i++) {
                        poll(1);
                        hit|=pc_actor_motion()==PC_STABBED;
                        for (const auto& peer:g.peers) if (peer.id>=0 && peer.synced) streamed=true;
                    }
                    assert(streamed);
                    for (int i=0;i<600 && !g.dead();i++) {
                        poll(1);
                        hit|=pc_actor_motion()==PC_STABBED;
                    }
                    assert(hit && g.dead() && g.knifeDeath && g.lastWeapon==4 && pc_actor_motion()==PC_KNIFE_DOWN);
                }
                fprintf(stderr,"Paired team knife %s OK\n",role);
                return;
            }
            if (getenv("PC_TEST_MP_WRECK")) {
                assert(g.team==255);
                demo(20); assert(g.team==0);
                demo(20); assert(g.team==1);
                demo(20); assert(g.team==255);
                demo(21);
                int i=0;
                while (i<mp::Session::MaxCars && g.cars[i].model!=400) ++i;
                assert(i<mp::Session::MaxCars);
                const auto& v=g.cars[i];
                const auto& car=pc_car::cars[i];
                assert(v.hp==125 && car.health==125 && car.burnTicks>0 && !v.deathReported);
                for (int t=0;t<340 && car.health;t++) poll(1);
                assert(!v.deathReported && !v.hp && !car.health && car.wreckTicks);
                demo(21);
                assert(v.hp==1000 && car.health==1000 && !car.wreckTicks && !car.damaged && !car.missing);
                assert(g.riding==v.id && !g.seat);
                demo(21);
                assert(!g.riding && v.hp==125 && !v.deathReported);
                for (int t=0;t<340 && !v.deathReported;t++) poll(1);
                assert(v.deathReported && !v.hp && !car.health && car.wreckTicks);
                poll(40);
                demo(21);
                assert(!v.id && !car.exists);
                puts("Team switch 255/0/1/255, timed wreck and stream-out OK");
                return;
            }
            if (getenv("PC_TEST_MP_TUNING")) {
                using namespace pc_car;
                demo(19);
                poll(80);
                int i=0;
                while (i<Capacity && g.cars[i].model!=560) ++i;
                assert(i<Capacity);
                const auto& c=cars[i];
                fprintf(stderr,"Sultan model %d job %d kit",modelFor(c.type).ide.id,c.paintjob);
                for (auto part:c.mods.fitted) fprintf(stderr," %d",part);
                fputc('\n',stderr);
                assert(modelFor(c.type).ide.id==560 && c.paintjob==0 && paintReady(560,0));
                assert(c.mods.fitted[2]==139 && c.mods.fitted[3]==27 && c.mods.fitted[12]==74);
                assert(c.mods.fitted[13]==29 && c.mods.fitted[14]==170 && c.mods.fitted[15]==142);
                assert(c.mods.hydraulics() && c.mods.boostTicks==600);
                for (int part:{27,28,29,74,139,142,170,11}) assert(upgradeReady(part));
                auto inspect=[&](const char* label) {
                    view.x=c.x-4; view.y=c.y-4; view.z=c.z+1.7f;
                    view.yaw=.78539816f; view.pitch=.24f;
                    capture(label);
                };
                inspect("tuned");
                demo(19);
                assert(c.primaryColor==3 && c.secondaryColor==6 && c.paintjob==1 && paintReady(560,1));
                inspect("repaint");
                demo(19);
                for (auto part:c.mods.fitted) assert(!part);
                assert(!c.mods.boostTicks && c.paintjob==-1 && !paintReady(560,1));
                inspect("stock");
                demo(19);
                assert(!g.cars[i].id && !c.exists);
                puts("Sultan stream, kit, remaps, colours, component removal and despawn OK");
                return;
            }
            if (getenv("PC_TEST_MP_STREAM")) {
                pc_visibility::View frustum;
                frustum.begin(1,2,3,0,0,.75f,2,100,false);
                assert(frustum.distanceSquared(1,12,3,1)==100);
                assert(frustum.distanceSquared(1,-2,3,1)<0);
                assert(frustum.distanceSquared(17,12,3,1)>=0);
                assert(frustum.distanceSquared(19,12,3,1)<0);
                assert(frustum.distanceSquared(1,105,3,1)<0);
                frustum.begin(0,0,0,1.5707963f,-.7853982f,.2f,1,100,true);
                assert(frustum.distanceSquared(10,0,10,1)>=0);
                assert(frustum.distanceSquared(10,0,0,1)<0);
                auto counts=[&](int& cars,int& objects) {
                    cars=objects=0;
                    for (const auto& c:g.cars) if (c.id) ++cars;
                    for (const auto& o:g.scene.objects) if (o.id>=0) ++objects;
                };
                auto measure=[&](const char* phase) {
                    int actors=0,exact=0;
                    for (const auto& a:g.actors) if (a.id>=0) {
                        ++actors;
                        if (pc_ped::cachedSkin(a.pos.skin)>=0) ++exact;
                    }
                    uint64_t start=0;
                    for (int frame=-12;frame<40;frame++) {
                        if (!frame) start=SDL_GetPerformanceCounter();
                        mp_tick(t+=16,&view);
                        pc_play_move(&view,&controls,0,0,0,.016f);
                        pc_world_draw(&view,640,360);
                        pc_hud_draw(&view,640,360,.016f);
                        glFinish();
                    }
                    double ms=25.0*(SDL_GetPerformanceCounter()-start)/SDL_GetPerformanceFrequency();
                    rusage stats{};
                    assert(!getrusage(RUSAGE_SELF,&stats));
                    fprintf(stderr,"Stream %s: %.2f ms/frame, peak RSS %ld KiB, session %zu bytes, exact actor skins %d/%d\n",
                            phase,ms,stats.ru_maxrss,sizeof(g),exact,actors);
                    const auto drawn=pc_visibility::vehicles;
                    fprintf(stderr,"Vehicles full=%u low=%u culled=%u\n",drawn.full,drawn.low,drawn.culled);
                    if (!strcmp(phase,"crowd")) {
                        assert(actors>=24 && exact==actors);
                        assert(drawn.full+drawn.low+drawn.culled==mp::Session::MaxCars);
                    }
                };
                measure("baseline");
                int baseCars,baseObjects,cars,objects;
                counts(baseCars,baseObjects);
                for (int round=0;round<2;round++) {
                    demo(18);
                    poll(35);
                    counts(cars,objects);
                    fprintf(stderr,"Streamed %d cars, %d objects\n",cars,objects);
                    assert(cars==std::min(baseCars+63,mp::Session::MaxCars) && objects==baseObjects+36);
                    measure("crowd");
                    if (!round) {
                        // Look south over the rows of parked cars, then
                        // away. A visibility change must not unload them.
                        const mp_camera saved{view.x,view.y,view.z,view.yaw,view.pitch};
                        view.x=2491; view.y=-1640; view.z=31;
                        view.yaw=3.14159265f; view.pitch=.45f;
                        pc_world_draw(&view,640,360);
                        readFrame("vehicle-lod");
                        const auto seen=pc_visibility::vehicles;
                        fprintf(stderr,"Overlook full=%u low=%u culled=%u\n",seen.full,seen.low,seen.culled);
                        assert(seen.full && seen.low);
                        view.yaw=0;
                        pc_world_draw(&view,640,360);
                        assert(pc_visibility::vehicles.culled>=seen.full+seen.low);
                        mp_restore_view(&view,&saved);
                    }
                    for (int i=0;i<mp::Session::MaxCars;i++) if (g.cars[i].id)
                        assert(pc_car::cars[i].exists && g.carSlot[g.cars[i].id]==i+1);
                    for (int i=0;i<mp::Scene::Capacity;i++) if (g.scene.objects[i].id>=0)
                        assert(g.scene.findSlot(g.scene.objects[i].id)==i);
                    demo(18);
                    poll(10);
                    counts(cars,objects);
                    assert(cars==baseCars && objects==baseObjects);
                }
                // Reproduce handheld cache pressure with the Linux asset loader.
                pc_ped::clearSkins();
                unsigned ids[13]{},used=0;
                for (unsigned id=1;id<300 && used<10;id++)
                    if (id!=74 && pc_ped::cachedSkin(id)<0) ids[used++]=id;
                assert(used==10);
                ids[10]=ids[11]=ids[12]=ids[9];
                for (int i=0;i<8;i++) pc_ped::requestSkins(view.world,ids,13,2,8);
                for (int i=0;i<7;i++) assert(pc_ped::cachedSkin(ids[i])>=0);
                assert(pc_ped::cachedSkin(ids[9])>=0 && pc_ped::cachedSkin(ids[7])<0);
                assert(pc_ped::networkSkin(ids[7],7)>=0);
                pc_ped::requestSkins(view.world,ids,8,2,8);
                assert(pc_ped::cachedSkin(ids[7])>=0 && pc_ped::cachedSkin(ids[9])<0);
                pc_ped::clearSkins();
                puts("Streaming menu, slot reuse, shared skins and model restoration OK");
                return;
            }
            if (getenv("PC_TEST_MP_PLATFORM")) {
                auto& p=player::g;
                demo(17);
                poll(15);
                int id=mp_game::surfObject();
                fprintf(stderr,"Object %d at %.3f %.3f %.3f\n",id,p.x,p.y,p.z);
                assert(id>0 && !pc_car::surfCar());
                int slot=g.scene.findSlot(id);
                assert(slot>=0);
                const auto& obj=g.scene.objects[slot];
                float dz=p.z-obj.pos[2],start=p.y;
                for (int i=0;i<160;i++) {
                    poll(1);
                    float angle=obj.rot[2]*.01745329252f;
                    assert(mp_game::surfObject()==id && fabsf(p.z-obj.pos[2]-dz)<.03f);
                    assert(fabsf(p.x-obj.pos[0]-.2f*cosf(angle))<.04f);
                    assert(fabsf(p.y-obj.pos[1]-.2f*sinf(angle))<.04f);
                }
                assert(p.y>start+2 && obj.rot[2]>30);
                pc_actions hop{}; hop.jump=1;
                pc_play_move(&view,&hop,0,0,0,1.f/60);
                // CTaskSimpleJump::Launch keeps the planted foot on the deck
                // until takeoff. Check both sides of that transition.
                assert(mp_game::surfObject()==id && !player::inAir());
                for (int i=0;i<36 && !player::inAir();++i) {
                    assert(mp_game::surfObject()==id);
                    poll(1);
                }
                fprintf(stderr,"Platform takeoff motion=%d air=%d support=%d\n",
                        pc_actor_motion(),player::inAir(),mp_game::surfObject());
                assert(player::jumping() && !mp_game::surfObject());
                demo(17);
                assert(g.scene.findSlot(id)<0);
                demo(17);
                assert(mp_game::surfObject()>0);
                demo(17);
                assert(!mp_game::surfObject());
                puts("Object surfing rotation, lift, jump, removal and recreation OK");
                return;
            }
            if (getenv("PC_TEST_MP_FIGHT")) {
                for (int pass=1;pass<=6;pass++) {
                    const int group=pass%6;
                    auto& style=pc_fight::styles[group];
                    mp_chat_open(); mp_text("/tests"); mp_chat_send(); poll(18);
                    assert(g.selecting && mp_pointer(34,82+16.5f*16,640,448,1));
                    poll(16);
                    assert(g.dialog.id==814);
                    for (int i=0;i<group;i++) mp_keypress(MP_DOWN,t);
                    mp_keypress(MP_ACCEPT,t);
                    poll(18);
                    fprintf(stderr,"Style %u, received %u, weapon %d\n",style.id,g.fightingStyle,player::g.weaponType);
                    assert(g.fightingStyle==style.id && pc_fight::active()==group);
                    pc_actions swing{};
                    swing.attack=1;
                    unsigned seen=0;
                    for (int i=0;i<240 && seen<style.count;i++) {
                        SDL_Delay(17); t+=17;
                        mp_tick(t,&view);
                        pc_play_move(&view,&swing,0,0,0,1.f/60);
                        if (pc_actor_motion()!=PC_PUNCH1+int(seen)) continue;
                        if (group) assert(pc_fight::duration(group,seen)>0);
                        fprintf(stderr,"Strike %s frame %d\n",style.names[seen],i);
                        seen++;
                    }
                    assert(seen==style.count);
                    poll(90);
                }
                return;
            }
            mp_chat_open(); mp_text("/tests"); mp_chat_send(); poll(20);
            capture("test-menu",true);
            assert(g.selecting && mp_pointer(510,60,640,448,1));
            poll(20);
            assert(g.dialog.id==815);
            capture("audio-menu",true);
            mp_keypress(MP_ACCEPT,t);
            poll(20);
            assert(g.dialog.id<0);
            demo(14);
            capture("textdraw",true);
            demo(14);
            demo(15);
            capture("sign",true);
            demo(15);
            for (bool pass:{false,true,false}) {
                button(16);
                float a[]={2495,-1664.5f,14.1f},b[]={2495,-1666.5f,14.1f};
                col::Hit h;
                bool solid=col::castSegment(a,b,h),camera=col::castCamera(a,b,h);
                fprintf(stderr,"crate pass=%d solid=%d camera=%d\n",pass,solid,camera);
                assert(solid && camera!=pass);
            }
            button(14);
            auto& c=pc_car::current();
            assert(g.riding && !g.seat && g.world.stunts && pc_car::modelFor(c.type).bike());
            // Exercise the real controller before injecting exact contact durations.
            const auto parked=c;
            for (int i=0;i<100;i++)
                pc_play_move(&view,&controls,SA_INPUT_UP|SA_INPUT_NOSE_UP,0,0,1.f/60);
            auto& live=pc_scm::runtime().stunts;
            fprintf(stderr,"Bike speed %.2f pitch %.2f contacts %d stunt %d\n",c.speed,c.pitch,c.contacts,int(live.active));
            assert(live.active==scm::StuntStats::Wheelie);
            c.speed=16;
            for (int i=0;i<32;i++)
                pc_play_move(&view,&controls,SA_INPUT_DOWN|SA_INPUT_NOSE_DOWN,0,0,1.f/60);
            assert(live.active==scm::StuntStats::Stoppie);
            c=parked;
            auto perform=[&](bool front,int frames) {
                auto& stats=pc_scm::runtime().stunts;
                c.speed=6;
                c.contacts=5; c.pitch=0;
                mp_game::stuntStep();
                const auto kind=front ? scm::StuntStats::Stoppie : scm::StuntStats::Wheelie;
                c.contacts=front ? 1 : 4;
                c.pitch=front ? -.4f : .4f;
                for (int i=0;i<frames;i++) { c.x-=.1f; mp_game::stuntStep(); }
                assert(stats.active==kind && abs(stats.last[kind].ms-frames*1000/60)<=1);
                assert(fabsf(stats.last[kind].distance-frames*.1f)<.1f);
                c.contacts=5; c.pitch=0;
                mp_game::stuntStep();
                assert(stats.active==scm::StuntStats::None);
                unsigned paid=g.money;
                mp_game::stuntStep();
                assert(g.money==paid);
            };
            unsigned start=g.money;
            perform(false,299);
            assert(g.money==start);
            perform(false,300);
            assert(g.money==start+6);
            start=g.money;
            perform(true,119);
            assert(g.money==start);
            perform(true,120);
            assert(g.money==start+6);
            const auto bikeType=c.type;
            for (const auto& other:pc_car::cars)
                if (other.exists && !pc_car::modelFor(other.type).specialized()) { c.type=other.type; break; }
            assert(c.type!=bikeType);
            for (int side:{-1,1}) for (int frames:{119,120}) {
                start=g.money;
                c.contacts=side<0 ? 5 : 10;
                c.roll=side*.45f;
                for (int i=0;i<frames;i++) { c.x-=.1f; mp_game::stuntStep(); }
                assert(live.active==scm::StuntStats::TwoWheels);
                c.contacts=15; c.roll=0;
                mp_game::stuntStep();
                assert(g.money==start+(frames==120 ? 7 : 0));
            }
            c.type=bikeType;
            button(15);
            assert(!g.world.stunts);
            start=g.money;
            perform(false,300);
            assert(g.money==start);
            mp_close();
            return;
        }
        if (getenv("PC_TEST_MP_RADIO")) {
            const auto& g=mp_game::radarSession();
            auto poll=[&](int frames) {
                for (int i=0;i<frames;i++) {
                    SDL_Delay(16); t+=16;
                    mp_tick(t,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
                assert(mp_playing());
            };
            auto button=[&](int row) {
                mp_chat_open(); mp_text("/tests"); mp_chat_send(); poll(18);
                assert(g.selecting && mp_pointer(510,82+16.5f*row,640,448,1));
                poll(20);
            };
            button(11);
            assert(mp_modal() && g.stream.ask && !pc_stream::played());
            capture("audio-permission",true);
            mp_keypress(MP_ACCEPT,t);
            poll(65);
            fprintf(stderr,"Radio frames %u source %s\n",pc_stream::played(),g.stream.origin);
            assert(!mp_modal() && !g.stream.spatial && pc_stream::played()>4096);
            button(12);
            assert(!mp_modal() && g.stream.spatial && g.stream.range==22 && g.stream.x==2499);
            poll(55);
            assert(pc_stream::played()>4096);
            button(13);
            unsigned stopped=pc_stream::played();
            poll(10);
            assert(!g.stream.url[0] && stopped==pc_stream::played());
            button(11);
            poll(50);
            assert(pc_stream::played()>4096);
            mp_close();
            assert(!g.allowedAudio[0] && !g.stream.url[0]);
            return;
        }
        if (getenv("PC_TEST_MP_EDITOR")) {
            const auto& g=mp_game::radarSession();
            auto cmd=[&](const char* text,int frames=25) {
                if (*text) { mp_chat_open(); mp_text(text); mp_chat_send(); }
                for (int i=0;i<frames;i++) {
                    SDL_Delay(16); t+=16;
                    mp_tick(t,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
                assert(mp_playing());
                fprintf(stderr,"editor %s mode %u slot %d last %s\n",text,g.editor.mode,g.editor.slot,
                    g.lines ? g.history[(g.lines-1)%g.History].text : "");
            };
            auto reply=[&](const char* expected) {
                cmd("");
                assert(!mp_modal() && g.lines && strstr(g.history[(g.lines-1)%g.History].text,expected));
            };
            cmd("/tests");
            assert(g.selecting && mp_pointer(510,82+16.5f*6,640,448,1));
            cmd("");
            assert(mp_object_editor()==27);
            capture("pick",true);
            assert(mp_pointer(396,163,640,360,1));
            cmd("");
            assert(mp_object_editor()==117 && !g.editor.local);
            int slot=g.editor.slot;
            assert(mp_pointer(480,680,960,720,1));
            assert(g.scene.objects[slot].pos[0]>2497.05f);
            capture("edit",true);
            mp_keypress(MP_BACK,t);
            reply("response 0 x 2497.00");
            assert(g.scene.objects[slot].pos[0]==2497);
            cmd("/localedit");
            assert(g.editor.local);
            mp_keypress(MP_UP,t);
            mp_keypress(MP_RIGHT,t);
            mp_keypress(MP_ACCEPT,t);
            reply("response 1 x 2493.50 rz 5.00");
            cmd("/hat");
            assert(mp_object_editor()==116);
            for (int i=0;i<3;i++) mp_keypress(MP_UP,t);
            mp_keypress(MP_RIGHT,t);
            // Bone transforms are exported during the actor draw for the next frame.
            pc_world_draw(&view,640,360);
            cmd("",3);
            assert(g.scene.objects[g.editor.slot].sampled);
            int count=0;
            auto* placements=mp_placements(&count);
            bool cone=false;
            for (int i=0;i<count;i++) if (placements[i].model==1238) cone=true;
            assert(cone);
            capture("accessory",true);
            mp_keypress(MP_ACCEPT,t);
            reply("response 1 scale 1.01");
            cmd("/timeout");
            mp_keypress(MP_LEFT,t);
            cmd("",140);
            assert(!mp_modal() && g.scene.objects[slot].pos[0]==2497);
            auto& vm=pc_scm::runtime();
            static uint8_t code[256]{};
            assert(vm.openBuffer(code,sizeof code,128));
            auto opcode=[&](bool attached) {
                int n=0;
                code[n++]=attached ? 0xce : 0xcd; code[n++]=11;
                auto integer=[&](int i) {
                    code[n++]=scm::PARAM_INT16;
                    code[n++]=uint8_t(i); code[n++]=uint8_t(i>>8);
                };
                auto real=[&](float f) {
                    code[n++]=scm::PARAM_FLOAT;
                    memcpy(code+n,&f,4); n+=4;
                };
                if (attached) {
                    integer(1); integer(0); integer(1238); integer(2);
                    for (int i=0;i<9;i++) real(i<6 ? 0 : 1.25f);
                } else {
                    integer(0); integer(g.editor.original.id); integer(1);
                    real(2497.5f); real(-1661); real(13.5f); real(0); real(0); real(90);
                }
                code[n++]=0x4e; code[n++]=0;
                int tid=vm.startThread(0,0,"EDIT");
                assert(tid>=0);
                vm.update(0);
                assert(!vm.thread(tid)->faulted && !vm.thread(tid)->active);
            };
            cmd("/edit"); opcode(false);
            reply("response 1 x 2497.50 rz 90.00");
            cmd("/hat"); opcode(true);
            reply("response 1 scale 1.25");
            mp_close();
            return;
        }
        if (getenv("PC_TEST_MP_VISIBILITY")) {
            const auto& session=mp_game::radarSession();
            const auto& vis=session.visibility;
            const auto& peer=session.scores[1];
            auto cmd=[&](const char* s,int frames=20) {
                if (*s) { mp_chat_open(); mp_text(s); mp_chat_send(); }
                for (int i=0;i<frames;i++) {
                    SDL_Delay(16); t+=16;
                    mp_tick(t,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
                fprintf(stderr,"%s marker %d %d %d target %u %u %u %u camera %.2f\n",
                    s,peer.marked,peer.x,peer.y,vis.last[0],vis.last[1],vis.last[2],vis.last[3],session.preview.eye.x);
                assert(mp_playing());
            };
            cmd("",160);
            assert(vis.mode==1 && vis.tags && vis.distance==42 && vis.targeting);
            assert(peer.marked && peer.x==2495 && peer.y==-1659);
            float mx,my;
            assert(session.radarPlayer(1,mx,my));
            cmd("/hide"); assert(peer.hiddenTag && peer.alpha && session.radarPlayer(1,mx,my));
            cmd("/show"); assert(!peer.hiddenTag);
            cmd("/off"); assert(!peer.alpha && !session.radarPlayer(1,mx,my));
            cmd("/on",85); assert(peer.alpha && session.radarPlayer(1,mx,my));
            cmd("/track");
            float x=session.preview.eye.x;
            cmd("",35);
            assert(session.preview.camera && session.preview.eye.x>x+.4f);
            cmd("/reset"); assert(session.preview.object<0 && !session.preview.camera);
            auto check=[&](const char* button,const char* expected) {
                cmd(button);
                unsigned lines=session.lines;
                cmd("/read");
                assert(session.lines>lines);
                assert(!strcmp(session.history[(session.lines-1)%mp::Session::History].text,expected));
            };
            check("/actor","Camera object 65535 vehicle 65535 player 65535 actor 0");
            check("/car","Camera object 65535 vehicle 1 player 65535 actor 65535");
            check("/crate","Camera object 1 vehicle 65535 player 65535 actor 65535");
            // This open.mp version reads the weapon player from its camera
            // player getter. Check the actual RPC 168 slot independently.
            cmd("/peer");
            assert(vis.last[2]==1);
            auto readWeapon=[&](const char* expected) {
                const unsigned lines=session.lines;
                cmd("/weaponids");
                assert(session.lines>lines);
                const auto* line=session.history[(session.lines-1)%mp::Session::History].text;
                fprintf(stderr,"Weapon target check: %s, expected %s\n",line,expected);
                assert(!strcmp(line,expected));
            };
            readWeapon("Weapon player 65535 actor 65535");
            cmd("/reset");
            cmd("/pistol");
            assert(!vis.targeting && player::g.weaponType==22);
            auto checkWeapon=[&](float x,bool aiming,const char* expected) {
                controls.aim=aiming;
                controls.free_aim=1;
                const float dx=x-player::g.x,dy=-1659.f-player::g.y;
                // The free-aim camera sits 0.95 m right of the player.
                view.yaw=atan2f(dx,dy)-asinf(.95f/hypotf(dx,dy));
                view.pitch=.045f;
                cmd("",15);
                readWeapon(expected);
            };
            checkWeapon(2492,true,"Weapon player 65535 actor 0");
            checkWeapon(2495,true,"Weapon player 1 actor 65535");
            checkWeapon(2495,false,"Weapon player 65535 actor 65535");
            cmd("/reset"); assert(vis.targeting);
            cmd("/pausepeer",215);
            assert(session.peerSlot[1]);
            const auto& remote=session.peers[session.peerSlot[1]-1];
            assert(session.playerPaused(remote));
            assert((remote.team==0 && peer.rgb==0x28AAFF) || (remote.team==1 && peer.rgb==0xFF6040));
            cmd("",90);
            assert(!session.playerPaused(remote));
            puts("Radar visibility, team colour, paused peer and resumed sync OK");
            mp_close();
            return;
        }
        if (getenv("PC_TEST_MP_PHYSICS")) {
            auto& p=player::g;
            bool sawExit=false;
            auto cmd=[&](const char* s,int frames=25,unsigned heldKeys=0) {
                if (*s) { mp_chat_open(); mp_text(s); mp_chat_send(); }
                for (int i=0;i<frames;i++) {
                    SDL_Delay(16); t+=16;
                    mp_tick(t,&view);
                    if (pc_car::current().stage==pc_car::Stage::Leave) {
                        assert(mp_game::radarSession().riding);
                        sawExit=true;
                    }
                    pc_play_move(&view,&controls,heldKeys,0,0,.016f);
                }
                auto& c=pc_car::current();
                fprintf(stderr,"%s xyz %.2f %.2f %.2f gravity %.3f HP %d $%d car %d velocity %.2f spin %.2f\n",
                        s,p.x,p.y,p.z,mp_game::gravityScale(),int(p.health),int(p.money),c.occupied,c.vertical,c.yawRate);
                assert(mp_playing());
            };
            assert(fabsf(mp_game::gravityScale()-1)<.001f);
            cmd("/fractional");
            assert(fabsf(p.health-.75f)<.001f && fabsf(p.armour-125.5f)<.001f);
            assert(!mp_game::radarSession().dead());
            cmd("/resethealth");
            assert(p.health==100 && !p.armour);
            cmd("/low");
            assert(fabsf(mp_game::gravityScale()-.5f)<.001f);
            cmd("/bounds");
            float z=p.z;
            const auto& session=mp_game::radarSession();
            auto armed=*pc_weapons::inventory(1);
            armed.selected=22;
            pc_scm::applyGear(armed,false);
            assert(p.weaponType==22);
            cmd("/launch");
            const auto& warning=session.banners[5];
            assert(p.z>z+.5f && p.x<2495.8f && p.x>2488);
            assert(!p.weaponType && !session.gear.selected && session.gear.ammo(22)==armed.ammo(22));
            assert(warning.duration==1000 && strstr(warning.text,"~r~world boundries"));
            // Exercise the other three edges and a stationary out-of-area warp.
            float x=2487,y=-1664,vx=-4,vy=2,vz=-2;
            assert(mp_game::enforceBounds(x,y,z,vx,vy,vz) && x==2488 && vx==10 && vy==2 && vz==5);
            y=-1657;
            assert(mp_game::enforceBounds(x,y,z,vx,vy,vz) && y==-1658 && vx==10 && vy==-10);
            y=-1671;
            assert(mp_game::enforceBounds(x,y,z,vx,vy,vz) && y==-1670 && vy==10);
            x=2501; vx=vz=0;
            assert(!mp_game::enforceBounds(x,y,z,vx,vy,vz) && x==2496 && !vx && !vz);
            // Clear before hitting the opposite wall and restarting the timer.
            cmd("/clear",125);
            assert(!*warning.text);
            x=2501; vx=4;
            assert(!mp_game::enforceBounds(x,y,z,vx,vy,vz) && x==2501 && vx==4);
            cmd("/normal");
            cmd("/boom");
            assert(p.health>0 && p.health<100);
            cmd("/ghost");
            assert(mp_game::ghostCars());
            auto testOverlap=[] {
                for (auto& other:pc_car::cars) if (other.exists && &other!=&pc_car::current())
                    return pc_car::overlaps(other,pc_car::current());
                return false;
            };
            cmd("/car",60);
            assert(pc_car::current().occupied && !testOverlap());
            cmd("/exitcar",155);
            assert(sawExit && !session.riding && !pc_car::current().occupied);
            cmd("/launch",5);
            cmd("/freeze",10);
            assert(!session.controllable && p.z>12.6f);
            const float frozenX=p.x,frozenZ=p.z;
            cmd("",20);
            assert(p.x==frozenX && p.z==frozenZ);
            cmd("/unfreeze",90);
            assert(session.controllable && p.z<frozenZ);
            cmd("/car",45);
            cmd("/floor",60);
            assert(!session.riding && !session.findZ && fabsf(p.x-2495)<.2f && fabsf(p.z-12.4f)<.4f);
            cmd("/car",60);
            cmd("/solid");
            assert(testOverlap());
            impactComparison();
            const unsigned driven=session.riding;
            assert(driven && !session.seat);
            cmd("/markveh");
            assert(pc_car::current().objective && pc_car::current().access.lock==scm::CarAccess::Locked);
            cmd("/moveveh");
            assert(fabsf(pc_car::current().x-2493)<.3f && fabsf(pc_car::current().y+1664)<.3f);
            cmd("/turnveh");
            assert(cosf(pc_car::current().heading)<-.99f && session.riding==driven && !session.seat);
            cmd("/unlockveh");
            assert(!pc_car::current().objective && pc_car::current().access.lock==scm::CarAccess::Unlocked);
            cmd("/fractionalcar");
            assert(pc_car::current().health==999.75f);
            cmd("/ghost");
            cmd("/bonus");
            int cash=p.money;
            z=p.z;
            cmd("/boost");
            assert(p.z>z+1 && pc_car::vx(pc_car::current())>5);
            cmd("/spin");
            assert(fabsf(pc_car::current().yawRate)>1);
            cmd("",100);
            assert(int(p.money)>cash);
            cmd("/solid");
            assert(!mp_game::ghostCars());
            cmd("/nobonus");
            cash=p.money;
            cmd("/boost",140);
            assert(int(p.money)==cash);
            cmd("/reset",60);
            cmd("/car",60);
            cmd("/bounds");
            cmd("/boost",25);
            assert(pc_car::current().occupied && pc_car::vx(pc_car::current())<0);
            assert(*warning.text && p.x<2496);
            cmd("/clear");
            cmd("/low");
            cmd("/ghost");
            cmd("/station",95);
            cmd("/train",45);
            auto& engine=pc_car::current();
            assert(session.riding && engine.scriptMotion && pc_car::modelFor(engine.type).ide.id==538);
            cmd("/railmove",25);
            assert(fabsf(engine.y+1634.89f)<2 && engine.x<2216);
            const float initial=engine.y;
            cmd("",90,SA_INPUT_UP);
            assert(engine.speed>1 && engine.y>initial+.9f);
            x=engine.x; y=engine.y;
            for (unsigned n=1;n<=3;n++) {
                int slot=-1;
                for (int j=0;j<pc_car::Capacity;j++) if (session.cars[j].id==session.riding+n) slot=j;
                assert(slot>=0);
                const auto& coach=pc_car::cars[slot];
                const float gap=hypotf(coach.x-x,coach.y-y);
                assert(coach.scriptMotion && pc_car::modelFor(coach.type).ide.id==570 && gap>8 && gap<35);
                x=coach.x; y=coach.y;
            }
            cmd("",115,SA_INPUT_DOWN);
            assert(engine.speed<0);
            mp_close();
            assert(mp_game::gravityScale()==1 && !mp_game::ghostCars());
            return;
        }
        if (getenv("PC_TEST_MP_ACTORS")) {
            constexpr int h=mp::Session::ActorBase;
            auto cmd=[&](const char* s) {
                if (*s) { mp_chat_open(); mp_text(s); mp_chat_send(); }
                // Stream changes are dispatched on the server's own timer.
                const bool hide=!strcmp(s,"/hide") || !strcmp(s,"/destroy");
                for (int k=0;k<160;k++) {
                    SDL_Delay(16); t+=16; mp_tick(t,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                    if (k>=30 && (mp_game::remote(h)==nullptr)==hide) break;
                }
                auto* a=mp_game::remote(h);
                fprintf(stderr,"Actor %s model %d HP %d\n",s,a ? a->model : -1,a ? a->health : 0);
                if (*s) capture(s+1,true);
                return a;
            };
            auto* a=cmd("");
            assert(a && a->model==285 && a->health==100 && !mp_game::remote(1001));
            cmd("/hudtest");
            assert(mp_game::radarSession().icons[99].sprite==35 && mp_game::radarSession().icons[98].rgba==0x00ff00ff);
            assert(aebank::find(59,12,false)>=0);
            cmd("/spatial");
            assert(aebank::find(39,33,false)>=0);
            cmd("/clearicons");
            assert(mp_game::radarSession().icons[99].sprite<0 && mp_game::radarSession().icons[98].sprite<0);
            cmd("/walk");
            assert(mp_game::animationCommand(h,0x0611,"walk_civi",0));
            assert(mp_game::animationCommand(h,0x062e,nullptr,0x0812)==1);
            assert(mp_game::animationCommand(h,0x062e,nullptr,0x0605)==7);
            cmd("/stop");
            assert(mp_game::animationCommand(h,0x062e,nullptr,0x0812)==7);
            cmd("/timed");
            assert(mp_game::animationCommand(h,0x062e,nullptr,0x0812)==1);
            cmd(""); cmd("");
            assert(!mp_game::animationCommand(h,0x0611,"walk_civi",0));
            a=cmd("/move"); assert(a && fabsf(a->x-2493)<.01f);
            a=cmd("/turn"); assert(a && fabsf(a->heading-1.570796f)<.01f);
            assert(cmd("/protect")->rules&scm::EntityRules::Invulnerable);
            mp_game::heavyImpact(1,h,16,25);
            assert(cmd("")->health==100);
            assert(cmd("/expose")->rules==scm::EntityRules::NoCritical);
            mp_game::heavyImpact(1,h,16,25);
            assert(cmd("")->health==75);
            cmd("/walk");
            a=cmd("/killactor");
            assert(!a->health && a->motion==pc_ped::Down);
            assert(mp_game::animationCommand(h,0x062e,nullptr,0x0812)==7);
            mp_game::heavyImpact(1,h,16,25);
            assert(cmd("/heal")->health==100);
            assert(!mp_game::animationCommand(h,0x0611,"walk_civi",0));
            assert(!cmd("/hide"));
            assert(cmd("/show"));
            assert(!cmd("/destroy"));
            assert(cmd("/create"));
            for (auto test : {std::pair<const char*,int>{"/smoke",149}, {"/ogloc",293}, {"/extra",311}}) {
                a=cmd(test.first);
                assert(a && a->model==test.second);
                assert(pc_ped::cachedSkin(test.second)>=0);
            }
            cmd("/bot");
            const auto& session=mp_game::radarSession();
            int bot=-1;
            for (int attempt=0;attempt<6 && bot<0;attempt++) {
                for (const auto& r:session.peers) if (r.id>=0) {
                    fprintf(stderr,"Peer %d %s npc %d skin %u\n",r.id,session.nickname(r.id),session.scores[r.id].npc,r.to.skin);
                    if (!strcmp(session.nickname(r.id),"Walker23") && mp_game::remote(1001+r.id)) bot=r.id;
                }
                if (bot<0) cmd("");
            }
            assert(bot>=0 && session.scores[bot].npc);
            const int handle=1001+bot;
            auto* walker=mp_game::remote(handle);
            assert(walker && walker->model==285 && walker->health>0);
            const float begin=walker->x;
            cmd("/jog"); cmd("");
            walker=mp_game::remote(handle);
            assert(walker && walker->x>begin+.5f && walker->speed>0);
            cmd("/botkill");
            walker=mp_game::remote(handle);
            assert(!walker || !walker->health);
            cmd("/botremove");
            assert(!mp_game::remote(handle) && !session.scores[bot].npc);
            assert(mp_game::remote(h) && mp_game::remote(h)->health==100);
            mp_close();
            assert(!mp_game::remote(h));
            return;
        }
        if (getenv("PC_TEST_MP_INTERIORS")) {
            auto visit=[&](const char* cmd,int area,float x,float y,float z) {
                mp_chat_open(); mp_text(cmd); mp_chat_send();
                for (int i=0;i<65;i++) {
                    SDL_Delay(16); t+=16; mp_tick(t,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                    if (i%10==0) capture(cmd+1,true);
                }
                const auto& p=player::g;
                fprintf(stderr,"%s area %d at %.2f %.2f %.2f, %u colliders\n",cmd,world::area(),
                        p.x,p.y,p.z,col::stats().nearCount);
                assert(world::area()==area && hypotf(p.x-x,p.y-y)<1 && fabsf(p.z-z)<1);
                col::Hit floor{};
                assert(!col::nearPending() && col::groundAt(p.x,p.y,p.z+.2f,p.z-.2f,floor));
            };
            visit("/house",3,2496,-1695,1014);
            visit("/burger",10,363,-75,1001);
            visit("/lspd",6,247,64,1003);
            visit("/findz",0,2495,-1663.5f,12.5f);
            const auto& session=mp_game::radarSession();
            assert(!session.findZ && fabsf(session.spawn.z-player::g.z-1.5f)<.2f);
            visit("/outside",0,2495,-1663.5f,12.5f);
            auto pump=[&](const char* cmd) {
                if (cmd) { mp_chat_open(); mp_text(cmd); mp_chat_send(); }
                for (int i=0;i<35;i++) { SDL_Delay(16); t+=16; mp_tick(t,&view); }
            };
            auto worldCheck=[&](bool alternate) {
                bool original=false,replacement=false,actor=false;
                for (const auto& v:session.cars) if (v.id) {
                    original|=v.model==411;
                    replacement|=v.model==451;
                }
                for (const auto& a:session.actors) if (a.id>=0 && a.pos.skin==285) actor=true;
                assert(!world::area() && original!=alternate && replacement==alternate && actor==alternate);
            };
            worldCheck(false);
            visit("/world1",0,2495,-1663.5f,12.5f);
            worldCheck(true);
            assert(previewRemoval && mp_removed(1211,2495,-1660,13));
            visit("/world0",0,2495,-1663.5f,12.5f);
            worldCheck(false);
            int car=-1;
            for (int i=0;i<pc_car::Capacity;i++) if (session.cars[i].model==411) car=i;
            assert(car>=0 && pc_car::cars[car].exists);
            pump("/hidecar");
            assert(session.cars[car].interior==3 && !pc_car::cars[car].exists);
            pump("/sharedcar");
            assert(session.cars[car].interior==13 && pc_car::cars[car].exists);
            pump("/showcar");
            assert(session.cars[car].id && pc_car::cars[car].exists);
            pump("/plate");
            assert(!strcmp(pc_car::cars[car].plate.text,"SAN 2026"));
            capture("plate",true);
            pump("/newplate");
            assert(!strcmp(pc_car::cars[car].plate.text,"OPEN 123"));
            capture("newplate",true);
            pump("/resetcam");
            if (getenv("PC_TEST_AUDIO")) {
                pump("/report");
                assert(aebank::find(151,7,false)>=0 && aebank::find(150,4,false)>=0);
                assert(aebank::find(147,51,false)>=0);
                assert(aesound::playing(32001,aesound::OWNER_SCRIPT));
            }
            mp_scores(1); capture("network",true); mp_scores(0);
            auto cash=session.money;
            mp_map_toggle();
            assert(mp_map_open());
            capture("fullmap",true);
            assert(mp_pointer(580,410,960,720,1));
            pump(nullptr);
            assert(!mp_map_open() && session.money==cash+73);
            visit("/food",10,363,-75,1001);
            assert(mp_modal() && !strcmp(pc_scm::runtime().loadedShopName(),"FDBURG"));
            mp_keypress(MP_ACCEPT,t);
            assert(session.money==4998 && session.health==70);
            mp_keypress(MP_BACK,t);
            pump("/arms");
            assert(mp_modal() && !strcmp(pc_scm::runtime().loadedShopName(),"AMMUN1"));
            capture("arms",true);
            int ammo=session.gear.ammo(22);
            mp_keypress(MP_ACCEPT,t);
            pump(nullptr);
            assert(session.money==4800 && session.gear.ammo(22)==ammo+30);
            mp_keypress(MP_BACK,t);
            visit("/house",3,2496,-1695,1014);
            assert(!pc_scm::runtime().loadedShop());
            visit("/outside",0,2495,-1663.5f,12.5f);
            if (getenv("PC_TEST_MP_CLIPS")) {
                char lib[28]{};
                bool owned=false;
                int block=-1;
                unsigned total=0,missing=0;
                for (unsigned i=1;*mp::animationName(i);++i) {
                    const char* name=mp::animationName(i);
                    const char* sep=strchr(name,':');
                    assert(sep && sep>name && size_t(sep-name)<sizeof lib);
                    if (strlen(lib)!=size_t(sep-name) || strncmp(lib,name,sep-name)) {
                        if (owned) animstore::removeScriptBlock(lib);
                        memcpy(lib,name,sep-name);
                        lib[sep-name]=0;
                        block=animstore::scriptBlock(lib);
                        owned=block<0;
                        if (owned) {
                            animstore::requestScriptBlock(lib);
                            animstore::serviceScriptBlocks();
                            block=animstore::scriptBlock(lib);
                        }
                    }
                    auto* clip=block<0 ? nullptr : animstore::acquire(block,sep+1);
                    ++total;
                    if (clip) animstore::release(clip);
                    else { fprintf(stderr,"Missing animation %s\n",name); ++missing; }
                }
                if (owned) animstore::removeScriptBlock(lib);
                fprintf(stderr,"Verified %u of %u animation indices\n",total-missing,total);
                assert(total && !missing);
            }
            pump("/manual");
            int targetHandle=-1;
            for (int i=0;i<=3;i++) {
                if (i) pump(nullptr);
                for (const auto& a:session.actors) if (a.id>=0 && a.pos.skin==285)
                    targetHandle=mp::Session::ActorBase+a.id;
                if (targetHandle>=0 && mp_game::remote(targetHandle)) break;
            }
            assert(targetHandle>=0);
            auto* target=mp_game::remote(targetHandle);
            assert(target);
            capture("manual-target",true);
            int targetIndex=0;
            while (targetIndex<mp_game::capacity() && mp_game::actor(targetIndex)!=target) ++targetIndex;
            float origin[]={target->x,target->y-4,target->z+1.2f},direction[]={0,1,0},distance=10;
            assert(mp_game::traceBody(targetIndex,origin,direction,distance));
            assert(distance>3 && distance<5);
            assert(player::g.weaponType==22);
            pc_actions pad{};
            pad.aim=1;
            float yaw=0,pitch=0;
            pc_weapons::tick(pad,yaw,pitch);
            assert(pc_weapons::aiming() && yaw==0 && pitch==0);
            assert(pc_weapons::reticleOffset(view,360)==0);
            pc_weapons::tick({},yaw,pitch);
            if (getenv("PC_TEST_MP_FISH")) {
                pump("/fish");
                assert(mp_game::animationCommand(1,0x0611,"FishingIdle",0));
                assert(mp_game::animationCommand(targetHandle,0x0611,"FishingIdle",0));
                capture("fishing",true);
            }
            pump("/poses");
            assert(mp_game::animationCommand(1,0x0611,"dnce_m_a",0));
            assert(mp_game::animationCommand(targetHandle,0x0611,"walk_civi",0));
            for (int i=0;i<3;i++) pump(nullptr);
            assert(!mp_game::animationCommand(1,0x0611,"dnce_m_a",0));
            assert(!mp_game::animationCommand(targetHandle,0x0611,"walk_civi",0));
            // Send the driver command through the SCM host and RPC 50.
            auto& vm=pc_scm::runtime();
            static uint8_t command[]={0xf9,0x0a,scm::PARAM_PASCAL_STR,7,
                '/','d','r','i','v','e','r',scm::PARAM_END,0x4e,0};
            assert(vm.openBuffer(command,sizeof command,128));
            int driver=vm.startThread(0,0,"DRIVER");
            assert(driver>=0);
            vm.update(0);
            assert(!vm.thread(driver)->faulted && !vm.thread(driver)->active);
            pump(nullptr);
            assert(session.riding && !session.seat && pc_car::selected>=0);
            for (int i=0;i<12;i++) {
                SDL_Delay(16); t+=16; mp_tick(t,&view);
                mp_game::drive(0,0,0,0);
            }
            const int h=pc_car::selected+1;
            assert(session.cars[h-1].model==560);
            static uint8_t tune[256]{};
            assert(vm.openBuffer(tune,sizeof tune,128));
            int n=0;
            auto word=[&](int v) { tune[n++]=v; tune[n++]=v>>8; };
            auto param=[&](int v) { tune[n++]=scm::PARAM_INT16; word(v); };
            auto shopEvent=[&](int entering) {
                word(0x0AFC); param(session.riding); param(4); param(entering); param(3);
            };
            shopEvent(1);
            word(0x0229); param(h); param(45); param(120);
            word(0x06ED); param(h); param(1);
            word(0x06E7); param(h); param(1010);
            tune[n++]=scm::PARAM_LOCAL_VAR; word(0);
            word(0x004E);
            int tid=vm.startThread(0,0,"TUNE");
            assert(tid>=0);
            vm.update(0);
            assert(!vm.thread(tid)->faulted && !vm.thread(tid)->active);
            const auto& local=pc_car::cars[h-1];
            fprintf(stderr,"SCM tuning %d %d %d %d\n",local.primaryColor,local.secondaryColor,local.paintjob,local.mods.fitted[8]);
            assert(local.primaryColor==45 && local.secondaryColor==120 && local.paintjob==1 && local.mods.fitted[8]==11);
            cash=session.money;
            pump(nullptr);
            pump(nullptr);
            assert(session.money==cash+1111);
            n=0;
            shopEvent(0); word(0x004E);
            tid=vm.startThread(0,0,"EXIT");
            assert(tid>=0);
            vm.update(0);
            pump(nullptr);
            assert(session.money==cash+11111);
            const auto& tuned=session.cars[h-1];
            assert(tuned.primary==45 && tuned.secondary==120 && tuned.paintjob==1 && tuned.upgrades[8]==11);
            auto road=[] {
                for (int i=0;i<20;i++) {
                    col::update(2495,-1663.5f,13);
                    if (!col::nearPending()) break;
                }
                col::Hit hit{};
                assert(!col::nearPending());
                return col::groundAt(2495,-1663.5f,13,12,hit);
            };
            assert(world::area()==0 && road());
            pump("/removefloor");
            assert(mp_removed(1,2495,-1663.5f,13) && !road());
            mp_close();
            assert(world::area()==0 && !mp_removed(1211,2495,-1660,13) && road());
            return;
        }
        if (const char* expected=getenv("PC_TEST_MP_GAIT")) {
            // R5 alias overrides measured via GetPlayerAnimationIndex.
            assert(pc_ped::gaitClip(5,PC_RUN).id==1226);
            assert(pc_ped::gaitClip(65,PC_RUN).id==1276 && pc_ped::femaleSkin(65));
            assert(pc_ped::gaitClip(299,PC_RUN).id==1224);
            for (unsigned id=1;id<=311;id++) {
                if (id==74) continue;
                for (int motion=PC_IDLE;motion<=PC_SPRINT;motion++) {
                    auto c=pc_ped::gaitClip(id,motion);
                    if (!c.clip) fprintf(stderr,"Missing gait skin %u motion %d\n",id,motion);
                    assert(c.clip && pc_ped::gaitAnimation(c.id));
                }
            }
            for (unsigned skin=300;skin<=311;skin++) {
                const unsigned run=skin==308 ? 1280 : skin>=306 && skin<=309 ? 1276 : 1249;
                assert(pc_ped::gaitClip(skin,PC_RUN).id==run);
            }
            const bool cj=!strcmp(expected,"player");
            assert(mp_game::gaitSkin()==(cj ? 0u : unsigned(mp_game::localSkin())));
            const unsigned player[]={1189,1266,1231,1246},swat[]={1189,1257,1249,1247};
            const unsigned civilian[]={1189,1257,1224,1247},sexy[]={1275,1286,1280,1279};
            const auto* ids=cj ? player : !strcmp(expected,"swat") ? swat :
                            !strcmp(expected,"sexywoman") ? sexy : civilian;
            for (int motion:{PC_IDLE,PC_WALK,PC_RUN,PC_SPRINT}) {
                pc_actor_tick(motion==PC_IDLE ? PC_WALK : PC_IDLE,0);
                pc_actor_tick(motion,0);
                const auto id=ids[motion];
                const auto* name=strchr(mp::animationName(id),':')+1;
                assert(pc_ped::activeGaitId()==id && pc_actor_query(0x0611,name));
                const int duration=lroundf(pc_actor_query(0x061a,name)*.06f);
                assert(duration>0);
                for (int i=1;i<=duration;i++) {
                    const unsigned contact=pc_actor_tick(motion,1.f/60);
                    const unsigned feet=unsigned(i==(duration+14)/15)+2u*(i==(17*duration+29)/30);
                    assert(contact==(motion==PC_IDLE ? 0 : feet));
                    assert(fabsf(pc_actor_phase()-float(i%duration)/duration)<.001f);
                    if (i==duration/2) {
                        mp_tick(t+=50,&view);
                        assert(mp_game::animationCommand(1,0x0613,name,0)==pc_actor_phase());
                        fprintf(stderr,"Skin %d motion %d animation %u %s ticks %d\n",
                            mp_game::localSkin(),motion,id,name,duration);
                        if (motion==PC_RUN) capture("gait-run");
                    }
                }
            }
            pc_actor_tick(PC_IDLE,1.f/60);
            assert(pc_actor_query(0x0611,"run_stop"));
            for (int i=0;i<100;i++) pc_actor_tick(PC_IDLE,1.f/60);
            assert(pc_ped::activeGaitId()==ids[PC_IDLE]);
            pc_actor_tick(PC_SPRINT,0);
            const float sprintMs=pc_actor_query(0x061a,strchr(mp::animationName(ids[PC_SPRINT]),':')+1);
            pc_actor_tick(PC_SPRINT,sprintMs*.00075f);
            pc_actor_tick(PC_IDLE,1.f/60);
            assert(pc_actor_query(0x0611,"run_stopr"));
            pc_actor_tick(PC_RUN,1.f/60);
            assert(pc_ped::activeGaitId()==ids[PC_RUN]);
            pc_actor_tick(PC_IDLE,0);
            const char* runName=strchr(mp::animationName(ids[PC_RUN]),':')+1;
            pc_actor_tick(PC_RUN,.15f);
            auto control=[&](int op,float value) { return mp_game::animationCommand(1,op,runName,value); };
            control(0x0614,.25f);
            control(0x0612,0);
            const float held=pc_actor_phase();
            assert(held>.13f && held<=.25f);
            assert(!pc_actor_tick(PC_RUN,.1f) && pc_actor_phase()==held);
            control(0x0393,.5f);
            control(0x0612,1);
            pc_actor_tick(PC_RUN,2.f/60);
            assert(fabsf(pc_actor_phase()-held-1.f/(control(0x061a,0)*.06f))<.001f);
            pc_actor_tick(PC_LAUNCH,1.f/60);
            for (int i=0;i<3;i++) {
                assert(pc_ped::activeGaitId()==1198 && pc_actor_query(0x0611,"jump_launch_r"));
                pc_actor_tick(PC_LAUNCH,1.f/60);
            }
            pc_actor_tick(PC_RUN,.15f);
            control(0x0614,.85f);
            pc_actor_tick(PC_LAUNCH,1.f/60);
            assert(pc_ped::activeGaitId()==1197 && pc_actor_query(0x0611,"jump_launch"));
            pc_actor_tick(PC_IDLE,0);
            if (getenv("PC_TEST_MP_GAIT_PAIR")) {
                // Real FootSync packets. Measure the receiver's own cursor
                // across swaps, independent of latency and sender phase.
                const auto& session=mp_game::radarSession();
                int lastMotion=-1,checked=0;
                float lastPhase=0;
                for (int i=0;i<200;i++) {
                    SDL_Delay(17);
                    pc_actor_tick(PC_WALK+(i/19)%3,.017f);
                    mp_tick(t+=17,&view);
                    for (auto& peer:session.peers) if (peer.id>=0) {
                        const int h=1001+peer.id;
                        for (int m=PC_WALK;m<=PC_SPRINT;m++) {
                            const char* n=strchr(mp::animationName(ids[m]),':')+1;
                            if (!mp_game::animationCommand(h,0x0611,n,0)) continue;
                            const float phase=mp_game::animationCommand(h,0x0613,n,0);
                            if (lastMotion>=0 && m!=lastMotion) {
                                const float delta=fabsf(phase-lastPhase);
                                assert(fminf(delta,1.f-delta)<.08f);
                                if (phase>.1f && phase<.9f) checked++;
                            }
                            lastMotion=m;
                            lastPhase=phase;
                        }
                    }
                }
                fprintf(stderr,"Remote stride transitions checked %d\n",checked);
                assert(checked>=2);
                pc_actor_tick(PC_IDLE,0);
            }
            fprintf(stderr,"Network gait %s OK\n",expected);
        }
        if (getenv("PC_TEST_MP_AVATARS")) {
            while (!pc_hud_step(&view)) {}
            auto cmd=[&](const char* s) {
                mp_chat_open(); mp_text(s); mp_chat_send();
                for (int i=0;i<32;i++) {
                    SDL_Delay(16); t+=16; mp_tick(t,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
                capture(s+1,true);
            };
            if (getenv("PC_TEST_MP_LABELS")) {
                const auto& pool=mp_game::radarSession().text3d;
                const unsigned base=pool.size();
                assert(base>=3);
                cmd("/labels");
                assert(pool.size()==base+160);
                bool found=false;
                for (unsigned i=0;i<pool.size();++i)
                    if (pool[i].id>=1024 && !strcmp(pool[i].text,"Label 160")) found=true;
                assert(found && glGetError()==GL_NO_ERROR);
                cmd("/unlabels");
                assert(pool.size()==base && glGetError()==GL_NO_ERROR);
                mp_close();
                assert(!pool.size());
                unlink(path);
                pc_vehicle_close(&view);
                pc_peds_close(&view);
                fprintf(stderr,"Live 160 player labels, global labels and removal OK\n");
                return;
            }
            if (getenv("PC_TEST_MP_EXTRAS")) {
                for (unsigned id=300;id<=311;id++) {
                    pc_ped::requestSkins(view.world,&id,1);
                    fprintf(stderr,"SA-MP skin %u slot %d\n",id,pc_ped::networkSkin(id,0));
                    assert(pc_ped::networkSkin(id,0)>=pc_ped::Models);
                }
                unsigned props[]={2,11,13,20,21,22,23,24};
                for (auto type:props) assert(pc_weapons::hasProp(type));
            }
            capture("swat",true);
            assert(pc_ped::networkSkin(285,0)>=pc_ped::Models);
            // Swing into empty space on the network rig, without a hit event.
            pc_actions fists{};
            auto box=[&](int frames) {
                for (int i=0;i<frames;i++) {
                    SDL_Delay(17); t+=17;
                    mp_tick(t,&view);
                    pc_play_move(&view,&fists,0,0,0,1.f/60);
                }
            };
            fists.duck=1;
            box(1);
            fists.duck=0;
            box(10);
            assert(player::isCrouching() && mp_game::animationCommand(1,0x0611,"weapon_crouch",0));
            capture("swat-duck",true);
            fists.world_y=1;
            box(10);
            assert(mp_game::animationCommand(1,0x0611,"guncrouchfwd",0));
            fists.walk=1;
            box(12);
            assert(mp_game::animationCommand(1,0x0611,"player_sneak",0));
            capture("swat-sneak",true);
            fists.duck=1;
            box(1);
            fists={};
            assert(!player::isCrouching());
            const float floorZ=player::g.z;
            fists.world_y=.5f;
            fists.walk=1;
            box(10);
            assert(mp_game::animationCommand(1,0x0611,mp_game::gaitSkin() ? "walk_civi" : "walk_player",0));
            fists.walk=0;
            fists.world_y=1;
            box(12);
            assert(mp_game::animationCommand(1,0x0613,mp_game::gaitSkin() ? "swat_run" : "run_player",0)>0);
            capture("swat-run",true);
            fists.sprint=1;
            box(12);
            assert(mp_game::animationCommand(1,0x0613,mp_game::gaitSkin() ? "sprint_panic" : "sprint_civi",0)>0);
            capture("swat-sprint",true);
            fists.jump=1;
            box(1);
            fists.jump=0;
            box(7);
            assert(mp_game::animationCommand(1,0x0611,"jump_launch",0));
            fists={};
            box(12);
            assert(player::g.z>floorZ+.5f);
            assert(mp_game::animationCommand(1,0x0611,"jump_glide",0));
            capture("swat-jump",true);
            // Terrain changes the landing tick. Check both the movement
            // controller and its network clip within one second of flight.
            auto landing=[&](int expected) {
                for (int i=0;i<60 && pc_actor_motion()!=PC_PLANT && pc_actor_motion()!=PC_LAND;i++) box(1);
                fprintf(stderr,"Landing motion %d expected %d at %.2f %.2f %.2f\n",
                        pc_actor_motion(),expected,player::g.x,player::g.y,player::g.z);
                assert(pc_actor_motion()==expected);
                box(1); // Publish the new motion on the following network tick.
            };
            landing(PC_PLANT);
            // Releasing movement during flight plants the feet on landing.
            assert(mp_game::animationCommand(1,0x0611,"fall_land",0));
            capture("swat-land",true);
            for (int i=0;i<90 && pc_actor_motion()!=PC_IDLE;i++) box(1);
            assert(pc_actor_motion()==PC_IDLE);
            fists.world_y=-1;
            fists.jump=1;
            box(1);
            fists.jump=0;
            landing(PC_LAND);
            assert(mp_game::animationCommand(1,0x0611,"jump_land",0));
            fists={};
            for (int i=0;i<60 && pc_actor_motion()!=PC_IDLE;i++) box(1);
            assert(pc_actor_motion()==PC_IDLE);
            fists.aim=1;
            box(12);
            assert(mp_game::animationCommand(1,0x0611,"fightidle",0));
            fists.aim=0;
            fists.attack=1;
            box(12);
            assert(mp_game::animationCommand(1,0x0613,"fighta_1",0)>0);
            capture("air-punch",true);
            box(22);
            assert(mp_game::animationCommand(1,0x0613,"fighta_2",0)>0);
            box(34);
            assert(mp_game::animationCommand(1,0x0613,"fighta_3",0)>0);
            fists={};
            box(45);
            assert(!mp_game::animationCommand(1,0x0611,"fighta_3",0));
            if (getenv("PC_TEST_SWIM_SYNC")) {
                auto original=player::g;
                pc_walk_resume(780,-2220,0);
                col::resetScene();
                box(80);
                assert(mp_game::animationCommand(1,0x0611,"swim_tread",0));
                fists.attack=1;
                box(1);
                fists={};
                box(70);
                fists.world_y=1;
                box(15);
                assert(mp_game::animationCommand(1,0x0611,"swim_under",0));
                capture("swat-under",true);
                fists={};
                pc_walk_resume(original.x,original.y,original.z);
                col::resetScene();
                box(30);
            }
            for (auto action:{12u,68u}) {
                mp_game::setNetworkAction(action);
                for (int i=0;i<8;i++) mp_tick(t+=16,&view);
                assert(mp_game::networkAction(mp_game::radarSession().id)==int(action));
                assert(mp_game::animationCommand(1,0x0611,action==12 ? "parksit_m_in" : "piss_in",0));
                mp_game::setNetworkAction(0);
                for (int i=0;i<8;i++) mp_tick(t+=16,&view);
                assert(!mp_game::specialAction());
                assert(mp_game::animationCommand(1,0x0611,action==12 ? "parksit_m_out" : "piss_out",0));
            }
            // A blend out of a moving upper-body action must retain both
            // the standing torso and the current step, on both rigs.
            for (int slot:{int(pc_ped::PlayerSkin),pc_ped::networkSkin(285,0)}) {
                anim::Player idle{},legs{};
                pc_ped::animate(slot,pc_ped::Idle,idle,true);
                pc_ped::animate(slot,pc_ped::Run,legs,true);
                anim::advance(legs,7);
                anim::Local still[anim::MAX_NODES]{},run[anim::MAX_NODES]{},mixed[anim::MAX_NODES]{};
                pc_ped::snapshot(slot,idle,still);
                pc_ped::snapshot(slot,legs,run);
                pc_ped::snapshot(slot,idle,mixed,&legs);
                unsigned torso=0,feet=0;
                for (int i=0;i<anim::MAX_NODES;i++) {
                    if (!memcmp(still+i,run+i,sizeof *still)) continue;
                    if (!memcmp(mixed+i,run+i,sizeof *mixed)) feet++;
                    else { assert(!memcmp(mixed+i,still+i,sizeof *mixed)); torso++; }
                }
                assert(torso && feet);
                // Interrupt the blend twice, using the same buffer as the
                // avatar. No time elapsed between the last two changes.
                pc_ped::State transition{};
                transition.prior=still;
                transition.priorWeight=2048;
                transition.lowerBody=&legs;
                pc_ped::snapshotTransition(slot,idle,transition,still);
                assert(memcmp(still,mixed,sizeof still));
                memcpy(run,still,sizeof run);
                transition.priorWeight=4096;
                pc_ped::snapshotTransition(slot,legs,transition,still);
                assert(!memcmp(still,run,sizeof still));
            }
            cmd("/skin");
            assert(pc_ped::networkSkin(287,0)>=pc_ped::Models);
            const auto rootStart=player::g;
            cmd("/visualrun");
            assert(mp_game::animationCommand(1,0x0611,"run_player",0));
            assert(hypotf(player::g.x-rootStart.x,player::g.y-rootStart.y)<.01f);
            cmd("/lockedrun");
            assert(hypotf(player::g.x-rootStart.x,player::g.y-rootStart.y)>.25f);
            cmd("/clear");
            const auto stoppedRoot=player::g;
            box(10);
            assert(hypotf(player::g.x-stoppedRoot.x,player::g.y-stoppedRoot.y)<.01f);
            cmd("/dance");
            assert(mp_game::animationCommand(1,0x0611,"dnce_M_a",0)==1);
            cmd("/wave");
            assert(mp_game::animationCommand(1,0x0613,"wave_loop",0)>0);
            cmd("/clear");
            assert(mp_game::animationCommand(1,0x0611,"wave_loop",0)==0);
            if (getenv("PC_TEST_MP_EXTRAS")) {
                cmd("/skin 306");
                assert(mp_game::localSkin()==306);
                auto stepProp=[&](int frames,bool fire=false,bool drop=false) {
                    pc_actions use{};
                    use.attack=fire; use.interact=drop;
                    for (int i=0;i<frames;i++) {
                        SDL_Delay(10); t+=50;
                        mp_tick(t,&view);
                        pc_play_move(&view,&use,0,0,0,.05f);
                    }
                };
                cmd("/beer");
                assert(!mp_game::drunkLevel() && !mp_game::animationCommand(1,0x0611,"dnk_stndf_loop",0));
                stepProp(20,true);
                assert(mp_game::animationCommand(1,0x0611,"dnk_stndf_loop",0));
                assert(mp_game::drunkLevel()>1200 && mp_game::drunkLevel()<=1250);
                capture("drinking",true);
                stepProp(46,true);
                assert(mp_game::drunkLevel()<1250 && mp_game::specialAction()==20);
                stepProp(24,true);
                assert(mp_game::drunkLevel()>2000 && mp_game::drunkLevel()<2500);
                float yaw=0,pitch=0;
                mp_camera_sway(&yaw,&pitch);
                assert(yaw || pitch);
                stepProp(1,false,true);
                assert(!mp_game::specialAction());
                cmd("/sober");
                assert(mp_game::drunkLevel()==0);
                cmd("/skin 311"); cmd("/wine"); stepProp(24);
                // Keep forward held before, during and after one sip.
                pc_actions moving{};
                moving.world_y=1;
                auto move=[&]() {
                    SDL_Delay(10); t+=50;
                    mp_tick(t,&view);
                    pc_play_move(&view,&moving,0,0,0,.05f);
                };
                move();
                assert(player::g.speed>0);
                float startX=player::g.x,startY=player::g.y;
                moving.attack=1;
                move();
                moving.attack=0;
                assert(mp_game::drinking());
                unsigned frames=0;
                while (mp_game::drinking() && ++frames<120) {
                    assert(player::g.speed==0 && player::g.x==startX && player::g.y==startY);
                    move();
                    if (frames==15) assert(mp_game::animationCommand(1,0x0611,"dnk_stndm_loop",0));
                }
                assert(frames>15 && frames<120 && mp_game::specialAction()==22);
                assert(player::g.speed>0 && player::g.y>startY);
                assert(mp_game::drunkLevel()>1100);
                fprintf(stderr,"Wine held position for %u ticks, forward movement resumed\n",frames);
                cmd("/sober"); cmd("/sprunk"); stepProp(34); stepProp(20,true);
                assert(!mp_game::drunkLevel());
                assert(mp_game::animationCommand(1,0x0611,"dnk_stndm_loop",0));
                cmd("/smoke"); stepProp(50); stepProp(20,true);
                assert(mp_game::animationCommand(1,0x0611,"smkcig_prtl",0));
                assert(!mp_game::drunkLevel());
                capture("smoking",true);
                stepProp(64);
                assert(!mp_game::animationCommand(1,0x0611,"smkcig_prtl",0) && mp_game::specialAction()==21);
                cmd("/cuffs"); cmd("/carry"); cmd("/jetpack"); cmd("/clear");
                cmd("/skin 311");
                assert(mp_game::localSkin()==311);
            }
            cmd("/reset"); cmd("/wave"); cmd("/hands"); cmd("/phone");
            assert(mp_game::specialAction()==11);
            cmd("/hangup");
            assert(!mp_game::specialAction());
            assert(mp_game::animationCommand(1,0x0611,"phone_out",0));
            const float phaseOut=mp_game::animationCommand(1,0x0613,"phone_out",0);
            for (int i=0;i<4;i++) mp_tick(t+=16,&view);
            assert(mp_game::animationCommand(1,0x0613,"phone_out",0)>phaseOut);
            mp_game::setNetworkAction(11);
            mp_tick(t+=16,&view);
            assert(mp_game::animationCommand(1,0x0611,"phone_in",0));
            assert(!mp_game::animationCommand(1,0x0611,"phone_out",0));
            cmd("/carry"); cmd("/hangup");
            assert(mp_game::specialAction()==25);
            cmd("/clear"); cmd("/hide");
            cmd("/tests");
            auto click=[&](int column,int row) {
                assert(mp_modal());
                assert(mp_pointer(column ? 510 : 34,82+18*row,640,448,1));
                for (int i=0;i<24;i++) {
                    SDL_Delay(16); t+=16; mp_tick(t,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
            };
            click(1,7);
            assert(mp_game::localSkin()==306);
            click(0,0);
            assert(mp_game::animationCommand(1,0x0611,"dnce_M_a",0)==1);
            capture("menu-dance",true);
            click(0,9);
            assert(mp_game::specialAction()==24);
            click(0,12);
            assert(mp_game::specialAction()==0);
            click(1,14);
            assert(mp_game::specialAction()==12);
            click(1,15);
            assert(mp_game::specialAction()==68);
            click(0,12);
            assert(!mp_game::specialAction());
            click(1,17);
            assert(mp_game::animationCommand(1,0x0611,"run_player",0));
            click(1,18);
            assert(mp_game::animationCommand(1,0x0611,"run_player",0));
            click(0,12);
            click(1,19);
            assert(!mp_modal());
        }
        if (getenv("PC_TEST_MP_DEATH")) {
            auto frame=[&](int count) {
                for (int i=0;i<count;i++) {
                    SDL_Delay(16);
                    mp_tick(t+=16,&view);
                    if (mp_playing()) pc_play_move(&view,&controls,0,0,0,.016f);
                }
            };
            auto& p=player::g;
            for (int step=0;step<6;step++) {
                if (step==5) mp_choose_class(); // F4 before death
                mp_chat_open(); mp_text("/tests"); mp_chat_send();
                frame(16);
                assert(mp_modal());
                int row=step>=4 ? 0 : step;
                assert(mp_pointer(34,82+20*row,640,448,1));
                frame(18);
                if (!row) assert(pc_car::current().occupied && p.armour==80);
                if (step==1) assert(fabsf(p.x-2495)<.2f);
                assert(mp_pointer(34,162,640,448,1));
                frame(36);
                assert(mp_dead() && !mp_modal() && !mp_game::controllable() && !p.health);
                assert(!pc_car::current().occupied && view.draw_actor && pc_actor_motion()==PC_DOWN);
                mp_camera saved;
                assert(mp_fixed_view(&view,&saved));
                float eye=view.z;
                mp_restore_view(&view,&saved);
                float oldX=p.x;
                controls.attack=controls.world_x=1;
                controls.jump=step==4;
                frame(75);
                controls={};
                assert(!p.fired && p.x==oldX && mp_dead() && mp_fixed_view(&view,&saved));
                assert(view.z>eye+1);
                mp_restore_view(&view,&saved);
                const auto& feed=mp_game::radarSession();
                assert(*feed.deaths[4].victim && !strcmp(feed.deaths[4].victim,feed.nickname(feed.id)));
                if (step<2) capture(step ? "death-foot" : "death",true);
                for (int i=0;i<300 && mp_dead();i++) frame(1);
                if (step>=2) {
                    assert(mp_connecting());
                    auto waitForClass=[&] {
                        for (int i=0;i<120 && mp_game::radarSession().phase!=mp::Phase::Selecting;i++) frame(1);
                        assert(mp_game::radarSession().phase==mp::Phase::Selecting);
                    };
                    waitForClass();
                    if (step==2) { mp_keypress(MP_RIGHT,t); waitForClass(); }
                    mp_keypress(MP_ACCEPT,t);
                    frame(20);
                    if (step==3) {
                        waitForClass();
                        mp_keypress(MP_ACCEPT,t);
                        frame(20);
                    }
                }
                assert(mp_playing() && !mp_dead() && mp_game::controllable() && p.health==100 && !p.armour);
                assert(fabsf(p.x-(step ? 2498 : 2495))<.2f);
                assert(pc_weapons::inventory(1)->has(step ? 29 : 22) && !pc_weapons::inventory(1)->has(31));
                fprintf(stderr,"Death scenario %d OK\n",step);
            }
        }
        if (getenv("PC_TEST_MP_WATCH")) {
            auto frame=[&](int n) {
                for (int i=0;i<n;i++) {
                    SDL_Delay(16);
                    mp_tick(t+=16,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
            };
            auto command=[&](const char* cmd) {
                mp_chat_open(); mp_text(cmd); mp_chat_send();
                frame(18);
            };
            auto shot=[&]() {
                mp_camera saved;
                assert(mp_spectating() && mp_fixed_view(&view,&saved));
                mp_camera result{view.x,view.y,view.z,view.yaw,view.pitch};
                mp_restore_view(&view,&saved);
                fprintf(stderr,"Shot %.2f %.2f %.2f yaw %.2f\n",result.x,result.y,result.z,result.yaw);
                return result;
            };
            command("/watchped");
            auto target=shot();
            assert(fabsf(target.x-2505)<.2f);
            auto& p=player::g;
            float oldX=p.x;
            controls.attack=controls.jump=controls.interact=controls.world_x=1;
            pc_sample_pad(SA_INPUT_JUMP,0,-1,.5f,0,0);
            frame(12);
            pc_sample_pad(0,0,0,0,0,0);
            frame(8);
            assert(!mp_game::controllable() && !p.fired && p.x==oldX && fabsf(shot().y-target.y)>.05f);
            controls={};
            command("/watchcar");
            auto carView=shot();
            assert(fabsf(carView.x-2496.45f)<.2f);
            // Inject a stream-out locally so the server cannot change the
            // spectate target or release the spectator during this check.
            auto& session=const_cast<mp::Session&>(mp_game::radarSession());
            auto send=shortRpc(session);
            uint8_t vehicle[28]={1,0,155,1};
            send(165,vehicle,2);
            frame(4);
            assert(!session.vehicle(1));
            auto held=shot();
            assert(held.x==carView.x && held.y==carView.y && held.z==carView.z);
            float pose[]={2496.45f,-1663.5f,13.1f,0};
            memcpy(vehicle+6,pose,sizeof pose);
            const float hp=1000;
            memcpy(vehicle+24,&hp,4);
            send(164,vehicle,sizeof vehicle);
            frame(4);
            assert(session.vehicle(1) && fabsf(shot().x-carView.x)<.2f);
            command("/watchside");
            assert(fabsf(shot().x-2503.45f)<.2f);
            capture("watch",true);
            command("/watchfixed");
            assert(fabsf(shot().y+1670.5f)<.2f);
            command("/watchpath");
            auto moving=shot();
            assert(moving.x>2485 && moving.x<2493);
            frame(65);
            auto end=shot();
            assert(fabsf(end.x-2493)<.01f && fabsf(end.yaw-atan2f(4,6))<.01f);
            command("/tests");
            assert(mp_modal());
            // Stop watching is row 22 in the right column of the vehicle fixture.
            assert(mp_pointer(510,378,640,448,1));
            frame(18);
            assert(!mp_modal());
            mp_camera saved;
            assert(!mp_spectating() && mp_playing() && mp_game::controllable() &&
                   !mp_fixed_view(&view,&saved) && p.health==100);
            puts("Spectate player, vehicle modes, path, control lock and spawn OK");
        }
        if (getenv("PC_TEST_MP_SURF")) {
            auto& p=player::g;
            auto frame=[&](pc_actions a) {
                SDL_Delay(17);
                mp_tick(t+=17,&view);
                pc_play_move(&view,&a,0,0,0,1.f/60);
            };
            mp_chat_open(); mp_text("/surf"); mp_chat_send();
            for (int i=0;i<90 && !pc_car::surfCar();i++) frame({});
            int h=pc_car::surfCar();
            fprintf(stderr,"Support %d at %.2f %.2f %.2f\n",h,p.x,p.y,p.z);
            assert(h>0 && !pc_vehicle_state().occupied_handle);
            auto& car=pc_car::cars[h-1];
            float dy=p.y-car.y,start=p.y;
            for (int i=0;i<50;i++) frame({});
            fprintf(stderr,"Moved %.2f drift %.2f\n",p.y-start,p.y-car.y-dy);
            assert(p.y>start+.3f && fabsf(p.y-car.y-dy)<.05f);
            pc_actions gun{};
            gun.aim=gun.attack=gun.free_aim=1;
            frame(gun);
            assert(p.fired && pc_car::surfCar()==h);
            capture("surf",true);
            for (int i=0;i<18;i++) frame({});
            pc_actions hop{};
            hop.jump=1;
            frame(hop);
            assert(!pc_car::surfCar());
            for (int i=0;i<16;i++) frame({});
        }
        if (getenv("PC_TEST_MP_CAR")) {
            auto& p=player::g;
            auto* inv=pc_weapons::inventory(1);
            assert(inv->has(4) && inv->has(16) && inv->has(22));
            auto cycle=[&](int type) {
                for (int i=0;i<5 && p.weaponType!=type;i++) pc_weapon_cycle(1);
                assert(p.weaponType==type);
            };
            auto step=[&](pc_actions a,unsigned bits=0,float turn=0.f) {
                SDL_Delay(17); t+=17;
                mp_tick(t,&view);
                pc_play_move(&view,&a,bits,turn,0,1.f/60);
                assert(mp_playing());
            };
            if (const char* role=getenv("PC_TEST_MP_COLLISION")) {
                const bool driver=!strcmp(role,"driver");
                const auto& session=mp_game::radarSession();
                mp_chat_open(); mp_text(driver ? "/sedan" : "/observeimpact"); mp_chat_send();
                int slot=-1;
                for (int frame=0;frame<1200 && slot<0;frame++) {
                    step({});
                    bool ready=driver ? session.riding==3 : session.driven(3);
                    if (ready) for (int i=0;i<pc_car::Capacity;i++)
                        if (session.cars[i].id==1 && pc_car::cars[i].exists) slot=i;
                }
                assert(slot>=0);
                auto& parked=pc_car::cars[slot];
                const auto& net=session.cars[slot];
                if (driver) {
                    for (int k=0;k<35;k++) step({});
                    auto& sedan=pc_car::current();
                    assert(sedan.occupied && !parked.occupied);
                    // Resolve an offset bumper contact using the loaded COL.
                    sedan.x=parked.x+.3f; sedan.y=parked.y-6; sedan.z=parked.z;
                    sedan.heading=0; sedan.speed=12;
                    for (int i=0;i<70 && !parked.coast;i++) {
                        sedan.y+=.05f;
                        pc_car::contact(sedan,sedan);
                    }
                    assert(parked.coast && parked.health<1000);
                    assert(pc_scm::runtime().damage.byCar(slot+1,pc_car::selected+1,nullptr));
                    sedan.speed=sedan.lateral=0;
                    sedan.y-=1;
                }
                bool rolling=false;
                int still=0;
                for (int frame=0;frame<420 && still<35;frame++) {
                    step({});
                    if (hypotf(net.velocity[0],net.velocity[1])>.5f) rolling=true;
                    if (rolling && !net.velocity[0] && !net.velocity[1] && !net.velocity[2] &&
                        !net.angular[0] && !net.angular[1] && !net.angular[2]) ++still;
                    else still=0;
                }
                fprintf(stderr,"Impact %s %.3f %.3f %.3f hp %d rolling %d still %d\n",
                    role,parked.x,parked.y,parked.z,int(parked.health),rolling,still);
                assert(rolling && still==35 && parked.health<1000 && parked.y>-1663 && !parked.coast);
                if (driver) {
                    auto& c=pc_car::current();
                    c.speed=4;
                    const float x=c.x,y=c.y;
                    assert(mp_game::switchSeat() && mp_game::passenger());
                    for (int i=0;i<120;i++) step({});
                    assert(!c.coast && hypotf(c.x-x,c.y-y)>.4f);
                    assert(mp_game::switchSeat());
                }
                mp_close();
                return;
            }
            if (const char* role=getenv("PC_TEST_MP_BIKE")) {
                const bool driver=!strcmp(role,"driver");
                const auto& session=mp_game::radarSession();
                if (driver) {
                    mp_chat_open(); mp_text("/bikerider"); mp_chat_send();
                } else {
                    for (int i=0;i<1200 && !session.driven(2);i++) step({});
                    assert(session.driven(2));
                    // Approach the occupied bike from five metres away.
                    pc_walk_resume(2495.f,-1658.f,pc_car::cars[session.carSlot[2]-1].z-.5f);
                    for (int i=0;i<15;i++) step({});
                    pc_actions enter{};
                    enter.aim=enter.interact=1;
                    step(enter);
                    assert(session.boarding==2 && session.boardSeat==1);
                }
                bool ready=false;
                for (int i=0;i<1500 && !ready;i++) {
                    step({});
                    int slot=session.carSlot[2];
                    ready=slot && session.riding==2 && mp_game::occupant(slot,driver ? 0 : -1)>1 &&
                        pc_car::modelFor(pc_car::current().type).ide.id==522;
                }
                assert(ready && session.seat==unsigned(!driver));
                auto& bike=pc_car::current();
                if (driver) {
                    assert(session.carSlot[1]);
                    auto& target=pc_car::cars[session.carSlot[1]-1];
                    bike.x=target.x; bike.y=target.y-14; bike.z=target.z;
                    bike.heading=bike.roll=bike.pitch=0;
                    col::update(bike.x,bike.y,bike.z);
                    assert(pc_car::settle(bike));
                    // Separate the fixture teleport from the measured impact.
                    for (int i=0;i<45;i++) step({});
                    bike.speed=26;
                }
                bool fell=false,rose=false;
                for (int i=0;i<360;i++) {
                    step({});
                    if (pc_actor_motion()==PC_ROLLOUT_L || pc_actor_motion()==PC_ROLLOUT_R) {
                        if (!fell) fprintf(stderr,"Bike %s impact hp %d speed %.2f\n",role,int(bike.health),bike.speed);
                        fell=true;
                        assert(!session.riding && !bike.occupied);
                        if (!driver) assert(!bike.coast);
                    }
                    if (fell && pc_actor_motion()==PC_GETUP_FRONT) rose=true;
                    if (rose && !player::isDown()) break;
                }
                fprintf(stderr,"Bike %s hp %d seat %u fell %d rose %d\n",role,int(bike.health),session.riding,fell,rose);
                assert(bike.health<1000 && fell && rose && !player::isDown());
                for (int i=0;i<30;i++) step({});
                fprintf(stderr,"Bike rollout OK\n");
                mp_close();
                return;
            }
            if (const char* barrier=getenv("PC_TEST_MP_RACE")) {
                const auto& session=mp_game::radarSession();
                assert(session.id<=1);
                for (int i=0;i<50;i++) step({});
                // Synchronise input before either client consumes the other's RPC 26.
                if (session.id==1) {
                    FILE* ready=fopen(barrier,"w");
                    assert(ready);
                    fclose(ready);
                    SDL_Delay(100); // Let the first client finish its polling step.
                } else {
                    bool ready=false;
                    for (int i=0;i<1600 && !ready;i++) {
                        step({});
                        if (FILE* signal=fopen(barrier,"r")) {
                            fclose(signal);
                            ready=true;
                        }
                    }
                    assert(ready);
                }
                pc_actions a{};
                a.interact=1;
                pc_play_move(&view,&a,0,0,0,1.f/60);
                assert(session.boarding==1);
                for (int i=0;i<320;i++) step({});
                assert(!session.boarding && session.riding==(session.id==0 ? 1u : 0u));
                int slot=session.carSlot[1];
                assert(slot && mp_game::occupant(slot,-1)==(session.id==0 ? 1 : 1001));
                fprintf(stderr,"Seat race %u driver 0 verified\n",session.id);
                return;
            }
            if (const char* role=getenv("PC_TEST_MP_JACK")) {
                bool driver=!strcmp(role,"driver");
                if (driver) {
                    mp_chat_open(); mp_text("/jackdriver"); mp_chat_send();
                }
                const bool resist=getenv("PC_TEST_MP_RESIST")!=nullptr;
                if (driver) {
                    const auto& session=mp_game::radarSession();
                    for (int i=0;i<1600 && !session.peerSlot[session.id ? 0 : 1];i++)
                        step({},resist ? SA_INPUT_HORN : 0);
                }
                bool ready=false,pulled=false,done=false;
                unsigned pulledAt=0;
                for (int frame=0;frame<650 && !done;frame++) {
                    pc_actions a{};
                    auto& car=pc_car::current();
                    if (!driver && !ready && frame>60) {
                        for (auto& c:pc_car::cars)
                            if (c.exists && c.remoteDriver && pc_car::modelFor(c.type).ide.id==411) {
                                ready=true;
                                a.interact=1;
                            }
                    }
                    step(a,resist && driver ? SA_INPUT_HORN : 0);
                    if (driver && car.occupied) ready=true;
                    if (driver ? pc_actor_motion()==PC_JACKED : pc_car::current().stage==pc_car::Stage::Pull) pulled=true;
                    if (driver) {
                        const auto& banner=mp_game::radarSession().banners[5];
                        bool notified=!strcmp(banner.text,"~r~Car Jacked~w~!");
                        if (pulled && !pulledAt) {
                            assert(!resist && notified && banner.duration==1000);
                            pulledAt=banner.start;
                        }
                        assert(notified==(pulled && t-pulledAt<1000));
                    }
                    if (resist) {
                        if (ready) assert(pc_car::current().occupied==driver);
                        done=ready && (driver ? frame>310 && !pulled : pulled && pc_car::current().stage==pc_car::Stage::Free);
                    } else done=ready && pulled && (driver ? !car.occupied && car.remoteDriver : pc_car::current().occupied);
                }
                fprintf(stderr,"%s seat transfer ready=%d pull=%d done=%d\n",role,ready,pulled,done);
                assert(done);
                for (int i=0;i<85;i++) step({});
                assert(pc_car::current().occupied==(resist ? driver : !driver));
                return;
            }
            if (const char* role=getenv("PC_TEST_MP_TYRE")) {
                bool driver=!strcmp(role,"driver");
                if (driver) {
                    mp_chat_open(); mp_text("/sedan"); mp_chat_send();
                } else cycle(22);
                // mp_vehicle parks an Infernus in the diagonal line from
                // spawn. Send one obstructed wheel hit, then step clear.
                int blockedFrame=-1;
                bool fired=false,flat=false;
                for (int frame=0;frame<1200 && !flat;frame++) {
                    if (!driver && blockedFrame>=0 && frame==blockedFrame+30)
                        pc_walk_resume(2500,-1663.5f,p.z);
                    step({});
                    for (int i=0;i<pc_car::Capacity;++i) {
                        auto& c=pc_car::cars[i];
                        if (!c.exists || !(driver ? c.occupied : c.remoteDriver)) continue;
                        auto& m=pc_car::modelFor(c.type);
                        if (m.ide.id!=560) continue;
                        if (!driver && !fired && frame>60 && (blockedFrame<0 || frame>=blockedFrame+50)) {
                            float at[]={m.wheel[0][0],m.wheel[0][1],m.wheel[0][2]};
                            mp::HitFrame({c.x,c.y,c.z,c.heading*57.29578f,0,c.pitch,c.roll}).world(at);
                            at[0]+=c.x; at[1]+=c.y; at[2]+=c.z;
                            float origin[]={p.x,p.y,p.z+1.15f};
                            mp_game::fire(-1,22,origin,at,i+1);
                            if (blockedFrame<0) blockedFrame=frame;
                            else fired=true;
                        }
                        if (!driver && !fired) assert(!c.burst && c.health==1000);
                        if (c.burst) {
                            fprintf(stderr,"%s tyre mask %d health %d\n",role,int(c.burst),int(c.health));
                            assert(c.burst==1 && c.health==1000);
                            flat=true;
                        }
                    }
                }
                assert(flat && (driver || fired));
                if (driver) assert(pc_heavy::activeShots()>0);
                bool marked=false;
                for (int frame=0;frame<180 && !marked;frame++) {
                    step({});
                    for (int i=0;i<pc_car::Capacity;i++) {
                        auto& c=pc_car::cars[i];
                        if (!c.exists || !c.burst || pc_car::modelFor(c.type).ide.id!=560) continue;
                        if (!driver && frame==25) {
                            float origin[]={p.x,p.y,p.z+1.15f},at[]={c.x,c.y,c.z};
                            mp_game::fire(-1,22,origin,at,i+1);
                        }
                        marked=c.scars.count==1;
                    }
                }
                fprintf(stderr,"%s body mark=%d\n",role,marked);
                assert(marked);
                for (int i=0;i<35;i++) step({});
                return;
            }
            if (const char* role=getenv("PC_TEST_MP_CAR_FIRE")) {
                bool passenger=!strcmp(role,"passenger");
                mp_chat_open(); mp_text(passenger ? "/wreckcar" : "/burncar"); mp_chat_send();
                int ticks=0;
                for (;ticks<390 && !mp_dead();ticks++) {
                    step({});
                    if (!passenger && ticks==100) {
                        assert(pc_car::current().occupied && pc_car::current().burnTicks>0);
                        assert(!mp_dead());
                    }
                }
                fprintf(stderr,"Online %s explosion after %d frames\n",role,ticks);
                assert(mp_dead() && !p.health && pc_car::current().wreckTicks);
                assert(passenger ? ticks<90 : ticks>=285);
                return;
            }
            assert(pc_car::onlineType(411)>=pc_car::ModelCount);
            assert(pc_car::onlineType(522)>=pc_car::ModelCount);
            assert(pc_car::onlineType(560)>=pc_car::ModelCount);
            assert(pc_car::modelFor(pc_car::onlineType(411)).ide.id==411);
            if (getenv("PC_TEST_MP_POSE")) {
                cycle(22);
                pc_actions gun{};
                gun.attack=gun.free_aim=1;
                auto profile=[&](const char* name) {
                    auto saved=view;
                    view.yaw=1.5707963f-p.heading;
                    view.pitch=.04f;
                    view.x=p.x-2.8f*cosf(p.heading);
                    view.y=p.y-2.8f*sinf(p.heading);
                    view.z=p.z+1.15f;
                    capture(name);
                    view=saved;
                };
                gun.attack=0;
                gun.aim=1;
                for (int i=0;i<7;i++) step(gun);
                const float halfRaise=pc_weapons::aimBlend();
                assert(halfRaise>.4f && halfRaise<.55f);
                profile("raising");
                assert(pc_weapons::aimBlend()==halfRaise); // extra draws must not advance IK
                for (int i=0;i<9;i++) step(gun);
                assert(pc_weapons::aimBlend()==1);
                for (int i=0;i<5;i++) step({});
                assert(!pc_weapons::aiming() && fabsf(pc_weapons::aimBlend()-.5f)<.01f);
                profile("lowering");
                for (int i=0;i<6;i++) step({});
                assert(pc_weapons::aimBlend()==0);
                gun.aim=0;
                gun.attack=1;
                step(gun);
                assert(pc_weapons::aimBlend()==1 && p.fired);
                gun.attack=0;
                for (int i=0;i<4;i++) step(gun);
                assert(pc_weapons::aiming() && pc_weapons::shotAge()==4);
                capture("rear-fire");
                profile("fire");
                for (int i=0;i<16;i++) step(gun);
                assert(pc_weapons::aiming());
                profile("after");
                gun.aim=1;
                const float pitch=view.pitch;
                for (float angle:{-.32f,0.f,.55f}) {
                    view.pitch=angle;
                    for (int i=0;i<12;i++) step(gun);
                    assert(fabsf(pc_weapons::shotPitch()-angle)<.001f);
                    if (angle==0) capture("rear-aim");
                    profile(angle<0 ? "up" : angle>0 ? "down" : "aim");
                }
                view.pitch=0;
                assert(pc_weapons::twin(22));
                for (unsigned level:{0u,200u,999u}) {
                    mp_chat_open(); mp_text("/deskill"); mp_chat_send();
                    for (int i=0;i<24;i++) step(gun);
                    assert(p.weaponType==24 && pc_weapons::onlineSkill(24)==level);
                    // Strafe away from the vehicle parked on the right.
                    gun.world_x=-1;
                    for (int i=0;i<5;i++) step(gun);
                    float rate=level==0 ? 0.f : level==200 ? 1.2f : 1.5f;
                    assert(fabsf(p.speed-rate*(1846.f/1024)*5*.07f*50/60)<.03f);
                    gun.attack=1;
                    step(gun);
                    fprintf(stderr,"Skill %u fired %d clip %d speed %.3f rate %.3f\n",level,p.fired,p.weapon.clip,p.speed,pc_weapons::aimRate());
                    assert(p.fired && fabsf(pc_weapons::aimRate()-(level==999 ? 1.5f : 0.f))<.001f);
                    assert(level==999 ? p.speed>.1f : p.speed<.03f);
                    gun.attack=0;
                    gun.world_x=0;
                    for (int i=0;i<50;i++) step(gun);
                }
                fprintf(stderr,"Deagle skill 0/200/999 movement and fire OK\n");
                for (const char* cmd:{"/solo","/pair"}) {
                    mp_chat_open(); mp_text(cmd); mp_chat_send();
                    for (int i=0;i<24;i++) step(gun);
                    assert(pc_weapons::twin(22)==(cmd[1]=='p'));
                    assert(pc_weapons::onlineSkill(22)==(cmd[1]=='s' ? 500u : 1000u));
                    if (cmd[1]=='s') assert(p.weapon.clip<=17);
                    // Fixed rear view for comparing the two arms without
                    // the nearby Infernus obstructing the shoulder camera.
                    auto saved=view;
                    view.x=p.x+.32f*cosf(p.heading)+1.75f*sinf(p.heading);
                    view.y=p.y+.32f*sinf(p.heading)-1.75f*cosf(p.heading);
                    view.z=p.z+1.37f;
                    view.pitch=.025f;
                    capture(cmd+1);
                    view=saved;
                }
                view.pitch=pitch;
                for (int i=0;i<40;i++) step({});
                assert(!pc_weapons::aiming() && pc_weapons::aimBlend()==0);
                // One third of a second at the controller's run and sprint speeds.
                const auto gaitSkin=mp_game::gaitSkin();
                const auto* runName=gaitSkin ? pc_ped::gaitClip(gaitSkin,PC_RUN).name : "run_player";
                const auto* sprintName=gaitSkin ? pc_ped::gaitClip(gaitSkin,PC_SPRINT).name : "sprint_civi";
                p.speed=4.5f;
                for (int i=0;i<20;i++) pc_actor_tick(PC_RUN,1.f/60);
                mp_tick(t+=17,&view);
                const float run=pc_actor_phase();
                const float runTicks=pc_actor_query(0x061a,runName)*.06f;
                assert(runTicks>0 && fabsf(run-20.f/runTicks)<.001f);
                assert(mp_game::animationCommand(1,0x0613,runName,0)==run);
                p.speed=7.4f;
                for (int i=0;i<20;i++) pc_actor_tick(PC_SPRINT,1.f/60);
                mp_tick(t+=17,&view);
                const float sprint=pc_actor_phase();
                const float sprintTicks=pc_actor_query(0x061a,sprintName)*.06f;
                assert(sprintTicks>0 && fabsf(sprint-fmodf(run+20.f/sprintTicks,1.f))<2.f/sprintTicks);
                assert(mp_game::animationCommand(1,0x0613,sprintName,0)==sprint);
                fprintf(stderr,"Run %.3f sprint %.3f and gun pose OK\n",run,sprint);
                p.speed=0;
                step({});
            }
            unsigned voices=aesound::stats().started;
            cycle(4);
            pc_actions swing{};
            swing.attack=1;
            step(swing);
            assert(pc_actor_motion()==PC_KNIFE1);
            for (int i=0;i<11;i++) step({});
            if (getenv("PC_TEST_AUDIO")) {
                assert(audio::enabled() && aesound::stats().started>voices);
                fprintf(stderr,"Online melee voices: %u\n",aesound::stats().started-voices);
            }
            capture("network-knife");
            for (int i=0;i<29;i++) step({});
            cycle(16);
            int total=inv->ammo(16);
            step(swing);
            assert(pc_actor_motion()==PC_WINDUP);
            for (int i=0;i<16;i++) step({});
            assert(pc_actor_motion()==PC_THROW && inv->ammo(16)==total);
            capture("network-throw");
            for (int i=0;i<24;i++) step({});
            assert(inv->ammo(16)==total-1);
            if (getenv("PC_TEST_MP_HITS")) {
                assert(p.health<100);
                int afterPunch=p.health;
                for (int i=0;i<150;i++) step({});
                fprintf(stderr,"After punch %d, after grenade %.0f\n",afterPunch,p.health);
                assert(p.health<afterPunch && p.health>0);
            }
            auto& vm=pc_scm::runtime();
            constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
            static uint8_t script[256]={
                0x01,5,I,0,I,1, // 0501, as in the PCDRIVE startup program
                0xd9,0,I,1,G,80,0, 0x6c,4,G,80,0,G,84,0,
                0x32,4,G,80,0,I,0,G,88,0, 0x27,2,G,80,0,G,92,0,
                0xdb,0,I,1,G,80,0, 0x4e,0
            };
            assert(vm.openBuffer(script,sizeof script,128));
            auto seats=[&](int driver,int passenger) {
                int tid=vm.startThread(0,0,"MPSEATS");
                assert(tid>=0);
                vm.update(0);
                assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult);
                assert(vm.globalInt(80)==pc_vehicle_state().occupied_handle && vm.globalInt(84)==driver);
                assert(vm.globalInt(88)==passenger && vm.globalInt(92)==pc_vehicle_state().health);
            };
            int copies=0;
            for (const auto& car:pc_car::cars)
                if (car.exists && car.type==pc_car::onlineType(411)) ++copies;
            assert(copies==2);
            pc_actions use{};
            use.interact=1;
            auto params=[&](const char* command) {
                mp_chat_open(); mp_text(command); mp_chat_send();
                for (int i=0;i<18;i++) step({});
            };
            auto checkPhysics=[&](bool vehicle) {
                if (!getenv("PC_TEST_MP_FLAGS")) return;
                const auto handle=uint8_t(vehicle ? pc_vehicle_state().occupied_handle : 1);
                // Exercise 02AB/02AC through the VM, then restore damage rules.
                for (uint8_t on:{1,0}) {
                    uint8_t code[]={uint8_t(vehicle ? 0xac : 0xab),2,I,handle,
                        I,on,I,0,I,on,I,0,I,0,0x4e,0};
                    memcpy(script+128,code,sizeof code);
                    int tid=vm.startThread(128,0,"MPFLAGS");
                    assert(tid>=0);
                    vm.update(0);
                    assert(!vm.thread(tid)->faulted);
                    params("/physics");
                }
            };
            checkPhysics(false);
            if (getenv("PC_TEST_MP_WEATHER")) {
                assert(view.clock_paused);
                params("/clockon");
                assert(!view.clock_paused);
                params("/clockoff");
                assert(view.clock_paused);
                auto sky=[&](const char* command,int hour,int minute,int type) {
                    params(command);
                    assert(view.clock.hour==unsigned(hour) && view.clock.minute==unsigned(minute));
                    assert(weather::g.forcedType==type);
                    // Weather strength ramps on real VBlanks even with a frozen clock.
                    if (type==8 || type==19) {
                        for (int frame=0;frame<24;frame++) {
                            step({});
                            pc_world_draw(&view,640,360);
                        }
                        assert((type==8 ? weather::g.rain : weather::g.sandstorm)>0.f);
                    }
                    capture(command+1);
                };
                sky("/noon",12,0,1);
                sky("/sunset",18,30,0);
                sky("/night",0,0,1);
                sky("/fog",12,0,9);
                sky("/rain",12,0,8);
                sky("/sand",12,0,19);
                params("/noon");
                fprintf(stderr,"Server clock and weather presets OK\n");
            }
            if (getenv("PC_TEST_MP_PARAMS")) {
                // Network slots follow stream order, not server IDs.
                pc_car::Car* first=nullptr;
                for (auto& candidate:pc_car::cars)
                    if (candidate.exists && candidate.type==pc_car::onlineType(411) &&
                        fabsf(candidate.x-2496.45f)<.5f) first=&candidate;
                assert(first);
                auto& target=*first;
                params("/sidecam");
                mp_camera saved;
                assert(mp_fixed_view(&view,&saved));
                assert(fabsf(view.x-target.x+5)<.1f && fabsf(view.yaw-1.5707963f)<.01f);
                mp_restore_view(&view,&saved);
                params("/mark");
                assert(target.objective);
                for (const auto& other:pc_car::cars) if (&other!=first) assert(!other.objective);
                capture("objective");
                // R5 at 4:3 has 70 degrees horizontal field of view.
                // Widescreen preserves the vertical span of that shot.
                GLfloat projection[16];
                glGetFloatv(GL_PROJECTION_MATRIX,projection);
                assert(fabsf(projection[5]-1.9042f)<.002f);
                assert(fabsf(projection[0]*640.f/360.f-projection[5])<.001f);
                params("/unmark");
                assert(!target.objective);
                params("/windows");
                assert(target.openWindows==15);
                for (const auto& other:pc_car::cars) if (&other!=first) assert(!other.openWindows);
                capture("windows");
                params("/driverwindow");
                assert(target.openWindows==1);
                params("/glass");
                assert(!target.openWindows);
                const auto chase=view;
                capture("closed");
                assert(view.x==chase.x && view.y==chase.y && view.pitch==chase.pitch);
                params("/resetcam");
                assert(!mp_fixed_view(&view,&saved));
                params("/lock");
                step(use);
                assert(!pc_vehicle_busy() && !pc_vehicle_state().occupied_handle);
                params("/unlock");
            }
            auto transition=[&](bool entering) {
                step(use);
                assert(pc_vehicle_busy());
                assert(bool(pc_vehicle_state().occupied_handle)!=entering);
                bool door=false,body=false,closing=false;
                for (int i=0;i<550 && pc_vehicle_busy();++i) {
                    const auto stage=pc_car::current().stage;
                    const float angle=pc_car::current().entryDoor();
                    door|=angle>.8f;
                    if (!body && stage==(entering ? pc_car::Stage::Enter : pc_car::Stage::Leave) &&
                        pc_actor_phase()>.45f) {
                        body=true;
                        capture(entering ? "network-in" : "network-out");
                    }
                    closing|=stage==(entering ? pc_car::Stage::Shut : pc_car::Stage::Close);
                    step({});
                }
                assert(!pc_vehicle_busy() && door && body && closing);
                assert(pc_car::current().entryDoor()==0);
                assert(bool(pc_vehicle_state().occupied_handle)==entering);
                fprintf(stderr,"Manual %s completed, seat %u\n",entering ? "entry" : "exit",mp_game::seat());
            };
            transition(true);
            assert(pc_vehicle_state().model==411 && pc_vehicle_state().health==1000);
            seats(1,0);
            checkPhysics(true);
            if (getenv("PC_TEST_MP_PARAMS")) {
                auto& car=pc_car::current();
                params("/off");
                assert(!car.engineOn());
                for (int i=0;i<12;i++) step({},SA_INPUT_UP);
                assert(fabsf(car.speed)<.15f);
                params("/alarm");
                assert(car.alarm && !car.engineOn());
                const unsigned beforeAlarm=aesound::stats().started;
                bool sounded=false,silent=false,lit=false,dark=false;
                for (int i=0;i<120;i++) {
                    step({});
                    sounded|=car.alarmHorn();
                    silent|=!car.alarmHorn();
                    lit|=car.headlights();
                    dark|=!car.headlights();
                    if (i>50 && sounded && silent && lit && dark) break;
                }
                assert(sounded && silent && lit && dark);
                if (getenv("PC_TEST_AUDIO")) assert(aesound::stats().started>beforeAlarm);
                params("/quiet");
                assert(!car.alarm && !car.alarmHorn() && !car.headlights());
                fprintf(stderr,"Online objective, windows and parked alarm OK\n");
                params("/on");
                params("/beamcam");
                mp_camera saved;
                assert(mp_fixed_view(&view,&saved));
                assert(fabsf(view.pitch-.48f)<.01f);
                mp_restore_view(&view,&saved);
                capture("unlit");
                params("/lights");
                capture("lit");
                assert(pc_ground::texture(pc_ground::Headlights) && pc_ground::texture(pc_ground::Single));
                car.brokenLights|=1;
                capture("single-right");
                car.brokenLights=(car.brokenLights&~1)|4;
                capture("single-left");
                car.brokenLights|=5;
                capture("broken-lights");
                car.brokenLights&=~5;
                params("/resetcam");
                assert(!mp_fixed_view(&view,&saved));
                assert(car.engineOn() && car.headlights());
                params("/siren");
                assert(car.signal());
                capture("signals");
                GLfloat chaseProjection[16];
                glGetFloatv(GL_PROJECTION_MATRIX,chaseProjection);
                assert(fabsf(chaseProjection[5]-1.f/.7f)<.002f);
                params("/quiet");
                assert(!car.headlights() && !car.signal());
                for (int i=0;i<5;i++) step({},SA_INPUT_HORN);
                assert(car.signal());
                step({});
                step({},SA_INPUT_HORN);
                assert(!car.signal());
                params("/doors");
                assert(car.doors[0]>.9f && car.doors[1]>.9f && car.doors[2]>.9f);
                capture("doors");
                params("/shut");
                assert(!car.doors[0] && !car.doors[2]);
                params("/damage");
                assert(car.health==640 && car.burst==1 && car.brokenLights==1);
                assert((car.missing&pc_car::RightFront) && (car.damaged&pc_car::WingLF));
                capture("damage");
                car.burst|=8;
                for (int i=0;i<15;i++) step({});
                params("/off");
                params("/repair");
                assert(!car.engineOn());
                params("/on");
                assert(car.health==1000 && !car.burst && !car.brokenLights && !car.damaged && !car.missing);
                fprintf(stderr,"Online lock, engine, lights, siren, doors, damage and repair OK\n");
            }
            if (getenv("PC_TEST_AUDIO")) {
                for (int i=0;i<12;i++) step({});
                voices=aesound::stats().started;
                for (int i=0;i<12;i++) step({},SA_INPUT_HORN);
                assert(aehw::activeMask() && aesound::stats().started>voices);
                fprintf(stderr,"Online horn voices: %u\n",aesound::stats().started-voices);
            }
            for (int i=0;i<45;i++) step({},SA_INPUT_UP);
            assert(pc_vehicle_state().speed>0);
            capture("network-car");
            auto driveBy=[&](bool passenger) {
                if (!getenv("PC_TEST_MP_DRIVEBY")) return;
                assert(mp_game::passenger()==passenger);
                if (!passenger) {
                    mp_chat_open(); mp_text("/driveby"); mp_chat_send();
                    for (int i=0;i<24;i++) step({});
                }
                const int ammo=inv->ammo(28);
                assert(ammo>0 && inv->selected==22);
                pc_actions shoot{};
                shoot.free_aim=shoot.aim=1;
                // Rotate a quarter turn towards the occupied side window.
                const float turn=(passenger ? 1.f : -1.f)*5.235988f;
                for (int i=0;i<18;i++) step(shoot,0,turn);
                assert(pc_weapons::driving() && p.weaponType==28);
                shoot.attack=1;
                step(shoot);
                assert(p.fired && inv->ammo(28)==ammo-1 && inv->selected==22);
                const uint8_t query[]={0x70,4,I,1,G,96,0, 0x1a,4,I,1,I,28,G,100,0,
                                       0xe0,2,I,1, 0x4e,0};
                memcpy(script+128,query,sizeof query);
                int tid=vm.startThread(128,0,"MPGUN");
                assert(tid>=0);
                vm.update(0);
                assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult);
                assert(vm.globalInt(96)==28 && vm.globalInt(100)==ammo-1);
                capture(passenger ? "passenger-fire" : "driver-fire",true);
                for (int i=0;i<12;i++) step({});
                assert(!p.fired && inv->ammo(28)==ammo-1);
            };
            driveBy(false);
            // A sports car coasts longer than the old Greenwood fallback.
            for (int i=0;i<120 && pc_vehicle_state().speed>.35f;i++) step({},SA_INPUT_DOWN);
            for (int i=0;i<15;i++) step({},SA_INPUT_JUMP);
            assert(pc_vehicle_state().speed<1);
            transition(false);
            for (int i=0;i<15;i++) step({});
            use.aim=1;
            transition(true);
            assert(pc_vehicle_state().occupied_handle && mp_game::passenger());
            seats(0,1);
            checkPhysics(true);
            driveBy(true);
            for (int i=0;i<15;i++) step({});
            step(use);
            seats(1,0);
            use.aim=0;
            for (int i=0;i<15;i++) step({});
            transition(false);
            if (getenv("PC_TEST_MP_DRIVEBY")) { step({}); assert(p.weaponType==22 && !pc_weapons::driving()); }
            if (getenv("PC_TEST_MP_ENTRY")) {
                auto special=[&](const char* command,int id,bool doors) {
                    mp_chat_open(); mp_text(command); mp_chat_send();
                    for (int i=0;i<95;i++) step({});
                    fprintf(stderr,"Board %d at %.2f %.2f %.2f near=%d\n",id,p.x,p.y,p.z,pc_vehicle_near());
                    assert(pc_vehicle_near());
                    for (bool enter:{true,false}) {
                        step(use);
                        assert(pc_vehicle_busy());
                        assert(pc_vehicle_state().model==id);
                        bool hinge=false,body=false;
                        for (int i=0;i<450 && pc_vehicle_busy();i++) {
                            hinge|=pc_car::current().entryDoor()>.5f;
                            if (!body && pc_car::current().stage==(enter ? pc_car::Stage::Enter : pc_car::Stage::Leave)
                                && pc_actor_phase()>.45f) {
                                body=true;
                                char name[48];
                                snprintf(name,sizeof name,"model-%d-%s",id,enter ? "in" : "out");
                                capture(name);
                            }
                            step({});
                        }
                        assert(body && hinge==doors && !pc_vehicle_busy());
                        assert(bool(pc_vehicle_state().occupied_handle)==enter);
                        for (int i=0;i<35;i++) step({});
                    }
                    fprintf(stderr,"Vehicle %d entry and exit OK\n",id);
                };
                special("/bikeentry",522,false);
                special("/boatentry",446,false);
                special("/planeentry",593,true);
                special("/helientry",487,true);
            }
            if (getenv("PC_TEST_MP_TOW")) {
                auto command=[&](const char* cmd) {
                    mp_chat_open(); mp_text(cmd); mp_chat_send();
                    for (int i=0;i<25;i++) step({});
                };
                int looseSlot=-1,trailerSlot=-1;
                for (int i=0;i<pc_car::Capacity;i++) {
                    if (mp_game::model(i+1)==411 && pc_car::cars[i].x<2490) looseSlot=i;
                    if (mp_game::model(i+1)==435) trailerSlot=i;
                }
                assert(looseSlot>=0 && trailerSlot>=0);
                auto& loose=pc_car::cars[looseSlot];
                float last=loose.x;
                loose.coast=30;
                loose.speed=3;
                for (int i=0;i<55;i++) step({});
                assert(fabsf(loose.x-last)>.1f);
                command("/sedan");
                assert(pc_vehicle_state().model==560);
                use.aim=1;
                static uint8_t shuffle[]={0x76,6,I,1,I,0,0x4e,0};
                shuffle[5]=uint8_t(pc_car::selected+1);
                assert(vm.openBuffer(shuffle,sizeof shuffle,128));
                for (int i=1;i<=4;i++) {
                    if (i==1) {
                        int tid=vm.startThread(0,0,"MPSHUFF");
                        assert(tid>=0);
                        vm.update(0);
                        assert(!vm.thread(tid)->faulted);
                    } else step(use);
                    assert(mp_game::occupant(pc_car::selected+1,i%4-1)==1);
                    for (int k=0;k<10;k++) step({});
                }
                static uint8_t check[]={0xab,7,I,0,I,0,0x4e,0};
                check[3]=uint8_t(trailerSlot+1);
                for (int i=0;i<pc_car::Capacity;i++) if (mp_game::model(i+1)==403) check[5]=uint8_t(i+1);
                assert(vm.openBuffer(check,sizeof check,128));
                command("/tow");
                assert(pc_vehicle_state().model==403);
                auto towing=[&]() {
                    assert(check[5]==pc_car::selected+1);
                    int tid=vm.startThread(0,0,"MPHITCH");
                    assert(tid>=0);
                    vm.update(0);
                    assert(!vm.thread(tid)->faulted);
                    return vm.thread(tid)->condResult;
                };
                assert(towing());
                float y=pc_car::cars[trailerSlot].y;
                for (int i=0;i<70;i++) step({},SA_INPUT_UP);
                assert(pc_car::cars[trailerSlot].y>y+.05f);
                capture("tow",true);
                command("/detach");
                assert(!towing());
                command("/attach");
                assert(towing());
                fprintf(stderr,"Online seat changes, coasting and hitch OK\n");
            }
            if (getenv("PC_TEST_MP_BUS")) {
                const uint8_t check[]={0xea,1,G,80,0,G,96,0, 0xe9,1,G,80,0,G,100,0,
                    0x32,4,G,80,0,I,7,G,104,0, 0x31,4,G,80,0,I,6, 0x4e,0};
                memcpy(script+128,check,sizeof check);
                for (const char* cmd:{"/busentry","/coachentry"}) {
                    params(cmd);
                    for (int i=0;i<90;i++) step({});
                    fprintf(stderr,"%s at %.2f %.2f %.2f near=%d\n",cmd,p.x,p.y,p.z,pc_vehicle_near());
                    use.aim=1;
                    transition(true);
                    assert(mp_game::seat()==1);
                    const auto& bus=pc_car::modelFor(pc_car::current().type);
                    assert(bus.bus() && !bus.visibleSeat(8) && bus.visibleSeat(0));
                    assert(pc_car::vehicleClip(bus,PC_ENTER_R,8).data!=pc_car::vehicleClip(pc_car::modelFor(0),PC_ENTER_R,1).data);
                    for (unsigned i=2;i<=8;i++) {
                        for (int j=0;j<10;j++) step({});
                        step(use);
                        assert(mp_game::seat()==i && !pc_vehicle_busy());
                    }
                    seats(0,0);
                    int tid=vm.startThread(128,0,"BUS");
                    assert(tid>=0);
                    vm.update(0);
                    assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult);
                    assert(vm.globalInt(96)==8 && vm.globalInt(100)==1 && vm.globalInt(104)==1);
                    use.aim=0;
                    transition(false);
                    fprintf(stderr,"%s eight passenger seats and SCM queries OK\n",cmd);
                }
                params("/vanentry");
                for (int i=0;i<90;i++) step({});
                use.aim=1;
                transition(true);
                const auto& van=pc_car::modelFor(pc_car::current().type);
                assert(van.ide.id==413 && van.passengers()==3 && van.vanRear(2));
                assert(pc_car::vehicleClip(van,PC_ENTER_L,2).data!=pc_car::vehicleClip(van,PC_ENTER_L,1).data);
                float left[3],right[3];
                pc_car::seatPoint(van,2,left);
                pc_car::seatPoint(van,3,right);
                assert(fabsf(left[1]-right[1]-.6f)<.001f && van.seatYaw(2)==-90 && van.seatYaw(3)==90);
                step(use);
                assert(mp_game::seat()==2);
                use.aim=0;
                transition(false);
                fprintf(stderr,"Van rear seat and door OK\n");
            }
            fprintf(stderr,"Online knife, grenade, driver and passenger OK\n");
        }
        if (getenv("PC_TEST_MP_GUN")) {
            auto& p=player::g;
            assert(p.weaponType==22 && p.weapon.clip>0 && p.weapon.clip<=34);
            const int clip=p.weapon.clip;
            const int rounds=p.weapon.total;
            pc_actions fire{};
            fire.aim=fire.attack=fire.free_aim=1;
            pc_play_move(&view,&fire,0,0,0,1.f/30);
            assert(p.weapon.total==rounds-1 && p.weapon.clip==clip-1);
            mp_tick(t+33,&view);
            t+=33;
            assert(p.weapon.total==rounds-1);
        }
        if (auto fixture=getenv("PC_TEST_DL_FIXTURE")) {
            const auto& session=mp_game::radarSession();
            const bool large=getenv("PC_TEST_DL_EXTRA") && atoi(getenv("PC_TEST_DL_EXTRA"))>0;
            assert(session.spawn.skin==20001 && session.downloads.total==(large ? 603u : 3u));
            if (large) {
                assert(session.downloads.index(20001)>=512 && session.downloads.index(-1000)>=512);
                assert(session.downloads.base(-2599)==1337);
            }
            // Object creation order and delivery relative to spawn can vary.
            for (int i=0;i<20;i++) {
                SDL_Delay(10);
                mp_tick(t+=10,&view);
            }
            assert((pc_ped::cachedSkin(20001)>=pc_ped::Models)==(strcmp(fixture,"broken")!=0));
            int count=0;
            auto* objects=mp_placements(&count);
            bool found=false;
            for (int i=0;i<count;i++) if (objects[i].custom==-1000) {
                found=objects[i].model==1337;
                assert(mp_custom_fallback(&objects[i])==(!strcmp(fixture,"broken") ? 18631 : 1337));
            }
            assert(found);
            if (!strcmp(fixture,"valid")) {
                col::update(player::g.x,player::g.y,player::g.z);
                col::Hit h{};
                assert(col::groundAt(2496,-1663.5f,16,14,h) && h.onlineSlot && h.surface==9);
                assert(fabsf(h.z-14.55f)<.02f);
                float floor=0;
                assert(pc_scm::groundZ(2496,-1663.5f,16,floor) && fabsf(floor-h.z)<.02f);
                auto& vm=pc_scm::runtime();
                static uint8_t bytes[256]{};
                assert(vm.openBuffer(bytes,sizeof bytes,128));
                auto clear=[&](int mask) {
                    int n=0;
                    bytes[n++]=0xbd; bytes[n++]=6;
                    for (float f:{2496.f,-1663.5f,16.f,2496.f,-1663.5f,14.f}) {
                        bytes[n++]=scm::PARAM_FLOAT;
                        memcpy(bytes+n,&f,4); n+=4;
                    }
                    for (int i=0;i<5;i++) {
                        bytes[n++]=scm::PARAM_INT16; bytes[n++]=(mask>>i)&1; bytes[n++]=0;
                    }
                    bytes[n++]=0x4e; bytes[n++]=0;
                    int tid=vm.startThread(0,0,"SIGHT");
                    assert(tid>=0);
                    vm.update(0);
                    assert(!vm.thread(tid)->faulted);
                    return vm.thread(tid)->condResult;
                };
                assert(!clear(scm::Sight::Objects) && clear(scm::Sight::Buildings));
                unsigned near=mp_game::customTriangles(-1001,10);
                unsigned far=mp_game::customTriangles(-1001,60);
                fprintf(stderr,"Custom COL ground %.2f, SCM 06BD OK, LOD %u -> %u triangles\n",floor,near,far);
                assert(far && far<near);
            } else {
                assert(mp_game::customCollision(-1000)==-1);
                assert((mp_game::customTriangles(-1000,10)>0)==!strcmp(fixture,"badcol"));
            }
        }
        capture("joined");
        if (auto fixture=getenv("PC_TEST_DL_FIXTURE"); fixture && !strcmp(fixture,"valid")) {
            for (auto command:{"/private","/missing","/stock"}) {
                mp_chat_open(); mp_text(command); mp_chat_send();
                for (int i=0;i<24;i++) {
                    SDL_Delay(10);
                    mp_tick(t+=10,&view);
                    if (i%6==0) pc_world_draw(&view,captureWidth,captureHeight);
                }
                capture(command+1);
            }
            const auto& dl=mp_game::radarSession().downloads;
            if (dl.models[dl.index(-1000)].world==0) {
                const auto initial=dl.budget;
                for (int world:{7,0}) {
                    mp_chat_open(); mp_text(world ? "/away" : "/home"); mp_chat_send();
                    for (int i=0;i<150;i++) {
                        SDL_Delay(10);
                        mp_tick(t+=10,&view);
                        if (i>30 && dl.world==world && dl.stage==mp::Downloads::Idle) break;
                    }
                    assert(dl.world==world && dl.stage==mp::Downloads::Idle && dl.budget==initial);
                    assert(dl.base(20001)==7 && dl.base(-1001)==1337);
                    assert(dl.base(-1000)==(world ? -1 : 1337));
                    int count=0;
                    auto* objects=mp_placements(&count);
                    bool found=false;
                    for (int i=0;i<count;i++) found|=objects[i].custom==-1000;
                    assert(found==(world==0));
                    assert(world ? mp_game::customCollision(-1000)==mp_game::HiddenModel :
                                   mp_game::customCollision(-1000)>=0);
                }
                fprintf(stderr,"DL world round trip, skin, collision and cache reuse OK\n");
                const auto& live=mp_game::radarSession();
                mp_chat_open(); mp_text("/dense"); mp_chat_send();
                for (int i=0;i<240;i++) {
                    SDL_Delay(10);
                    mp_tick(t+=10,&view);
                }
                int count=0;
                const auto* scene=mp_placements(&count);
                unsigned visibleMeshes=0,solids=0;
                for (int id=-2000;id>-2200;--id) {
                    visibleMeshes+=mp_game::customTriangles(id,10)>0;
                    solids+=mp_game::customCollision(id)>=0;
                }
                fprintf(stderr,"Dense DL map %d placements, %u meshes and %u collisions\n",count,visibleMeshes,solids);
                assert(count>=201 && visibleMeshes>0 && solids>visibleMeshes);
                assert(mp_game::customCollision(-2200)<0);
                // Force a graphics-only eviction while keeping the physical map.
                for (int i=0;i<60;i++)
                    mp_game::streamObjects(scene,count,2516,-1655,13,view.clock.hour);
                assert(!mp_game::customTriangles(-1000,10) && mp_game::customCollision(-1000)>=0);
                col::update(2496,-1663.5f,16);
                col::Hit hit{};
                assert(col::groundAt(2496,-1663.5f,16,14,hit) && hit.onlineSlot && hit.surface==9);
                mp_chat_open(); mp_text("/probe"); mp_chat_send();
                for (int i=0;i<240;i++) {
                    SDL_Delay(10);
                    mp_tick(t+=10,&view);
                    if (!live.findZ && fabsf(live.spawn.x-2595)<.1f) break;
                }
                fprintf(stderr,"DL teleport target %.2f, player Z %.2f\n",live.spawn.z,player::g.z);
                assert(!live.findZ && fabsf(live.spawn.z-83.25f)<.02f && player::g.z>=81.75f);
                assert(mp_game::customCollision(-2200)>=0 && mp_game::customCollision(-1000)<0);
                // A second model 80 m ahead is outside the stationary radius.
                mp_placement road{};
                road.custom=-2250;
                road.matrix[12]=2675;
                road.matrix[13]=80;
                road.matrix[14]=1663.5f;
                mp_game::streamCollision(&road,1,2595,-1663.5f,82,view.clock.hour,0,0,false);
                assert(mp_game::customCollision(-2250)<0);
                mp_game::streamCollision(&road,1,2595,-1663.5f,82,view.clock.hour,32,0,false);
                assert(mp_game::customCollision(-2250)>=0);
            }
        }
        if (!getenv("PC_TEST_MP_AVATARS")) while (!pc_hud_step(&view)) {}
        if (getenv("PC_TEST_MP_WORLD")) {
            auto waitFrames=[&](int frames) {
                for (int i=0;i<frames;i++) {
                    SDL_Delay(10);
                    mp_tick(t+=10,&view);
                    col::update(player::g.x,player::g.y,player::g.z);
                }
            };
            auto command=[&](const char* cmd) {
                mp_chat_open(); mp_text(cmd); mp_chat_send();
                waitFrames(30);
            };
            auto crate=[]() -> const float* {
                int count;
                auto* entries=mp_placements(&count);
                bool barrier=false;
                const float* found=nullptr;
                for (int i=0;i<count;i++) {
                    if (entries[i].model==1425) barrier=true;
                    if (entries[i].model==1224) found=entries[i].matrix;
                }
                assert(barrier);
                return found;
            };
            auto solid=[](float x) {
                col::Hit hit;
                bool ok=col::groundAt(x,-1660,15,12.55f,hit);
                fprintf(stderr,"Object probe %.1f hit=%d z=%.2f\n",x,ok,ok ? hit.z : 0);
                return ok;
            };
            waitFrames(20);
            assert(mp_removed(1211,2495,-1660,13) && !mp_removed(1211,2400,-1660,13));
            assert(crate() && solid(2493) && !solid(2497));
            auto placement=[](int model,int nth=0) -> const mp_placement* {
                int n;
                auto* entries=mp_placements(&n);
                for (int i=0;i<n;i++) if (entries[i].model==model && nth--==0) return &entries[i];
                return nullptr;
            };
            auto material=[&]() {
                auto* p=placement(1224);
                assert(p && p->materials[0]);
                return p->materials[0];
            };
            assert(placement(1271) && placement(1271)->materials[0]);
            assert(fabsf(placement(1271)->matrix[12]-2493.25f)<.01f);
            assert(placement(1238) && fabsf(placement(1238)->matrix[12]-2499)<.1f);
            capture("objects",true);
            command("/paint");
            assert(material()->color==0xff4040ffu);
            command("/texture");
            assert(!strcmp(material()->texture,"Crate_B"));
            capture("texture",true);
            command("/sign");
            assert(material()->kind==2 && !strcmp(material()->text,"GROVE"));
            command("/hat");
            capture("firstpose",true);
            waitFrames(3);
            const auto* hat=placement(1238,1);
            assert(hat && hat->materials[0] && hat->materials[1]);
            assert(hat->materials[0]->color==0xff563412 && hat->materials[1]->color==0xffefcdab);
            capture("sign",true);
            command("/off");
            assert(!placement(1238,1));
            command("/move");
            assert(crate()[12]>2493 && crate()[12]<2497);
            command("/stop");
            float stopped=crate()[12],axis=crate()[0];
            const auto& stoppedSession=mp_game::radarSession();
            assert(stoppedSession.lines);
            const auto& line=stoppedSession.history[(stoppedSession.lines-1)%mp::Session::History];
            float serverX=0,serverAngle=0;
            assert(sscanf(line.text,"Stopped X=%f Z-angle=%f",&serverX,&serverAngle)==2);
            fprintf(stderr,"StopObject X %.5f (server %.5f), server rotation %.5f\n",stopped,serverX,serverAngle);
            assert(fabsf(serverX-stopped)<.0005f && fabsf(axis-cosf(serverAngle*.01745329252f))<.0001f);
            waitFrames(10);
            assert(crate()[12]==stopped && crate()[0]==axis && solid(stopped));
            command("/reset");
            assert(crate()[12]==2493 && crate()[0]==1);
            command("/turn");
            // Shortest arc to 270 degrees, including the attached box.
            assert(crate()[12]>2493 && crate()[12]<2497 && placement(1271)->matrix[14]>1660);
            command("/shift");
            assert(crate()[12]>2495 && crate()[12]<2497);
            waitFrames(110);
            assert(crate()[12]==2497 && fabsf(crate()[0])<.001f);
            assert(solid(2497) && !solid(2493));
            assert(fabsf(placement(1271)->matrix[14]-1660.25f)<.01f);
            command("/reset");
            command("/move");
            waitFrames(210);
            assert(crate()[12]==2497 && fabsf(crate()[0])<.001f);
            assert(!solid(2493) && solid(2497));
            assert(fabsf(placement(1271)->matrix[12]-2497)<.01f);
            assert(fabsf(placement(1271)->matrix[14]-1659.75f)<.01f);
            command("/carry");
            assert(placement(1271) && fabsf(placement(1271)->matrix[12]-player::g.x)<1);
            command("/remove");
            assert(!crate() && !solid(2497));
            capture("removed",true);
            for (const char* action:{"/chain","/reverse"}) {
                command(action);
                int boxes=0;
                bool last=false;
                int count;
                const auto* entries=mp_placements(&count);
                for (int i=0;i<count;i++) if (entries[i].model==1271) {
                    const auto& box=entries[i];
                    ++boxes;
                    if (box.materials[0] && box.materials[0]->color==0xff563412)
                        last=fabsf(box.matrix[12]-2511)<.01f;
                }
                fprintf(stderr,"%s visible boxes=%d last material=%d\n",action,boxes,last);
                assert(boxes==mp::Scene::MaxChain && last);
                command("/clearchain");
                assert(!placement(1271));
            }
            const auto& session=mp_game::radarSession();
            for (bool low : {false,true}) {
                const float x=low ? -6400.f : 4500.f,y=low ? 7250.f : -5100.f,z=low ? -450.f : 65000.f;
                command(low ? "/lowmap" : "/highmap");
                float floor=0;
                fprintf(stderr,"Map teleport %.2f %.2f %.2f interior=%d\n",player::g.x,player::g.y,player::g.z,session.world.interior);
                assert(mp_playing() && session.world.interior==(low ? 3 : 0));
                assert(session.world.bounds.xmax==x+8 && session.world.bounds.ymin==y-8);
                assert(material()->color==(low ? 0xff55ff55u : 0xff4040ffu));
                assert(pc_scm::groundZ(x,y,z+10,floor) && fabsf(floor-z)<2);
                assert(fabsf(player::g.z-floor-.6f)<.1f);
                for (int i=0;i<90;++i) {
                    waitFrames(1);
                    pc_play_move(&view,&controls,0,0,0,.01f);
                }
                assert(fabsf(player::g.x-x)<.1f && fabsf(player::g.y-y)<.1f && fabsf(player::g.z-floor)<.1f);
                capture(low ? "lowmap" : "highmap",true);
            }
            command("/mapreset");
            assert(!placement(1224) && !session.world.interior && session.world.bounds.xmax==mp::WorldLimit);
            assert(fabsf(player::g.x-2495)<.1f);
        }
        if (const char* role=getenv("PC_TEST_MP_TRAJECTORY")) {
            const bool shooter=!strcmp(role,"shooter");
            const char* requested=getenv("PC_TEST_PROJECTILE");
            const int weapon=requested ? atoi(requested) : 35;
            assert(weapon==35 || weapon==36 || weapon==39);
            const auto& g=mp_game::radarSession();
            auto advance=[&](int frames) {
                while (frames--) {
                    SDL_Delay(16);
                    mp_tick(t+=16,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
            };
            if (!shooter) {
                const auto& p=player::g;
                pc_walk_resume(p.x-4,p.y,p.z);
            } else {
                mp_chat_open(); mp_text("/tests"); mp_chat_send();
                advance(36);
                int row=weapon==39 ? 18 : weapon==36 ? 16 : 15;
                assert(mp_modal() && mp_pointer(34,82+20*row,640,448,1));
                advance(55);
                assert(player::g.weaponType==weapon);
                view.yaw=0;
                view.pitch=.08f;
                controls.attack=1;
                advance(2);
                controls={};
            }
            bool moving=false,exploded=false;
            for (int i=0;i<1600 && !exploded;i++) {
                int actor=shooter ? 1 : -1;
                if (!shooter) for (const auto& peer:g.peers) if (peer.id>=0) actor=1001+peer.id;
                float point[3];
                int type,life;
                if (actor>=0 && pc_heavy::sample(actor,point,type,life)) {
                    moving|=type==weapon;
                    exploded=type==51;
                    fprintf(stderr,"Trajectory %s %d %d %.5f %.5f %.5f\n",role,type,life,point[0],point[1],point[2]);
                }
                if (shooter && weapon==39 && i==100) {
                    pc_weapon_cycle(1);
                    advance(15);
                    assert(player::g.weaponType==40);
                    controls.attack=1;
                }
                advance(1);
                controls.attack=0;
            }
            assert(moving && exploded);
            // An explosion lasts 18 ticks. Check again after it has expired
            // so a repeated fire bit cannot hide a second delayed rocket.
            advance(21);
            for (int i=0;i<39;i++) {
                float xyz[3];
                int type,life;
                if (shooter) assert(!pc_heavy::sample(1,xyz,type,life));
                else for (const auto& peer:g.peers) if (peer.id>=0)
                    assert(!pc_heavy::sample(1001+peer.id,xyz,type,life));
                advance(1);
            }
            mp_close();
            return;
        }
        if (getenv("PC_TEST_MP_HEAVY")) {
            auto step=[&](int frames) {
                while (frames--) {
                    SDL_Delay(16);
                    mp_tick(t+=16,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
            };
            int row=15;
            for (int type:{35,36,37,39,40}) {
                if (type==40) pc_weapon_cycle(1);
                else {
                    mp_chat_open(); mp_text("/tests"); mp_chat_send();
                    step(22);
                    assert(mp_modal() && mp_pointer(34,82+20*row,640,448,1));
                    ++row;
                }
                step(20);
                assert(!mp_modal() && player::g.weaponType==type);
                view.pitch=-.35f;
                controls.attack=1;
                step(5);
                controls={};
                step(type==39 ? 70 : 18);
                fprintf(stderr,"Online heavy weapon %d fired\n",type);
            }
        }
        if (getenv("PC_TEST_MP_PARA")) {
            auto step=[&](int frames) {
                while (frames--) {
                    SDL_Delay(16);
                    mp_tick(t+=16,&view);
                    pc_play_move(&view,&controls,0,0,0,.016f);
                }
            };
            mp_chat_open(); mp_text("/tests"); mp_chat_send();
            step(24);
            assert(mp_modal() && mp_pointer(34,362,640,448,1));
            step(55);
            fprintf(stderr,"Parachute spawn z %.2f weapon %d motion %d\n",player::g.z,player::g.weaponType,pc_actor_motion());
            assert(!mp_modal() && pc_weapons::inventory(1)->has(46) && pc_actor_motion()==PC_SKYDIVE);
            controls.attack=1;
            step(6);
            controls={};
            for (int i=0;i<240 && pc_actor_motion()==PC_PARA_OPEN;i++) step(1);
            step(10);
            capture("canopy",true);
            assert(pc_actor_motion()==PC_PARA_FLOAT);
            controls.world_x=-1;
            step(12);
            assert(pc_actor_motion()==PC_PARA_LEFT);
        }
        if (getenv("PC_TEST_MP_JET")) {
            auto fly=[&](unsigned buttons,int frames) {
                for (int i=0;i<frames;i++) {
                    SDL_Delay(16);
                    mp_tick(t+=16,&view);
                    pc_play_move(&view,&controls,buttons,0,0,.016f);
                }
            };
            mp_chat_open(); mp_text("/tests"); mp_chat_send();
            fly(0,30);
            assert(mp_modal() && mp_pointer(34,302,640,448,1));
            fly(0,30);
            assert(!mp_modal() && mp_game::specialAction()==2);
            const float start=player::g.z;
            fly(SA_INPUT_JUMP,60);
            assert(player::g.z>start+3);
            capture("jet",true);
            controls.world_y=1;
            float y=player::g.y;
            fly(0,40);
            assert(player::g.y>y+1);
            controls.world_y=0;
            fly(SA_INPUT_SECONDARY,110);
            assert(player::g.z<start+1);
            controls.interact=1;
            fly(0,1);
            controls.interact=0;
            fly(0,10);
            assert(!mp_game::specialAction());
        }
        if (getenv("PC_TEST_MP_PICKUPS")) {
            // open.mp defaults to a 1000 ms entity streaming interval.
            auto poll=[&](int frames=40) {
                for (int i=0;i<frames;i++) { SDL_Delay(10); mp_tick(t+=10,&view); }
            };
            mp_chat_open(); mp_text("/tests"); mp_chat_send();
            poll();
            const auto& markers=mp_game::radarSession();
            for (int i=0;i<=8;i++) {
                assert(mp_modal() && mp_pointer(34,242,640,448,1));
                poll(18);
                const auto& m=markers.checkpoints[1];
                assert(markers.checkpoints[0].id==0 && m.id==1 && m.type==i && m.radius==2.f);
                assert(m.forward().z>.5f && markers.icons[99].style==3 && markers.icons[99].rgba==0x62e5c4ff);
                if (i==7 || i==8) assert(m.animationTick && m.heightOffset>0);
                if (i==1 || i==4) capture(i==1 ? "finish" : "air",true);
            }
            // The server observes entry and exit from on-foot sync, even
            // with TextDraw selection active. Cross the raised gate last.
            const auto origin=player::g;
            for (const auto& m:markers.checkpoints) {
                player::g.x=m.x;
                player::g.y=m.y;
                player::g.z=m.z-.9f;
                const float anchor=m.z,offset=m.heightOffset;
                poll(35);
                if (m.id==1) {
                    // Entering near the top of the bobbing cycle can
                    // leave the ring above its anchor for several ticks.
                    fprintf(stderr,"Race ring height %.2f -> %.2f, anchor %.2f\n",offset,m.heightOffset,m.z);
                    assert(m.descending && m.heightOffset<offset && m.z==anchor);
                    poll(140);
                    assert(m.heightOffset<0 && m.z==anchor);
                }
            }
            player::g.x=origin.x;
            player::g.y=origin.y;
            player::g.z=origin.z;
            poll(35);
            assert(mp_pointer(34,122,640,448,1));
            poll();
            assert(markers.checkpoints[0].id<0 && markers.checkpoints[1].id<0 && markers.icons[99].sprite<0);
            puts("Normal checkpoint, nine race types, altitude and icon removal OK");
            assert(mp_modal() && mp_pointer(34,82,640,448,1));
            poll(150);
            int count=0;
            auto* pickups=mp_placements(&count);
            capture("pickups",true);
            unsigned mask=0;
            for (int i=0;i<count;i++) {
                fprintf(stderr,"Pickup model %d at %.1f %.1f %.1f\n",pickups[i].model,
                        pickups[i].matrix[12],-pickups[i].matrix[14],pickups[i].matrix[13]);
                if (pickups[i].model==1240) mask|=1;
                if (pickups[i].model==1242) mask|=2;
                if (pickups[i].model==1212) mask|=4;
            }
            assert(count==3 && mask==7);
            auto& cj=player::g;
            assert(!mp_modal() && cj.health==50 && !cj.armour);
            int money=cj.money;
            float startX=cj.x,startY=cj.y;
            // Enter every pickup separately, then leave its radius so the
            // client cannot hide a missed server removal behind the inside flag.
            for (int i=0;i<4;i++) {
                cj.x=startX-3+2*i;
                cj.y=startY+2.2f;
                poll();
                cj.y=startY;
                poll();
                mp_placements(&count);
                assert(count==(i<3 ? 2-i : 0));
                assert(cj.health==100 && cj.armour==(i>=1 ? 100 : 0));
                assert(cj.money==money+(i>=2 ? 100 : 0));
                assert(pc_weapons::inventory(1)->ammo(31)==(i==3 ? 120 : 0));
            }
            money=cj.money;
            mp_chat_open(); mp_text("/tests"); mp_chat_send();
            poll();
            assert(mp_pointer(34,102,640,448,1));
            poll(150);
            mp_placements(&count);
            assert(!count && player::g.money==money);
            pc_street::report(pc_street::Crime::ShootCop,pc_police::Officer);
            assert(!mp_game::showClock() && !mp_game::widescreen() && !cj.wantedLevel);
            assert(mp_pointer(34,142,640,448,1));
            poll();
            assert(cj.wantedLevel==4 && mp_game::showClock() && !view.clock_paused);
            assert(view.clock.hour==18 && view.clock.minute==30);
            pc_street::report(pc_street::Crime::ShootCop,pc_police::Officer);
            assert(cj.wantedLevel==4 && !pc_police::wanted());
            capture("serverstars",true);
            assert(mp_pointer(34,162,640,448,1));
            poll();
            assert(mp_game::widescreen() && cj.wantedLevel==4);
            capture("serverwide",true);
            assert(mp_pointer(34,182,640,448,1));
            poll();
            assert(!mp_game::widescreen() && !mp_game::showClock() && !cj.wantedLevel);
            assert(view.clock_paused && view.clock.hour==12);
            assert(mp_pointer(34,202,640,448,1));
            poll();
            assert(!mp_modal());
            auto& vm=pc_scm::runtime();
            constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
            // Start multiplayer-test --spectated first for a second row.
            uint8_t local=getenv("PC_TEST_MP_SCORES") ? 1 : 0;
            static uint8_t script[256]={
                0xd6,11,I,1,0xd5,11,0x4e,0,
                0x65,11,I,local,G,80,0,0x2a,11,I,local,G,84,0,0x4e,0,
                0xd6,11,I,0,0xd5,11,0x4e,0,
                0x39,11,scm::PARAM_GLOBAL_LONG_STR,92,0,G,88,0,
                0x3a,11,scm::PARAM_GLOBAL_LONG_STR,108,0,0x4e,0,
                0x0b,1,I,0,G,120,0,0xc0,1,I,0,G,124,0,0x4e,0,
                0xbf,0,G,128,0,G,132,0,0xbd,1,G,136,0,0x4e,0
            };
            assert(vm.openBuffer(script,sizeof script,144));
            auto run=[&](int offset) {
                int tid=vm.startThread(offset,0,"SCORES");
                assert(tid>=0);
                vm.update(0);
                assert(!vm.thread(tid)->faulted);
                return vm.thread(tid)->condResult;
            };
            if (getenv("PC_TEST_LOCKED")) {
                run(32);
                assert(vm.globalInt(88)==17942 && vm.globalInt(92)==0x2e373231);
                assert(vm.globalInt(108)==0x706f6f6c);
            }
            assert(run(0) && mp_modal());
            poll(325);
            run(8);
            assert(vm.globalInt(80)==-42 && vm.globalInt(84)>=0);
            capture("scoreboard",true);
            if (local) {
                assert(mp_pointer(320,130,640,360,1));
                assert(mp_pointer(320,130,640,360,2));
            }
            else mp_keypress(MP_ACCEPT,t);
            assert(!mp_modal());
            poll();
            mp_scores(1);
            poll(330);
            run(8);
            assert(vm.globalInt(80)==-35);
            assert(!run(24) && !mp_modal());
            puts("Scoreboard, ping, signed score, refresh, player click and SAMPFUNCS OK");
            if (getenv("PC_TEST_MP_POOLS")) {
                mp_chat_open(); mp_text("/tests"); mp_chat_send();
                poll();
                assert(mp_pointer(34,222,640,448,1));
                poll(200);
                const auto& g=mp_game::radarSession();
                auto checkPools=[&](int expected,int areas) {
                    int items=0,zones=0,flashing=0;
                    for (int i=0;i<g.pickups.size();i++) items+=g.pickups[i].id>=0;
                    for (int i=0;i<g.scene.zones.size();i++) if (g.scene.zones[i].id>=0) {
                        ++zones;
                        flashing+=g.scene.zones[i].flashing;
                    }
                    fprintf(stderr,"Pool stress: %d pickups, %d zones, %d flashing\n",items,zones,flashing);
                    assert(items==expected && zones==areas && flashing==(areas ? 4 : 0));
                };
                checkPools(160,260);
                mp_placements(&count);
                assert(count==mp::Session::VisiblePickups);
                capture("poolstress",true);
                mp_chat_open(); mp_text("/tests"); mp_chat_send();
                poll();
                assert(mp_pointer(34,122,640,448,1));
                poll(150);
                checkPools(0,0);
                auto hudAction=[&](int y) {
                    mp_chat_open(); mp_text("/tests"); mp_chat_send(); poll();
                    assert(mp_pointer(34,y,640,448,1));
                    poll();
                    assert(!mp_modal());
                    run(47); // STORE_SCORE and STORE_WANTED_LEVEL
                };
                hudAction(262);
                assert(!strcmp(g.nickname(g.id),"Driver_0"));
                assert(vm.globalInt(120)==-75 && vm.globalInt(124)==6);
                assert(g.scores[g.id].points==-35);
                assert(!*g.banners[4].text && !strcmp(g.banners[3].text,"~r~Debt~N~~h~$75"));
                capture("player-hud",true);
                hudAction(282);
                assert(!vm.globalInt(120) && !vm.globalInt(124) && !*g.banners[3].text);
                puts("Server rename, debt, reset, stars and GameText replacement through HUD and SCM OK");
                hudAction(302);
                assert(!view.clock_paused && mp_game::showClock() && g.timerSynced);
                assert(view.clock.hour==23 && view.clock.minute==58);
                assert(weather::g.oldType==8 && weather::g.newType==8 && weather::g.forcedType==8);
                for (int i=0;i<11;i++) pc_world_move(&view,0,0,0,0,0,.1f);
                hudAction(322);
                assert(view.clock.hour==23 && view.clock.minute==59);
                assert(weather::g.oldType==8 && weather::g.newType==8 && weather::g.forcedType==1);
                hudAction(342);
                assert(view.clock_paused && !mp_game::showClock());
                assert(view.clock.hour==6 && view.clock.minute==59);
                assert(weather::g.oldType==9 && weather::g.newType==9 && weather::g.forcedType==9);
                run(63); // GET_TIME_OF_DAY and GET_GAME_TIMER
                assert(vm.globalInt(128)==6 && vm.globalInt(132)==59);
                assert(uint32_t(vm.globalInt(136))==g.serverTime(t));
                puts("Running clock, global hour, frozen minute, weather targets and server timer OK");
            }
        }
        if (getenv("PC_TEST_MP_PREVIEW")) {
            mp::Session::Label label{};
            label.w=.48f; label.h=1.5f; label.x=320; label.y=70; label.selectable=true;
            strcpy(label.text,"Groves ~g~Stra\337e~n~{FF0000}Test");
            const int sizes[][2]={{400,240},{960,544},{640,360},{1366,768},{1920,1080}};
            for (unsigned style=0;style<4;style++) for (unsigned align:{0u,4u,8u}) {
                label.style=style; label.flags=align|16; label.outline=style%2;
                label.right=align==8 ? 90 : 480;
                label.bottom=align==8 ? 160 : 90;
                auto ref=pc_textdraw::layout(label,640,448);
                assert(ref.w==160 && ref.h==90 && ref.x==(align==8 ? 240 : align==4 ? 160 : 320));
                for (auto& size:sizes) {
                    auto b=pc_textdraw::layout(label,size[0],size[1]);
                    assert(fabsf(b.x*640/size[0]-ref.x)<.001f && fabsf(b.y*448/size[1]-ref.y)<.001f);
                    assert(fabsf(b.w*640/size[0]-ref.w)<.001f && fabsf(b.h*640/size[0]-ref.h)<.001f);
                }
            }
            label.selectable=false; label.flags=16; label.style=3;
            label.w=1; label.outline=0;
            strcpy(label.text,"!!");
            auto spaces=pc_textdraw::layout(label,640,448);
            // Original fonts.dat replacement width, or fallback on old packs.
            assert(spaces.w==20 || spaces.w==38);
            label.w=.48f; label.flags=0; label.right=350;
            strcpy(label.text,"MMMMMMMMMMMMMMMM");
            auto wrapped=pc_textdraw::layout(label,640,448);
            assert(wrapped.w<=30 && wrapped.h>20);
            mp_material mat{};
            mat.size=40; mat.fontSize=24; mat.color=0xffff0000; mat.bold=1;
            strcpy(mat.texture,"Arial");
            strcpy(mat.text,"ABC\r{FF00FF00}Test");
            GLuint sign=mp_text_texture(&mat);
            assert(sign && mp_text_texture(&mat)==sign);
            glBindTexture(GL_TEXTURE_2D,sign);
            unsigned char ink[64][128][4];
            glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,ink);
            unsigned redInk=0,greenInk=0;
            for (int y=0;y<64;y++) for (auto& px:ink[y]) if (px[3]) {
                if (y<24 && px[0]>px[1]) redInk++;
                if (y>=24 && px[1]>px[0]) greenInk++;
            }
            assert(redInk && greenInk);
            auto poll=[&] {
                for (int i=0;i<35;i++) { SDL_Delay(10); mp_tick(t+=10,&view); }
            };
            mp_chat_open(); mp_text("/tests"); mp_chat_send();
            poll();
            assert(mp_modal() && mp_pointer(34,82,640,448,1));
            poll();
            for (auto& size:sizes) {
                float sx=size[0]/640.f,sy=size[1]/448.f;
                assert(mp_pointer(220*sx,200*sy,size[0],size[1],0));
                assert(!mp_pointer(291*sx,200*sy,size[0],size[1],0));
            }
            assert(!mp_pointer(189,200,640,448,0));
            assert(!mp_pointer(290,200,640,448,0));
            capture("preview",true);
            unsigned char pixel[4];
            glReadPixels(240,190,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
            assert(pixel[0]<160 && pixel[1]>200 && pixel[2]>200);
            unsigned char car[80][100][4];
            glReadPixels(300,151,100,80,GL_RGBA,GL_UNSIGNED_BYTE,car);
            int red=0;
            for (auto& row:car) for (auto& c:row)
                if (c[0]>70 && c[0]>2*c[1] && c[0]>2*c[2]) red++;
            assert(red>200);
            assert(mp_pointer(240,200,640,448,1));
            poll();
            capture("swapped",true);
            glReadPixels(240,190,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
            assert(pixel[0]>=160 || pixel[1]<=200 || pixel[2]<=200);
            assert(mp_pointer(330,220,640,448,1));
            poll();
            assert(!mp_modal());
        }
        if (getenv("PC_TEST_MP_CHAT")) {
            auto poll=[&] {
                for (int i=0;i<25;i++) { SDL_Delay(10); mp_tick(t+=10,&view); }
            };
            mp_chat_open(); mp_text("/tests"); mp_chat_send();
            poll();
            assert(mp_modal() && mp_pointer(34,82,640,448,1));
            poll();
            assert(mp_pointer(34,122,640,448,1)); // Check uptime
            poll();
            assert(mp_modal() && mp_pointer(34,142,640,448,1));
            poll();
            assert(!mp_modal());
            mp_chat_open();
            mp_text("/RCON login Test!");
            assert(!strcmp(mp_draft(),"/RCON login *****"));
            mp_chat_cancel();
            mp_chat_open();
            mp_text(u8"Grüße🌞");
            assert(strlen(mp_draft())==6 && mp_draft()[5]=='?');
            mp_chat_delete();
            assert(!strcmp(mp_draft(),"Gr\xfc\xdf" "e"));
            mp_chat_send();
            poll();
            capture("colours",true);
            mp_chat_open();
            for (int i=0;i<135;i++) mp_text_codepoint(0xfc);
            assert(strlen(mp_draft())==128);
            mp_chat_cancel();
        }
        if (getenv("PC_TEST_CHAT_DELAY")) {
            // Keep the connection alive beyond the old 14-second timeout.
            for (int i=0;i<300;i++) {
                SDL_Delay(50);
                t+=50;
                mp_tick(t,&view);
            }
            assert(mp_playing());
        }
        mp_chat_open();
        mp_text("Test!");
        mp_chat_delete();
        assert(mp_typing() && !strcmp(mp_draft(),"Test"));
        capture("chat",true);
        mp_chat_cancel();
        assert(!mp_typing() && !*mp_draft());
        capture("chat-closed",true);
        pc_hud_close();
        mp_close();
        if (getenv("PC_TEST_MP_WEATHER")) {
            assert(view.clock.hour==offlineClock.hour && view.clock.minute==offlineClock.minute);
            assert(!view.clock_paused && weather::g.forcedType==offlineWeather);
        }
        int remaining;
        mp_placements(&remaining);
        assert(!remaining && !mp_removed(1211,2495,-1660,13));
        assert(!mp_visible() && !mp_playing() && vehicles==view.draw_vehicle && peds==view.draw_peds);
        assert(player::g.x==before.x && player::g.y==before.y && player::g.z==before.z);
        assert(player::g.weaponType==before.weaponType && player::g.weapon.total==before.weapon.total);
        unlink(path);
        pc_vehicle_close(&view);
        pc_peds_close(&view);
        puts("Localhost join, class, spawn and return OK");
        return;
    }
    if (getenv("PC_TEST_RULES") || getenv("PC_TEST_PARTS")) { rulesTest(); return; }
    if (getenv("PC_TEST_ROAD")) { roadTest(); return; }
    if (testBox) {
        auto& a=pc_car::current();
        a.occupied=true;
        a.speed=14;
        float pose[7];
        assert(!pc_prop_pose(testBox,pose));
        pc_actions action{};
        // Separate the one-off collision loss from the mass-dependent coast.
        float largestLoss=0;
        for (int i=0;i<45;i++) {
            float before=a.speed;
            pc_play_move(&view,&action,0,0,0,1.f/60);
            largestLoss=fmaxf(largestLoss,before-a.speed);
        }
        assert(largestLoss>.5f && largestLoss<2);
        fprintf(stderr,"Crate: x %.2f speed %.2f health %d\n",a.x,a.speed,int(a.health));
        assert(pc_prop_pose(testBox,pose) && pose[0]<-.5f);
        assert(a.x<2486 && a.speed>10.5f && a.health==1000);
        capture("crate");
        pc_vehicle_close(&view);
        return;
    }
    if (prefix) {
        float x=view.x,y=view.y,z=view.z,pitch=view.pitch,yaw=view.yaw;
        view.x=car.x; view.y=car.y-6; view.z=car.z+.4f;
        view.yaw=0; view.pitch=.06f;
        capture("wheels");
        view.x=x; view.y=y; view.z=z; view.pitch=pitch; view.yaw=yaw;
    }
    capture("parked");
    auto step=[](unsigned held,unsigned pressed,int frames) {
        for (int i=0;i<frames;++i) {
            pc_actions a{};
            pc_actions_update(held,i ? 0 : pressed,-view.yaw,1.f/60,&a);
            pc_play_move(&view,&a,held,0,0,1.f/60);
        }
    };
    if (getenv("PC_TEST_TACTICS")) {
        using namespace pc_ped;
        do result=pc_peds_step(&view); while (!result);
        while (!pc_hud_step(&view)) {}
        step(0,0,2);
        auto& p=player::g;
        auto& c=pc_car::current();
        auto& a=*scriptActor(2);
        auto& b=*scriptActor(3);
        auto& vm=pc_scm::runtime();
        assert(vm.rules().controls.driveBy);
        a.x=c.x+.85f; a.y=c.y+1.46f; a.z=p.z;
        b.x=c.x-.85f; b.y=c.y+1.46f; b.z=p.z;
        a.weapons.give(22,8);
        b.weapons.give(22,8);
        attack(2,1); attack(3,1);
        p.armour=100;
        int first=0,second=0;
        for (int k=1;k<=200;k++) {
            step(0,0,1);
            if (k==2) {
                fprintf(stderr,"Cover %d/%d at %.2f %.2f car %.2f %.2f heading %.2f rules %u\n",
                        a.duck,b.duck,a.x,a.y,c.x,c.y,c.heading,c.rules);
                assert(a.duck && b.duck && !a.fired && !b.fired);
                capture("cover",true);
            }
            if (a.fired && !first) first=k;
            if (b.fired && !second) second=k;
        }
        fprintf(stderr,"Squad fired at %d / %d\n",first,second);
        assert(first && second && first!=second && p.armour<100);
        cancel(2); cancel(3);
        pc_weapon_toggle();
        assert(p.weaponType==22);
        auto draw=view.draw_vehicle;
        view.draw_vehicle=nullptr;
        uint8_t code[128]{};
        assert(vm.openBuffer(code,sizeof code,128));
        constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
        auto run=[&](std::initializer_list<uint8_t> bytes) {
            assert(bytes.size()+2<=sizeof code);
            memcpy(code,bytes.begin(),bytes.size());
            code[bytes.size()]=0x4e; code[bytes.size()+1]=0;
            int thread=vm.startThread(0,0,"PCTACT");
            assert(thread>=0);
            vm.update(0);
            assert(!vm.thread(thread)->faulted && !vm.thread(thread)->active);
            return vm.thread(thread)->condResult;
        };
        run({0xc7,9,I,0,scm::PARAM_INT16,uint8_t(a.model),uint8_t(a.model>>8)});
        assert(vm.rules().playerModel==a.model);
        run({0xc7,9,I,0,I,0});
        assert(!vm.rules().playerModel);
        assert(run({0xeb,4,I,2,I,1,0x97,5,I,2}));
        assert(!run({0x56,8,I,2,I,0,0xeb,4,I,2,I,1,0x97,5,I,2}));
        assert(!run({0x30,4,I,2,I,1,I,0,0x32,4,I,1,I,0,G,80,0,0x31,4,I,1,I,0}));
        assert(vm.globalInt(80)==2 && a.car==1);
        b.x=c.x+6; b.y=c.y; b.z=p.z;
        b.weapons.remove(-1);
        int ammo=a.weapons.ammo(22);
        vm.setGlobalFloat(84,12);
        run({0x13,7,I,2,I,3,I,0,I,0,I,0,I,0,G,84,0,I,0,I,0,I,60});
        assert(ordered(2,0x0713));
        for (int k=0;k<50;k++) tick(view.low_end);
        assert(a.weapons.ammo(22)==ammo);
        run({0x13,7,I,2,I,3,I,0,I,0,I,0,I,0,G,84,0,I,8,I,1,I,60});
        for (int k=0;k<120 && b.health==100;k++) {
            b.x=c.x+6; b.y=c.y;
            tick(view.low_end);
        }
        assert(a.weapons.ammo(22)==ammo-1 && b.health==75);
        capture("passenger",true);
        // Trace into the occupied front passenger window, then the door.
        float eye[]={a.x+3*cosf(c.heading),a.y+3*sinf(c.heading),a.z+.48f};
        float depth=6;
        const float across=-1.5707963f-c.heading;
        int cabin=pc_weapons::cameraTrace(eye,across,0,depth,0);
        fprintf(stderr,"Cabin hit %d at %.2f\n",cabin,depth);
        assert(cabin==2);
        eye[2]=a.z;
        depth=6;
        assert(pc_weapons::cameraTrace(eye,across,0,depth,0)==-1);
        auto& sedan=pc_car::modelFor(c.type);
        for (int wheel=0;wheel<4;wheel++) {
            const float side=wheel%2 ? 1.f : -1.f;
            const auto& hub=sedan.wheel[wheel];
            float point[]={hub[0]+side*2,hub[1],hub[2]+c.travel[wheel]};
            float ray[]={-side,0,0};
            float distance=5;
            unsigned mask=scm::tyreMask(wheel%2*2+wheel/2);
            assert(pc_car::traceTyre(c,point,ray,distance)==mask);
            point[0]+=ray[0]*distance;
            assert(pc_car::traceTyre(c,point,nullptr,distance)==mask);
            point[2]+=1;
            assert(!pc_car::traceTyre(c,point,nullptr,distance));
        }
        for (int i=0;i<4;i++) for (bool right:{false,true})
            assert(pc_weapons::driveClipReady(i*1.5707963f-(i==3 ? 6.2831853f : 0.f),right));
        run({0x13,7,I,2,I,3,I,0,I,0,I,0,I,0,G,84,0,I,8,I,1,I,0});
        for (int k=0;k<60;k++) {
            b.x=c.x+6; b.y=c.y;
            tick(view.low_end);
        }
        assert(ordered(2,0x0713) && a.weapons.ammo(22)==ammo-1 && a.aiming);
        b.x=c.x+18;
        tick(view.low_end);
        assert(!ordered(2,0x0713));
        b.x=c.x+6;
        assert(!run({0xcd,5,I,2,I,1,0x31,4,I,1,I,0}));
        assert(ordered(2,0x05cd) && a.car==1);
        for (int k=0;k<60;k++) tick(view.low_end);
        assert(!a.car && !c.doors[3]);
        run({0xca,5,I,2,I,1,I,255,I,0});
        assert(ordered(2,0x05ca) && !a.car);
        bool opened=false;
        for (int k=0;k<150 && !a.car;k++) {
            tick(view.low_end);
            opened|=c.doors[3]>.5f;
        }
        assert(opened && a.car==1 && c.doors[3]==0);
        dismount(2);
        auto driver=[&]() {
            run({0x6c,4,I,1,G,80,0});
            return vm.globalInt(80);
        };
        run({0xcb,5,I,2,I,1,I,1});
        tick(view.low_end); tick(view.low_end);
        assert(!ordered(2,0x05cb) && !driver());
        run({0xcb,5,I,2,I,1,I,255});
        assert(ordered(2,0x05cb));
        run({0x6a,3,I,3,I,1});
        assert(!driver());
        for (int k=0;k<320 && !a.car;k++) tick(view.low_end);
        assert(driver()==2 && !c.doors[2]);
        run({0x2b,7,I,3,I,1,I,0,0x76,6,I,2,I,1});
        assert(driver()==2 && b.car==1 && !ordered(2,0x0676));
        dismount(3);
        assert(!run({0x76,6,I,2,I,1,0x31,4,I,1,I,0}));
        assert(ordered(2,0x0676) && driver()==2);
        for (int k=0;k<36;k++) tick(view.low_end);
        assert(!driver() && a.seat==0 && !ordered(2,0x0676));
        run({0x2a,7,I,3,I,1});
        assert(driver()==3);
        dismount(3); dismount(2);
        run({0x6a,3,I,1,I,1});
        assert(driver()==1 && c.occupied);
        run({0x76,6,I,1,I,1});
        step(0,0,38);
        assert(!driver() && c.doorSeat==1);
        run({0x30,4,I,1,I,1,I,1,0x32,4,I,1,I,1,G,80,0});
        assert(vm.globalInt(80)==1 && c.doorSeat==2);
        run({0xcd,5,I,1,I,1});
        assert(c.stage==pc_car::Stage::Leave);
        step(0,0,260);
        assert(!c.occupied && c.stage==pc_car::Stage::Free);
        run({0xcb,5,I,1,I,1,I,255});
        assert(c.stage==pc_car::Stage::Approach);
        step(0,0,360);
        assert(c.occupied && driver()==1);
        puts("SCM driver, passenger, warp, shuffle, reservation and exit OK");
        p.x=c.x; p.y=c.y; p.z=c.z;
        const int hp=c.health;
        pc_actions fire{};
        fire.aim=fire.attack=1;
        run({0x01,5,I,0,I,0});
        pc_weapons::vehicleTick(view,fire,1);
        assert(!pc_weapons::driving());
        run({0x01,5,I,0,I,1});
        view.yaw=1.5707963f; view.pitch=0;
        pc_weapons::vehicleTick(view,fire,1);
        assert(pc_weapons::driving() && p.weaponType==28 && p.weapon.total==499 && c.health==hp);
        run({0x01,5,I,0,I,0});
        pc_weapons::beginFrame(fire,1.f/60);
        assert(!pc_weapons::driving() && p.weaponType==22);
        c.occupied=false;
        // Fire through the real weapon trace, read and repair with SCM.
        const auto& hub=sedan.wheel[0];
        float wheel[]={hub[0],hub[1],hub[2]+c.travel[0]};
        mp::HitFrame({c.x,c.y,c.z,c.heading*57.29578f,0,c.pitch,c.roll}).world(wheel);
        State shooter{};
        shooter.weapons.give(22,8);
        shooter.weapons.selected=shooter.gunType=22;
        shooter.rounds=8;
        shooter.x=c.x+wheel[0]-cosf(c.heading);
        shooter.y=c.y+wheel[1]-sinf(c.heading);
        shooter.z=c.z+wheel[2]-1.15f;
        int health=c.health;
        for (int allow=0;allow<=1;allow++) {
            run({0x3f,5,I,1,I,uint8_t(allow)});
            shooter.delay=0; shooter.fired=false;
            assert(pc_weapons::shootAt(shooter,2,-1,c.x+wheel[0],c.y+wheel[1],c.z+wheel[2],true));
            assert(shooter.fired && c.health==health);
            assert(run({0x96,4,I,1,I,0})==bool(allow));
        }
        assert(!run({0x99,6,I,1,I,0,0x96,4,I,1,I,0}));
        view.draw_vehicle=draw;
        pc_hud_close(); pc_peds_close(&view); pc_vehicle_close(&view);
        puts("Cover, staggered shots, ducking, passenger and driver weapons OK");
        return;
    }
    if (getenv("PC_TEST_DAMAGE_STATS")) {
        while (!pc_peds_step(&view)) {}
        step(0,0,2);
        auto& p=player::g;
        auto& actor=*pc_ped::scriptActor(2);
        const auto model=actor.model;
        actor.armour=100;
        auto hit=[&](int weapon,int amount) {
            pc_ped::scriptHit(2,amount,false,weapon);
            pc_car::updateScript(17);
        };
        actor.model=274; // STAT_MEDIC
        hit(22,25);
        assert(actor.armour==65 && actor.health==100);
        actor.model=277; // STAT_FIREMAN
        hit(22,25);
        assert(actor.armour==45 && actor.health==100);
        auto& groups=pc_scm::runtime().groups();
        assert(groups.assign(0,2,false));
        hit(22,25);
        assert(actor.armour==43);
        groups.detach(2);
        actor.model=model;
        hit(0,6);
        assert(actor.armour==37 && actor.health==100);
        hit(scm::Fall,5);
        hit(scm::Drowning,5);
        assert(actor.armour==37 && actor.health==90);
        actor.x=p.x; actor.y=p.y-2; actor.z=p.z;
        actor.weapons.give(25,2);
        actor.gunType=25; actor.delay=0;
        p.armour=100;
        assert(pc_weapons::shootAt(actor,2,1,p.x,p.y,p.z+1.15f,true));
        pc_car::updateScript(17);
        assert(actor.weapons.ammo(25)==1 && p.armour<=94 && p.armour>=51 && p.health==100);
        pc_peds_close(&view); pc_vehicle_close(&view);
        puts("Ped defence, group fire, armour exceptions and NPC shotgun OK");
        return;
    }
    if (getenv("PC_TEST_HEAD")) {
        while (!pc_peds_step(&view)) {}
        step(0,0,2);
        auto& p=player::g;
        auto& actor=*pc_ped::scriptActor(2);
        pc_weapon_toggle();
        assert(p.weaponType==22);
        auto fireAt=[&](unsigned bone) {
            const auto* pose=pc_ped::shotPose(2);
            assert(pose);
            const auto* joint=pose->joint[bone];
            actor.heading=0;
            actor.x=p.x+.95f-joint[0];
            actor.y=p.y+2.5f-joint[1];
            actor.z=p.z;
            float yaw=0,pitch=atan2f(1.15f-joint[2],2.5f);
            pc_actions input{};
            input.aim=input.free_aim=1;
            for (int n=0;n<22;n++) pc_weapons::tick(input,yaw,pitch);
            input.attack=1;
            pc_weapons::tick(input,yaw,pitch);
            pc_car::updateScript(17);
            fprintf(stderr,"Joint %u at %.2f, hp %d armour %d\n",bone,joint[2],actor.health,actor.armour);
        };
        actor.armour=100;
        actor.rules=scm::EntityRules::Bullet;
        fireAt(4);
        assert(actor.health==100 && actor.armour==100);
        actor.rules=scm::EntityRules::NoCritical;
        fireAt(4);
        assert(actor.health==100 && actor.armour==75);
        actor.rules=0;
        fireAt(2);
        assert(actor.health==100 && actor.armour==50);
        fireAt(4);
        assert(!actor.health && actor.armour==25 && actor.motion==pc_ped::Down);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("Free-aim headshots, normal armour loss and critical immunity OK");
        return;
    }
    if (getenv("PC_TEST_SHOOTING")) {
        do result=pc_peds_step(&view); while (!result);
        step(0,0,2);
        auto& p=player::g;
        auto& actor=*pc_ped::scriptActor(2);
        actor.x=p.x; actor.y=p.y-4; actor.z=p.z;
        actor.weapons.give(22,2);
        p.armour=30;
        pc_ped::respond(2,true,0);
        step(0,0,35);
        assert(actor.aiming && !actor.fired && actor.weapons.ammo(22)==2);
        step(0,0,1);
        assert(actor.fired && actor.weapons.ammo(22)==1 && p.armour==22 && p.health==100);
        auto& vm=pc_scm::runtime();
        constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
        uint8_t code[128]={0xe0,2,I,2,0x4e,0,
            0xd6,2,I,2,G,80,0,G,84,0,G,88,0,G,92,0,I,1,0x4e,0};
        assert(vm.openBuffer(code,sizeof code,128));
        auto query=[&](int offset) {
            int id=vm.startThread(offset,0,"PCFIRE");
            assert(id>=0);
            vm.update(0);
            assert(!vm.thread(id)->faulted && !vm.thread(id)->active);
            return vm.thread(id)->condResult;
        };
        vm.setGlobalFloat(80,actor.x+1); vm.setGlobalFloat(84,actor.y+1);
        vm.setGlobalFloat(88,actor.x-1); vm.setGlobalFloat(92,actor.y-1);
        assert(query(0) && query(6));
        vm.setGlobalFloat(92,actor.y+.5f);
        assert(!query(6));
        pc_weapons::beginFrame({},0);
        assert(!query(0));
        pc_peds_close(&view); pc_vehicle_close(&view);
        puts("NPC shot, ammo, armour, SCM firing flag and reversed area bounds OK");
        return;
    }
    if (getenv("PC_TEST_AIM")) {
        do result=pc_peds_step(&view); while (!result);
        while (!pc_hud_step(&view)) {}
        step(0,0,2);
        auto& p=player::g;
        auto& actor=*pc_ped::scriptActor(2);
        pc_weapon_toggle();
        assert(p.weaponType==22);
        pc_actions moving{};
        moving.free_aim=moving.aim=1;
        view.yaw=0;
        for (int motion:{PC_GUN_RIGHT,PC_GUN_LEFT,PC_GUN_BACK,PC_GUN_FWD}) {
            moving.world_x=(motion==PC_GUN_RIGHT)-(motion==PC_GUN_LEFT);
            moving.world_y=(motion==PC_GUN_FWD)-(motion==PC_GUN_BACK);
            // Independent PED.IFP root key distances and durations.
            float base=motion==PC_GUN_FWD ? 1898.f/1024 : motion==PC_GUN_BACK ?
                       1960.f/1024*60/62 : 1846.f/1024;
            for (int k=1;k<=18;k++) {
                pc_play_move(&view,&moving,0,0,0,1.f/60);
                if (k==6) assert(fabsf(p.speed-base*.35f)<.03f);
            }
            assert(pc_actor_motion()==motion && fabsf(p.speed-base)<.03f);
            fprintf(stderr,"GunMove %d %.3f m/s expected %.3f\n",motion,p.speed,base);
            moving.world_x=moving.world_y=0;
            for (int k=0;k<18;k++) pc_play_move(&view,&moving,0,0,0,1.f/60);
            assert(p.speed<.03f);
        }
        const auto rounds=p.weapon.total;
        moving.world_y=1;
        moving.attack=moving.sprint=1;
        pc_play_move(&view,&moving,0,0,0,1.f/60);
        assert(pc_actor_motion()==PC_SPRINT && !pc_weapons::aiming() && !p.fired && p.weapon.total==rounds);
        step(0,0,18);
        puts("GunMove directions and sprint suppression OK");
        unsigned padBits=SA_INPUT_AIM;
#if SDL_VERSION_ATLEAST(2,0,14)
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
        assert(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)==0);
        int device=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                              SDL_CONTROLLER_AXIS_MAX,SDL_CONTROLLER_BUTTON_MAX,0);
        assert(device>=0);
        auto* pad=SDL_GameControllerOpen(device);
        assert(pad && pc_pad_find(pad)==pad);
        auto* joy=SDL_GameControllerGetJoystick(pad);
        assert(SDL_JoystickSetVirtualAxis(joy,SDL_CONTROLLER_AXIS_TRIGGERLEFT,32767)==0);
        assert(SDL_JoystickSetVirtualAxis(joy,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,-32768)==0);
        SDL_GameControllerUpdate();
        padBits=pc_pad_buttons(pad,0);
        assert(padBits==SA_INPUT_AIM && pc_pad_buttons(pad,1)==SA_INPUT_DOWN);
        assert(SDL_JoystickSetVirtualAxis(joy,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,32767)==0);
        SDL_GameControllerUpdate();
        assert(pc_pad_buttons(pad,0)==(SA_INPUT_AIM|SA_INPUT_PRIMARY));
        assert(SDL_JoystickDetachVirtual(device)==0);
        assert(!SDL_GameControllerGetAttached(pad));
        SDL_GameControllerClose(pad);
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
#endif
        auto aim=[&](bool mouse,unsigned held,bool fire) {
            pc_actions a{};
            unsigned input=held|(mouse ? unsigned(SA_INPUT_AIM) : 0u)|(fire ? unsigned(SA_INPUT_PRIMARY) : 0u);
            pc_actions_update(input,0,-view.yaw,1.f/60,&a);
            pc_pad_aim(&a,held,mouse);
            pc_play_move(&view,&a,input,0,0,1.f/60);
        };
        auto place=[&](float dx) {
            actor.x=p.x+dx; actor.y=p.y+2.5f; actor.z=p.z;
            view.yaw=view.pitch=0;
        };
        // Within the lock cone, but clear of the mouse ray.
        place(.35f);
        aim(true,padBits,false);
        assert(view.yaw==0 && view.pitch==0 && pc_weapons::reticleOffset(view,360)==0);
        aim(true,0,true);
        assert(actor.health==100 && p.weapon.total==499 && view.yaw==0 && view.pitch==0);
        assert(pc_weapons::shotAge()==0);
        capture("mouse-free",true);
        step(0,0,20);
        assert(pc_weapons::aiming() && pc_weapons::shotAge()==20);
        capture("mouse-follow-through",true);
        // A target on the centre ray of the right shoulder camera must be hit.
        place(.95f);
        aim(true,0,true);
        assert(actor.health==75 && view.yaw==0 && view.pitch==0);
        step(0,0,20);
        place(.35f);
        aim(false,padBits,false);
        assert(view.yaw>.08f && view.pitch>.02f);
        capture("controller-lock",true);
        aim(false,padBits|SA_INPUT_PRIMARY,false);
        assert(actor.health==50);
        // Run target predicates against the same sight that fired the shot.
        auto& vm=pc_scm::runtime();
        constexpr uint8_t I=scm::PARAM_INT8;
        uint8_t code[128]={0x57,4,I,0,I,2,0x4e,0, 0x8c,6,I,0,0x4e,0,
            0x68,5,I,2,I,1,0x4e,0, 0x68,5,I,2,I,0,0x4e,0};
        assert(vm.openBuffer(code,sizeof code,128));
        auto query=[&](int offset) {
            int id=vm.startThread(offset,0,"PCAIM");
            assert(id>=0);
            vm.update(0);
            assert(!vm.thread(id)->faulted && !vm.thread(id)->active);
            return vm.thread(id)->condResult;
        };
        assert(query(0) && query(8));
        query(14);
        assert(!query(0) && !query(8));
        query(22);
        assert(query(0) && query(8));
        pc_actions released{};
        pc_weapons::tick(released,view.yaw,view.pitch);
        assert(!query(0) && !query(8));
        step(0,0,30);
        view.yaw=view.pitch=0;
        moving={};
        moving.aim=moving.free_aim=1;
        const int ammoBeforeRoll=p.weapon.total;
        auto moveAim=[&](float x,float y,int frames) {
            moving.world_x=x; moving.world_y=y;
            for (int i=0;i<frames;i++) pc_play_move(&view,&moving,0,0,0,1.f/60);
        };
        moveAim(-.7071f,.7071f,20);
        assert(fabsf(pc_weapons::travelOffset()-.77f)<.03f);
        capture("diagonal-aim",true);
        moveAim(0,0,18);
        constexpr uint8_t G=scm::PARAM_GLOBAL_VAR;
        const uint8_t duck[]={0xeb,4,I,1,I,1,0x97,5,I,1,0x4e,0};
        memcpy(code+32,duck,sizeof duck);
        assert(query(32));
        moving.aim=moving.free_aim=0;
        moveAim(-1,0,19);
        const float untargeted=p.speed;
        assert(pc_actor_motion()==PC_DUCK_FWD && fabsf(p.heading-1.5707963f)<.01f);
        moveAim(0,0,18);
        moving.aim=moving.free_aim=1;
        moveAim(0,0,18);
        capture("crouch-aim",true);
        moveAim(0,1,19);
        fprintf(stderr,"Crouch %.3f aiming %.3f m/s\n",untargeted,p.speed);
        assert(fabsf(untargeted-p.speed)<.03f);
        assert(pc_actor_motion()==PC_DUCK_FWD && fabsf(p.speed-2806.f/1024*60/44)<.03f);
        moveAim(0,0,18);
        moveAim(0,-1,19);
        assert(pc_actor_motion()==PC_DUCK_BACK && fabsf(p.speed-1898.f/1024)<.03f);
        moveAim(0,0,18);
        for (int dir:{-1,1}) {
            float start=p.x;
            moving.attack=1;
            moveAim(dir,0,27);
            assert(pc_weapons::rolling() && !pc_weapons::aiming() && p.weapon.total==ammoBeforeRoll);
            assert(pc_actor_motion()==(dir<0 ? PC_ROLL_LEFT : PC_ROLL_RIGHT));
            const char* name=dir<0 ? "Crouch_Roll_L" : "Crouch_Roll_R";
            uint8_t animQuery[26]={0x11,6,I,1,scm::PARAM_LONG_STR};
            memcpy(animQuery+5,name,strlen(name));
            animQuery[21]=0x4e;
            memcpy(code+32,animQuery,sizeof animQuery);
            assert(query(32));
            animQuery[21]=G; animQuery[22]=100; animQuery[24]=0x4e;
            for (uint8_t cmd:{0x13,0x1a}) {
                animQuery[0]=cmd;
                memcpy(code+32,animQuery,sizeof animQuery);
                query(32);
                assert(fabsf(vm.globalFloat(100)-(cmd==0x13 ? 27.f/56 : 56000.f/60))<.001f);
            }
            const uint8_t status[]={0x1a,4,I,1,I,22,G,104,0,0xe0,2,I,1,0x4e,0};
            memcpy(code+32,status,sizeof status);
            assert(!query(32) && vm.globalInt(104)==ammoBeforeRoll);
            capture(dir<0 ? "roll-left" : "roll-right",true);
            moveAim(dir,0,29);
            assert(p.weapon.total==ammoBeforeRoll && fabsf((p.x-start)*dir-(dir<0 ? 2823.f : 2890.f)/1024)<.06f);
            moving.attack=0;
            moveAim(dir,0,5);
            assert(!pc_weapons::rolling() && player::isCrouching());
            moveAim(0,0,2);
        }
        memcpy(code+32,duck,sizeof duck);
        code[37]=0;
        assert(!query(32));
        puts("Diagonal aim, crouch stride, roll distance and fire lock OK");
        pc_weapon_cycle(1);
        pc_weapon_cycle(1);
        assert(p.weaponType==24);
        const uint8_t skill[]={0x1a,8,I,1,I,0,0x4e,0};
        memcpy(code+32,skill,sizeof skill);
        for (int tier=0;tier<3;tier++) {
            code[37]=tier;
            query(32);
            assert(fabsf(pc_weapons::aimRate()-(tier==0 ? 0.f : tier==1 ? 1.2f : 1.5f))<.001f);
        }
        pc_hud_close(); pc_peds_close(&view); pc_vehicle_close(&view);
        puts("Mouse priority, centre ray, manual miss and controller lock OK");
        return;
    }
    if (getenv("PC_TEST_GRIPS")) {
        const pc_weapons::FireLoop tec{11,15,12},duck{6,11,7};
        assert(tec.sample(-1)==22 && tec.sample(0)==24 && tec.sample(5)==29 && tec.sample(6)==22);
        assert(duck.sample(-1)==12 && duck.sample(0)==14);
        assert(pc_weapons::recoil(25,1,false)>pc_weapons::recoil(22,1,false));
        assert(pc_weapons::recoil(25,1,true)<pc_weapons::recoil(25,1,false));
        assert(pc_weapons::recoil(25,12,false)>0 && pc_weapons::recoil(25,16,false)==0);
        assert(pc_weapons::recoil(31,6,false)==0 && pc_weapons::recoil(37,1,false)==0);
        assert(pc_weapons::skillTier(24,199)==0 && pc_weapons::skillTier(24,200)==1 && pc_weapons::skillTier(24,999)==2);
        const int targets[]={30,30,30,35,30,40,30,40,45,45,30,55,50,50,50,4,65,30,25,4};
        for (int i=0;i<20;i++) assert(pc_weapons::targetRange(22+i,1)==targets[i]);
        assert(pc_weapons::targetRange(31,0)==40 && pc_weapons::targetRange(31,2)==50);
        assert(pc_weapons::shotTicks(25,1,false)==62 && pc_weapons::shotTicks(25,1,true)==66);
        pc_ped::State::Barrel spin{};
        for (int i=0;i<50;i++) pc_weapons::spinBarrel(spin,true,.02f);
        assert(spin.speed==.45f && spin.angle>0);
        for (int i=0;i<160;i++) pc_weapons::spinBarrel(spin,false,.02f);
        assert(!spin.speed);
        while (!pc_peds_step(&view)) {}
        while (!pc_hud_step(&view)) {}
        step(0,0,2);
        auto& p=player::g;
        pc_weapon_toggle();
        pc_actions gun{};
        gun.aim=gun.free_aim=1;
        for (int i=0;i<17;i++) {
            view.yaw=view.pitch=0;
            for (int j=0;j<26;j++) pc_play_move(&view,&gun,0,0,0,1.f/60);
            assert(pc_weapons::aimBlend()==1);
            auto saved=view;
            for (int side:{0,1,2}) {
                float angle=side==0 ? 0.f : side==1 ? 1.5707963f : -2.5f;
                view.yaw=angle-p.heading;
                view.pitch=.015f;
                view.x=p.x-1.65f*sinf(view.yaw);
                view.y=p.y-1.65f*cosf(view.yaw);
                view.z=p.z+1.34f;
                char key[32];
                snprintf(key,sizeof key,"grip%d-%d",p.weaponType,side);
                capture(key);
            }
            view=saved;
            pc_weapon_cycle(1);
        }
        return;
    }
    if (getenv("PC_TEST_WEAPONS")) {
        do result=pc_peds_step(&view); while (!result);
        while (!pc_hud_step(&view)) {}
        step(0,0,2);
        auto& p=player::g;
        auto& target=*pc_ped::scriptActor(2);
        target.x=p.x+.18f; target.y=p.y+2; target.z=p.z;
        target.rules=scm::EntityRules::Fire;
        pc_ped::scriptHit(2,7,true,37);
        step(0,0,2);
        assert(target.health==100);
        target.rules=scm::EntityRules::Bullet;
        pc_ped::scriptHit(2,7,true,37);
        step(0,0,2);
        assert(target.health==93);
        pc_ped::setHealth(2,100);
        target.armour=10;
        pc_weapon_toggle();
        assert(pc_weapon_yolo() && p.weaponType==22 && p.weapon.clip==17);
        const unsigned shoot=SA_INPUT_AIM|SA_INPUT_PRIMARY;
        step(shoot,shoot,1);
        assert(p.fired && pc_weapons::target()==2);
        assert(pc_heavy::activeShots()>0);
        assert(p.weapon.total==499 && p.weapon.clip==16 && target.health==100 && target.armour==10);
        float shakeYaw=0,shakePitch=0;
        mp_camera_sway(&shakeYaw,&shakePitch);
        assert(shakePitch<0 && shakeYaw==0);
        capture("pistol",true);
        step(0,0,18);
        shakePitch=0;
        mp_camera_sway(&shakeYaw,&shakePitch);
        assert(shakePitch==0);
        assert(!p.fired && !pc_weapons::target());
        target.rules=0;
        target.x=p.x; target.y=p.y+2;
        step(shoot,shoot,1);
        assert(target.health==85 && !target.armour && p.weapon.total==498);
        pc_weapon_reload();
        assert(pc_weapons::reloading());
        auto blend=[] { return pc_weapons::reloadWeight(22,-1,true); };
        assert(blend()==0);
        step(0,0,3);
        assert(blend()>0 && blend()<1);
        capture("reload-in",true);
        step(0,0,32);
        assert(blend()==1);
        capture("reload-mid",true);
        step(0,0,32);
        assert(blend()>0 && blend()<1);
        capture("reload-out",true);
        step(0,0,5);
        assert(blend()==0);
        assert(!pc_weapons::reloading() && p.weapon.clip==17 && p.weapon.total==498);
        for (int t:{23,24,25,26,27,28,29,32,30,31,33,34,38}) {
            pc_weapon_cycle(1);
            assert(p.weaponType==t);
            view.yaw=0; view.pitch=0;
            step(SA_INPUT_PRIMARY,SA_INPUT_PRIMARY,1);
            assert(p.weapon.total==499);
            capture(pc_weapons::name(),true);
            if (t==34) {
                step(SA_INPUT_AIM,SA_INPUT_AIM,1);
                assert(pc_weapon_zoom()==3.f);
                capture("scope",true);
                step(0,0,1);
                assert(pc_weapon_zoom()==1.f);
            }
            if (t==38) {
                step(SA_INPUT_PRIMARY,0,10);
                assert(p.weapon.total==494 && p.weapon.clip==494);
            }
            if (t==25) {
                assert(p.weapon.clip==0);
                step(0,0,15);
                assert(pc_weapons::reloading());
                step(0,0,15); assert(pc_weapons::shotAge()==30);
                step(0,0,40);
                assert(p.weapon.clip==1 && p.weapon.total==499);
            }
        }
        for (int i=0;i<4;++i) pc_weapon_cycle(-1);
        assert(p.weaponType==30 && p.weapon.total==499 && p.weapon.clip==29);
        pc_weapon_toggle();
        assert(!p.weaponType && !pc_weapon_yolo());
        pc_ped::setHealth(2,100);
        target.weapons.give(28,34);
        target.x=p.x; target.y=p.y+.5f; target.z=p.z;
        pc_ped::setHealth(2,0);
        step(0,0,3);
        assert(p.weaponType==28 && p.weapon.total==34);
        pc_weapons::setAmmo(1,28,1);
        step(SA_INPUT_PRIMARY,SA_INPUT_PRIMARY,1);
        assert(p.fired && !p.weapon.clip && !p.weapon.total);
        step(SA_INPUT_PRIMARY,0,10);
        assert(!p.fired && !pc_weapons::reloading());
        pc_weapons::pickup(28,3);
        step(0,0,80);
        assert(p.weapon.total==3 && p.weapon.clip==3);
        step(SA_INPUT_PRIMARY,SA_INPUT_PRIMARY,1);
        assert(p.fired && p.weapon.clip==2 && p.weapon.total==2);
        // Story inventory, hip fire without holding the aim button.
        step(0,0,15);
        assert(!pc_weapon_yolo() && pc_weapons::aiming() && pc_weapons::shotAge()==15);
        capture("story-uzi",true);
        step(0,0,12);
        assert(!pc_weapons::aiming());
        pc_hud_close(); pc_peds_close(&view); pc_vehicle_close(&view);
        puts("Weapon proofs, armour, reload, 14 guns, YOLO, drop and SCM pickup OK");
        return;
    }
    if (getenv("PC_TEST_AUDIO")) {
        assert(audio::enabled() && aebank::available());
        if (getenv("PC_TEST_MISSION_AUDIO")) {
            pc_audio::MissionStream stream;
            int tracks=0;
            for (int event=1000;event<=1190;event++) {
                int id=scm::ScriptEvent::track(event);
                if (id<=0) continue;
                ++tracks;
                stream.command(id);
                float peak=0;
                for (int i=0;i<48;i++) {
                    stream.service();
                    assert(stream.track()==id);
                    float pcm[4096]{};
                    stream.mix(pcm,2048);
                    for (float v:pcm) peak=fmaxf(peak,fabsf(v));
                }
                fprintf(stderr,"Mission track %d peak %.4f\n",id,peak);
                assert(peak>.0001f && peak<=1);
                stream.command(-id-1);
                assert(stream.track()==id);
                stream.command(scm::ScriptEvent::track(event+1));
                assert(!stream.track());
            }
            assert(tracks==9);
            stream.close();
            assert(ae::defaultVolume(1002)==-8 && ae::defaultVolume(1020)==14 &&
                   ae::defaultVolume(1190)==-3 && ae::defaultVolume(2000)==0);
            auto flushCues=[] {
                while (!aebank::idle()) aebank::service(2000);
                pc_audio::update(view,0);
            };
            pc_audio::stopScriptSounds();
            pc_audio::networkSound(1164,view.x,view.y,view.z);
            flushCues();
            assert(aesound::playing(1164,aesound::OWNER_SCRIPT)==2);
            pc_audio::stopScriptSounds();
            const float x=view.x+6,y=view.y,z=view.z;
            for (int i=0;i<2;i++) pc_audio::networkSound(1079,x,y,z);
            flushCues();
            assert(aesound::playing(1079,aesound::OWNER_SCRIPT)==1);
            const float nearLevel=aesound::levelAt(x,y,z,x,y,z);
            const float farLevel=aesound::levelAt(x+30,y,z,x,y,z);
            float expected=aesound::volumeFromDb(ae::defaultVolume(1079)+aesound::distanceAttenuation(10))*(100.f/2047);
            assert(nearLevel>farLevel && farLevel>0 && fabsf(farLevel-expected)<.01f);
            pc_audio::networkSound(1079,x,y,z);
            flushCues();
            assert(aesound::playing(1079,aesound::OWNER_SCRIPT)==1);
            pc_audio::stopScriptSounds();
            auto& audioVm=pc_scm::runtime();
            uint8_t script[64]{};
            assert(audioVm.openBuffer(script,sizeof script,128));
            auto playAtPoint=[&](unsigned opcode,unsigned event) {
                script[0]=uint8_t(opcode); script[1]=uint8_t(opcode>>8);
                unsigned n=2;
                for (float v:{x,y,z}) {
                    script[n++]=scm::PARAM_FLOAT;
                    memcpy(script+n,&v,sizeof v);
                    n+=sizeof v;
                }
                script[n++]=scm::PARAM_INT16;
                script[n++]=uint8_t(event); script[n++]=uint8_t(event>>8);
                script[n++]=0x4e; script[n]=0;
                int tid=audioVm.startThread(0,0,"MIX");
                assert(tid>=0);
                audioVm.update(16);
                assert(!audioVm.thread(tid)->faulted && !audioVm.thread(tid)->active);
            };
            playAtPoint(0x018c,1081);
            flushCues();
            assert(aesound::playing(1081,aesound::OWNER_SCRIPT)==2);
            playAtPoint(0x097a,1082);
            flushCues();
            assert(!aesound::playing(1081,aesound::OWNER_SCRIPT));
            audioVm.shutdown();
            pc_audio::scriptSound(1823,0,0,0);
            pc_audio::scriptSound(1028,0,0,0);
            flushCues();
            assert(aebank::find(345,3,false)>=0 && aesound::playing(1028,aesound::OWNER_SCRIPT));
            pc_audio::stopScriptSounds();
            pc_audio::scriptSound(1028,0,0,0);
            flushCues();
            assert(aebank::find(242,0,false)>=0 && aesound::playing(1028,aesound::OWNER_SCRIPT));
            fprintf(stderr,"Script audio stereo, bank reset, layers, duplicates and range %.2f -> %.2f OK\n",nearLevel,farLevel);
            pc_audio::stopScriptSounds();
            for (int event=1800;event<=1829;event++) pc_audio::scriptSound(event,0,0,0);
            pc_audio::networkSound(2000,1,2,3);
            pc_audio::networkSound(2001,0,0,0);
            pc_audio::networkSound(0,0,0,0);
            pc_audio::scriptSound(1019,0,0,0);
            pc_audio::scriptSound(1020,0,0,0);
            pc_audio::scriptSound(1021,0,0,0);
            pc_audio::scriptSound(1022,0,0,0);
            pc_audio::scriptSound(1163,0,0,0);
            pc_audio::scriptSound(1031,0,0,0);
            pc_audio::scriptSound(1150,0,0,0);
            pc_audio::update(view,0);
            while (!aebank::idle()) aebank::service(2000);
            pc_audio::update(view,0);
            assert(!aesound::playing(32002,aesound::OWNER_SCRIPT));
            pc_audio::networkSound(2000,0,0,0);
            pc_audio::update(view,0);
            assert(aesound::playing(32002,aesound::OWNER_SCRIPT)==1);
            pc_audio::networkSound(0,0,0,0);
            assert(!aesound::playing(32002,aesound::OWNER_SCRIPT));
            assert(!aesound::playing(1020,aesound::OWNER_SCRIPT));
            assert(aebank::bankReady(352) && aebank::bankReady(339));
            assert(aebank::find(44,2,false)>=0 && aebank::find(0,0,false)>=0);
            assert(aebank::find(310,2,false)>=0 && aebank::find(59,16,false)>=0);
            pc_audio::stopScriptSounds();
        }
        const auto* skidSample=aebank::sample(aebank::find(138,24,false));
        assert(skidSample && skidSample->loopStart>=0 && skidSample->rate>0);
        assert(!aebank::sample(-1) && aebank::find(65535,0)<0);
        auto& c=pc_car::current();
        c.occupied=true;
        auto play=[&](unsigned input,int frames) {
            for (int i=0;i<frames;i++) {
                step(input,0,1);
                SDL_Delay(16);
            }
        };
        play(0,12);
        assert(aehw::activeMask() && aebank::find(95,0,false)>=0);
        unsigned before=aesound::stats().started;
        play(SA_INPUT_HORN,12);
        assert(aesound::stats().started>before);
        play(SA_INPUT_UP,18);
        c.speed=14;
        play(SA_INPUT_JUMP|SA_INPUT_LEFT,15);
        assert(pc_car::tyres::volume()>.1f);
        pc_audio::event(c,aeveh::EV_CRASH,500);
        play(0,10);
        pc_sound_level(0);
        play(0,10);
        pc_sound_level(40);
        play(0,8);
        fprintf(stderr,"Audio: %u samples, %u bytes, %u failed, %u voices started\n",
                aebank::stats().loads,aebank::stats().bytes,aebank::stats().failed,aesound::stats().started);
        pc_vehicle_close(&view);
        assert(!audio::enabled() && !aebank::stats().bytes);
        return;
    }
    if (getenv("PC_TEST_WEATHER_GRIP")) {
        using namespace vehicle_environment;
        for (unsigned slot=0;slot<64;++slot) {
            unsigned minute=lightSeed(slot)%64;
            assert(lighting(23,0,0,0).automatic(slot));
            assert(!lighting(12,0,0,0).automatic(slot));
            assert(lighting(12,0,1,0).automatic(slot));
            assert(lighting(12,0,0,1).automatic(slot));
            for (unsigned m=0;m<60;++m) {
                assert(lighting(20,m,0,0).automatic(slot)==(m>minute));
                assert(lighting(6,m,0,0).automatic(slot)==(m<minute));
            }
        }
        auto& vehicle=pc_car::current();
        vehicle.occupied=true;
        pc_environment env{};
        auto sample=[&](int hour,int minute) {
            view.clock.hour=hour;
            view.clock.minute=minute;
            pc_environment_update(&view.clock,0,view.x,view.y,view.z,view.view_range,&env);
            step(0,0,1);
            return pc_car::tyreGrip(1,weather::g.wetRoads);
        };
        weather::init();
        weather::forceWeatherNow(weather::EXTRASUNNY_LA);
        const float dry=sample(12,59);
        assert(!vehicle.headlights() && weather::g.trafficLightsBrightness==0);
        weather::forceWeather(weather::RAINY_SF);
        assert(sample(13,0)==dry);
        const float half=sample(13,30);
        assert(half==dry*.875f && weather::g.trafficLightsBrightness==.5f);
        const float wet=sample(14,0);
        assert(wet==dry*.75f && vehicle.headlights());
        assert(pc_car::tyreGrip(2,1)==pc_car::tyreGrip(2,0));
        weather::forceWeather(weather::EXTRASUNNY_LA);
        assert(sample(14,59)==wet && sample(15,0)==wet);
        assert(sample(15,30)==half && sample(16,0)==dry);
        assert(!vehicle.headlights());
        weather::forceWeatherNow(weather::FOGGY_SF);
        assert(sample(16,1)==dry && vehicle.headlights());
        assert(weather::g.trafficLightsBrightness==1);
        vehicle.lightControl.forced=scm::CarLights::Off;
        assert(!vehicle.headlights());
        pc_vehicle_close(&view);
        puts("Hourly rain, surface grip, drying, fog and staggered vehicle lights OK");
        return;
    }
    if (getenv("PC_TEST_STEER")) {
        auto& vehicle=pc_car::current();
        const auto initial=vehicle;
        for (int sign:{-1,1}) {
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=7;
            const unsigned key=sign>0 ? SA_INPUT_LEFT : SA_INPUT_RIGHT;
            step(key,key,20);
            checkTurn(initial,vehicle,sign,492);
            // CAutomobile::ProcessControlInputs at 60 Hz, full digital input.
            const float raw=1.f-powf(1.f-50.f/(60.f*5.f),20);
            assert(fabsf(sign*vehicle.rawSteer-raw)<.0001f);
            const float full=sign*vehicle.steer;
            assert(fabsf(full-30.f*handling::Rad*raw*raw)<.001f);
            for (float axis:{.25f,.5f}) {
                vehicle=initial;
                vehicle.occupied=true;
                vehicle.speed=7;
                pc_actions pad{};
                pad.steering_x=-sign*axis;
                for (int i=0;i<20;i++) pc_play_move(&view,&pad,0,0,0,1.f/60);
                checkTurn(initial,vehicle,sign,492);
                assert(fabsf(sign*vehicle.steer/full-axis*axis)<.001f);
            }
        }
        float straight=0;
        for (int mask:{0,1,4,15}) {
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=8;
            vehicle.burst=mask;
            step(SA_INPUT_UP,SA_INPUT_UP,12);
            if (!mask) straight=vehicle.speed;
            else assert(vehicle.speed<straight);
            if (mask==1) assert(vehicle.yawRate>0);
            else if (mask==4) assert(vehicle.yawRate<0);
            // Grove Street is cambered. Symmetric tyres should stay below
            // 0.06 degrees/s of yaw even with the road normal applied.
            else assert(fabsf(vehicle.yawRate)<.001f);
        }
        const auto& model=pc_car::modelFor(initial.type);
        assert(model.handling.gears==4 && model.handling.drive=='R');
        // Load stock handling profiles through the same model jobs as SA:MP.
        {
            using namespace pc_car;
            int requests[Capacity]={530,444,431};
            for (int i=0;i<3;i++) {
                const int id=requests[i];
                for (int j=0;j<100 && modelFor(onlineType(id)).ide.id!=id;j++)
                    streamOnline(view.world,requests,i);
                assert(modelFor(onlineType(id)).ide.id==id);
            }
            for (int id:{530,444}) {
                vehicle=initial;
                vehicle.type=onlineType(id);
                const auto& m=modelFor(vehicle.type);
                vehicle.z=vehicle.groundZ+m.rideHeight;
                assert(settle(vehicle));
                vehicle.occupied=true;
                vehicle.speed=5;
                const unsigned keys=SA_INPUT_LEFT|(id==444 ? SA_INPUT_JUMP : 0);
                step(keys,keys,8);
                const unsigned flags=m.handling.handling_flags;
                const float front=vehicle.wheelAngle(flags,true),rear=vehicle.wheelAngle(flags,false);
                fprintf(stderr,"Model %d front %.3f rear %.3f yaw %.3f locked %u\n",
                        id,front,rear,vehicle.yawRate,unsigned(vehicle.locked));
                assert(rear<0 && vehicle.yawRate>0 && !(vehicle.locked&12));
                if (id==530) assert(!front && rear==-vehicle.steer);
                else {
                    assert(front>0);
                    step(0,0,12);
                    assert(fabsf(vehicle.rearSteer)<fabsf(rear)*.5f);
                }
            }
            // Long buses can touch before their origins are seven metres apart.
            auto& other=cars[1];
            const auto saved=other;
            vehicle=initial;
            vehicle.type=onlineType(431);
            vehicle.heading=0;
            other=vehicle;
            assert(modelFor(vehicle.type).body.count>32);
            float gap=14;
            for (;gap>7;gap-=.05f) {
                other.y=vehicle.y+gap;
                if (overlaps(vehicle,vehicle)) break;
            }
            fprintf(stderr,"Bus contact at %.2f m\n",gap);
            assert(gap>7);
            vehicle.speed=10;
            assert(contact(vehicle,vehicle) && other.speed>0);
            other=saved;
            vehicle=initial;
            clearOnlineModels();
        }
        auto throttle=[&](bool nitro,bool shift) {
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=shift ? model.gears[1].up+.25f : 4.f;
            // Keep both engine responses above the inertia floor and below tyre saturation.
            const float offset=model.handling.max_vel*50/(3*model.handling.gears);
            vehicle.engineRatio=(offset+vehicle.speed)/(offset+model.gears[1].up)
                                -.6f/model.handling.engine_inertia;
            vehicle.power=.2f;
            vehicle.applyUpgrade(8,10);
            const unsigned input=SA_INPUT_UP|(nitro ? SA_INPUT_PRIMARY : 0);
            step(input,input,1);
            assert(vehicle.boosting==nitro && vehicle.gear==(shift ? 2 : 1));
            return vehicle;
        };
        const auto standard=throttle(false,false),boosted=throttle(true,false);
        assert(boosted.power>standard.power && boosted.speed>standard.speed);
        const auto shiftNormal=throttle(false,true),shiftBoosted=throttle(true,true);
        assert(fabsf(shiftNormal.speed-shiftBoosted.speed)<.0001f);
        auto stopDistance=[&](bool hand) {
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=12;
            float distance=0;
            for (int i=0;i<240 && vehicle.speed>.5f;i++) {
                const unsigned keys=hand ? SA_INPUT_JUMP : SA_INPUT_DOWN;
                step(keys,keys,1);
                distance+=fabsf(vehicle.speed)/60;
            }
            assert(vehicle.speed<=.5f);
            return distance;
        };
        const float foot=stopDistance(false),hand=stopDistance(true);
        const float roads=weather::g.wetRoads;
        weather::g.wetRoads=1;
        const float rainStop=stopDistance(false);
        weather::g.wetRoads=roads;
        fprintf(stderr,"12 m/s braking: foot %.2f hand %.2f wet foot %.2f m\n",foot,hand,rainStop);
        assert(rainStop>=foot);
        assert(foot>0 && hand>foot);
        assert(pc_car::tyreGrip(1,1)<pc_car::tyreGrip(1,0));
        assert(pc_car::tyreGrip(9,0)<pc_car::tyreGrip(1,0));
        {
            using namespace pc_car;
            assert(tyreGrip(6,1)>tyreGrip(9,1) && tyreGrip(6,0)==tyreGrip(9,0));
            assert(tyreGrip(6,0,0x200000)>tyreGrip(6,0));
            assert(tyreGrip(1,0,0x200000)==tyreGrip(1,0));
            assert(!sandSink(9,.3f,0,0,0) && !sandSink(6,.3f,0,0,0));
            float depth=sandSink(28,.3f,0,0,0);
            assert(depth>.089f && sandSink(28,.3f,15,0,0)<depth);
            assert(sandSink(28,.3f,0,1,0)<depth && sandSink(28,.3f,0,0,0x200000)<depth);
            auto coast=[&](int mask,float wet) {
                Car c=initial;
                c.contacts=mask;
                c.speed=10; c.vertical=2; c.roll=c.pitch=0;
                for (auto& surface:c.surface) surface=28;
                for (int i=0;i<60;i++) softGroundResistance(c,wet);
                assert(c.vertical==2);
                return c.speed;
            };
            const float dry=coast(1,0),wet=coast(15,1);
            fprintf(stderr,"Sand after one second: dry %.3f wet %.3f m/s\n",dry,wet);
            assert(dry==coast(15,0) && dry<wet && wet<10 && coast(0,0)==10);
            Car c=initial;
            c.occupied=true; c.contacts=5; c.roll=.4f;
            for (int i=0;i<30;i++) updateBalance(c,1);
            assert(!c.balanceZ);
            for (int i=0;i<60;i++) updateBalance(c,1);
            assert(c.balanceZ>0 && fabsf(c.balanceZ-.16f*model.roofZ)<.0001f);
            updateBalance(c,-1);
            assert(c.balanceZ<0);
            c.contacts=7;
            updateBalance(c,1);
            assert(!c.balanceZ && !c.balanceTicks);
        }
        // CAutomobile::ProcessAI. Start each jump with identical momentum.
        auto jump=[&](unsigned input,float rollRate=0.f) {
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.z+=6;
            vehicle.pitch=vehicle.roll=0;
            vehicle.rollRate=rollRate;
            vehicle.speed=6;
            step(input,input,10);
            assert(!vehicle.contacts && !vehicle.supported && vehicle.vertical<0);
            return vehicle;
        };
        auto coast=jump(0);
        auto rev=jump(SA_INPUT_UP|SA_INPUT_LEFT|SA_INPUT_NOSE_UP);
        assert(rev.engineRatio>coast.engineRatio && rev.engineRatio<=1);
        assert(fabsf(rev.speed-coast.speed)<.001f && fabsf(rev.vertical-coast.vertical)<.001f);
        assert(!rev.rollRate && !rev.pitchRate);
        for (int sign:{-1,1}) {
            unsigned key=sign>0 ? SA_INPUT_LEFT : SA_INPUT_RIGHT;
            auto bank=jump(key);
            auto spin=jump(key|SA_INPUT_JUMP);
            auto tilt=jump(sign>0 ? SA_INPUT_NOSE_UP : SA_INPUT_NOSE_DOWN);
            assert(sign*bank.rollRate<-.1f && fabsf(bank.yawRate)<.00001f);
            assert(sign*spin.yawRate>.1f && fabsf(spin.rollRate)<.00001f);
            fprintf(stderr,"Air %d: roll %.5f yaw %.5f pitch %.5f cross %.8g rad/s\n",
                    sign,bank.rollRate,spin.yawRate,tilt.pitchRate,tilt.rollRate);
            assert(sign*tilt.pitchRate>.1f && fabsf(tilt.rollRate)<.00001f);
        }
        auto fast=jump(0,2);
        assert(fast.rollRate>1 && fabsf(jump(SA_INPUT_RIGHT,2).rollRate-fast.rollRate)<.001f);
        assert(jump(SA_INPUT_LEFT,2).rollRate<fast.rollRate-.1f);
        vehicle=initial;
        vehicle.occupied=true;
        step(SA_INPUT_NOSE_UP,SA_INPUT_NOSE_UP,1);
        auto grounded=vehicle;
        vehicle=initial;
        vehicle.occupied=true;
        step(0,0,1);
        assert(grounded.contacts && fabsf(grounded.pitchRate-vehicle.pitchRate)<.0001f);
        // Under braking the front springs compress. Under power the
        // rear takes the load. Start both runs with the same road pose.
        auto axleTravel=[&](unsigned input) {
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=10;
            step(input,input,15);
            return .5f*(vehicle.travel[0]+vehicle.travel[1]-vehicle.travel[2]-vehicle.travel[3]);
        };
        float onGas=axleTravel(SA_INPUT_UP),onBrake=axleTravel(SA_INPUT_DOWN);
        fprintf(stderr,"Front minus rear travel: gas %.4f brake %.4f m\n",onGas,onBrake);
        assert(onGas<0 && onBrake>0);
        for (int sign:{-1,1}) {
            unsigned key=sign>0 ? SA_INPUT_LEFT : SA_INPUT_RIGHT;
            // Compare front spring compression with the same initial
            // velocity. Pitching down increases grip at the front axle.
            auto yaw=[&](float pitch) {
                vehicle=initial;
                vehicle.occupied=true;
                vehicle.speed=15;
                vehicle.rawSteer=sign;
                vehicle.pitch=pitch;
                step(key,key,1);
                return sign*vehicle.yawRate;
            };
            float lift=yaw(.04f),dive=yaw(-.04f);
            fprintf(stderr,"Turn-in %d: lift %.4f dive %.4f rad/s\n",sign,lift,dive);
            assert(dive>lift+.005f);
            // Rear slip alone must not bypass the steering limit.
            // Countersteering above 2.5 m/s of chassis slip does.
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=28;
            vehicle.rawSteer=sign;
            vehicle.lateral=-sign*2;
            vehicle.yawRate=-sign;
            vehicle.sliding=12;
            const auto skid=vehicle;
            step(key,key,1);
            assert(sign*vehicle.steer<.2f);
            vehicle=skid;
            vehicle.lateral=-sign*3;
            step(key,key,1);
            assert(sign*vehicle.steer>.5f);
            vehicle=initial;
            vehicle.occupied=true;
            step(SA_INPUT_UP|SA_INPUT_DOWN|key,key,25);
            assert(vehicle.spinning==12 && sign*vehicle.yawRate>0);
        }
        // SCM 04BA can launch a pitched car. Its axial speed must select
        // the same gear as on level ground even when horizontal speed lags.
        vehicle=initial;
        vehicle.occupied=true;
        vehicle.z+=6;
        vehicle.pitch=.65f;
        const float axial=model.gears[1].up+.6f;
        vehicle.speed=axial*cosf(vehicle.pitch);
        vehicle.vertical=axial*sinf(vehicle.pitch);
        assert(vehicle.speed<model.gears[1].up);
        step(SA_INPUT_UP,0,1);
        assert(vehicle.gear==2);
        // At the same speed the transmission keeps its gear inside the
        // hysteresis band, then shifts down when the lower threshold is crossed.
        vehicle=initial;
        vehicle.occupied=true;
        vehicle.speed=model.gears[1].up+.2f;
        step(SA_INPUT_UP,0,1);
        assert(vehicle.gear==2);
        vehicle.speed=(model.gears[1].up+model.gears[2].down)*.5f;
        step(0,0,1);
        assert(vehicle.gear==2);
        vehicle.speed=model.gears[2].down-.2f;
        step(0,0,1);
        assert(vehicle.gear==1);
        for (int sign:{-1,1}) {
            const unsigned turn=sign>0 ? SA_INPUT_LEFT : SA_INPUT_RIGHT;
            const unsigned counter=sign>0 ? SA_INPUT_RIGHT : SA_INPUT_LEFT;
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=18;
            // Measure lateral velocity at the rear axle, not at the centre of mass.
            auto rear=[&]() { return sign*(vehicle.lateral-model.wheel[2][1]*vehicle.yawRate); };
            step(turn,turn,15);
            const auto corner=vehicle;
            step(turn,0,21);
            float normal=fabsf(rear());
            vehicle=corner;
            step(turn|SA_INPUT_JUMP,SA_INPUT_JUMP,21);
            float slide=rear();
            const int rearContacts=vehicle.contacts&12;
            assert(rearContacts && vehicle.locked==rearContacts && slide>normal+1 && vehicle.speed>9);
            step(counter,0,16);
            assert(!vehicle.locked && sign*vehicle.yawRate<0);
            step(SA_INPUT_UP,0,30);
            fprintf(stderr,"Handbrake %d: normal %.2f, slide %.2f, recovered %.2f m/s\n",
                    sign,normal,slide,rear());
            assert(fabsf(rear())<.1f && vehicle.speed>8);
        }
        vehicle=initial;
        vehicle.occupied=true;
        step(SA_INPUT_UP|SA_INPUT_DOWN,0,30);
        assert(vehicle.spinning==12 && vehicle.speed==0 && vehicle.tyreTemperature>1);
        const float hot=vehicle.tyreTemperature;
        step(SA_INPUT_UP,0,10);
        assert(vehicle.speed>0 && vehicle.tyreTemperature<hot);
        // A lightly loaded driven axle breaks traction under both inputs.
        // ProcessCarWheelPair keeps the spinning state only in forward gear.
        for (int direction:{-1,1}) {
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=direction*2.f;
            vehicle.pitch=-.055f;
            vehicle.gear=direction>0 ? 1 : 0;
            vehicle.power=1;
            vehicle.engineRatio=1;
            unsigned input=direction>0 ? SA_INPUT_UP : SA_INPUT_DOWN;
            step(input,input,1);
            fprintf(stderr,"Throttle %d: contacts %u spin %u slip %u speed %.3f\n",
                    direction,unsigned(vehicle.contacts),unsigned(vehicle.spinning),
                    unsigned(vehicle.sliding),vehicle.speed);
            assert(vehicle.contacts==15 && direction*vehicle.speed>2);
            assert(vehicle.spinning==(direction>0 ? 12 : 0));
            assert((vehicle.sliding&12)==vehicle.spinning);
        }
        const int speeds[]={6,14,28,-5};
        for (int speed:speeds) for (int sign=-1;sign<=1;sign+=2) {
            vehicle=initial;
            vehicle.occupied=true;
            vehicle.speed=speed;
            const unsigned key=sign>0 ? SA_INPUT_LEFT : SA_INPUT_RIGHT;
            const int direction=speed<0 ? -sign : sign;
            step(key,key,6);
            float early=direction*(pc_vehicle_state().heading-car.heading);
            step(key,0,12);
            float turn=direction*(pc_vehicle_state().heading-car.heading);
            float radius=fabsf(vehicle.speed/vehicle.yawRate);
            float raw=1-powf(5.f/6,18);
            assert(fabsf(sign*vehicle.rawSteer-raw)<.0001f);
            step(sign>0 ? SA_INPUT_RIGHT : SA_INPUT_LEFT,0,12);
            fprintf(stderr,"Steer %d m/s %d: 100ms %.2f deg, 300ms %.2f deg, radius %.2f m, reversal %.2f rad/s\n",
                    speed,sign,early,turn,radius,direction*vehicle.yawRate);
            assert(early>0 && turn>early && isfinite(radius));
            assert(direction*vehicle.yawRate<0);
            // ProcessControlInputs filters then squares keyboard steering.
            float lock=model.handling.steering_lock*.017453293f;
            if (speed==28) {
                assert(turn<10 && radius>30);
            } else {
                assert(early>.5f && turn>5 && radius<13);
            }
            assert(fabsf(vehicle.steer)<lock);
            step(0,0,30);
            assert(fabsf(vehicle.rawSteer)<.005f);
            assert(fabsf(vehicle.steer)<lock*.005f*.005f && fabsf(vehicle.yawRate)<.001f);
        }
        pc_vehicle_close(&view);
        return;
    }
    auto finish=[&](bool occupied) {
        assert(pc_car::current().stage!=pc_car::Stage::Free);
        int frames=0;
        while (pc_car::current().stage!=pc_car::Stage::Free && frames++<480) step(0,0,1);
        assert(frames<480 && pc_car::current().entryDoor()==0);
        assert(bool(pc_vehicle_state().occupied_handle)==occupied);
    };
    using Radar=scm::ScriptRadar;
    auto onlyBlip=[](Radar::Target expected) {
        const Radar::Marker* found=nullptr;
        for (auto& m:pc_radar::traces().slots) {
            if (m.target==Radar::Free) continue;
            assert(!found && m.target==expected);
            found=&m;
        }
        assert(bool(found)==(expected!=Radar::Free));
        return found;
    };
    if (getenv("PC_TEST_RADAR")) {
        assert(view.world.landmark_count>0);
        fprintf(stderr,"%zu radar landmarks\n",view.world.landmark_count);
        while (!pc_hud_step(&view)) {}
        const auto& p=player::g;
        assert(pc_radar::objective(p.x+90,p.y,p.z));
        pc_car::updateScript(0);
        const auto* marker=onlyBlip(Radar::Coord);
        assert(marker->x==p.x+90 && !marker->handle);
        auto check=[&](float yaw,int x,int y) {
            view.yaw=yaw;
            pc_hud_draw(&view,640,360,0);
            unsigned char px[4];
            glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
            auto colour=marker->tint();
            assert(px[0]==colour.r && px[1]==colour.g && px[2]==colour.b);
        };
        check(0,89,65);
        check(1.5707963f,66,88);
        view.yaw=0;
        assert(pc_radar::objective(p.x+300,p.y+300,p.z,41));
        pc_car::updateScript(0);
        assert(onlyBlip(Radar::Coord)->handle==41);
        capture("radar",true);
        // The waypoint is clamped to the north-east rim, not the player.
        unsigned char pixels[12*12*4];
        glReadPixels(86,85,12,12,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        bool red=false;
        for (size_t i=0;i<sizeof pixels;i+=4)
            if (pixels[i]>130 && pixels[i+1]<70 && pixels[i+2]<70) red=true;
        assert(red);
        assert(pc_radar::clearObjective());
        pc_car::updateScript(0);
        onlyBlip(Radar::Free);
        pc_hud_close();
        pc_vehicle_close(&view);
        puts("Radar rotation, landmark loading and objective lifetime OK");
        return;
    }
    if (getenv("PC_TEST_WASTED")) {
        auto& p=player::g;
        p.money=150; p.armour=20;
        view.clock={20,17,31,12,7,0}; view.clock_fraction=0;
        pc_ped::scriptHit(1,200,false);
        step(0,0,2);
        assert(pc_car::wasted() && pc_car::deathBanner() && !p.health);
        const float x=p.x,y=p.y;
        step(SA_INPUT_UP,SA_INPUT_UP,165);
        assert(pc_car::wasted() && p.x==x && p.y==y && !p.health && p.money==150);
        while (!pc_hud_step(&view)) {}
        capture("wasted",true);
        pc_hud_close();
        step(0,0,100);
        fprintf(stderr,"Hospital %.2f %.2f %.2f, cash %d, clock %d:%d\n",p.x,p.y,p.z,p.money,view.clock.hour,view.clock.minute);
        assert(!pc_car::wasted() && p.health==p.maxHealth && !p.armour && !p.wantedLevel);
        assert(p.money==50 && view.clock.hour==8 && view.clock.minutes_passed>=720);
        assert(view.clock.minute==17+view.clock.minutes_passed-720);
        assert(view.clock.day==1 && view.clock.month==1 && view.clock.weekday==1);
        assert(fabsf(p.x-2033)<1 && fabsf(p.y+1405)<1 && fabsf(p.z-17.2f)<2);
        auto& car=pc_car::current();
        car.occupied=true;
        car.speed=5;
        pc_ped::scriptHit(1,200,false);
        step(0,0,185);
        assert(!pc_car::wasted() && !car.occupied && !car.speed && !p.money && p.health==p.maxHealth);
        pc_vehicle_close(&view);
        p.health=0;
        step(0,0,185);
        assert(p.health==p.maxHealth && !pc_car::wasted());
        puts("Death, WASTED, hospital restart and vehicle cleanup OK");
        return;
    }
    if (getenv("PC_TEST_STREET")) {
        using namespace pc_street;
        do result=pc_peds_step(&view); while (!result);
        step(0,0,2);
        auto& p=player::g;
        auto& s=*pc_ped::scriptActor(2);
        s.x=p.x; s.y=p.y+3; s.z=p.z; s.heading=0;
        if (getenv("PC_TEST_ALLIES")) {
            using namespace pc_ped;
            const int victim=createScript(7,-1,p.x,p.y+2,p.z);
            const int far=createScript(7,-1,p.x,p.y+6,p.z);
            const int near=createScript(7,-1,p.x,p.y+3,p.z);
            assert(victim && far && near);
            auto& policy=*combatRules(victim);
            policy.informCustom=true;
            policy.informCount=1;
            policy.informRadius=8;
            alertGang(victim,1);
            // A new threat cannot interrupt the ally already engaged.
            gunshot(1,22,p.x,p.y,p.z+1);
            assert(lookup(near)->event.current(0)!=15);
            assert(lookup(far)->event.current(0)==15);
            pc_peds_close(&view); pc_vehicle_close(&view);
            puts("Limited ally alert favours nearest gang member OK");
            return;
        }
        if (getenv("PC_TEST_PERCEPTION")) {
            auto& vm=pc_scm::runtime();
            p.weaponType=22;
            s.heading=3.14159f;
            assert(vm.groups().assign(0,2,false));
            gunshot(1,22,p.x,p.y,p.z+1);
            aimAt(2);
            assert(!s.event.ticks);
            vm.groups().detach(2);
            s.area=1;
            gunshot(1,22,p.x,p.y,p.z+1);
            aimAt(2);
            assert(!s.event.ticks);
            s.area=0;
            s.y=p.y+15;
            aimAt(2);
            assert(!s.event.ticks);
            s.y=p.y+14;
            s.z=p.z+8;
            aimAt(2);
            assert(!s.event.ticks);
            s.z=p.z;
            aimAt(2);
            assert(s.event.current(0)==31);
            auto& b=*pc_ped::scriptActor(3);
            b.event={}; // Discard earlier shots heard before joining this group.
            b.x=p.x; b.y=p.y+17; b.z=p.z;
            int group=vm.groups().create();
            assert(group>0 && vm.groups().assign(group,2,true) && vm.groups().assign(group,3,false));
            gunshot(2,22,s.x,s.y,s.z+1);
            assert(!b.event.ticks);
            vm.groups().detach(3);
            vm.groups().detach(2);
            b.y=p.y+45;
            gunshot(1,22,p.x,p.y,p.z+1);
            assert(b.event.current(0)==15);
            b.event={}; b.z+=1;
            gunshot(1,22,p.x,p.y,p.z+1);
            assert(!b.event.ticks);
            const int gang=pc_ped::createScript(16,-1,p.x,p.y+40,p.z);
            assert(gang);
            auto& member=*pc_ped::scriptActor(gang);
            gunshot(1,22,p.x,p.y,p.z+1);
            assert(member.event.current(0)==15);
            member.event={}; member.y+=1;
            gunshot(1,22,p.x,p.y,p.z+1);
            assert(!member.event.ticks);
            pc_peds_close(&view); pc_vehicle_close(&view);
            puts("Group safety, interiors, 3D sight and civilian and gang hearing OK");
            return;
        }
        if (getenv("PC_TEST_EVASION")) {
            auto& far=pc_car::cars[0];
            auto& near=pc_car::cars[1];
            for (auto& v:pc_car::cars) v.exists=false;
            far.exists=true; far.health=1000; far.type=pc_car::Greenwood;
            far.heading=0; far.speed=8; far.lateral=0;
            far.x=s.x-1; far.y=s.y-10; far.z=s.z;
            near=far; near.x=s.x+1; near.y=s.y-5;
            pc_ped::scanner(2,1);
            pc_ped::tick(false);
            assert(s.event.current(0)!=12);
            pc_ped::scanner(2,0);
            s.event.begin(9);
            pc_ped::tick(false);
            assert(s.event.current(0)==9);
            s.event={};
            const float x=s.x;
            pc_ped::tick(false);
            assert(s.event.current(0)==12 && s.motion==pc_ped::Run && s.x<x);
            gunshot(1,22,p.x,p.y,p.z+1);
            assert(s.event.current(0)==12);
            puts("Vehicle threat priority, 0688 scan gate and earliest arrival OK");
            return;
        }
        gunshot(1,23,p.x,p.y,p.z+1);
        assert(s.motion!=pc_ped::Run);
        s.heading=3.14159f;
        gunshot(1,23,p.x,p.y,p.z+1);
        assert(s.motion==pc_ped::Run && s.event.current(0)==15);
        p.weaponType=22;
        aimAt(2);
        assert(s.event.current(0)==31);
        auto& b=*pc_ped::scriptActor(3);
        b.x=p.x; b.y=p.y+6; b.z=p.z; b.heading=0;
        gunshot(1,22,p.x,p.y,p.z+1);
        assert(b.motion==pc_ped::Run);
        step(0,0,5);
        assert(b.y>p.y+6);
        for (int i=0;i<800 && !pc_police::patrols[0].cop.model;i++) pc_ped::tick(false);
        auto& patrol=pc_police::patrols[0];
        auto& cop=patrol.cop;
        assert(cop.model && !patrol.chasing && !p.wantedLevel);
        float x=cop.x,y=cop.y;
        for (int i=0;i<35;i++) pc_ped::tick(false);
        assert(hypotf(cop.x-x,cop.y-y)>.1f);
        cop.x=p.x+30; cop.y=p.y; cop.z=p.z;
        for (int i=1;i<=6;i++) report(Crime::Theft,-i);
        pc_car::updateScript(600);
        assert(!p.wantedLevel);
        cop.x=p.x; cop.y=p.y+2;
        cop.area=1;
        report(Crime::Theft,-7);
        pc_car::updateScript(600);
        assert(!p.wantedLevel);
        cop.area=0;
        report(Crime::Theft,-1);
        assert(p.wantedLevel==1);
        report(Crime::Assault,2);
        assert(p.wantedLevel==1);
        pc_ped::tick(false);
        assert(patrol.chasing && cop.model==280);
        auto& car=pc_car::current();
        car.occupied=true; car.speed=19; car.heading=0;
        car.x=p.x; car.y=p.y+6; car.z=p.z+.7f;
        auto& victim=*pc_ped::scriptActor(2);
        victim.x=car.x; victim.y=car.y+1; victim.z=p.z;
        victim.aiming=true; victim.weapons.give(22,17);
        victim.rules=scm::EntityRules::Collision;
        vehicleContacts();
        pc_car::updateScript(16);
        assert(victim.health==100);
        victim.rules=0;
        vehicleContacts();
        pc_car::updateScript(16);
        assert(!victim.health && victim.motion==pc_ped::Down);
        puts("Gunshot response, foot patrol, witnesses and vehicle impact against armed NPC OK");
        return;
    }
    if (getenv("PC_TEST_POLICE")) {
        using namespace pc_police;
        auto& cop=patrols[0].cop;
        auto& unit=patrols[0].unit;
        do result=pc_peds_step(&view); while (!result);
        step(0,0,2);
        assert(ready && !unit && !cop.model);
        auto& p=player::g;
        if (getenv("PC_TEST_PURSUIT_LIMITS")) {
            assert(pc_police::create(p.x,p.y,p.z+8)==Officer);
            assert(nearby());
            cop.x=p.x+8; cop.z=p.z;
            assert(!nearby(8) && nearby());
            patrols[0].hurt(0);
            assert(!nearby());
            standDown();
            int h=pc_ped::createScript(6,Model,p.x+10,p.y,p.z);
            assert(h && nearby(14));
            pc_ped::removeScript(h,false);
            assert(!nearby());
            auto& car=pc_car::cars[1];
            const auto saved=car;
            car={};
            car.type=Heli;
            car.exists=car.remoteDriver=true;
            car.x=p.x; car.y=p.y; car.z=p.z+10;
            assert(nearby(14));
            car.occupied=true;
            assert(!nearby());
            car.occupied=car.remoteDriver=false;
            assert(!nearby());
            car.remoteDriver=true;
            car.health=0;
            assert(!nearby());
            car=saved;

            for (int i=0;i<5;++i) {
                assert(pc_police::create(p.x+24-4*i,p.y,p.z)==Officer+i);
                patrols[i].cop.frozen=patrols[i].chasing=true;
            }
            for (int level:{3,2,1}) {
                p.wantedLevel=level;
                pc_police::tick();
                for (int i=0;i<5;++i) {
                    assert(patrols[i].cop.model);
                    assert(patrols[i].pursuing()==(i>=5-limits[level].officers));
                }
            }
            patrols[4].hurt(0);
            pc_police::tick();
            assert(patrols[4].cop.model && !patrols[4].pursuing() && patrols[3].pursuing());
            p.wantedLevel=3;
            pc_police::tick();
            for (int i=0;i<4;++i) assert(patrols[i].pursuing());
            standDown();
            // A passenger must never retain the chase after the driver
            // leaves the pursuit. Both can rejoin on the next escalation.
            const auto saved2=pc_car::cars[2];
            for (int j=1;j<=2;++j) {
                auto& c=pc_car::cars[j];
                c={};
                c.exists=c.traffic=true;
                c.type=Cruiser;
                c.x=p.x+25-10*j; c.y=p.y; c.z=p.z;
                c.mission=BlockFar;
                for (int seat=0;seat<(j==1 ? 2 : 1);++seat) {
                    auto* q=officer(pc_police::create(c.x,c.y,c.z));
                    assert(q);
                    q->unit=j+1;
                    q->passenger=seat;
                    q->cop.frozen=true;
                }
            }
            p.wantedLevel=1;
            pc_police::tick();
            assert(!car.mission && patrols[0].standby && patrols[1].standby && patrols[2].pursuing());
            p.wantedLevel=2;
            pc_police::tick();
            assert(car.mission==BlockFar && patrols[0].pursuing() && patrols[1].pursuing());
            patrols[0].hurt(0);
            assert(!car.mission && !car.traffic);
            standDown();
            car=saved;
            pc_car::cars[2]=saved2;
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("Police presence, pursuit limits and replacement OK");
            return;
        }
        if (getenv("PC_TEST_AIR_AIM")) {
            p.wantedLevel=3;
            for (int n=0;n<180;n++) pc_police::stream(view.world);
            assert(available(Heli));
            p.wantedLevel=0;
            pc_weapon_toggle();
            auto* inv=pc_weapons::inventory(1);
            inv->selected=30;
            pc_weapons::changed(1,30,true);
            auto& car=pc_car::current();
            auto& target=pc_car::cars[pc_car::Capacity-1];
            const auto& body=pc_car::modelFor(Heli).body;
            assert(body.count);
            auto sphere=body.spheres[0];
            for (bool seated:{false,true}) {
                car.occupied=seated;
                pc_actions aim{};
                aim.aim=1;
                aim.free_aim=!getenv("PC_TEST_PAD");
                view.pitch=0;
                for (int n=0;n<35;n++) pc_play_move(&view,&aim,0,0,3,1.f/60);
                assert(view.pitch<=(seated ? -1.04f : -1.39f));
                assert(view.z>p.z+(seated ? 0.f : .15f));
                assert(pc_weapons::driving()==seated);
                // Put the police helicopter's first collision sphere on the crosshair.
                target={};
                target.exists=true;
                target.type=Heli;
                target.x=view.x+25*sinf(view.yaw)*cosf(view.pitch)-sphere.x;
                target.y=view.y+25*cosf(view.yaw)*cosf(view.pitch)-sphere.y;
                target.z=view.z-25*sinf(view.pitch)-sphere.z;
                aim.attack=1;
                pc_play_move(&view,&aim,0,0,0,1.f/60);
                fprintf(stderr,"Air aim weapon %d, pitch %.1f deg, helicopter HP %d\n",
                    p.weaponType,view.pitch*57.29578f,int(target.health));
                assert(p.fired && target.health<1000 && target.health>0);
                target={};
            }
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("On-foot and drive-by helicopter hits OK");
            return;
        }
        if (getenv("PC_TEST_BULLETS")) {
            // Move the pair above the street so only aim error affects hits.
            p.z+=100;
            int h=create(p.x,p.y-15,p.z);
            assert(h==Officer);
            cop.weapons.give(22,500);
            cop.gunType=22;
            auto shot=[&] {
                cop.delay=0;
                int ammo=cop.weapons.ammo(22);
                assert(pc_weapons::engage(cop,h,p.y-cop.y));
                assert(cop.weapons.ammo(22)==ammo-1);
                pc_car::updateScript(0);
            };
            auto& accuracy=patrols[0].combat.accuracy;
            accuracy=scm::Combat::percent(100);
            p.health=100; p.armour=25;
            for (int i=1;i<=4;i++) {
                shot();
                int dmg=825*i/100;
                assert(p.health==100-(dmg>25 ? dmg-25 : 0));
                assert(p.armour==(dmg>25 ? 0 : 25-dmg));
            }
            auto hits=[&](int model) {
                int count=0;
                cop.model=model;
                for (int i=0;i<100;i++) {
                    p.health=100;
                    shot();
                    count+=p.health<100;
                }
                return count;
            };
            accuracy=0;
            int normal=hits(280),army=hits(287);
            accuracy=scm::Combat::percent(0);
            int poor=hits(280);
            fprintf(stderr,"15 m hits per 100 rounds: low %d, police %d, army %d\n",poor,normal,army);
            assert(poor<normal && normal<army && army<=100);
            accuracy=scm::Combat::percent(100);
            p.health=100;
            for (int i=0;i<12;i++) shot();
            assert(p.health==1);
            shot();
            assert(!p.health);
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("Pistol damage, armour, misses and 13-hit survival threshold OK");
            return;
        }
        if (getenv("PC_TEST_UNITS")) {
            auto load=[&](int stars) {
                p.wantedLevel=stars;
                for (int n=0;n<180;n++) pc_police::stream(view.world);
            };
            for (int type:{Bike,Enforcer,Rancher,Barracks,Rhino}) {
                int stars=type==Bike ? 2 : type==Enforcer ? 4 : type==Rancher ? 5 : 6;
                load(stars);
                fprintf(stderr,"Police model %d available=%d shift=%d\n",vehicles[type-Bike],available(type),bikeShift());
                assert(available(type));
                assert(chooseUnit(stars,type==Rhino ? 1 : 2)==type);
                pc_car::Car spawn{};
                for (int n=0;n<40 && spawn.type!=type;n++) assert(plan(spawn));
                assert(spawn.type==type && dispatch(spawn));
                pc_car::updateScript(0);
                assert(unit && pc_car::cars[unit-1].type==type);
                pc_ped::streamScripts(view.world);
                assert(cop.model==uniform(type) && patrols[0].skin()!=Skin);
                int count=0;
                for (auto& q:patrols) if (q.unit==unit) {
                    ++count;
                    assert(q.cop.model==uniform(type));
                    if (type!=Bike) assert(q.cop.armour>=50 && q.cop.weapons.selected>=28);
                }
                assert(count==(type==Bike || type==Rhino ? 1 : type==Barracks ? 2 : 4));
                pc_car::cars[unit-1].x=p.x+95;
                pc_police::standDown();
                pc_car::updateScript(0);
            }
            load(3);
            assert(available(Heli));
            for (int i=0;i<720;++i) pc_police::tick();
            assert(flights()==1);
            p.wantedLevel=4;
            for (int i=0;i<1080;++i) pc_police::tick();
            assert(flights()==2);
            p.wantedLevel=0;
            for (int i=0;i<1200;++i) pc_police::tick();
            assert(!flights());
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("Police bike, SWAT, FBI, military and air support OK");
            return;
        }
        float yaw=view.yaw;
        for (int i=0;i<8;i++) {
            view.yaw=i*.78539816f;
            assert(!offCamera(view.x+70*sinf(view.yaw),view.y+70*cosf(view.yaw),view.z,5));
            pc_car::Car candidate{};
            if (plan(candidate)) {
                assert(offCamera(candidate.x,candidate.y,candidate.z,5));
                assert(offCamera(candidate.x-8*sinf(candidate.heading),candidate.y+8*cosf(candidate.heading),candidate.z,5));
                assert(hypotf(candidate.x-p.x,candidate.y-p.y)>=60);
            }
        }
        view.yaw=yaw;
        for (int i=1;i<=10;i++) {
            pc_ped::scriptHit(2,1,false);
            step(0,0,1);
            assert(!p.wantedLevel);
        }
        pc_car::updateScript(501);
        assert(!p.wantedLevel);
        pc_ped::scriptHit(2,1,false,22);
        pc_ped::scriptHit(3,1,false,22);
        step(0,0,1);
        pc_car::updateScript(501);
        assert(p.wantedLevel==1);
        step(0,0,350);
        assert(!unit && !cop.model);
        step(0,0,10);
        assert(unit && cop.model==uniform(pc_car::cars[unit-1].type));
        step(0,0,1); // Bind the trace after the SCM spawn pass.
        auto& cruiser=pc_car::cars[unit-1];
        assert(offCamera(cruiser.x,cruiser.y,cruiser.z,5));
        fprintf(stderr,"Patrol at %.2f %.2f, %.1f m away\n",cruiser.x,cruiser.y,hypotf(cruiser.x-p.x,cruiser.y-p.y));
        const auto* blip=onlyBlip(Radar::Car);
        assert(blip->handle==unit && blip->colour==2);
        float oldX=blip->x;
        step(0,0,30);
        assert(blip->x==cruiser.x && blip->y==cruiser.y && blip->x!=oldX);
        assert((cruiser.type==Cruiser || cruiser.type==Bike) && cruiser.mission==BlockFar && cruiser.style==2 && cruiser.signal());
        assert(fabsf(cruiser.cruise-25.f*50/60)<.001f);
        if (getenv("PC_TEST_FOOT_APPROACH")) {
            // An officer has just passed a pedestrian on a straight street.
            // Keep the dispatch route, but start with the bike facing away.
            assert(!pc_car::current().occupied && cruiser.type==Bike);
            for (int i=1;i<=2;++i) pc_street::report(pc_street::Crime::Wreck,-i);
            pc_car::updateScript(501);
            assert(p.wantedLevel==2);
            bool incoming=getenv("PC_TEST_FOOT_FAST");
            if (incoming) {
                cruiser.x=p.x-40;
                cruiser.y=p.y+3;
                cruiser.z=p.z+.6f;
                cruiser.heading=-1.57079633f;
            } else {
                // Move the target behind the actual lane, without moving
                // the unit or overwriting its pending junction decision.
                p.x=cruiser.x+34*sinf(cruiser.heading);
                p.y=cruiser.y-34*cosf(cruiser.heading);
                for (int i=0;i<80;i++) {
                    col::update(p.x,p.y,p.z);
                    if (!col::nearPending()) break;
                }
                col::Hit ground;
                assert(col::groundAt(p.x,p.y,p.z+3,p.z-3,ground));
                p.z=ground.z;
            }
            cruiser.speed=incoming ? 24 : 12;
            float farthest=0,nearest=100;
            int elapsed=0;
            for (;elapsed<540 && unit;++elapsed) {
                pc_car::trafficStep(false);
                pc_car::updateScript(17);
                float d=hypotf(cruiser.x-p.x,cruiser.y-p.y);
                farthest=fmaxf(farthest,d);
                nearest=fminf(nearest,d);
            }
            fprintf(stderr,"Bike dismount after %d ticks\n",elapsed);
            if (incoming) assert(elapsed<=180);
            fprintf(stderr,"Bike approach: closest %.1f m, farthest %.1f m, unit %d\n",nearest,farthest,unit);
            assert(!unit && patrols[0].chasing && nearest>=3 && nearest<=10 && farthest<45);
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("Two-star motorcycle patrol reaches pedestrian and dismounts OK");
            return;
        }
        if (getenv("PC_TEST_APPROACH")) {
            // An oncoming patrol on the other lane must stop beside a
            // stationary stolen cruiser even at three-star approach speeds.
            auto& target=pc_car::current();
            target.type=Cruiser;
            target.occupied=true;
            p.x=target.x; p.y=target.y; p.z=target.z;
            for (int i=1;i<=8;i++) pc_street::report(pc_street::Crime::Wreck,-i);
            pc_car::updateScript(501);
            assert(p.wantedLevel==3);
            cruiser.type=Cruiser;
            cruiser.x=p.x-38; cruiser.y=p.y+5; cruiser.z=p.z;
            cruiser.heading=-1.57079633f; cruiser.speed=24;
            float start=cruiser.heading;
            float turn=0,nearest=100;
            int elapsed=0;
            for (;elapsed<420 && unit;++elapsed) {
                pc_car::trafficStep(false);
                pc_car::updateScript(17);
                nearest=fminf(nearest,hypotf(cruiser.x-p.x,cruiser.y-p.y));
                turn=fmaxf(turn,fabsf(remainderf(cruiser.heading-start,6.2831853f)));
            }
            fprintf(stderr,"Cruiser dismount after %d ticks\n",elapsed);
            assert(elapsed<=145);
            fprintf(stderr,"Approach min %.1f m, max turn %.1f deg, unit %d, speed %.2f\n",
                    nearest,turn*57.29578f,unit,cruiser.speed);
            assert(!unit && patrols[0].chasing && turn<1.57f && nearest>=4 && nearest<=10);
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("Stopped player vehicle: brake and exit without U-turn OK");
            return;
        }
        if (getenv("PC_TEST_BLOCK")) {
            pc_car::Car lane{};
            assert(plan(lane));
            auto& target=pc_car::current();
            target.occupied=true;
            target.heading=lane.heading+3.14159265f;
            target.speed=14; target.lateral=0;
            float ux=pc_car::vx(target)/14,uy=pc_car::vy(target)/14;
            view.x=p.x=target.x=lane.x-75*ux;
            view.y=p.y=target.y=lane.y-75*uy;
            view.z=p.z=target.z=lane.z;
            view.yaw=atan2f(-ux,-uy);
            cruiser.x=p.x+8; cruiser.y=p.y;
            for (int i=1;i<=8;++i) pc_street::report(pc_street::Crime::Wreck,-i);
            pc_car::updateScript(501);
            assert(p.wantedLevel==3);
            pc_car::Car block{};
            bool found=false;
            for (int tries=0;tries<64 && !found;tries++) {
                assert(plan(block));
                found=fabsf(cosf(block.heading-target.heading))<.45f &&
                    fabsf((block.x-p.x)*uy-(block.y-p.y)*ux)<5;
            }
            assert(found && offCamera(block.x,block.y,block.z,5));
            assert(dispatch(block));
            pc_car::updateScript(0);
            int id=patrols[1].unit;
            assert(id && partner(id));
            auto& barrier=pc_car::cars[id-1];
            assert(!barrier.speed);
            pc_car::trafficStep(false);
            assert(!barrier.speed);
            target.heading+=3.14159265f;
            pc_car::trafficStep(false);
            assert(barrier.speed>0);
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("Off-camera police roadblock and pursuit after diversion OK");
            return;
        }
        if (getenv("PC_TEST_CHASE")) {
            assert(fabsf(pursuit::cruiseSpeed(6,1.f)-65)<.001f);
            const float onFoot=pursuit::chaseSpeed(30,2,15,false,0);
            assert(fabsf(onFoot-5.f*50/60)<.001f);
            assert(pursuit::approachSpeed(onFoot,15,false,true,1)==onFoot);
            assert(pursuit::approachSpeed(onFoot,5,false,true,1)==0);
            for (int level=1;level<=6;level++) {
                int count=0;
                for (int roll=0;roll<4;roll++) count+=chooseMission(level,roll)==BlockFar;
                assert(count==(level<4 ? 5-level : 1));
            }
            assert(chaseSpeed(30,1,8,true,8)<chaseSpeed(30,2,8,true,8));
            assert(chaseSpeed(30,1,8,false,0)<chaseSpeed(30,1,8,true,8));
            auto& target=pc_car::current();
            target.occupied=true;
            p.x=target.x; p.y=target.y; p.z=target.z;
            target.heading=0; target.speed=10;
            cruiser.x=p.x+12; cruiser.y=p.y; cruiser.z=p.z;
            cruiser.heading=1.57079633f; cruiser.speed=6;
            pc_car::trafficStep(false);
            // The target is crossing north. Lead it instead of braking on its old position.
            assert(cruiser.mission==BlockClose && cruiser.signal());
            assert(cruiser.steer<-.1f && cruiser.speed>6);
            p.wantedLevel=2;
            pc_car::trafficStep(false);
            assert(fabsf(cruiser.cruise-34.f*50/60)<.001f);
            cruiser.x=p.x+7; cruiser.speed=0;
            p.wantedLevel=0;
            pc_police::tick();
            assert(unit && cruiser.exists && !cruiser.signal() && !cruiser.mission);
            p.wantedLevel=2;
            pc_police::tick();
            assert(unit && cruiser.signal() && cruiser.mission==BlockFar);
            target.speed=0;
            auto hold=[&](int frames) {
                while (frames--) { patrols[0].advance(); pc_car::updateScript(0); }
            };
            hold(8); // A brake tap must not trigger a dismount.
            assert(unit);
            target.speed=5;
            hold(1);
            target.speed=0;
            hold(11);
            assert(unit);
            hold(1);
            assert(!unit && cop.model && !detained && !patrols[0].wait);
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("Police interception, speed scaling and stop timer OK");
            return;
        }
        for (int i=0;i<900 && (unit || hypotf(cop.x-p.x,cop.y-p.y)>1.45f);i++) step(0,0,1);
        assert(!unit && nearby() && !detained);
        assert(!patrols[1].cop.model); // One star permits only one officer.
        int traces=0;
        blip=nullptr;
        for (const auto& m:pc_radar::traces().slots) if (m.target!=Radar::Free) {
            ++traces;
            if (m.target==Radar::Char && m.handle==Officer) blip=&m;
        }
        assert(blip && traces==1);
        assert(blip->colour==0 && blip->handle==Officer && blip->x==cop.x && blip->y==cop.y);
        step(0,0,25);
        step(SA_INPUT_DOWN|SA_INPUT_SECONDARY,SA_INPUT_DOWN,22);
        assert(!detained && p.speed>7);
        for (int i=0;i<300 && !detained;i++) step(0,0,1);
        assert(detained && banner() && !p.wantedLevel);
        while (!pc_hud_step(&view)) {}
        capture("busted",true);
        pc_hud_close();
        step(0,0,240);
        fprintf(stderr,"Released %.2f %.2f %.2f\n",p.x,p.y,p.z);
        onlyBlip(Radar::Free);
        assert(!detained && !banner() && !cop.model && fabsf(p.x-1553)<2 && p.z>10);
        for (int i=1;i<=8;i++) pc_street::report(pc_street::Crime::Wreck,-i);
        pc_car::updateScript(501);
        assert(p.wantedLevel==3);
        pc_car::updateScript(16000);
        assert(p.wantedLevel==2);
        assert(callFoot(p.x+5,p.y,p.z));
        pc_car::updateScript(0);
        assert(!unit && cop.model==280 && nearby());
        // Keep CJ moving for arrest purposes while testing the dispatch clock.
        p.speed=4;
        for (int i=0;i<905;i++) {
            pc_police::tick();
            pc_car::updateScript(17);
        }
        assert(patrols[1].unit && patrols[2].unit==patrols[1].unit);
        assert(pc_ped::occupant(patrols[1].unit,0)==patrols[2].actor());
        assert(pc_ped::reserved(patrols[1].unit,0,1));
        for (int i=0;i<65;i++) {
            pc_police::tick();
            pc_car::updateScript(17);
        }
        assert(patrols[2].cop.model && !patrols[3].cop.model);
        pc_ped::scriptHit(Officer,1,false);
        pc_car::updateScript(0);
        assert(p.wantedLevel==3);
        for (int i=0;i<610;i++) {
            pc_police::tick();
            pc_car::updateScript(17);
        }
        assert(!detained);
        traces=0;
        int units=0,officers=0;
        for (auto& patrol: patrols) if (patrol.cop.model) {
            ++officers;
            assert(patrol.cop.model==280 && pc_ped::lookup(patrol.actor())==&patrol.cop);
            if (patrol.unit && !patrol.passenger) {
                ++units;
                assert(pc_police::driver(patrol.unit)==patrol.actor());
            }
        }
        fprintf(stderr,"Three stars: %d officers, %d units, camera %.1f %.1f, player %.1f %.1f %.1f\n",officers,units,view.x,view.y,p.x,p.y,p.z);
        assert(officers==4 && units<=2);
        for (const auto& m:pc_radar::traces().slots)
            if (m.target==Radar::Char || m.target==Radar::Car) ++traces;
        assert(traces==3);
        int car=patrols[1].unit;
        auto& parked=pc_car::cars[car-1];
        parked.x=p.x+5; parked.y=p.y; parked.z=p.z; parked.speed=0;
        patrols[1].advance();
        pc_car::updateScript(0);
        patrols[2].advance();
        pc_car::updateScript(0);
        assert(!driver(car) && !partner(car) && patrols[1].chasing && patrols[2].chasing);
        pc_police::standDown();
        pc_car::updateScript(0);
        onlyBlip(Radar::Free);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("Police dispatch, pursuit, arrest and restart OK");
        return;
    }
    if (getenv("PC_TEST_STOMP")) {
        using namespace pc_ped;
        do result=pc_peds_step(&view); while (!result);
        step(0,0,2);
        auto& cj=player::g;
        auto& s=*scriptActor(2);
        const int wallet=s.cash;
        view.yaw=0;
        auto place=[&] { s.x=cj.x; s.y=cj.y+1; s.z=cj.z; };
        place();
        step(SA_INPUT_PRIMARY,SA_INPUT_PRIMARY,10);
        assert(s.health==94);
        step(SA_INPUT_PRIMARY,0,26);
        assert(s.health==85);
        step(SA_INPUT_PRIMARY,0,38);
        fprintf(stderr,"Finisher hp=%d motion=%d ground=%d\n",s.health,s.motion,s.groundTicks);
        assert(s.health==70 && s.prone() && s.cash==wallet);
        assert(!target(0,1.65f) && floorTarget(0)==2);
        step(SA_INPUT_PRIMARY,0,21);
        assert(pc_actor_motion()==PC_STOMP && s.health==70);
        step(0,0,20);
        assert(s.health==45 && s.motion==FloorHit && s.cash==wallet);
        step(0,0,28);
        step(SA_INPUT_PRIMARY,SA_INPUT_PRIMARY,1);
        assert(pc_actor_motion()==PC_STOMP);
        s.y=cj.y+3;
        step(0,0,22);
        assert(s.health==45);
        bool rose=false;
        for (int i=0;i<300 && s.recovering();i++) {
            step(0,0,1);
            rose|=s.motion==GetUp;
        }
        assert(rose && !s.recovering() && s.health==45 && !cj.money);
        place();
        fall(2,true,-1);
        step(0,0,180);
        assert(s.motion==FallFace);
        step(SA_INPUT_PRIMARY,SA_INPUT_PRIMARY,21);
        assert(s.health==20 && s.motion==FloorFace && s.cash==wallet);
        step(SA_INPUT_PRIMARY,0,46);
        assert(!s.health && s.motion==Down && !s.cash);
        step(0,0,65);
        assert(cj.money==wallet && s.motion==Down);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("Fist combo, knockdown, floor contact, miss, recovery and fatal stomp OK");
        return;
    }
    if (getenv("PC_TEST_MELEE")) {
        using namespace pc_ped;
        do result=pc_peds_step(&view); while (!result);
        step(0,0,2);
        auto& cj=player::g;
        auto* a=lookup(2);
        auto* b=lookup(3);
        assert(a && b);
        assert(a->cash>=5 && a->cash<=50 && b->cash>=5 && b->cash<=50);
        setRules(2,scm::EntityRules::OnlyPlayer,scm::EntityRules::OnlyPlayer);
        const int wallet=a->cash;
        assert(!cj.wantedLevel && !cj.money);
        step(SA_INPUT_PRIMARY,SA_INPUT_PRIMARY,1);
        step(0,0,30);
        assert(a->health==100 && b->health==100 && !cj.wantedLevel);
        // Place a walking civilian on the flat spawn patch.
        auto& fixture=*const_cast<State*>(a);
        fixture.x=cj.x+.24f; fixture.y=cj.y+1.2f; fixture.z=cj.z;
        view.yaw=0;
        assert(target(0,2)==2 && !target(3.14f,2));
        step(SA_INPUT_AIM,SA_INPUT_AIM,1);
        assert(cj.heading<0 && pc_weapons::target()==2);
        pc_actions tap{};
        tap.attack=1;
        pc_play_move(&view,&tap,0,0,0,.001f);
        step(0,0,9);
        assert(a->health==100);
        step(0,0,1);
        assert(a->health==94 && a->motion==Hurt && b->health==100);
        assert(!cj.wantedLevel);
        capture("punch");
        scriptHit(2,1,true);
        step(0,0,18);
        assert(a->motion!=Counter && cj.health==100);
        // Interrupt the first wind-up before contact. No stale hit may land.
        for (int i=0;i<500 && a->motion!=Counter;i++) step(0,0,1);
        assert(a->motion==Counter);
        scriptHit(2,1,true);
        step(0,0,22);
        assert(a->motion!=Counter && cj.health==100);
        for (int i=0;i<500 && a->motion!=Counter;i++) step(0,0,1);
        assert(a->motion==Counter);
        step(0,0,10);
        assert(cj.health==94);
        // Retreat without throwing another punch. The opponent should
        // close the gap and land another blow on their own.
        const float startY=fixture.y;
        cj.y-=3;
        for (int i=0;i<500 && cj.health>88;i++) step(0,0,1);
        assert(fixture.y<startY-1 && cj.health==88);
        cj.y+=3;
        fixture.y=cj.y+1;
        step(0,0,20);
        scriptHit(2,1,false);
        for (int i=0;i<100 && a->motion!=Run;i++) step(0,0,1);
        assert(a->motion==Run);
        fixture.x=cj.x+.9f; fixture.y=cj.y+.3f; fixture.z=cj.z;
        scriptHit(2,100,true);
        scriptHit(2,100,true); // Queued in the same VM pass.
        const int skinBeforeDeath=a->model;
        const int killsBefore=pc_scm::runtime().modelKills.count(skinBeforeDeath);
        step(0,0,1);
        assert(!a->cash);
        assert(!cj.wantedLevel && !cj.money);
        scriptHit(2,100,true); // A corpse cannot pay twice.
        assert(pc_scm::runtime().modelKills.count(skinBeforeDeath)==killsBefore+1);
        step(0,0,35);
        assert(!cj.money);
        while (!pc_hud_step(&view)) {}
        capture("cash",true);
        pc_hud_close();
        step(0,0,45);
        assert(cj.money==wallet && !cj.wantedLevel);
        pc_car::updateScript(30000);
        assert(!cj.wantedLevel);
        pc_car::updateScript(30000);
        assert(!cj.wantedLevel && cj.money==wallet);
        assert(a->health==0 && a->motion==Down && !target(0,2));
        capture("down");
        auto& second=*const_cast<State*>(b);
        second.x=cj.x; second.y=cj.y+.8f; second.z=cj.z;
        step(SA_INPUT_PRIMARY,SA_INPUT_PRIMARY,10);
        assert(b->health==94);
        step(SA_INPUT_PRIMARY,0,25);
        // Hold the target in reach for contact two, then move it out
        // during the windup of the third punch.
        second.x=cj.x; second.y=cj.y+1; second.z=cj.z;
        step(SA_INPUT_PRIMARY,0,1);
        assert(b->health==85);
        step(SA_INPUT_PRIMARY,0,37);
        second.y=cj.y+3;
        step(SA_INPUT_PRIMARY,0,1);
        assert(b->health==85);
        scriptHit(3,100,false);
        step(0,0,2);
        assert(!cj.wantedLevel);
        pc_car::updateScript(45000);
        pc_walk_resume(second.x,second.y,second.z);
        step(0,0,2);
        assert(cj.money==wallet);
        for (int h=4;h<=8;h++) {
            assert(lookup(h));
            scriptHit(h,100,false);
        }
        step(0,0,1);
        assert(!cj.wantedLevel);
        pc_car::updateScript(501);
        assert(!cj.wantedLevel); // Five distinct unarmed assaults still total below 50.
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        fprintf(stderr,"Cash collection, expiry and wanted level OK\n");
        fprintf(stderr,"Melee timing, damage, counter, flee and knockout OK\n");
        return;
    }
    if (getenv("PC_TEST_TURF")) {
        using namespace pc_ped;
        do result=pc_peds_step(&view); while (!result);
        assert(result==1);
        auto& vm=pc_scm::runtime();
        auto* turf=pc_pop::scriptZone("GAN1");
        auto& cj=player::g;
        assert(turf && !vm.canStartGangWar());
        turf->gang[1]=0;
        turf->gang[0]=40;
        pc_weapon_toggle();
        assert(pc_weapon_yolo() && vm.canStartGangWar());
        step(0,0,150);
        const auto& war=vm.rules().war;
        int kills=0;
        for (int i=2;i<Capacity+2 && kills<3;++i) if (actorType(i)==7) {
            auto* rival=scriptActor(i);
            rival->x=cj.x; rival->y=cj.y+2; rival->z=cj.z;
            scriptHit(i,500,false,22);
            step(0,0,2);
            ++kills;
            assert(!rival->health && war.local.casualties==kills);
        }
        assert(kills==3 && war.active());
        step(0,0,200);
        assert(war.local.phase==scm::GangWar::Fighting);
        int foe=0;
        for (int h=2;h<Capacity+2;++h) if (waveMember(h)) foe=h;
        assert(foe && actorType(foe)==7);
        while (!pc_hud_step(&view)) {}
        capture("wave",true);
        scriptHit(foe,500,false,22);
        step(0,0,40);
        assert(war.local.wave==2 && war.local.phase==scm::GangWar::Provoked);
        pc_weapon_toggle();
        assert(!pc_weapon_yolo() && !war.active() && !vm.canStartGangWar());
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("YOLO live population, player damage, wave transition and Story reset OK");
        return;
    }
    if (getenv("PC_TEST_GANG")) {
        using namespace pc_ped;
        do result=pc_peds_step(&view); while (!result);
        step(0,0,150);
        auto& cj=player::g;
        int pair[2]{},n=0;
        for (int h=2;h<=Capacity+1;h++) if (actorType(h)==8) {
            assert(n<2);
            pair[n++]=h;
        }
        assert(n==2 && cj.health==100);
        auto& a=*const_cast<State*>(lookup(pair[0]));
        auto& b=*const_cast<State*>(lookup(pair[1]));
        assert(a.model>=105 && a.model<=107 && b.model>=105 && b.model<=107 && a.model!=b.model);
        a.x=cj.x; a.y=cj.y+1; a.z=cj.z;
        b.x=cj.x+1; b.y=cj.y; b.z=cj.z;
        strike(0,18);
        step(0,0,3);
        assert(a.health==82 && b.health==100 && b.motion!=Counter);
        for (int i=0;i<500 && cj.health==100;i++) step(0,0,1);
        assert(cj.health<100);
        auto& vm=pc_scm::runtime();
        uint8_t code[128]={0x9f,8,scm::PARAM_INT8,uint8_t(pair[1]),scm::PARAM_GLOBAL_VAR,100,0,0x4e,0};
        assert(vm.openBuffer(code,sizeof code,128));
        int id=vm.startThread(0,0,"PCGANG");
        assert(id>=0);
        vm.update(0);
        assert(!vm.thread(id)->faulted && vm.globalInt(100)==8);
        constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
        const auto h=uint8_t(pair[1]);
        const uint8_t health[]={
            0xaf,8,I,h,I,70,0x23,2,I,h,I,99,0x26,2,I,h,G,104,0,
            0xa9,2,I,h,I,1,0x51,8,I,h,I,90,I,1,0xa9,2,I,h,I,0,
            0x5f,3,I,h,I,30,0x51,8,I,h,I,10,I,1,0xdd,4,I,h,G,108,0,
            0x51,8,I,h,I,25,I,1,0x26,2,I,h,G,112,0,0x84,1,I,h,I,64,0x4e,0
        };
        memcpy(code,health,sizeof health);
        id=vm.startThread(0,0,"PCHEALTH");
        assert(id>=0);
        vm.update(0);
        assert(!vm.thread(id)->faulted && vm.thread(id)->condResult);
        assert(vm.globalInt(104)==70 && vm.globalInt(108)==20 && vm.globalInt(112)==65);
        assert(b.health==65 && !b.armour && a.health==82);
        // Re-populate the same streets after the VM changes GAN1 to Ballas.
        // The test VM has no PCDRIVE wallet thread.
        auto draw=view.draw_vehicle;
        view.draw_vehicle=nullptr;
        auto refill=[&](std::initializer_list<uint8_t> script) {
            assert(script.size()<=sizeof code);
            memcpy(code,script.begin(),script.size());
            int thread=vm.startThread(0,0,"PCTURF");
            assert(thread>=0);
            vm.update(0);
            assert(!vm.thread(thread)->faulted && !vm.thread(thread)->active);
            float x=cj.x;
            cj.x=4000;
            tick(view.low_end);
            cj.x=x;
            for (int i=0;i<160;i++) tick(view.low_end);
        };
        refill({0x6c,7,9,'G','A','N','1',0,0,0,0,I,1,I,0,
                0x6c,7,9,'G','A','N','1',0,0,0,0,I,0,I,40,
                0x37,2,I,0,I,29,I,29,I,29,0x83,9,I,1,0x4e,0});
        // A single group can legitimately be entirely unarmed.
        assert(vm.rules().gangGear[0].custom);
        int armed=0,total=0;
        for (int wave=0;wave<4;wave++) {
            if (wave) refill({0x4e,0});
            for (int h=2;h<=Capacity+1;h++) if (auto* actor=lookup(h)) {
                assert(actorType(h)==7);
                ++total;
                if (actor->weapons.selected) {
                    assert(actor->weapons.selected==29 && actor->weapons.ammo(29)==30);
                    ++armed;
                }
            }
        }
        fprintf(stderr,"Gang weapons: %d MP5s across %d actors\n",armed,total);
        assert(armed>0 && armed<total);
        // Put both gangs on the same street. Disable default hostilities
        // before the spawn pass so the test controls the first shot.
        refill({0x6c,7,9,'G','A','N','1',0,0,0,0,I,1,I,40,
                0x47,7,I,4,I,7,I,8,0x47,7,I,4,I,8,I,7,0x4e,0});
        auto run=[&](std::initializer_list<uint8_t> bytes) {
            assert(bytes.size()+2<=sizeof code);
            memcpy(code,bytes.begin(),bytes.size());
            code[bytes.size()]=0x4e; code[bytes.size()+1]=0;
            int thread=vm.startThread(0,0,"PCENEMY");
            assert(thread>=0);
            vm.update(0);
            assert(!vm.thread(thread)->faulted && !vm.thread(thread)->active);
            return vm.thread(thread)->condResult;
        };
        uint8_t shooter=0,victim=0;
        for (int slot=2;slot<=Capacity+1;++slot) {
            if (actorType(slot)==7) shooter=slot;
            if (actorType(slot)==8) victim=slot;
        }
        assert(shooter && victim);
        auto& balla=*scriptActor(shooter);
        auto& grove=*scriptActor(victim);
        auto place=[&]() {
            balla.x=cj.x-2; balla.y=cj.y-3; balla.z=cj.z;
            grove.x=cj.x+2; grove.y=cj.y-3; grove.z=cj.z;
        };
        place();
        balla.weapons.give(22,3);
        grove.armour=10;
        auto scanFor=[&](int frames) {
            for (int k=0;k<frames;k++) { place(); tick(view.low_end); }
        };
        assert(run({0x46,7,I,4,I,7,I,8,0xe8,7,I,4,I,7,I,8}));
        run({0x7b,7,I,shooter,I,4,I,8});
        scanFor(30);
        assert(!balla.aiming && !balla.fired);
        run({0x7a,7,I,shooter,I,4,I,8});
        scanFor(30);
        assert(balla.aiming && !balla.fired);
        run({0x7c,7,I,shooter,I,4});
        scanFor(1);
        assert(!balla.aiming && !balla.fired);
        const int stars=cj.wantedLevel,hp=cj.health;
        run({0xe2,5,I,shooter,I,victim});
        for (int i=0;i<40 && !balla.fired;i++) scanFor(1);
        assert(balla.fired && grove.health==85 && !grove.armour);
        assert(cj.wantedLevel==stars && cj.health==hp);
        assert(run({0x1a,5,I,victim,I,shooter}));
        assert(!run({0x1a,5,I,victim,I,1}));
        assert(run({0x1d,3,I,victim,I,22}));
        assert(!run({0x67,4,I,victim,0x1d,3,I,victim,I,22}));
        refill({0xea,8,I,0,0x4e,0});
        for (int h=2;h<(view.low_end ? 9 : 10);h++) assert(actorType(h)==4 || actorType(h)==5);
        // CGangWars through the live PC host and SCM command stream.
        refill({0xea,8,I,1,0x79,8,I,1,0xa3,8,I,1,
                0x6c,7,9,'G','A','N','1',0,0,0,0,I,1,I,0,
                0x6c,7,9,'G','A','N','1',0,0,0,0,I,0,I,40,0x4e,0});
        auto* turf=pc_pop::scriptZone("GAN1");
        assert(turf && !turf->grove() && vm.canStartGangWar() && vm.rules().missionGangWars);
        const auto& war=vm.rules().war;
        run({0x0c,9,9,'G','A','N','1',0,0,0,0,0xb3,8,9,'B','A','D',0,0,0,0,0});
        assert(war.count==1 && !vm.gangCasualty(0,cj.x,cj.y,cj.z));
        run({0x0d,9,0xb3,8,9,'G','A','N','1',0,0,0,0,0xac,8,I,1});
        assert(!war.count && war.training);
        auto provoke=[&]() {
            int kills=0;
            for (int i=2;i<Capacity+2 && kills<3;++i) if (actorType(i)==7 && lookup(i)->health) {
                auto* rival=scriptActor(i);
                rival->x=cj.x; rival->y=cj.y+2; rival->z=cj.z;
                scriptHit(i,500,false,22);
                ++kills;
                assert(!rival->health && war.local.casualties==kills);
            }
            assert(kills==3 && run({0x7a,8}) && !run({3,10}));
        };
        auto win=[&]() {
            for (int wave=1;wave<=3;++wave) {
                vm.update(3000);
                for (int j=1;j<wave;++j) vm.update(500);
                assert(run({3,10}) && war.local.wave==wave);
                int killed=0;
                for (int i=2;i<Capacity+2;++i) if (waveMember(i)) {
                    assert(actorType(i)==7);
                    scriptHit(i,500,false,22);
                    ++killed;
                }
                fprintf(stderr,"Gang wave %d, killed %d, defeated %d\n",wave,killed,war.local.defeated);
                assert(killed==wave && war.local.defeated==wave);
                vm.update(500);
                assert(!run({3,10}));
            }
            assert(!run({0x7a,8}));
        };
        provoke();
        assert(!war.visible());
        win();
        assert(!turf->grove() && !turf->capturedFrom);
        refill({0xac,8,I,0,0x0d,9,0x4e,0});
        provoke();
        assert(war.visible());
        win();
        assert(turf->grove() && turf->capturedFrom==1);
        assert(!strcmp(pc_scm::hudNotice(),"Territory gained"));
        vm.update(179999);
        assert(!war.active());
        vm.update(1);
        assert(war.local.defending && run({0x7a,8}));
        vm.update(5000);
        win();
        assert(turf->grove() && turf->capturedFrom==1);
        assert(!strcmp(pc_scm::hudNotice(),"Territory defended"));
        vm.update(180000);
        assert(war.local.defending && run({0x7a,8}));
        float savedX=cj.x;
        cj.x+=110;
        vm.update(5000);
        cj.x=savedX;
        assert(!war.active() && !turf->grove() && !turf->capturedFrom && turf->gang[0]==25);
        // Vagos provoke independently. A change of training zone aborts
        // an active fight without awarding the district.
        run({0x6c,7,9,'G','A','N','1',0,0,0,0,I,0,I,0,
             0x6c,7,9,'G','A','N','1',0,0,0,0,I,2,I,25});
        for (int j=0;j<3;++j) assert(vm.gangCasualty(2,cj.x,cj.y,cj.z));
        assert(war.local.gang==2 && war.active());
        run({0xb3,8,9,'B','A','D',0,0,0,0,0});
        assert(!war.active() && !turf->grove());
        run({0x79,8,I,0,0xa3,8,I,0});
        assert(!vm.canStartGangWar() && !vm.rules().missionGangWars);
        puts("SCM turf restrictions, training, three waves, capture, defence and loss OK");
        view.draw_vehicle=draw;
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("SCM gang gear, territory, relationships, rival combat and attacker attribution OK");
        return;
    }
    if (getenv("PC_TEST_PEDS")) {
        using namespace pc_ped;
        do result=pc_peds_step(&view); while (!result);
        assert(view.draw_peds && !lookup(1) && !lookup(Capacity+2));
        step(0,0,1);
        const auto& cj=player::g;
        view.x=cj.x+3; view.y=cj.y; view.z=cj.z+1.15f;
        view.yaw=-1.5707963f; view.pitch=.02f;
        capture("shoulder");
        view.x=cj.x-3; view.yaw=1.5707963f;
        capture("shoulder-left");
        auto* a=lookup(2);
        auto* b=lookup(3);
        assert(a && b && a->motion==Chat && b->motion==Chat && a->model!=b->model);
        float x=a->x,y=a->y;
        view.x=(a->x+b->x)*.5f+4*cosf(a->heading);
        view.y=(a->y+b->y)*.5f+4*sinf(a->heading);
        view.z=a->z+1.4f;
        view.yaw=atan2f((a->x+b->x)*.5f-view.x,(a->y+b->y)*.5f-view.y);
        view.pitch=.1f;
        capture("chat");
        step(0,0,200);
        assert(a->motion==Idle && b->motion==Chat);
        int count=0;
        for (int h=2;h<=Capacity+1;h++) if (auto* p=lookup(h)) {
            for (int k=2;k<h;k++) if (auto* q=lookup(k)) assert(q->model!=p->model);
            assert(isfinite(p->x+p->y+p->z) && p->z>8 && p->z<20);
            ++count;
        }
        fprintf(stderr,"Population %d, pair %d %d\n",count,a->model,b->model);
        assert(count==(view.low_end ? 7 : 8));
        auto* zone=pc_pop::scriptZone("GAN1");
        assert(zone && zone->popType==7);
        zone->popType=2; // Raise the cap to exercise all civilian slots.
        step(0,0,190);
        assert(a->motion==Walk && hypotf(a->x-x,a->y-y)>.5f);
        int full=0;
        for (int h=2;h<=Capacity+1;h++) if (auto* p=lookup(h)) {
            for (int k=2;k<h;k++) if (auto* q=lookup(k)) assert(q->model!=p->model);
            ++full;
        }
        assert(full==(view.low_end ? 7 : Capacity));
        auto& vehicle=pc_car::cars[0];
        vehicle.x=a->x; vehicle.y=a->y-6; vehicle.z=a->z+.7f;
        vehicle.heading=0; vehicle.speed=8;
        step(0,0,1);
        assert(a->motion==Run);
        pc_peds_close(&view);
        assert(!lookup(2));
        pc_vehicle_close(&view);
        puts("Civilian models, conversation, walking and traffic reaction OK");
        return;
    }
    if (getenv("PC_TEST_TRAFFIC")) {
        using namespace pc_car;
        // The distance rejection must retain the corners of a rotated car.
        {
            const Car saved=cars[0];
            Car& probe=cars[0];
            probe.exists=true;
            probe.occupied=probe.noCollision=false;
            probe.x=probe.y=0;
            probe.z=5000; // Isolate the probe from traffic.
            for (int i=0;i<16;++i) {
                probe.heading=i*.39269908f;
                const float si=sinf(probe.heading),co=cosf(probe.heading);
                for (int sign=-1;sign<=1;sign+=2) {
                    float x=sign*1.359f*co-3.098f*si,y=sign*1.359f*si+3.098f*co;
                    separate(x,y,probe.z);
                    assert(fabsf(x*co+y*si-sign*1.36f)<.00001f);
                    assert(fabsf(y*co-x*si-3.098f)<.00001f);
                    const float outsideX=x+sign*.02f*co,outsideY=y+sign*.02f*si;
                    x=outsideX;
                    y=outsideY;
                    separate(x,y,probe.z);
                    assert(x==outsideX && y==outsideY);
                }
            }
            probe=saved;
        }
        assert(!pc_vehicle_by_handle(-1).handle && !pc_vehicle_by_handle(Capacity+1).handle);
        step(0,0,180);
        pc_vehicle_status before[Capacity]{};
        int count=0,moving=0,other=-1;
        for (int i=1;i<Capacity;i++) {
            before[i]=pc_vehicle_by_handle(i+1);
            if (!before[i].handle) continue;
            ++count;
            assert(before[i].handle==i+1 && cars[i].traffic && !overlaps(cars[i],cars[i]));
            if (before[i].model!=Greenwood) other=i;
        }
        step(0,0,60);
        for (int i=1;i<Capacity;i++) {
            auto b=pc_vehicle_by_handle(i+1);
            if (b.handle && before[i].handle && hypotf(b.x-before[i].x,b.y-before[i].y)>1) ++moving;
        }
        int unique=0;
        for (int i=1;i<Capacity;++i) if (before[i].handle) {
            int id=before[i].model;
            assert(id>0 && id!=pc_police::Vehicle && !pc_scm::rules().traffic.blocked(id));
            bool first=true;
            for (int k=1;k<i;++k) if (before[k].handle && before[k].model==id) first=false;
            if (first) ++unique;
            fprintf(stderr," %d",id);
        }
        fprintf(stderr," (%d distinct)\n",unique);
        assert(unique>3);
        fprintf(stderr,"Traffic %d moving %d other %d\n",count,moving,other);
        assert(count==(view.low_end ? 5 : 8) && moving>=2 && other>0);
        const auto& target=cars[other];
        view.x=target.x-6*sinf(target.heading)+2*cosf(target.heading);
        view.y=target.y+6*cosf(target.heading)+2*sinf(target.heading);
        view.z=target.z+1.3f;
        view.yaw=atan2f(target.x-view.x,target.y-view.y);
        view.pitch=.19f;
        capture("traffic");
        view.yaw=0;
        // Isolate door access from random routes by stopping a second model
        // at the same tested curb, with the first car parked farther west.
        cars[0].x-=12;
        auto& npc=cars[other];
        npc.x=car.x; npc.y=car.y; npc.z=car.z; npc.heading=1.5707963f;
        npc.speed=0;
        do result=pc_peds_step(&view); while (!result);
        for (int i=1;i<Capacity;i++) if (cars[i].traffic) {
            assert(cars[i].driverSkin>=0);
            for (int k=1;k<i;k++) if (cars[k].traffic) assert(cars[k].driverSkin!=cars[i].driverSkin);
        }
        // Civilian slots are shuffled on every load. Gang drivers always resist.
        if (getenv("PC_TEST_RECLAIM")) npc.driverSkin=pc_ped::Civilians;
        const int owner=npc.driverSkin;
        bool opposite=getenv("PC_TEST_OPPOSITE")!=nullptr;
        pc_walk_resume(car.x,car.y+(opposite ? 1.9f : -1.9f),player::g.z);
        assert(pc_vehicle_near());
        step(SA_INPUT_INTERACT,SA_INPUT_INTERACT,1);
        assert(npc.stage==Stage::Approach && npc.traffic);
        for (int i=0;i<300 && npc.stage==Stage::Approach;i++) {
            step(0,0,1);
            assert(fabsf(player::g.x-npc.x)>2.65f || fabsf(player::g.y-npc.y)>1.25f);
        }
        assert(npc.stage==Stage::Open && npc.side==-1);
        step(SA_INPUT_UP,SA_INPUT_INTERACT,40);
        assert(!npc.occupied && npc.traffic && npc.entryDoor()>.5f && !npc.speed);
        capture("open");
        step(0,0,65);
        assert(!npc.traffic && !npc.occupied && npc.stage==Stage::Pull);
        bool pulled=false;
        for (int h=2;h<=pc_ped::Capacity+1;h++) {
            auto* p=pc_ped::lookup(h);
            if (p && p->motion==pc_ped::Pulled) pulled=true;
        }
        assert(pulled);
        capture("pull");
        step(0,0,120);
        capture("boarding");
        finish(true);
        bool recovered=false;
        for (int h=2;h<=pc_ped::Capacity+1;h++) {
            auto* p=pc_ped::lookup(h);
            if (p && p->motion==pc_ped::Rise) recovered=true;
        }
        assert(recovered);
        auto taken=pc_vehicle_state();
        assert(taken.occupied_handle==other+1 && taken.handle==other+1 && !npc.traffic);
        assert(taken.model==before[other].model && pc_vehicle_by_handle(1).model==492);
        if (getenv("PC_TEST_RECLAIM")) {
            for(int n=0;n<800 && !npc.traffic;n++) step(0,0,1);
            assert(npc.traffic && npc.driverSkin==owner && !npc.occupied);
            pc_peds_close(&view);
            pc_vehicle_close(&view);
            puts("Traffic driver reclaimed car OK");
            return;
        }
        step(SA_INPUT_UP,0,150);
        assert(npc.x<car.x-2 && npc.x>cars[0].x+4 && !overlaps(npc,npc));
        // Isolate two loaded slots from any duplicates or collision debris.
        for (int n=0;n<150;++n) stepDebris();
        int retired=0,kept=0;
        for (int id=400;id<=611;++id) if (trafficModelType(id)>=0 && id!=taken.model) {
            if (!retired) retired=id;
            else { kept=id; break; }
        }
        assert(retired && kept);
        for (auto& c:cars) if (!c.occupied) c={};
        cars[0].exists=true;
        cars[0].type=trafficModelType(kept);
        cars[1].exists=true;
        cars[1].type=trafficModelType(retired);
        streamTraffic(view.world,view.low_end);
        detachPart(cars[1],1);
        cars[1]={};
        streamTraffic(view.world,view.low_end);
        assert(trafficModelType(retired)>=0);
        for (int n=0;n<150;++n) stepDebris();
        for (int n=0;n<100;++n) streamTraffic(view.world,view.low_end);
        assert(trafficModelType(retired)<0 && trafficModelType(kept)==cars[0].type);
        assert(pc_vehicle_state().model==taken.model);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        assert(!pc_vehicle_by_handle(other+1).handle);
        puts("Traffic routes, handles, takeover and vehicle contact OK");
        return;
    }
    step(SA_INPUT_INTERACT,SA_INPUT_INTERACT,1);
    assert(!pc_vehicle_state().occupied_handle);
    step(SA_INPUT_UP,SA_INPUT_UP,58);
    assert(pc_vehicle_near());
    step(SA_INPUT_INTERACT,SA_INPUT_INTERACT,1);
    finish(true);
    assert(pc_vehicle_state().occupied_handle==car.handle);
    view.yaw=0;
    view.x=car.x; view.y=car.y-5; view.z=car.z+1; view.pitch=.15f;
    capture("seat");
    step(SA_INPUT_UP,SA_INPUT_UP,100);
    auto moving=pc_vehicle_state();
    fprintf(stderr,"SCM moving %.2f %.2f %.2f m/s\n",moving.x,moving.y,moving.speed);
    assert(moving.x<car.x-3 && moving.speed>3);
    capture("drive");
    if (getenv("PC_TEST_ROUTE")) {
        // Compare at 145 m. Faster cars can reach cross traffic past the test segment.
        int topGear=0;
        for (int i=0;i<480 && pc_car::current().x>=car.x-145;i++) {
            step(SA_INPUT_UP,0,1);
            const int gear=pc_car::current().gear;
            if (gear>topGear) topGear=gear;
        }
        assert(topGear==4 && pc_car::current().health==1000);
        auto route=pc_vehicle_state();
        fprintf(stderr,"Route %.2f %.2f %.2f speed %.2f\n",route.x,route.y,route.z,route.speed);
        assert(route.x<car.x-145 && route.speed>24 && route.z>10 && route.z<20);
        capture("route");
        pc_vehicle_close(&view);
        return;
    }
    // Keep driving here. Interact at speed starts the separately tested rollout.
    assert(pc_vehicle_state().occupied_handle==car.handle);
    step(SA_INPUT_RIGHT,SA_INPUT_RIGHT,20);
    assert(pc_vehicle_state().heading<85);
    const auto braking=pc_vehicle_state();
    int brakeTicks=0;
    while (pc_car::magnitude(pc_car::current())>0 && brakeTicks<90) {
        step(SA_INPUT_JUMP,brakeTicks ? 0 : SA_INPUT_JUMP,1);
        ++brakeTicks;
    }
    auto stopped=pc_vehicle_state();
    float distance=hypotf(braking.x-stopped.x,braking.y-stopped.y);
    fprintf(stderr,"Handbrake stop from %.2f m/s in %d ticks over %.2f m\n",braking.speed,brakeTicks,distance);
    assert(brakeTicks<90 && distance>4 && distance<12);
    // The body may still be settling on the springs after the tyres stop.
    assert(pc_car::magnitude(pc_car::current())==0);
    assert(fabsf(stopped.speed-fabsf(stopped.velocity[2]))<.001f);
    step(SA_INPUT_JUMP,0,90);
    assert(pc_vehicle_state().speed<.02f);
    step(SA_INPUT_DOWN,SA_INPUT_DOWN,50);
    assert(pc_vehicle_state().x>stopped.x+.5f);
    step(SA_INPUT_JUMP,SA_INPUT_JUMP,60);
    step(SA_INPUT_INTERACT,SA_INPUT_INTERACT,1);
    step(0,0,38);
    capture("leaving");
    finish(false);
    assert(!pc_vehicle_state().occupied_handle && view.draw_actor && pc_vehicle_near());
    step(0,0,18);
    capture("exit");
    auto& c=pc_car::current();
    pc_walk_resume(c.x+1.8f*cosf(c.heading),c.y+1.8f*sinf(c.heading),player::g.z);
    step(SA_INPUT_INTERACT,SA_INPUT_INTERACT,1);
    assert(c.side==1);
    finish(true);
    assert(pc_vehicle_state().occupied_handle==car.handle);
    pc_vehicle_close(&view);
    puts("SCM spawn, entry, steering, braking, reverse, exit and re-entry OK");
}

int main(int argc,char** argv) {
    const char* root=argc>1 ? argv[1] : "game";
    if (argc>2) prefix=argv[2];
    if (!pc_world_open(&view,root)) return 1;
    const char* preset=getenv("PC_TEST_LOWEND");
    if (preset) {
        pc_world_set_low_end(&view,1);
        assert(view.packed==(!strcmp(preset,"packed")));
    }
    pc_files_set_root(root);
    pc_game_load_text();
    pc_anim_set_root(root);
    pc_environment_init(view.x,view.y);
    if (SDL_Init(SDL_INIT_VIDEO)) return 2;
    if (getenv("PC_TEST_800")) { captureWidth=800; captureHeight=600; }
    auto* window=SDL_CreateWindow("Walk",0,0,captureWidth,captureHeight,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    auto context=window ? SDL_GL_CreateContext(window) : nullptr;
    if (!context) return 3;
    if (getenv("PC_TEST_FRONTEND")) frontendTest(root);
    if (getenv("PC_TEST_MAIN")) {
        pc_front_open(root);
        auto ok=[] { return pc_front_frame(FRONT_OK,.1f,640,360); };
        assert(ok()==FRONT_WAIT && ok()==FRONT_WAIT && ok()==FRONT_WAIT);
        assert(ok()==FRONT_GAME);
        pc_front_close();
    }
    if (const char* dir=getenv("PC_TEST_CAMPAIGN_LOAD")) {
        checkpoints::directory(dir);
        assert(checkpoints::load(1));
    }
    if (const char* dir=getenv("PC_TEST_RESTORE")) {
        pc_front_open(root);
        char scratch[900];
        int length=snprintf(scratch,sizeof scratch,"%s/checkpoints",dir);
        if (length<=0 || size_t(length)>=sizeof scratch) abort();
        checkpoints::directory(scratch);
        auto key=[](unsigned k) { return pc_front_frame(k,.1f,640,360); };
        assert(key(FRONT_OK)==FRONT_WAIT && key(FRONT_OK)==FRONT_WAIT);
        assert(key(FRONT_DOWN)==FRONT_WAIT && key(FRONT_DOWN)==FRONT_WAIT);
        assert(key(FRONT_OK)==FRONT_WAIT);
        assert(key(FRONT_DOWN)==FRONT_WAIT);
        readFrame("load-slots");
        assert(key(FRONT_OK)==FRONT_GAME);
        pc_front_close();
    }
    int status;
    if (getenv("PC_TEST_CRATE")) {
        for (size_t i=0;i<view.world.instance_count;i++) {
            auto& in=view.world.instances[i];
            if (in.area || in.model!=1224) continue;
            testBox=&in;
            break;
        }
        assert(testBox);
        double* t=testBox->transform;
        t[0]=2488; t[1]=-1659.5; t[2]=12.95;
        t[3]=t[4]=t[5]=0; t[6]=1;
    }
    do status=pc_collision_step(&view.world); while (!status);
    assert(status==1);
    do status=pc_actor_step(); while (!status);
    assert(status==1);
    do status=pc_walk_spawn(&view); while (!status);
    assert(status==1);
    if (getenv("PC_TEST_DRIVE") || getenv("PC_TEST_MELEE") || getenv("PC_TEST_HUD")) {
        if (getenv("PC_TEST_HUD")) hudTest();
        else driveTest();
        pc_actor_close();
        pc_collision_close();
        pc_world_close(&view);
        SDL_GL_DeleteContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    }
    const auto& p=player::g;
    const float ground=p.z;
    assert(ground>12 && ground<13 && col::stats().nearCount);
    if (getenv("PC_TEST_MOVEMENT")) {
        const float x=p.x,y=p.y;
        for (int hz:{20,30,60}) {
            for (int gait=0;gait<4;gait++) {
                pc_walk_resume(x,y,ground);
                pc_actions keys{};
                keys.walk=gait==0;
                keys.sprint=gait==2;
                keys.world_y=keys.walk ? .5f : 1;
                for (int i=0;i<hz;i++) {
                    keys.duck=gait==3 && i==0;
                    pc_walk_move(&view,&keys,0,0,1.f/hz);
                }
                constexpr float metres[]={1.3f,4.5f,7.4f,3.406f};
                fprintf(stderr,"Linux %d Hz gait %d distance %.3f\n",hz,gait,p.y-y);
                assert(fabsf(p.y-y-metres[gait])<.02f);
            }
            pc_walk_resume(x,y,ground);
            pc_actions keys{};
            keys.jump=true;
            float peak=0,landed=0;
            for (int i=1;i<=hz;i++) {
                pc_walk_move(&view,&keys,0,0,1.f/hz);
                keys.jump=false;
                peak=fmaxf(peak,p.z-ground);
                if (!landed && peak>.5f && !player::inAir()) landed=float(i)/hz;
            }
            fprintf(stderr,"Linux %d Hz peak %.3f landing %.3f\n",hz,peak,landed);
            assert(fabsf(peak-.92f)<.03f && landed>=.8f && landed<=.86f);
        }
        pc_walk_resume(x,y,ground);
    }
    capture("idle");
    unsigned packed=0;
    for (const auto& slot:view.cache) packed+=slot.packed!=nullptr;
    fprintf(stderr,"Packed meshes at spawn: %u\n",packed);
    assert((packed>0)==bool(view.packed));
    pc_actions input{};
    auto steps=[&](int n) { while (n--) pc_walk_move(&view,&input,0,0,1.f/60); };
    pc_actions_update(SA_INPUT_RIGHT|SA_INPUT_SECONDARY,SA_INPUT_RIGHT,0,1.f/60,&input);
    assert(input.sprint && input.world_x>.99f);
    pc_actions_update(0,0,0,1.f/60,&input);
    assert(!input.world_x && !input.world_y);
    for (int i=0;i<60;++i) {
        pc_actions_update(SA_INPUT_UP, i ? 0 : SA_INPUT_UP, -view.yaw, 1.f/60, &input);
        if (!i) assert(input.world_y>.99f);
        steps(1);
    }
    fprintf(stderr,"running %.2f %.2f %.2f\n",p.x,p.y,p.z);
    assert(p.y>-1663);
    capture("run");
    pc_actions_update(SA_INPUT_UP | SA_INPUT_JUMP,SA_INPUT_JUMP,-view.yaw,1.f/60,&input);
    assert(input.jump);
    steps(1);
    input.jump=0;
    assert(pc_actor_motion()==PC_LAUNCH && !player::inAir());
    steps(28);
    assert(p.z>ground+.6f);
    capture("jump");
    input.world_y=0;
    steps(60);
    assert(fabsf(p.z-ground)<.25f);
    player::g.z+=3.f;
    steps(15);
    assert(p.z>ground+1 && p.z<ground+2.9f);
    steps(75);
    assert(fabsf(p.z-ground)<.25f);
    capture("land");
    input.world_y=1;
    input.sprint=1;
    steps(220);
    assert(p.y>-1645 && p.y<-1640 && p.speed<.1f);
    const float stop=p.y;
    steps(80);
    assert(fabsf(stop-p.y)<.02f);
    input={};
    view.yaw=3.14159265f;
    steps(1);
    fprintf(stderr,"chase camera %.2f %.2f %.2f\n",view.x,view.y,view.z);
    assert(!view.draw_actor && fabsf(view.y-p.y)<.65f);
    capture("wall");
    if (getenv("PC_TEST_CLIMB")) {
        // Real COL surfaces near Grove Street, sampled at 60 Hz.
        auto climb=[&](float x,float y,float z,float angle,float landing,int expected,const char* shot) {
            pc_walk_resume(x,y,z);
            for (int i=0;i<100;i++) {
                col::update(x,y,z);
                if (!col::nearPending()) break;
            }
            player::g.heading=angle;
            view.yaw=1.f-angle;
            input={};
            input.jump=1;
            bool seen=false;
            player::Grip grip[2]{};
            int frames=0;
            do {
                float prev=p.z;
                steps(1);
                input.jump=0;
                assert(fabsf(p.z-prev)<.10f);
                if (!seen && pc_actor_motion()==expected) seen=true;
                ++frames;
                for (int side=0;side<2;side++) {
                    player::Grip hand{};
                    const float weight=player::climbGrip(side,hand);
                    if (frames==15) {
                        assert(weight==1);
                        grip[side]=hand;
                    }
                    if (frames>15 && weight>0)
                        assert(hand.x==grip[side].x && hand.y==grip[side].y && hand.z==grip[side].z);
                    if (!player::isClimbing()) assert(weight==0);
                }
                if (frames==15) capture(expected==PC_VAULT ? "vault-grab" : expected==PC_PULL_UP ? "pull-grab" : "climb-grab");
                if (frames==27) capture(shot);
                assert(frames<170);
            } while (player::isClimbing());
            fprintf(stderr,"%s: %d frames, z %.3f, motion %d\n",shot,frames,p.z,pc_actor_motion());
            assert(seen);
            if (expected==PC_VAULT) steps(45);
            else assert(pc_actor_motion()==PC_CLIMB_FINISH);
            assert(fabsf(p.z-landing)<.1f);
        };
        climb(2501.445f,-1651.25f,12.552f,5.497787f,13.279f,PC_STAND_UP,"climb");
        climb(2504.6484f,-1646.25f,12.6015f,.78539816f,14.2134f,PC_PULL_UP,"pull");
        climb(2501.1484f,-1650.75f,12.5665f,5.497787f,12.5858f,PC_VAULT,"vault");
        puts("Low ledge, pull-up and vault OK");
        return 0;
    }
    view.yaw=0;
    steps(1);
    assert(view.draw_actor && p.y-view.y>2);
    pc_actions_update(SA_INPUT_UP|SA_INPUT_WALK,0,0,1.f/60,&input);
    assert(input.walk);
    puts("Spawn, movement, jump, landing, wall and chase camera OK");
    float level;
    for (size_t i=0;i<view.world.instance_count;i++) assert(unsigned(view.world.instances[i].area)<=255);
    assert(water::available() && !water::levelAt(p.x,p.y,level));
    assert(water::levelAt(780,-2220,level) && level==0);
    input={};
    steps(35);
    const float safeX=p.x,safeY=p.y,safeZ=p.z;
    player::g.z=-110;
    steps(30);
    assert(fabsf(p.z-safeZ)<.1f && fabsf(p.x-safeX)<.1f && fabsf(p.y-safeY)<.1f);
    player::g.x=780; player::g.y=-2220; player::g.z=3;
    col::resetScene();
    steps(130);
    assert(player::isSwimming() && fabsf(p.z+1.25f)<.01f && view.z>0);
    capture("tread");
    input.attack=1;
    steps(1);
    input.attack=0;
    steps(75);
    assert(player::isDiving() && player::swimState()==4 && p.z<-1.6f && p.breath<95);
    input.world_y=1;
    steps(8);
    assert(pc_actor_motion()==PC_UNDER);
    capture("under");
    input={};
    player::g.breath=.01f;
    float hp=p.health;
    steps(12);
    assert(p.health<hp);
    input.attack=1;
    steps(1);
    input.attack=0;
    steps(120);
    assert(!player::isDiving() && player::isSwimming() && p.breath>0);
    player::g.breath=p.maxBreath;
    player::g.y=-2220;
    input.world_y=1;
    steps(60);
    assert(p.speed>2.7f && p.speed<2.9f);
    capture("breast");
    input.sprint=1;
    steps(60);
    fprintf(stderr,"Crawl %.2f %.2f %.2f speed %.2f swim %d\n",p.x,p.y,p.z,p.speed,player::isSwimming());
    assert(p.speed>4.7f && p.speed<4.9f);
    capture("crawl");
    // The 350 m crossing includes rest periods at breaststroke speed.
    // Allow 400 m at 2.8 m/s, and check that stamina really limits crawl.
    bool rested=false;
    for (int i=0;i<8600 && p.z<.3f;i++) {
        const float before=p.sprint;
        steps(1);
        if (pc_actor_motion()==PC_BREAST && before<90 && p.sprint>before) {
            const float maximum=150.f+.9f*p.fitness.stamina;
            assert(p.sprint-before<=12.5f/maximum+.001f);
            rested=true;
        }
    }
    assert(rested);
    fprintf(stderr,"Beach %.2f %.2f %.2f speed %.2f\n",p.x,p.y,p.z,p.speed);
    assert(!player::isSwimming() && p.z>=.3f && p.x>775 && p.x<785);
    capture("beach");
    input={};
    steps(60);
    const float beachY=p.y;
    player::g.x=3210;
    steps(30);
    assert(!player::isSwimming() && fabsf(p.y-beachY)<.1f && fabsf(p.x-780)<1);
    puts("Swimming, shore exit and safe recovery OK");
    pc_actor_close();
    pc_collision_close();
    pc_world_close(&view);
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
