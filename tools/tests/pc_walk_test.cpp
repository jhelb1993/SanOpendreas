extern "C" {
#include "platform/pc/gameplay.h"
#include "platform/pc/hud.h"
#include "platform/pc/assets/anim_source.h"
#include "platform/pc/game_state_bridge.h"
#include "platform/pc/platform/files.h"
}
#include "engine/input_bits.h"
#include "platform/pc/car.h"
#include "platform/pc/tyre_effects.h"
#include "game/skidmarks.h"
#include "audio/aebankloader.h"
#include "audio/audioengine.h"
#include "audio/aesoundmanager.h"
#include "platform/pc/audio.h"
#include "platform/pc/radar.h"
#include "platform/pc/scm.h"
#include "game/scm_vm.h"
#include "game/weather.h"
#include <initializer_list>
#include "platform/pc/road_rules.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/police.h"
#include "platform/pc/population.h"
#include "game/collision.h"
#include "game/player.h"
#include "game/waterlevel.h"
#include <GL/gl.h>
#include <SDL.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pc_world_view view;
static const char* prefix;

extern "C" int pc_prop_pose(const ipl_instance*,float*);
static ipl_instance* testBox;

static void capture(const char* name,bool hud=false) {
    for (int i=0;i<36;++i) {
        pc_world_draw(&view,640,360);
        if (!view.mesh_reads) break;
    }
    if (hud) pc_hud_draw(&view,640,360,1.f/60);
    assert(glGetError()==GL_NO_ERROR);
    if (!prefix) return;
    static unsigned char image[360][640][3];
    glReadPixels(0,0,640,360,GL_RGB,GL_UNSIGNED_BYTE,image);
    char path[4096];
    snprintf(path,sizeof path,"%s-%s.ppm",prefix,name);
    FILE* file=fopen(path,"wb");
    assert(file);
    fprintf(file,"P6\n640 360\n255\n");
    for (int row=359;row>=0;--row) fwrite(image[row],1,sizeof image[row],file);
    fclose(file);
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
    pc_hud_close();
    puts("HUD loading, drawing and health changes OK");
}

static void roadTest() {
    using namespace pc_car;
    Junction light{};
    assert(light.limit(0,true,true,36,4)==0 && light.waiting);
    assert(light.limit(660,true,true,36,0)>8 && light.committed);
    assert(light.limit(0,true,true,25,5)>8);
    light={};
    assert(light.limit(490,false,true,144,6)<6 && light.waiting);
    assert(light.limit(490,false,true,49,6)>6);
    light={};
    assert(light.limit(0,true,false,36,5)>8);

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
    other={};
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
        for (int j=0;j<670;j++) trafficStep(view.low_end);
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
static void rulesTest() {
    using namespace pc_car;
    auto& vm=pc_scm::runtime();
    assert(weather::g.region==weather::findRegion(player::g.x,player::g.y));
    auto& p=player::g;
    uint8_t code[512]{};
    assert(vm.openBuffer(code,sizeof code,128));
    constexpr uint8_t I=scm::PARAM_INT8,S=scm::PARAM_INT16,G=scm::PARAM_GLOBAL_VAR,F=scm::PARAM_FLOAT;
    auto run=[&](std::initializer_list<uint8_t> commands) {
        assert(commands.size()+2<=sizeof code);
        memcpy(code,commands.begin(),commands.size());
        code[commands.size()]=0x4e;
        code[commands.size()+1]=0;
        int id=vm.startThread(0,0,"PCRULES");
        assert(id>=0);
        vm.update(0);
        assert(!vm.thread(id)->faulted && !vm.thread(id)->active);
        return vm.thread(id)->condResult;
    };
    if (getenv("PC_TEST_PARTS")) {
        auto& car=current();
        assert(car.exists && !car.damaged && !car.burst);
        view.x=car.x-5; view.y=car.y-5; view.z=car.z+1.8f;
        view.yaw=.78539816f; view.pitch=.23f;
        capture("intact");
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

static void driveTest() {
    int result;
    do result=pc_vehicle_step(&view); while (!result);
    assert(result==1);
    auto car=pc_vehicle_state();
    fprintf(stderr,"SCM car %d model %d at %.2f %.2f %.2f heading %.2f\n",
            car.handle,car.model,car.x,car.y,car.z,car.heading);
    assert(car.handle && car.model==492 && !car.occupied_handle && car.heading==90);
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
        fprintf(stderr,"Crate: x %.2f speed %.2f health %d\n",a.x,a.speed,a.health);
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
    if (getenv("PC_TEST_AUDIO")) {
        assert(audio::enabled() && aebank::available());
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
    if (getenv("PC_TEST_STEER")) {
        auto& vehicle=pc_car::current();
        const auto initial=vehicle;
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
            assert(!vehicle.steer && fabsf(vehicle.yawRate)<.001f);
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
    if (getenv("PC_TEST_POLICE")) {
        using namespace pc_police;
        auto& cop=patrols[0].cop;
        auto& unit=patrols[0].unit;
        do result=pc_peds_step(&view); while (!result);
        step(0,0,2);
        assert(ready && !unit && !cop.model);
        auto& p=player::g;
        float yaw=view.yaw;
        for (int i=0;i<8;i++) {
            view.yaw=i*.78539816f;
            assert(!offCamera(view.x+70*sinf(view.yaw),view.y+70*cosf(view.yaw),view.z,5));
            pc_car::Car candidate{};
            if (plan(candidate)) {
                assert(offCamera(candidate.x,candidate.y,candidate.z,5));
                assert(hypotf(candidate.x-p.x,candidate.y-p.y)>=60);
            }
        }
        view.yaw=yaw;
        for (int i=1;i<=10;i++) {
            pc_ped::scriptHit(2,1,false);
            step(0,0,1);
            assert(p.wantedLevel==(i>=10));
        }
        step(0,0,350);
        assert(!unit && !cop.model);
        step(0,0,10);
        assert(unit && cop.model==280);
        step(0,0,1); // Bind the trace after the SCM spawn pass.
        auto& cruiser=pc_car::cars[unit-1];
        assert(offCamera(cruiser.x,cruiser.y,cruiser.z,5));
        fprintf(stderr,"Patrol at %.2f %.2f, %.1f m away\n",cruiser.x,cruiser.y,hypotf(cruiser.x-p.x,cruiser.y-p.y));
        const auto* blip=onlyBlip(Radar::Car);
        assert(blip->handle==unit && blip->colour==2);
        float oldX=blip->x;
        step(0,0,30);
        assert(blip->x==cruiser.x && blip->y==cruiser.y && blip->x!=oldX);
        assert(cruiser.type==Cruiser && cruiser.mission==2 && cruiser.style==2 && cruiser.cruise>10);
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
        for (int i=1;i<=110;i++) {
            pc_ped::scriptHit(i<=90 ? 2 : 3,1,false);
            pc_car::updateScript(0);
            assert(p.wantedLevel==(i>=110 ? 3 : i>=36 ? 2 : i>=10 ? 1 : 0));
        }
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
        assert(patrols[1].cop.model && !patrols[2].cop.model);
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
            if (patrol.unit) {
                ++units;
                assert(pc_police::driver(patrol.unit)==patrol.actor());
            }
        }
        fprintf(stderr,"Three stars: %d officers, %d units, camera %.1f %.1f, player %.1f %.1f %.1f\n",officers,units,view.x,view.y,p.x,p.y,p.z);
        assert(officers==4 && units<=2);
        for (const auto& m:pc_radar::traces().slots)
            if (m.target==Radar::Char || m.target==Radar::Car) ++traces;
        assert(traces==4);
        pc_police::standDown();
        pc_car::updateScript(0);
        onlyBlip(Radar::Free);
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("Police dispatch, pursuit, arrest and restart OK");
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
        assert(cj.heading<0);
        pc_actions tap{};
        tap.attack=1;
        pc_play_move(&view,&tap,0,0,0,.001f);
        step(0,0,9);
        assert(a->health==100);
        step(0,0,1);
        assert(a->health==82 && a->motion==Hurt && b->health==100);
        assert(!cj.wantedLevel);
        capture("punch");
        scriptHit(2,1,true);
        step(0,0,18);
        fprintf(stderr,"Counter %d, range %.2f\n",a->motion,hypotf(cj.x-a->x,cj.y-a->y));
        assert(a->motion==Counter);
        step(0,0,10);
        assert(cj.health==92);
        // Retreat without throwing another punch. The opponent should
        // close the gap and land another blow on their own.
        const float startY=fixture.y;
        cj.y-=3;
        step(0,0,110);
        assert(fixture.y<startY-1 && cj.health<=84);
        cj.y+=3;
        fixture.y=cj.y+1;
        step(0,0,20);
        scriptHit(2,1,false);
        step(0,0,18);
        assert(a->motion==Run);
        fixture.x=cj.x+.9f; fixture.y=cj.y+.3f; fixture.z=cj.z;
        scriptHit(2,100,true);
        scriptHit(2,100,true); // Queued in the same VM pass.
        step(0,0,1);
        assert(!a->cash);
        assert(!cj.wantedLevel && !cj.money);
        scriptHit(2,100,true); // A corpse cannot pay twice.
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
        assert(b->health==82);
        step(SA_INPUT_PRIMARY,0,25);
        // Hold the target in reach for contact two, then move it out
        // during the windup of the third punch.
        second.x=cj.x; second.y=cj.y+1; second.z=cj.z;
        step(SA_INPUT_PRIMARY,0,1);
        assert(b->health==58);
        step(SA_INPUT_PRIMARY,0,37);
        second.y=cj.y+3;
        step(SA_INPUT_PRIMARY,0,1);
        assert(b->health==58);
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
        assert(cj.wantedLevel==1); // Five knockouts give 125 points, not five stars.
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        fprintf(stderr,"Cash collection, expiry and wanted level OK\n");
        fprintf(stderr,"Melee timing, damage, counter, flee and knockout OK\n");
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
        assert(a.health==82 && b.health==100 && b.motion==Counter);
        step(0,0,12);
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
                0x83,9,I,1,0x4e,0});
        for (int h=2;h<(view.low_end ? 9 : 10);h++) assert(actorType(h)==7);
        refill({0xea,8,I,0,0x4e,0});
        for (int h=2;h<(view.low_end ? 9 : 10);h++) assert(actorType(h)==4 || actorType(h)==5);
        view.draw_vehicle=draw;
        pc_peds_close(&view);
        pc_vehicle_close(&view);
        puts("SCM gang models, territory changes, spawn flags and group retaliation OK");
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
        step(SA_INPUT_UP,0,150);
        assert(npc.x<car.x-2 && npc.x>cars[0].x+4 && !overlaps(npc,npc));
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
    step(SA_INPUT_INTERACT,SA_INPUT_INTERACT,1);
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
    auto* window=SDL_CreateWindow("Walk",0,0,640,360,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    auto context=window ? SDL_GL_CreateContext(window) : nullptr;
    if (!context) return 3;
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
    steps(16);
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
    input.world_y=1;
    steps(60);
    assert(p.speed>2.7f && p.speed<2.9f);
    capture("breast");
    input.sprint=1;
    steps(60);
    fprintf(stderr,"Crawl %.2f %.2f %.2f speed %.2f swim %d\n",p.x,p.y,p.z,p.speed,player::isSwimming());
    assert(p.speed>4.7f && p.speed<4.9f);
    capture("crawl");
    for (int i=0;i<5000 && p.z<.3f;i++) steps(1);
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
