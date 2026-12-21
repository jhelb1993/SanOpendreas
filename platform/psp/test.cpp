#include "game/combat_rules.h"
#include "game/vehicle_interaction.h"
#include <initializer_list>
#include "actors.h"
#include "clip.h"
#include "game/collision.h"
#include "game/pedmove_core.h"
#include <cassert>
#include <cstdio>
#include <cmath>

namespace street {
void patrolForTest();
void theftFixture();
void damageFixture();
bool displacedForTest();
Point carForTest();
Point wheelForTest();
unsigned flatsForTest();
void handlingForTest();
Point steeringForTest(unsigned,float,float,bool=false);
float flatPullForTest(unsigned);
bool panelsForTest();
unsigned chaosForTest();
void wantedFixture(unsigned);
float policeRange(bool);
void commandeerForTest();
bool backupActive();
void drivingFixture(float,float,float);
void fireFixture(bool);
void blastPedForTest();
bool wreckForTest(unsigned);
void driveByFixture(unsigned,int,bool);
void balanceForTest(bool,float,float,bool);
float leanForTest();
void clearTrafficForTest();
void bikeFixture(unsigned,float,float);
const vw_place* riderForTest();
Point stuntForTest();
Point motionForTest(unsigned);
void movementFixture();
Point movementForTest();
bool crouchingForTest();
void parkForTest(float,float,float);
void advanceClock(float);
void combatForTest(float,float,bool,bool=false);
bool proneForTest();
int healthForTest();
void prepareOpponent(bool,unsigned,int);
float rangeForTest();
unsigned dropsForTest();
}
static bool doorRotated,wheelRotated;
static unsigned textures,riderDraws,driverPoses;
void publish(void* data,unsigned n) {
    if (n==1101*sizeof(Vertex)) ++driverPoses;
    assert(!(uintptr_t(data)%64) && n && n<=street::MaxBytes);
}
void submit(const vw_place& place,const Vertex* v,const Batch& b,const uint16_t* indices,
            const Record* tex,const void* pixels) {
    if (&place==street::riderForTest()) ++riderDraws;
    assert(std::isfinite(v[indices ? indices[0] : 0].x) && b.count%3==0);
    if (pixels) {
        assert(tex->size==2u*tex->width*tex->height && dimension(tex->width) && dimension(tex->height));
        assert(!(uintptr_t(pixels)%16));
        ++textures;
    }
}
static unsigned effects[street::EffectCount];
void street::effect(const Camera&,Point at,Effect type,float life) {
    assert(std::isfinite(at.x+at.y+at.z) && life>0 && life<=1);
    ++effects[type];
}
void street::shadow(const vw_place&,bool) {}
void street::body(const vw_place& place,const BodyVertex* v,const Batch& b,const uint16_t* ids,
                  const Record*,const void* pixels) {
    assert(std::isfinite(v[ids[0]].y) && b.count%3==0);
    const auto m=place.matrix;
    if (fabsf(m[12]-2497.35f)<2 && fabsf(m[14]-1667)<5) {
        if (fabsf(m[2])>.8f) doorRotated=true;
        if (fabsf(m[6])>.5f) wheelRotated=true;
    }
    if (pixels) ++textures;
}
static void audioTest() {
    int16_t pcm[2048];
    auto peak=[&](unsigned side) {
        int max=0;
        for (unsigned i=side;i<2048;i+=2) {
            int value=pcm[i]<0 ? -int(pcm[i]) : int(pcm[i]);
            if (value>max) max=value;
        }
        return max;
    };
    for (unsigned i=0;i<sfx::Count;i++) {
        sfx::reset();
        sfx::play(sfx::Sound(i),.5f,1,-1);
        bool audible=false;
        for (int j=0;j<10;j++) {
            sfx::mix(pcm,1024);
            assert(!peak(1));
            if (peak(0)>32) audible=true;
        }
        assert(audible);
    }
    sfx::reset();
    sfx::play(sfx::Siren,.5f,1,1,4);
    for (int i=0;i<200;i++) sfx::mix(pcm,1024);
    assert(!peak(0) && peak(1)>32);
    sfx::pause(true);
    sfx::mix(pcm,1024);
    assert(!peak(0) && !peak(1));
    sfx::pause(false);
    sfx::mix(pcm,1024);
    assert(peak(1)>32);
    sfx::play(sfx::Siren,0,1,0,4);
    sfx::mix(pcm,1024);
    assert(!peak(0) && !peak(1));
    puts("PSP PCM samples, panning, siren loop, pause and stop passed");
}
int main(int argc,char** argv) {
    using namespace vehicle_action;
    for (float sign:{-1.f,1.f}) {
        for (bool side:{false,true}) {
            auto roll=[&](float v,bool bike) { return canRoll(side ? 0 : sign*v,side ? sign*v : 0,bike); };
            assert(!roll(15.81f,false) && roll(15.82f,false));
            assert(roll(35.35f,false) && !roll(35.36f,false));
            assert(!roll(13.22f,true) && roll(13.23f,true) && roll(36,true));
        }
    }
    static_assert(canRoll(15,5,false) && canRoll(25,25,false) && !canRoll(15,5,true,true));
    static_assert(finish(Stage::Open,true,false,false).next==Stage::Pull);
    static_assert(finish(Stage::Shut,true,false,false).seat==Seat::Reject);
    static_assert(finish(Stage::Leave,false,false,false).seat==Seat::Release);
    unsigned tyreMask=0,panels=0;
    assert(!puncture(tyreMask,1,true) && puncture(tyreMask,1) && !puncture(tyreMask,1));
    assert(mark(panels,2) && !mark(panels,2) && mark(panels,6) && panels==6);
    unsigned fuse=299;
    assert(advanceFire(fuse,1u,300u) && !advanceFire(fuse,1u,300u));
    assert(afterHit(100,120)==1 && afterHit(0,120)==0 && blastPower(9)==0);

    if (argc!=4 || !openWorld(argv[1]) || !openTerrain(argv[3])) return 1;
    // A road triangle crossing both the near plane and the GE guard band.
    guard::Frustum guard;
    float identity[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    guard.set({0,0,0},identity,0,1,0,1);
    Vertex a{-30,5,-30,-1,-5},b{30,5,30,-1,-5},c{0,-2,0,-1,2},out[18];
    unsigned n=guard.clip(out,a,b,c,guard.mask(a)|guard.mask(b)|guard.mask(c));
    assert(n>=3 && n<=18 && n%3==0);
    for (unsigned i=0;i<n;i++) {
        for (auto plane:guard.planes) assert(plane.at(out[i])>-.0001f);
        assert(fabsf(out[i].u-out[i].x)<.0001f && fabsf(out[i].v+out[i].z)<.0001f);
    }
    Camera points[]={{},{2495,15,1667,3.14f},{-1980,28,-120},{1690,14,-1450},{}};
    unsigned loaded=0;
    for (auto camera:points) {
        Frame f{};
        for (unsigned i=0;i<100;i++) {
            textures=0;
            f=drawWorld(camera);
            assert(f.reads<=16 && f.batches<=1200 && f.triangles<=55000 && f.textured==textures);
            loaded+=f.reads;
            if (!f.reads) break;
        }
        printf("%.0f %.0f yaw %.2f: %u models, %u/%u textured batches, %u triangles, %u reads\n",
               camera.x,camera.z,camera.yaw,f.models,f.textured,f.batches,f.triangles,f.reads);
        assert(f.models && f.triangles && f.textured && !f.reads);
        textures=0;
        auto replay=drawWorld(camera);
        assert(!replay.reads && replay.models==f.models && replay.triangles==f.triangles &&
               replay.batches==f.batches && textures==f.textured);
    }
    assert(loaded && street::open(argv[2]));
    audioTest();
    textures=0;
    street::draw();
    assert(textures);
    auto origin=street::update({},.016f);
    printf("On foot: camera %.2f %.2f %.2f, %u textured batches\n",origin.x,origin.y,origin.z,textures);
    street::Controls input{};
    input.enter=true;
    auto seated=street::update(input,.016f);
    int frames=0;
    while (!street::driving() && frames++<300) {
        seated=street::update({},.016f);
        street::draw();
    }
    assert(frames>160 && doorRotated);
    assert(street::driving());
    input.enter=false; input.forward=1;
    Camera moved{};
    for (int i=0;i<60;i++) {
        moved=street::update(input,1.f/60);
        drawWorld(moved);
        street::draw();
    }
    printf("Drive %.2f m in first second after %d frames to enter\n",seated.z-moved.z,frames);
    assert(moved.z<seated.z-3 && wheelRotated);
    input.forward=0; input.brake=true;
    for (int i=0;i<60;i++) street::update(input,1.f/60);
    input.brake=false; input.forward=-1; input.side=1;
    auto stopped=street::update({},0);
    for (int i=0;i<50;i++) moved=street::update(input,1.f/60);
    assert(moved.z>stopped.z+.8f && moved.yaw<-.04f);
    input={}; input.brake=true;
    for (int i=0;i<60;i++) street::update(input,1.f/60);
    input.enter=true;
    street::update(input,.016f);
    for (int i=0;i<140;i++) { street::update({},1.f/60); street::draw(); }
    assert(!street::driving());
    for (unsigned i=0;i<2;i++) {
        street::reset();
        auto step=[&](int frames,street::Controls keys={}) {
            for (int f=0;f<frames;f++) {
                street::update(keys,1.f/60);
                street::draw();
            }
        };
        street::clearTrafficForTest();
        step(25);
        input={}; input.side=-1; input.forward=i ? -.65f : .65f;
        step(26,input);
        input={}; input.enter=true; step(1,input);
        step(110);
        assert(street::driving());
        input={}; input.forward=1; step(48,input);
        auto state=street::motionForTest(6+i);
        printf("Two-wheeler %u speed %.2f\n",i,state.x);
        assert(state.x>(i ? 10 : 3));
        input={}; input.side=.65f; step(10,input);
        assert(street::leanForTest()>.01f);
        input={}; input.brake=true; step(100,input);
        assert(fabsf(street::leanForTest())<.01f);
        input={}; input.enter=true; step(1,input); step(65);
        assert(!street::driving());
        step(1,input); step(90);
        assert(street::driving());
        unsigned model=i ? street::NRG : street::BMX;
        street::bikeFixture(model,4,0);
        street::clearTrafficForTest();
        riderDraws=0;
        input={}; input.pull=input.forward=1; step(36,input);
        assert(riderDraws>=36 && street::stuntForTest().x>(i ? .33f : .49f));
        assert(fabsf(street::riderForTest()->matrix[12]-2497.35f)<.2f);
        input.pull=.65f; step(10,input);
        assert(street::driving() && street::stuntForTest().x>.3f);
        input={}; input.brake=true; step(70,input);
        assert(street::stuntForTest().x<.02f);
        input={}; input.hop=true; step(1,input); step(18);
        assert(i ? !street::stuntForTest().y : street::stuntForTest().y>.5f);
        step(35);
        assert(street::stuntForTest().y==0);
        street::bikeFixture(model,3,3.7f);
        step(15);
        assert(street::driving() && street::combat().health==100);
        street::bikeFixture(model,13,3.7f);
        step(8);
        assert(!street::driving() && street::combat().health<100);
        auto fall=street::stuntForTest();
        step(20);
        auto slide=street::stuntForTest();
        assert(hypotf(slide.z-fall.z,slide.y-fall.y)>.2f);
        step(140);
        assert(!street::stuntForTest().x && street::combat().health);
        street::bikeFixture(model,18,-1);
        step(110);
        assert(!street::driving() && street::combat().health<100);
        street::bikeFixture(model,11.7f,0);
        street::clearTrafficForTest();
        input={}; input.forward=input.pull=-1;
        step(30,input);
        assert(street::stuntForTest().x<-.33f && street::stuntForTest().z>1);
        input.pull=-.65f;
        step(105,input); step(45);
        printf("Stoppie cash %u\n",street::combat().money);
        assert(street::combat().money>0);
        assert(fabsf(street::stuntForTest().x)<.02f && street::stuntForTest().z>=0);
        street::reset();
        for (float direction : {-1.f,1.f}) {
            street::bikeFixture(model,10,0);
            street::clearTrafficForTest();
            input={}; input.forward=input.pull=direction;
            step(90,input);
            assert(!street::driving() && street::combat().health<100 && !street::combat().money);
        }
        street::reset();
        street::balanceForTest(false,4.99f,50,false);
        street::balanceForTest(true,1.99f,20,false);
        street::balanceForTest(false,6,60,true);
        assert(!street::combat().money);
        street::balanceForTest(false,5,54,false);
        assert(street::combat().money==10);
        street::balanceForTest(true,2,21,false);
        assert(street::combat().money==20);
        puts("PSP stoppie, bonus thresholds, crash cancellation and single payment passed");
        puts("PSP rider at 100 m, wheelie, hop, impact and recovery passed");
    }
    // Replay the same straight line on the real terrain at three update rates.
    static_assert(pedmove::contacts(0,2,30)==1 && pedmove::contacts(2,17,30)==2);
    static_assert(pedmove::contacts(29,18,30)==3 && pedmove::contacts(0,2,30,6)==0);
    static_assert(pedmove::launchRight(.3f) && !pedmove::launchRight(.9f));
    for (int hz:{20,30,60}) {
        for (int gait=0;gait<4;gait++) {
            street::movementFixture();
            for (int i=0;i<30;i++) street::update({},1.f/hz);
            auto start=street::movementForTest();
            street::Controls keys{};
            keys.forward=gait==0 ? .4f : 1;
            keys.fast=gait==2;
            keys.duck=gait==3;
            for (int i=0;i<hz;i++) {
                street::update(keys,1.f/hz);
                keys.duck=false;
                street::draw();
            }
            auto end=street::movementForTest();
            printf("PSP %d Hz gait %d distance %.3f contacts %.0f\n",hz,gait,start.x-end.x,end.z-start.z);
            constexpr float expected[]={1.3f,4.5f,7.4f,3.406f};
            constexpr int contacts[]={2,3,4,3};
            assert(fabsf(start.x-end.x-expected[gait])<.02f);
            assert(end.z-start.z==contacts[gait]);
            assert(street::crouchingForTest()==(gait==3));
            keys.fast=true;
            street::update(keys,1.f/hz);
            assert(!street::crouchingForTest());
        }
        street::reset();
        street::Controls keys{};
        keys.jump=true;
        float peak=0,landed=0;
        for (int i=1;i<=2*hz;i++) {
            street::update(keys,1.f/hz);
            keys.jump=false;
            street::draw();
            const float height=street::movementForTest().y;
            peak=fmaxf(height,peak);
            if (peak && !height && !landed) landed=float(i)/hz;
        }
        printf("PSP %d Hz jump peak %.3f m landing %.3f s\n",hz,peak,landed);
        assert(fabsf(peak-.922f)<.01f && landed>.8f && landed<.86f);
    }
    street::reset();
    input={}; input.jump=true;
    auto standing=street::update(input,.01f);
    for (int i=0;i<26;i++) { moved=street::update({},1.f/60); street::draw(); }
    assert(moved.y>standing.y+.3f);
    for (int i=0;i<45;i++) moved=street::update({},1.f/60);
    assert(fabsf(moved.y-standing.y)<.01f);
    input={}; input.forward=1;
    for (int i=0;i<60;i++) moved=street::update(input,1.f/60);
    assert(moved.z<origin.z-1);
    input.fast=true;
    for (int i=0;i<60;i++) {
        moved=street::update(input,1.f/60);
        drawWorld(moved);
        street::draw();
    }
    assert(moved.z<origin.z-6);
    for (int mode=0;mode<3;mode++) {
        street::reset();
        input={}; input.forward=mode ? 1 : .4f; input.fast=mode==2;
        auto start=street::update({},0);
        for (int i=0;i<30;i++) {
            moved=street::update(input,1.f/60);
            street::draw();
        }
        float speed=2*(start.z-moved.z);
        printf("Gait %d: %.3f m/s\n",mode,speed);
        assert(fabsf(speed-(mode==0 ? 1.3f : mode==1 ? 4.5f : 7.4f))<.01f);
    }
    street::reset();
    input={}; input.tilt=-1; input.turn=1;
    for (int i=0;i<240;i++) {
        moved=street::update(input,1.f/60);
        assert(drawWorld(moved).triangles>0);
    }
    assert(fabsf(moved.pitch+1.12f)<.001f);
    for (int side=0;side<2;side++) {
        street::drivingFixture(16,side ? 3.65f : 5.15f,side ? 1.5707963f : 0);
        for (int i=0;i<3;i++) street::update({},1.f/60);
        auto a=street::motionForTest(0),b=street::motionForTest(1);
        printf("Collision: speed %.2f, other %.2f / %.2f, condition %.0f / %.0f\n",a.x,b.x,b.y,a.z,b.z);
        assert(a.x>1 && a.x<12 && a.z<1000 && b.z<1000);
        assert(side ? b.y<-3 : b.x>3);
    }
    street::handlingForTest();
    for (unsigned id=street::PedCount;id<=street::Patrol;id++) {
        for (float speed:{5.f,10.f,15.f,20.f}) {
            auto right=street::steeringForTest(id,speed,1);
            auto left=street::steeringForTest(id,speed,-1);
            printf("Turn %u %.0f km/h lock %.2f deg, yaw in 0.5 s %.2f deg, slip %.2f m/s\n",
                   id,3.6f*speed,right.x*57.29578f,right.y*57.29578f,right.z);
            assert(fabsf(right.y+left.y)<.001f);
            assert(right.y>0 && fabsf(right.z)<.1f);
            if (speed==15) assert(right.y>.35f && right.y<1.f && right.x>.45f);
        }
    }
    auto lock=[](float speed,float stick,bool hand=false) {
        return street::steeringForTest(street::PedCount,speed,stick,hand).x;
    };
    assert(lock(20,1)<lock(5,1));
    assert(fabsf(lock(20,1,true)-lock(5,1))<.001f);
    assert(fabsf(lock(-10,1)-lock(5,1))<.001f);
    assert(fabsf(lock(10,.5f)-.25f*lock(10,1))<.001f);
    float slip[2];
    for (int brake=0;brake<2;brake++) {
        street::drivingFixture(14,0,0);
        input={}; input.side=1; input.brake=brake;
        for (int i=0;i<18;i++) street::update(input,1.f/60);
        slip[brake]=fabsf(street::motionForTest(0).y);
        for (int i=0;i<45;i++) street::update({},1.f/60);
        assert(fabsf(street::motionForTest(0).y)<.5f);
    }
    printf("Side slip: %.2f, handbrake %.2f m/s\n",slip[0],slip[1]);
    assert(slip[1]>slip[0]+1);
    street::drivingFixture(18,-1,0);
    for (int i=0;i<110;i++) street::update({},1.f/60);
    auto crashed=street::motionForTest(0);
    printf("Wall impact: %.2f m/s, condition %.0f\n",crashed.x,crashed.z);
    assert(crashed.x<1 && crashed.z<1000 && crashed.z>0);
    // Walk east across the incline at the Ganton cul-de-sac. The car
    // should meet the same wall earlier because of its front overhang.
    float stop[2]{};
    for (int car=0;car<2;car++) {
        float x=2495,y=12.5f,z=1667;
        for (int i=0;i<50 && !streamTerrain(x,y,z);i++) {}
        assert(!col::nearPending());
        y=ground(x,y,z);
        assert(y>12.2f && y<12.5f);
        for (int i=0;i<100;i++) {
            int wait=0;
            while (!streamTerrain(x,y,z)) { ++wait; assert(wait<50); }
            if (moveTerrain(x,y,z,car ? 1.92f : .5f,0,1.5707963f,car)) break;
        }
        stop[car]=x;
        printf("Ganton %s stopped at %.2f, elevation %.2f\n",car ? "car" : "ped",x,y);
        assert(x>2518 && x<2523 && y>13.2f);
        assert(cameraClearance(x,y+1.15f,z,{x+4,y+1.15f,z})<1);
        assert(col::stats().bytes<=4*1024*1024);
    }
    assert(stop[0]-stop[1]>1.5f);
    // Facing south, the driver door would open into the east wall.
    float parked=stop[0]-1.05f;
    street::parkForTest(parked,ground(parked,14,1667),1667);
    input={}; input.enter=true;
    street::update(input,.016f);
    for (int i=0;i<180;i++) {
        moved=street::update({},1.f/60);
        street::draw();
    }
    printf("Wall exit: car %.2f, player %.2f\n",parked,moved.x);
    assert(!street::driving() && moved.x<parked-1.3f);
    // Six Desert Eagle hits cross the engine fire threshold at 160 HP.
    street::fireFixture(false);
    input={}; input.attack=true;
    for (int i=0;i<350 && street::combat().ammo>1;i++) street::update(input,1.f/60);
    assert(street::motionForTest(0).z==160);
    for (auto& e:effects) e=0;
    street::draw();
    assert(effects[street::Smoke] && effects[street::Flame] && !effects[street::Blast]);
    for (int i=0;i<295;i++) street::update({},1.f/60);
    assert(!street::wreckForTest(0));
    street::blastPedForTest();
    for (int i=0;i<8;i++) street::update({},1.f/60);
    street::draw();
    assert(effects[street::Blast] && street::wreckForTest(0) && !street::wreckForTest(1));
    assert(street::combat().health==100 && street::healthForTest()==0);
    assert(street::motionForTest(1).z<250);
    for (int i=0;i<305;i++) street::update({},1.f/60);
    assert(street::wreckForTest(1));
    for (int i=0;i<910;i++) street::update({},1.f/60);
    assert(!street::wreckForTest(0));
    street::fireFixture(true);
    for (int i=0;i<305;i++) street::update({},1.f/60);
    assert(!street::combat().health && !street::driving());
    street::fireFixture(true);
    input={}; input.enter=true;
    street::update(input,1.f/60);
    input={}; input.fast=true; input.forward=1;
    for (int i=0;i<310;i++) street::update(input,1.f/60);
    assert(street::wreckForTest(0) && !street::driving() && street::combat().health>0);
    puts("PSP fire timer, blast radius, chain reaction, wreck cleanup, occupant death and escape passed");
    uint16_t radar[4096];
    street::reset();
    street::wantedFixture(100);
    bool arrested=false;
    for (int i=0;i<1500;i++) {
        street::update({},1.f/60);
        if (i%15==0) street::draw();
        if (i<359) assert(street::policeRange(false)<0);
        if (street::hud(0,radar).busted) { arrested=true; break; }
    }
    assert(arrested);
    for (int i=0;i<180;i++) street::update({},1.f/60);
    assert(!street::hud(0,radar).stars && !street::hud(0,radar).busted && !street::combat().reserve);

    street::reset();
    street::wantedFixture(105);
    for (int i=0;i<950 && street::policeRange(true)<0;i++) street::update({},1.f/60);
    assert(street::policeRange(true)>0);
    street::commandeerForTest();
    input={}; input.forward=1;
    for (int i=0;i<420;i++) street::update(input,1.f/60);
    assert(street::backupActive() && street::driving());
    street::reset();
    street::wantedFixture(220);
    for (int i=0;i<900;i++) {
        street::update({},1.f/60);
        if (i%10==0) street::draw();
        if (i<539) assert(!street::backupActive());
    }
    printf("Reinforcements %d, health %u, cop %.2f\n",street::backupActive(),street::combat().health,street::policeRange(true));
    assert(street::backupActive() && street::combat().health<100);
    street::drivingFixture(0,0,0);
    street::wantedFixture(105);
    for (int i=0;i<510;i++) street::update({},1.f/60);
    input={}; input.forward=1;
    for (int i=0;i<110;i++) street::update(input,1.f/60);
    assert(!street::hud(0,radar).busted && street::driving());
    street::patrolForTest();
    puts("PSP dispatch, blocked roads, full pool, despawn, arrest interruption and escape passed");
    street::reset();
    auto first=street::hud(0,radar);
    assert(first.minutes==720 && !first.stars && radar[0]==0 && radar[36*64]);
    for (int i=0;i<64;i++) street::update({},.015625f);
    assert(street::hud(0,radar).minutes==721);
    street::advanceClock(719);
    assert(!street::hud(0,radar).minutes);
    street::combatForTest(0,-1,false);
    for (int i=0;i<30;i++) street::update({},.016f);
    input={}; input.attack=true;
    street::update(input,.016f);
    assert(street::healthForTest()==100);
    for (int i=0;i<18;i++) { street::update({},.016f); street::draw(); }
    auto advance=[&](int frames,street::Controls controls={}) {
        for (int i=0;i<frames;i++) {
            street::update(controls,1.f/60);
            street::draw();
        }
    };
    assert(street::healthForTest()==94);
    static_assert(combat_rules::assisted(false,false));
    static_assert(!combat_rules::assisted(false,true));
    static_assert(!combat_rules::trigger(true,false,true,false,true,true));
    static_assert(!combat_rules::trigger(true,false,false,true,false,true));
    static_assert(combat_rules::magazine(4,17)==4);
    static_assert(combat_rules::reloadTicks(combat_rules::stats(22),true)==35);
    for (bool stomp:{false,true}) {
        street::combatForTest(0,-1,false);
        advance(30);
        advance(76,input);
        assert(street::healthForTest()==70 && street::proneForTest());
        if (stomp) {
            advance(40,input);
            assert(street::healthForTest()==45 && street::proneForTest());
        }
        advance(240);
        assert(!street::proneForTest() && street::healthForTest()==(stomp ? 45 : 70));
    }
    for (int i=0;i<30;i++) street::update({},.016f);
    puts("PSP three-hit combo, grounded kick and recovery passed");
    street::combatForTest(0,-6,false);
    advance(30);
    input={}; input.swap=1; advance(1,input);
    input={}; input.aim=input.attack=input.fast=true; input.forward=1;
    advance(5,input);
    assert(!street::combat().locked && street::combat().ammo==17 && street::healthForTest()==100);
    for (int cover=0;cover<3;cover++) {
        bool wall=cover==2;
        street::combatForTest(wall ? 5 : 1,wall ? 0 : -8,cover==1,wall);
        for (int i=0;i<30;i++) street::update({},.016f);
        input={}; input.aim=true; input.swap=1;
        street::update(input,.016f);
        assert(street::combat().selected && street::combat().locked==(cover==0));
        input.swap=false; input.attack=true;
        street::update(input,.016f);
        assert(street::combat().ammo==16 && street::healthForTest()==(cover ? 100 : 75));
        assert(street::hud(0,radar).icon!=first.icon && !street::hud(0,radar).stars);
        for (auto& n:effects) n=0;
        street::draw();
        assert(effects[street::Flash]==1);
        assert(effects[cover==1 ? street::Spark : wall ? street::Dust : street::Contact]==1);
        if (cover) continue;
        for (int i=0;i<63;i++) { street::update(input,.016f); street::draw(); }
        assert(street::healthForTest()==0 && !street::combat().locked);
        // Repeated shots on one victim within ten seconds count once.
        assert(!street::hud(0,radar).stars);
        assert(street::chaosForTest()>=29 && street::chaosForTest()<=30);
        street::wantedFixture(50);
        assert(street::hud(0,radar).stars==1);
        street::advanceClock(120);
        assert(!street::hud(0,radar).stars);
        puts("PSP clock rollover, radar, weapon icon and wanted decay passed");
        for (int i=0;i<300 && !street::combat().reloading;i++) street::update(input,.016f);
        assert(street::combat().reloading && !street::combat().ammo);
        advance(69);
        assert(street::combat().reloading && !street::combat().ammo);
        advance(1);
        assert(!street::combat().reloading && street::combat().ammo==17 && street::combat().reserve==51);
    }
    street::reset();
    assert(!street::combat().selected && street::combat().reserve==68);
    assert(!street::hud(0,radar).stars);
    street::combatForTest(0,-6,false);
    input={}; input.swap=1;
    advance(1,input);
    input={}; input.aim=true;
    advance(5,input);
    assert(street::combat().locked);
    input.freeAim=true;
    advance(1,input);
    input.freeAim=false;
    advance(4,input);
    assert(!street::combat().locked);
    advance(1);
    advance(1,input);
    assert(street::combat().locked);
    puts("PSP free aim persists until R release and restores target selection");
    street::damageFixture();
    advance(15);
    input={}; input.aim=input.freeAim=true;
    auto aim=street::update(input,1.f/60);
    assert(!street::combat().locked);
    input.freeAim=false;
    auto wheel=street::wheelForTest();
    for (int i=0;i<24;i++) {
        float x=wheel.x-aim.x,z=wheel.z-aim.z;
        float dx=atan2f(x,-z)-aim.yaw,dy=atan2f(wheel.y-aim.y,hypotf(x,z))-aim.pitch;
        input.side=copysignf(fminf(1,sqrtf(fabsf(dx)*60/2.25f)),dx);
        input.forward=copysignf(fminf(1,sqrtf(fabsf(dy)*60/1.55f)),dy);
        aim=street::update(input,1.f/60);
        assert(!street::combat().locked);
    }
    assert(aim.pitch<-.1f && aim.yaw>.05f);
    input.side=input.forward=0;
    input.attack=true;
    advance(1,input);
    unsigned tyre=street::flatsForTest();
    printf("Tyre %u ammo %u\n",tyre,street::combat().ammo);
    assert(tyre && !(tyre&(tyre-1)) && street::combat().ammo==16);
    assert(street::flatPullForTest(0)==0 && street::flatPullForTest(1)<0 && street::flatPullForTest(2)>0);
    assert(street::panelsForTest());
    advance(1);
    street::theftFixture();
    advance(15);
    input={}; input.enter=true;
    advance(1,input);
    driverPoses=0;
    bool pulled=false;
    for (int i=0;i<400 && !street::driving();i++) {
        advance(1);
        if (!street::driving() && street::displacedForTest()) pulled=true;
    }
    assert(driverPoses>60);
    assert(pulled && street::displacedForTest() && street::driving());
    input={}; input.enter=true;
    street::drivingFixture(9,0,0);
    street::clearTrafficForTest();
    advance(1,input);
    assert(street::driving());
    advance(240);
    assert(!street::driving() && street::combat().health==100 && !street::stuntForTest().x);
    street::drivingFixture(17,0,0);
    street::clearTrafficForTest();
    auto beforeJump=street::carForTest();
    advance(1,input);
    advance(3);
    assert(street::driving());
    advance(1);
    auto exit=street::stuntForTest();
    assert(!street::driving() && exit.x>0 && street::combat().health==100);
    advance(15);
    assert(street::carForTest().z<beforeJump.z-1 && street::stuntForTest().z<exit.z-.3f);
    advance(190);
    assert(!street::stuntForTest().x);
    street::bikeFixture(street::NRG,16,0);
    street::clearTrafficForTest();
    advance(1,input);
    advance(20);
    assert(street::driving());
    advance(1);
    assert(!street::driving() && street::stuntForTest().x>0 && street::combat().health==100);
    puts("PSP flat tyre, panel variants, carjacking and moving car and bike exits passed");
    for (unsigned model : {street::PedCount,street::NRG,street::BMX}) for (int side=-1;side<=1;side++) {
        street::driveByFixture(model,side,false);
        advance(20);
        input={};
        input.direction=side<0 ? street::DriveAim::Left : side ? street::DriveAim::Right : street::DriveAim::Forward;
        advance(1,input); advance(15);
        input={}; input.attack=true; input.forward=1;
        for (auto& n:effects) n=0;
        advance(1,input);
        if (model==street::BMX || (!side && model!=street::NRG)) {
            assert(street::combat().selected==street::Pistol && !effects[street::Flash]);
            continue;
        }
        assert(street::combat().selected==street::Uzi && street::combat().ammo==49);
        assert(street::healthForTest()==80 && effects[street::Flash] && effects[street::Contact]);
        assert(street::motionForTest(0).z==1000 && street::motionForTest(0).x>0);
        input={}; input.direction=street::DriveAim::Cancel; advance(1,input);
        assert(street::combat().selected==street::Pistol && street::combat().ammo==17);
        input.direction=street::DriveAim::Left; advance(1,input);
        assert(street::combat().ammo==49);
    }
    street::driveByFixture(street::PedCount,1,true);
    advance(20);
    input={}; input.direction=street::DriveAim::Right; advance(1,input); advance(15);
    input={}; input.attack=true; advance(1,input);
    assert(street::healthForTest()==100 && street::motionForTest(1).z==980);
    puts("PSP drive-by directions, hits, cover, inventory and self-exclusion passed");
    const unsigned magazines[]={0,17,17,7,50,50,1,2,7,30,50};
    const int remainingHealth[]={0,75,60,0,80,80,0,0,40,70,70};
    for (unsigned id=1;id<street::Grenade;id++) {
        street::combatForTest(0,-6,false);
        advance(30);
        input={}; input.swap=1;
        advance(id,input);
        assert(street::combat().selected==id && street::combat().ammo==magazines[id]);
        input={}; input.aim=input.attack=true;
        for (auto& n:effects) n=0;
        advance(1,input);
        assert(effects[street::Contact]==1 && effects[street::Flash]==(id!=street::Silenced));
        assert(street::healthForTest()==remainingHealth[id]);
        advance(id==street::Shotgun ? 70 : 55);
        input={}; input.swap=-1;
        advance(1,input);
        assert(street::combat().selected==id-1);
        input.swap=1;
        advance(1,input);
        assert(street::combat().selected==id && street::combat().ammo==magazines[id]-(id!=street::Shotgun));
    }
    input={}; input.swap=1; advance(1,input);
    assert(street::combat().selected==street::Grenade);
    input={}; input.attack=input.aim=true;
    for (auto& n:effects) n=0;
    advance(1,input);
    assert(street::combat().ammo==5);
    advance(80);
    assert(street::combat().ammo==4 && !effects[street::Flash] && !effects[street::Blast]);
    input={}; input.swap=1; advance(1,input);
    assert(street::combat().selected==street::Fists);
    advance(120);
    assert(effects[street::Blast] && street::healthForTest()<100);
    street::combatForTest(0,-6,false);
    advance(30);
    input.swap=-1; advance(street::WeaponCount-street::Tec9,input);
    assert(street::combat().selected==street::Tec9);
    input={}; input.attack=true; advance(60,input);
    assert(street::combat().ammo>=42 && street::combat().ammo<=43);
    street::combatForTest(0,-8,true);
    advance(30);
    input={}; input.swap=1; advance(street::Shotgun,input);
    input={}; input.attack=true;
    for (auto& n:effects) n=0;
    advance(1,input);
    assert(street::healthForTest()==100 && effects[street::Spark] && !effects[street::Contact]);
    for (unsigned id : {street::AK47,street::Sawnoff}) {
        street::combatForTest(0,-6,false);
        advance(30);
        input={}; input.swap=1; advance(id,input);
        unsigned reserve=street::combat().reserve;
        input={}; input.attack=true;
        for (int f=0;f<360 && !street::combat().reloading;f++) advance(1,input);
        assert(street::combat().reloading && !street::combat().ammo);
        for (int f=0;f<360 && street::combat().reloading;f++) advance(1);
        assert(street::combat().ammo==magazines[id] && street::combat().reserve==reserve-magazines[id]);
    }
    puts("PSP ten firearms, grenade fuse and blast, ammo retention, cycling, rapid fire, muzzle and impact effects passed");
    auto opponent=[&](bool brave,unsigned ammo,int hp) {
        street::combatForTest(0,-1,false);
        street::prepareOpponent(brave,ammo,hp);
        advance(30);
        input={}; input.attack=true;
        advance(1,input);
    };
    opponent(false,0,100);
    advance(110);
    assert(street::rangeForTest()>4 && street::combat().health==100);
    opponent(true,0,100);
    advance(95);
    assert(street::combat().health==100);
    advance(35);
    assert(street::combat().health==91);
    // A shot during the first swing cancels the upcoming melee contact.
    opponent(true,0,100);
    advance(117);
    assert(street::combat().health==100);
    input.swap=true;
    advance(1,input);
    advance(16);
    assert(street::healthForTest()==69 && street::combat().health==100);
    opponent(true,17,12);
    advance(140);
    assert(!street::combat().health);
    input={}; input.enter=true; input.attack=true;
    advance(80,input);
    assert(!street::combat().health && !street::driving());
    advance(115);
    assert(street::combat().health==100);
    input={}; input.enter=true;
    advance(1,input); advance(240);
    assert(street::driving());
    opponent(true,17,100);
    advance(205,input);
    assert(street::healthForTest()<=0);
    advance(45);
    assert(street::dropsForTest()==2);
    input={}; input.forward=.4f;
    advance(36,input);
    assert(!street::dropsForTest() && street::combat().money==20 && street::combat().reserve==85);
    advance(100);
    assert(street::combat().money==20 && street::combat().reserve==85);
    puts("PSP flee, delayed counter, armed response, death, respawn, re-entry and one-time rewards passed");
    puts("PSP punch timing, lock, pistol, death, reload, car and wall cover passed");
    puts("PSP movement, jump, doors, wheels, reverse, steering and wall exit passed");
}
