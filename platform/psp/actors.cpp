#include "game/vehicle_damage.h"
#include "game/traffic_route.h"
#include "game/pursuit.h"
#include "game/dispatch.h"
#include "game/arrest.h"
#include "game/ped_reaction.h"
#include "game/combat_rules.h"
#include "game/melee.h"
#include "game/vehicle_interaction.h"
#include "game/vehicle_handling.h"
#include "actors.h"
#include "game/wanted_rules.h"
#include "game/weather.h"
#include "game/collision.h"
#include "game/pedmove_core.h"
#include <algorithm>
#ifndef __PSP__
#include <cassert>
#endif
#include <array>
#include <cmath>
#include <initializer_list>
#include <cstdio>
#include <zlib.h>

namespace street {
namespace {
Directory dir;
handling::Gear ratios[Cash-PedCount][7];
alignas(64) unsigned char data[MaxBytes];
const Node* graph;
struct Actor {
    float x,y,z,yaw,speed,phase;
    unsigned model,from,to;
    vw_place place,parts[Components];
    float pitch,pitchRate,height,vertical,impactSpeed;
    float lean,cadence,steer,wheelAngle,hinge,lateral,spin,recoil;
    int condition=1000;
    float burn,wreck;
    bool playerDamage,occupied,seated,displaced;
    unsigned flats,panels;
    float jacked;
    int health=100;
    bool knocked;
    float reaction,alert,wait,swing,detour,flash;
    bool brave,hostile,shooting,dropped;
    unsigned rounds,cash;
    int gear=1;
};
Actor hero,cars[8],people[12],seats[4];
constexpr unsigned RouteBudget=64;
constexpr pursuit::Budget PatrolRange{72,90};
float policeFraction;
struct Unit {
    unsigned path[RouteBudget],next,hops;
    veh::Dispatch delay;
    arrest::Hold hold;
    int stuck,slow,retry,mission;
    bool deployed;
};
Unit units[2];
float busted;
Actor* driver;
bool pendingDoor,behind,stopToExit;
using vehicle_action::Stage;
struct RollingExit {
    Actor* car;
    int side;
    float ticks;
} rollingExit;
struct Door {
    Actor* car;
    Point out;
    int side;
    Stage action;
    float t;
    bool exiting;
} door;
float ride,jumpTime,lift,duckCommand;
bool crouching,jumping;
unsigned jumpClip;
float jumpPhase;
#ifndef __PSP__
unsigned stepCount;
#endif
// Sample ballistic height independently of the three baked clip lengths.
void advanceJump(float dt,bool moving,bool sprint) {
    constexpr float flight=2*pedmove::JumpSpeed/pedmove::Gravity;
    jumpTime+=dt;
    if (jumpClip==Jump || jumpClip==JumpRight) {
        if (jumpTime<dir.duration[jumpClip]) {
            jumpPhase=jumpTime/dir.duration[jumpClip];
            return;
        }
        jumpTime-=dir.duration[jumpClip];
        jumpClip=Jump+1;
    }
    if (jumpClip==Jump+1) {
        if (jumpTime<flight) {
            lift=jumpTime*(pedmove::JumpSpeed-.5f*pedmove::Gravity*jumpTime);
            jumpPhase=jumpTime/flight;
            return;
        }
        lift=0;
        jumpTime-=flight;
        jumpClip=moving ? Jump+2 : Plant;
        jumpTime*=pedmove::landingRate(moving,sprint);
    } else if (jumpClip==Jump+2 && sprint) jumpTime+=dt;
    jumpPhase=jumpTime/dir.duration[jumpClip];
    if (jumpPhase>=1) jumping=false;
}
struct RiderFall { float time,vx,vz,height,vertical; unsigned clip=BikeFall; };
RiderFall tumble;
unsigned zoom;
float yaw,pitch,eyeDistance;
Camera view;
pedmove::State motion;
using Gait=pedmove::MoveState;
constexpr Gait Idle=pedmove::PEDMOVE_NONE,Walk=pedmove::PEDMOVE_WALK,
               Run=pedmove::PEDMOVE_RUN,Sprint=pedmove::PEDMOVE_SPRINT;
struct Cycle { Gait gait; float phase; };
Cycle active,previous;
float transition,remaining;
// PC actor.cpp keeps the planted foot across gait changes and plays
// ordinary PED clips at their authored 60 Hz cadence.
void animate(Gait gait,float dt) {
    if (active.gait!=gait) {
        previous=active;
        active={gait,gait!=Idle && previous.gait!=Idle ? previous.phase : 0};
        remaining=transition=pedmove::transitionTime(previous.gait==Idle,gait>=Run);
    }
    const auto& m=dir.model[0];
    float seconds[]={m.idle.duration,m.walk.duration,m.run.duration,m.sprint.duration};
    auto advance=[&](Cycle& c) { c.phase=fmodf(c.phase+dt/seconds[c.gait],1); };
    const float before=active.phase;
    if (crouching && gait!=Idle) active.phase=fmodf(before+dt/dir.duration[DuckMove],1);
    else advance(active);
    if (gait!=Idle && !jumping) {
        const unsigned contacts=pedmove::contacts(before,active.phase,1.f,
            crouching ? pedmove::DuckStepDelay/dir.duration[DuckMove] : 0.f);
        const float volume=gait==Walk ? .26f : .39f,pitch=gait==Sprint ? 1.13f : 1;
#ifndef __PSP__
        stepCount+=unsigned(bool(contacts&1))+unsigned(bool(contacts&2));
#endif
        if (contacts&1) sfx::play(sfx::StepL,volume,pitch);
        if (contacts&2) sfx::play(sfx::StepR,volume,pitch);
    }
    if (remaining>0) {
        advance(previous);
        remaining=fmaxf(0,remaining-dt);
    }
}
struct Sample {
    unsigned left,right;
    float t;
    Sample(Cycle cycle,unsigned stride) {
        float step=cycle.phase*Steps;
        unsigned k=unsigned(step)%Steps;
        left=(cycle.gait*Steps+k)*stride;
        right=(cycle.gait*Steps+(k+1)%Steps)*stride;
        t=step-unsigned(step);
    }
    float value(const Vertex* v,float Vertex::*axis) const {
        return v[left].*axis+(v[right].*axis-v[left].*axis)*t;
    }
};
alignas(64) Vertex blended[3072];
unsigned tick;

float distance(float x,float z) { return sqrtf(x*x+z*z); }
float separation(const Actor& a,const Actor& b) { return distance(a.x-b.x,a.z-b.z); }
float angle(float a) { return atan2f(sinf(a),cosf(a)); }
float approach(float a,float b,float step) { return a+fminf(step,fmaxf(-step,b-a)); }
Actor& focus() { return driver ? *driver : hero; }
bool bike(const Actor& a) { return a.model==BMX || a.model==NRG; }
float halfWidth(const Actor& a) { return bike(a) ? .38f : 1.03f; }
float halfLength(const Actor& a) { return bike(a) ? 1.12f : 2.5f; }
const Rig& rig(const Actor& a) { return dir.rig[a.model-PedCount]; }
float smooth(float t,float lo,float hi) {
    float v=fminf(1,fmaxf(0,(t-lo)/(hi-lo)));
    return v*v*(3-2*v);
}
// CTaskComplexEnterCarAsDriver. The CAR clips start at the door and
// translate the pelvis to the front seat by 0.951, 0.486, -0.350 m.
Point doorOffset(const Actor& car,int side) {
    auto seat=rig(car).pivot[0];
    float s=sinf(car.yaw),c=cosf(car.yaw);
    float x=side*(seat.x+.951f),z=seat.z+.486f;
    if (bike(car)) { x=side*.84f; z=seat.z; }
    return {c*x-s*z,0,s*x+c*z};
}
bool doorPoint(Actor& car,int side,Point& out) {
    const auto offset=doorOffset(car,side);
    const float dx=offset.x,dz=offset.z;
    out={car.x,car.y,car.z};
    moveTerrain(out.x,out.y,out.z,dx,dz,car.yaw,false);
    if (distance(out.x-car.x-dx,out.z-car.z-dz)>.09f || fabsf(out.y-car.y)>.5f) return false;
    for (auto& b:cars) if (b.model && &b!=&car && fabsf(b.y-out.y)<2) {
        float u=out.x-b.x,v=out.z-b.z;
        if (fabsf(u*cosf(b.yaw)+v*sinf(b.yaw))<halfWidth(b)+.32f && fabsf(u*sinf(b.yaw)-v*cosf(b.yaw))<halfLength(b)+.3f) return false;
    }
    return true;
}
bool onDuty(const Actor& car) {
    return car.model==Patrol && !units[&car-cars-4].deployed;
}
void bailOut(Actor&,Point,int);
void pullDriver(Actor&);
void requestDoor() {
    Actor* car=driver;
    if (!car) {
        float best=3.2f;
        for (auto& b:cars) if (b.model && b.condition>=vehicle_action::FireThreshold && !onDuty(b) && distance(b.speed,b.lateral)<1 && fabsf(b.y-hero.y)<2 && separation(b,hero)<best) {
            car=&b; best=separation(b,hero);
        }
    }
    if (!car || car->height>0) return;
    int side=!driver && (hero.x-car->x)*cosf(car->yaw)+(hero.z-car->z)*sinf(car->yaw)>0 ? 1 : -1;
    if (car->occupied) side=-1;
    Point out;
    if (!doorPoint(*car,side,out)) {
        if (!driver || !doorPoint(*car,1,out)) return;
        side=1;
    }
    if (driver && vehicle_action::canRoll(car->speed,car->lateral,bike(*car))) {
        rollingExit={car,side,0};
        return;
    }
    if (driver && distance(car->speed,car->lateral)>1) {
        stopToExit=true;
        return;
    }
    const Stage start=!driver ? Stage::Approach : side>0 && !bike(*car) ? Stage::Shuffle : Stage::Leave;
    door={car,out,side,start,0,driver!=nullptr};
    car->pitch=car->pitchRate=car->lean=0;
    car->speed=car->spin=car->lateral=car->recoil=car->steer=car->wheelAngle=0;
    if (driver) {
        hero.x=out.x; hero.y=out.y; hero.z=out.z;
        hero.yaw=car->yaw; driver=nullptr;
    }
    pedmove::reset(motion);
}
unsigned clipIndex() {
    if (bike(*door.car)) return (door.car->model==BMX ? BmxMount : NrgMount)+(door.side>0);
    const unsigned offset=door.side>0 ? Actions : 0u;
    switch (door.action) {
    case Stage::Pull: return PullOut;
    case Stage::Shuffle: return 2*Actions;
    case Stage::Enter: return offset+Enter;
    case Stage::Shut: return offset+Shut;
    case Stage::Leave: return offset+Leave;
    case Stage::Close: return offset+Close;
    default: return offset+Open;
    }
}
float clipTime() {
    if (bike(*door.car)) return door.exiting ? 1-door.t : door.t;
    return door.action==Stage::Shuffle && door.exiting ? 1-door.t : door.t;
}
void stepDoor(float dt) {
    auto& car=*door.car;
    if (door.action==Stage::Approach) {
        float dx=door.out.x-hero.x,dz=door.out.z-hero.z,d=distance(dx,dz);
        if (d>.035f) {
            float step=fminf(d,dt*1.7f);
            hero.yaw=atan2f(dx,-dz);
            animate(Walk,dt);
            door.t+=dt;
            if (door.t>2.5f || moveTerrain(hero.x,hero.y,hero.z,dx*step/d,dz*step/d,hero.yaw,false)) door={};
            return;
        }
        car.to=0;
        hero.x=door.out.x; hero.y=door.out.y; hero.z=door.out.z;
        hero.yaw=car.yaw;
        door.action=vehicle_action::finish(door.action,false,bike(car),false).next;
        door.t=remaining=0;
    }
    const bool saddle=bike(car);
    if (!saddle && !door.t && (door.action==Stage::Open || door.action==Stage::Leave))
        sfx::play(sfx::DoorOpen,.47f);
    door.t=fminf(1,door.t+dt/dir.duration[clipIndex()]);
    if (!saddle) car.hinge=vehicle_action::hinge(door.action,door.t,car.hinge);
    if (door.action==Stage::Enter) ride=smooth(door.t,0,1);
    if (door.action==Stage::Leave) ride=1-smooth(door.t,0,1);
    if (door.t<1) return;
    if (door.action==Stage::Shut || door.action==Stage::Close) sfx::play(sfx::DoorClose,.54f);
    if (door.action==Stage::Pull && car.occupied) pullDriver(car);
    const auto change=vehicle_action::finish(door.action,car.occupied,saddle,door.side>0,door.exiting);
    if (change.seat==vehicle_action::Seat::Take) {
        driver=&car;
        if (car.condition && car.model!=BMX) sfx::play(sfx::Starter,.47f);
    }
    if (change.seat==vehicle_action::Seat::Reject) car.hinge=ride=0;
    if (change.next==Stage::Free) {
        active=previous={}; remaining=hero.speed=0;
        door={};
    } else {
        door.action=change.next;
        door.t=0;
    }
}
// CAutomobile::ProcessControl, reduced to a planar bicycle model.
bool drive(Actor& a,Controls in,float dt) {
    auto& h=rig(a);
    float throttle=a.condition ? in.forward : 0;
    float frontDecel=0;
    if (bike(a)) {
        // CBike::ProcessControl. Pull up against the rear axle under power.
        if (a.model==BMX && in.hop && !a.height && a.condition && !in.brake)
            a.vertical=3.45f;
        if (a.height>0 || a.vertical>0) {
            a.vertical-=9.81f*dt;
            a.height=fmaxf(0,a.height+a.vertical*dt);
            if (!a.height) a.vertical=0;
            a.pitch=approach(a.pitch,0,dt*2);
            a.pitchRate=0;
            return false; // No tyre forces in the air.
        }
        const handling::Bike bikeSpec{h.wheelie,h.stoppie,h.wheelieStability,h.stoppieStability,h.limit};
        auto result=handling::balance(bikeSpec,a.pitch,a.pitchRate,a.speed,throttle,in.pull,in.side,in.brake,h.brake,dt);
        in.side*=result.steering;
        frontDecel=result.brake;
        if (result.fell) return true;
    }
    if (a.model==BMX && throttle>0 && !in.brake)
        a.cadence=fmodf(a.cadence+dt*fminf(1.7f,.35f+fabsf(a.speed)*.17f),1);
    bool sliding=in.brake && fabsf(a.speed)>4 && fabsf(in.side)>.2f;
    const auto& gears=ratios[a.model-PedCount];
    const bool braking=handling::braking(throttle,a.speed);
    a.gear=handling::shift(gears,int(h.gears),a.gear,braking ? 0 : throttle,a.speed);
    if (!bike(a) && (braking || in.brake)) {
        // ProcessCarWheelPair on a level road, two contact patches per axle.
        float stop=0;
        for (int i=0;i<2;i++) {
            const bool front=i==0;
            float grip=handling::axleForce(h.grip*dir.roadGrip*handling::ContactGrip,h.tractionBias,front);
            const float demand=in.brake && !front ? 100.f : braking ?
                handling::axleForce(h.brake*fabsf(throttle),h.brakeBias,front) : 0.f;
            if (demand>grip) grip*=h.loss;
            const unsigned axle=(a.flats>>(2*i))&3;
            const float contacts=2.f-.5f*((axle&1)+(axle>>1));
            stop+=fminf(grip,demand)*contacts;
        }
        a.speed=approach(a.speed,0,stop*dt);
    } else if (in.brake) a.speed=approach(a.speed,0,(sliding ? .72f : 1.6f)*h.brake*dt);
    else if (frontDecel) a.speed=approach(a.speed,0,frontDecel*dt);
    else if (braking) a.speed=approach(a.speed,0,h.brake*fabsf(throttle)*dt);
    else if (!throttle) a.speed=approach(a.speed,0,(.65f+.003f*a.speed*a.speed)*dt);
    else {
        float limit=(throttle<0 ? h.reverse : h.limit)*(a.flats ? .68f : 1.f);
        if (bike(a) && throttle<0) limit=1.45f;
        if (a.model==BMX && throttle>0) limit=fminf(11,limit);
        const float accel=gears[a.gear].accel*(a.condition<250 ? .45f : 1.f);
        a.speed=approach(a.speed,throttle*limit,accel*dt);
    }
    // CA vehicle tyre states (0496/04FE). Uneven rolling resistance
    // pulls toward the flat side and a damaged front tyre costs steering.
    if (a.flats) {
        int left=!!(a.flats&1)+!!(a.flats&4),right=!!(a.flats&2)+!!(a.flats&8);
        a.speed=approach(a.speed,0,dt*(left+right)*(.65f+.08f*fabsf(a.speed)));
        in.side=in.side*((a.flats&3) ? .72f : 1)+.17f*(right-left)*smooth(fabsf(a.speed),1,6);
    }
    // CAutomobile::ProcessControlInputs and ProcessControl. Keep the
    // signed square response, with road adhesion in the forward speed cap.
    bool twoWheels=bike(a);
    a.steer=handling::steer(a.steer,in.side,dt);
    float traction=h.grip*(twoWheels ? 1.f : dir.roadGrip);
    a.wheelAngle=handling::wheelAngle(a.steer,h.lock,a.speed,a.lateral,traction,in.brake,true,twoWheels);
    float wheelbase=h.pivot[LR].z-h.pivot[LF].z;
    // Rotate the velocity into the new body frame before applying tyre
    // friction. Locked rear wheels keep more of the sideways momentum.
    float turn=a.speed*tanf(a.wheelAngle)/wheelbase;
    if (bike(a)) {
        turn=fminf(2.2f,fmaxf(-2.2f,turn));
        float tilt=atanf(a.speed*turn/9.81f);
        a.lean=approach(a.lean,fminf(.56f,fmaxf(-.56f,tilt)),dt*2.7f);
    }
    // Approximate ProcessCarWheelPair with four contact impulses.
    // Limit yaw by available lateral acceleration at speed. A locked
    // rear axle can rotate the chassis while the tyres slide sideways.
    float grip=(twoWheels ? 18.f : 4*handling::ContactGrip)*traction*(a.flats ? .54f : 1);
    if (sliding) turn*=1.45f;
    if (!twoWheels) {
        float maxYaw=grip/fmaxf(1,fabsf(a.speed));
        if (sliding) maxYaw=fminf(3.2f,1.45f*maxYaw);
        else {
            // Approximate front tyre scrub at saturation. Use the available
            // lock so increasing the stick cannot reduce the yaw limit.
            const float lock=handling::wheelAngle(1,h.lock,a.speed,0,traction,false,true);
            maxYaw*=h.loss*(1-h.loss*sinf(lock));
        }
        turn=fminf(maxYaw,fmaxf(-maxYaw,turn));
    }
    a.spin=approach(a.spin,turn,dt*(sliding ? 6 : 9));
    float delta=a.spin*dt,c=cosf(delta),s=sinf(delta);
    float side=a.lateral*c-a.speed*s;
    a.speed=a.speed*c+a.lateral*s;
    a.yaw=angle(a.yaw+delta);
    if (sliding) grip*=.28f*h.loss;
    else if (fabsf(side)>1) grip*=h.loss;
    a.lateral=approach(side,0,grip*dt);
    return false;
}
// Apply the same local roll to the body, wheels and rider.
void leanMatrix(float* m,float roll) {
    float c=cosf(roll),s=sinf(roll);
    for (int i=0;i<3;i++) {
        float x=m[i],y=m[4+i];
        m[i]=c*x-s*y; m[4+i]=s*x+c*y;
    }
}
void articulate(Actor& a) {
    for (unsigned i=Left;i<Components;i++) {
        if (bike(a) && (i==Right || i==RF || i==RR)) continue;
        auto p=rig(a).pivot[i];
        float turn=i==LF || i==RF ? a.wheelAngle : 0;
        if (bike(a) && i==Left) { turn=a.wheelAngle; p=rig(a).pivot[LF]; }
        if (!bike(a) && &a==door.car && i==unsigned(door.side<0 ? Left : Right)) turn=-door.side*a.hinge*1.22f;
        float spin=i>=LF ? -a.phase : 0;
        float s=sinf(turn),c=cosf(turn),u=sinf(spin),v=cosf(spin);
        float m[16]={};
        m[15]=1;
        auto base=a.place.matrix;
        // Compose steering and axle rotation in the leaned chassis basis.
        for (int j=0;j<3;j++) {
            float z=c*base[8+j]-s*base[j];
            m[j]=c*base[j]+s*base[8+j];
            m[4+j]=v*base[4+j]+u*z;
            m[8+j]=v*z-u*base[4+j];
            m[12+j]=base[12+j]+(base[j]-m[j])*p.x+(base[4+j]-m[4+j])*p.y+(base[8+j]-m[8+j])*p.z;
        }
        if (i>=LF && (a.flats&(1u<<(i-LF)))) {
            for (int k=1;k<16;k+=4) m[k]*=.76f;
            m[13]+=.24f*base[13];
        }
        memcpy(a.parts[i].matrix,m,sizeof m);
    }
}
Combat weapon;
// PSP has no VM. Mirror the bike subset of StuntStats (04FC, 07F1,
// 07F2) using measured ground travel and the supporting axle.
struct BalanceRun {
    Stunt active{},shown{};
    float remaining=0;
    void sample(const Actor& a,float travelled,float dt) {
        remaining=fmaxf(0,remaining-dt);
        if (!remaining) shown={};
        if (a.height || a.impactSpeed || !a.condition) { *this={}; return; }
        Balance kind=Balance::None;
        if (a.speed>1 && travelled>0) {
            if (a.pitch>.12f) kind=Balance::Wheelie;
            if (a.pitch<-.12f) kind=Balance::Stoppie;
        }
        if (kind!=Balance::None) {
            if (active.kind!=kind) {
                active={kind,0,0,0};
                shown={}; remaining=0;
            }
            active.seconds+=dt;
            active.metres+=travelled;
            if (active.seconds>=.2f) { shown=active; remaining=1.5f; }
        } else if (active.kind!=Balance::None && fabsf(a.pitch)<=.12f) {
            // Pay WHEEL once on a controlled landing. An interrupted
            // run still has a readout but cannot be cashed in later.
            bool wheelie=active.kind==Balance::Wheelie;
            if (active.seconds+.0001f>=(wheelie ? 5.f : 2.f)) {
                active.cash=unsigned(active.metres)/(wheelie ? 5 : 2);
                if (active.cash>999999-weapon.money) active.cash=999999-weapon.money;
                weapon.money+=active.cash;
                shown=active; remaining=2.5f;
            }
            active={};
        }
    }
};
BalanceRun balance;

unsigned minutes,chaos;
using wanted_rules::Crime;
unsigned wanted() { return wanted_rules::stars(chaos); }
wanted_rules::Queue<> crimes;
uint32_t crimeTime;
float crimeFraction;
void applyCrime(const wanted_rules::Report& event) {
    chaos=wanted_rules::score(chaos,event.type);
}
bool policeNear(float radius) {
    for (unsigned i=0;i<2;i++) {
        const auto& cop=people[6+i];
        const auto& car=cars[4+i];
        const auto& source=units[i].deployed ? cop : car;
        if (units[i].deployed ? cop.model!=Cop || cop.health<=0
                              : car.model!=Patrol || !car.condition || &car==driver) continue;
        if (fabsf(source.y-focus().y)<5 && separation(source,focus())<radius) return true;
    }
    return false;
}
void reportCrime(Crime crime,int victim) {
    const bool seen=policeNear(wanted_rules::radius(crime));
    crimes.add(crimeTime,crime,victim,false,seen,applyCrime);
    chaos=wanted_rules::detect(chaos,crime,seen);
}
float fraction;
// Standard skill rows of weapon.dat. The time between shots is the
// animation loop length at 30 Hz.
using combat_rules::stats;
constexpr combat_rules::Stats guns[WeaponCount]={
    {},stats(22),stats(23),stats(24),stats(28),stats(32),stats(25),stats(26),
    stats(27),stats(30),stats(31),{16,5,0,13,60,0}
};
// Restrict traces and lock-on to loaded collision geometry.
float shotRange() { return fminf(13.f,float(guns[weapon.selected].range)); }
float reloadDuration() { return combat_rules::reloadTicks(guns[weapon.selected])/60.f; }
constexpr float FloorTime=combat_rules::floorTicks/60.f;
bool prone(const Actor& a) {
    return a.knocked && a.health>0 && a.reaction<dir.duration[Fall]+FloorTime;
}
bool shotgun(Weapon id) { return id>=Shotgun && id<=Spas; }
bool rifle(Weapon id) { return id==AK47 || id==M4; }
unsigned reloadClip() { return rifle(weapon.selected) ? RifleLoad : shotgun(weapon.selected) ? ShellLoad : Reload; }
struct Ammo { unsigned loaded,reserve; };
Ammo inventory[WeaponCount];
void select(Weapon next) {
    if (weapon.selected) inventory[weapon.selected]={weapon.ammo,weapon.reserve};
    weapon.selected=next;
    auto set=inventory[next ? next : Pistol];
    weapon.ammo=set.loaded; weapon.reserve=set.reserve;
    weapon.flash=0;
}
struct Impact { Point at; Effect kind; float life; };
Impact impacts[6];
unsigned indexImpact;
void impact(Point at,Effect kind) {
    impacts[indexImpact++%6]={at,kind,.18f};
}
// CAEWeaponAudioEntity uses the same shot at different pitches for the
// Colt and Eagle, with separate low frequencies and a decaying tail.
void fireSound(Weapon id,float gain,float pan) {
    if (id==Silenced) { sfx::play(sfx::Quiet,.42f*gain,1,pan); return; }
    if (rifle(id) || shotgun(id)) {
        bool shell=shotgun(id);
        sfx::play(shell ? sfx::ShotgunShot : sfx::RifleShot,.53f*gain,1,pan);
        sfx::play(shell ? sfx::ShotgunLow : sfx::ShotLow,.29f*gain,1,pan);
        sfx::play(shell ? sfx::ShotgunTail : sfx::RifleTail,.21f*gain,1,pan);
        return;
    }
    bool smg=id==Uzi || id==Tec9;
    float pitch=id==Pistol ? 1.41421f : id==Eagle ? .94387f : id==Tec9 ? 1.26f : 1;
    sfx::play(smg ? sfx::Smg : sfx::Shot,.53f*gain,pitch,pan);
    sfx::play(smg ? sfx::SmgLow : sfx::ShotLow,.29f*gain,pitch,pan);
    if (!smg) sfx::play(sfx::ShotTail,.21f*gain,pitch,pan);
}
float panOf(const Actor& a) {
    float x=a.x-focus().x,z=a.z-focus().z;
    return .8f*(x*cosf(view.yaw)+z*sinf(view.yaw))/fmaxf(2,distance(x,z));
}
void vehicleSounds(bool brake) {
    // Reserve two voices for the player's engine and one each for
    // skidding, the nearest running vehicle and the nearest siren.
    bool running=driver && driver->model!=BMX && driver->condition;
    float speed=driver ? fabsf(driver->speed) : 0;
    float rev=0;
    if (running) {
        auto& h=rig(*driver);
        const auto& gear=ratios[driver->model-PedCount][driver->gear];
        rev=fminf(1,speed/(driver->gear ? gear.up : h.reverse));
    }
    bool green=driver && driver->model==PedCount;
    bool nrg=driver && driver->model==NRG;
    sfx::play(nrg ? sfx::NrgIdle : green ? sfx::GreenIdle : sfx::Idle,running ? .32f*(1-rev) : 0,1+.24f*rev,0,0);
    sfx::play(nrg ? sfx::NrgRev : green ? sfx::GreenRev : sfx::Rev,running ? .36f*rev : 0,.72f+.68f*rev,0,1);
    float slip=driver && driver->model!=BMX ? fmaxf(fabsf(driver->lateral),brake ? speed*.5f : 0) : 0;
    sfx::play(sfx::Skid,.32f*fminf(1,fmaxf(0,(slip-.6f)*.45f)),.85f+.06f*slip,0,2);
    float traffic=0,siren=0,carPan=0,sirenPan=0,pitch=1;
    sfx::Sound engine=sfx::Rev;
    for (auto& b:cars) if (b.model && b.model!=BMX && b.condition && &b!=driver) {
        float d=separation(focus(),b);
        if (onDuty(b) && wanted() && d<80) {
            float gain=.42f*(1-d/80)/(1+d*.06f);
            if (gain>siren) { siren=gain; sirenPan=panOf(b); }
        }
        if (fabsf(b.speed)<.5f || d>32) continue;
        float gain=.24f*(1-d/32)/(1+.2f*d);
        if (gain>traffic) {
            traffic=gain; carPan=panOf(b);
            pitch=.78f+fabsf(b.speed)*.022f;
            engine=b.model==NRG ? sfx::NrgRev : b.model==PedCount ? sfx::GreenRev : sfx::Rev;
        }
    }
    sfx::play(engine,traffic,pitch,carPan,3);
    sfx::play(sfx::Siren,siren,1,sirenPan,4);
}
// CAutomobile::VehicleDamage. Panel states select the original DFF atomics.
void panelHit(Actor& a,Point hit,bool heavy) {
    if (bike(a)) return;
    float x=hit.x-a.x,z=hit.z-a.z,c=cosf(a.yaw),s=sinf(a.yaw);
    float side=x*c+z*s,front=x*s-z*c;
    if (front>halfLength(a)*.6f) {
        if (heavy || hit.y-a.y<1.05f) vehicle_action::mark(a.panels,1u<<Hood);
        if (heavy || hit.y-a.y>=1.05f) vehicle_action::mark(a.panels,1u<<Glass);
    } else if (fabsf(front)<1.5f) vehicle_action::mark(a.panels,1u<<(side<0 ? Left : Right));
}
void dent(Actor& a,float speed,Point where,const Actor* source=nullptr,float nx=0,float nz=0) {
    if (&a==driver && bike(a) && speed>0) {
        // CBike::DamageKnockOffRider. The PSP contact solver is planar.
        const float s=sinf(a.yaw),c=cosf(a.yaw);
        const float weight=.6f*fabsf(nx*s-nz*c)+.45f*fabsf(nx*c+nz*s);
        a.impactSpeed=fmaxf(a.impactSpeed,speed*weight);
    }
    const auto& h=rig(a);
    const float intensity=speed*h.mass/50;
    if (intensity<=vehicle_damage::threshold(h.mass) || !a.condition) return;
    if (component(intensity,vehicle_damage::Part::Panel)) panelHit(a,where,intensity>h.mass*.2f);
    const bool playerSource=source && source==driver;
    int loss=int(vehicle_damage::healthLoss(intensity,h.mass,h.damage,&a==driver,playerSource,false));
    if (loss) a.playerDamage=playerSource;
    a.condition=vehicle_action::afterHit(a.condition,loss);
    if (&a==driver) sfx::play(sfx::Crash,fminf(.72f,speed*.06f));
    impact(where,Spark);
}
struct Velocity { float x,z; };
Velocity velocity(const Actor& a) {
    float s=sinf(a.yaw),c=cosf(a.yaw);
    return {s*a.speed+c*a.lateral,-c*a.speed+s*a.lateral};
}
void impulse(Actor& a,float x,float z) {
    float s=sinf(a.yaw),c=cosf(a.yaw);
    a.speed+=x*s-z*c;
    a.lateral+=x*c+z*s;
}
// Three discs per body, matching the terrain probes. Resolve only the
// deepest contact and preserve velocity tangent to the impact.
void collide(Actor& a,Actor& b,float dt) {
    if (fabsf(a.y-b.y)>2 || fabsf(a.x-b.x)>6 || fabsf(a.z-b.z)>6) return;
    Velocity v=velocity(a),w=velocity(b);
    float ax=sinf(a.yaw),az=-cosf(a.yaw),bx=sinf(b.yaw),bz=-cosf(b.yaw);
    float dx=a.x-b.x+(v.x-w.x)*dt,dz=a.z-b.z+(v.z-w.z)*dt;
    float radius=halfWidth(a)+halfWidth(b)-.06f;
    float best=radius*radius,nx=0,nz=0,arm=0;
    float la=bike(a) ? .65f : 1.5f,lb=bike(b) ? .65f : 1.5f;
    for (float i:{-la,0.f,la}) for (float j:{-lb,0.f,lb}) {
        float x=dx+i*ax-j*bx,z=dz+i*az-j*bz,d=x*x+z*z;
        if (d<best) { best=d; nx=x; nz=z; arm=i; }
    }
    if (best>=radius*radius || best<.000001f) return;
    float d=sqrtf(best);
    nx/=d; nz/=d;
    float closing=(w.x-v.x)*nx+(w.z-v.z)*nz;
    if (closing<=0) return;
    float share=rig(b).mass/(rig(a).mass+rig(b).mass);
    float kick=closing*1.22f,da=kick*share,db=kick-da;
    impulse(a,nx*da,nz*da);
    impulse(b,-nx*db,-nz*db);
    a.spin+=arm*(ax*nz-az*nx)*fminf(da*.08f,.9f);
    b.recoil=.65f;
    Point hit{a.x+arm*ax-nx,a.y+.75f,a.z+arm*az-nz};
    dent(a,da,hit,&b,nx,nz);
    dent(b,db,hit,&a,-nx,-nz);
}
void roll(Actor& a,float dt) {
    auto v=velocity(a);
    float dx=v.x*dt,dz=v.z*dt;
    WallContact wall;
    bool blocked=moveTerrain(a.x,a.y,a.z,dx,dz,a.yaw,true,a.height,&wall,bike(a));
    if (a.height>0 && a.vertical>0) {
        float from[]={a.x,-a.z,a.y+1.65f},to[]={a.x,-a.z,a.y+1.65f+a.height};
        col::Hit roof;
        if (col::castSegment(from,to,roof)) {
            a.height*=roof.t;
            a.vertical=0;
        }
    }
    float d=distance(wall.x,wall.z);
    if (d>.00001f) {
        float nx=wall.x/d,nz=wall.z/d;
        float closing=-v.x*nx-v.z*nz;
        impulse(a,1.12f*closing*nx,1.12f*closing*nz);
        dent(a,closing,{a.x-2*nx,a.y+.7f,a.z-2*nz},nullptr,nx,nz);
    } else if (blocked) a.speed=a.lateral=0;
    a.phase=fmodf(a.phase+a.speed*dt/(a.model==BMX ? .27f : a.model==NRG ? .34f : .35f),6.283185f);
}
unsigned strike,combo;
Actor* stompTarget;
float strikeLength;
float actionTime,cooldown;
bool contact;
Actor* target;
struct DriveBy {
    DriveAim direction;
    Weapon previous;
    float pose;
    int side() const { return direction==DriveAim::Left ? -1 : direction==DriveAim::Right ? 1 : 0; }
    bool active() const { return direction!=DriveAim::Off; }
    float heading() const { return driver->yaw+side()*1.5707963f; }
    void cancel() {
        if (!active()) return;
        select(previous);
        *this={};
        weapon.aiming=weapon.locked=weapon.reloading=false;
        actionTime=cooldown=0;
        target=nullptr;
    }
    void update(Controls& in,float dt) {
        if (!driver || driver->model==BMX || !driver->condition || behind || in.look ||
            in.direction==DriveAim::Cancel || in.enter || !hero.health || busted) {
            cancel();
            return;
        }
        if (in.direction!=DriveAim::Off && (in.direction!=DriveAim::Forward || bike(*driver))) {
            if (!active()) {
                // ENSURE_PLAYER_HAS_DRIVE_BY_WEAPON uses the SMG slot.
                Weapon id=weapon.selected==Tec9 ? Tec9 : Uzi;
                auto available=[&](Weapon w) {
                    return w==weapon.selected ? weapon.ammo || weapon.reserve :
                        inventory[w].loaded || inventory[w].reserve;
                };
                if (!available(id)) id=id==Uzi ? Tec9 : Uzi;
                if (!available(id)) return;
                previous=weapon.selected;
                select(id);
            }
            if (direction!=in.direction) pose=0;
            direction=in.direction;
        }
        if (active()) {
            pose=fminf(1,pose+dt/dir.duration[CarLeft]);
            in.aim=true;
            in.attack=in.attack && pose>=1;
            in.swap=0;
        }
    }
};
DriveBy driveBy;
Point shotOrigin() {
    if (!driver) return {hero.x,hero.y+1.42f,hero.z};
    auto seat=rig(*driver).pivot[0];
    float s=sinf(driver->yaw),c=cosf(driver->yaw);
    float x=bike(*driver) ? 0 : -seat.x;
    return {driver->x+c*x-s*seat.z,driver->y+seat.y+.56f,driver->z+s*x+c*seat.z};
}
bool freeAim;
float aimPitch;
bool clearShot(Point ped,bool report=false,const Point* start=nullptr,Point* intersection=nullptr) {
    auto origin=start ? *start : shotOrigin();
    float from[]={origin.x,-origin.z,origin.y},to[]={ped.x,-ped.z,ped.y+1.18f};
    col::Hit hit;
    float closest=col::castSegment(from,to,hit) ? hit.t : 1;
    Actor* struck=nullptr;
    Effect kind=Dust;
    // Segment against the oriented footprint of each car.
    for (auto& car:cars) if (car.model && &car!=driver) {
        float s=sinf(car.yaw),c=cosf(car.yaw);
        float dx=origin.x-car.x,dz=origin.z-car.z,x=ped.x-origin.x,z=ped.z-origin.z;
        float lo=0,hi=1;
        auto slab=[&](float start,float delta,float radius) {
            if (fabsf(delta)<.00001f) return fabsf(start)<radius;
            float a=(-radius-start)/delta,b=(radius-start)/delta;
            lo=fmaxf(lo,fminf(a,b)); hi=fminf(hi,fmaxf(a,b));
            return lo<=hi;
        };
        if (slab(dx*c+dz*s,x*c+z*s,halfWidth(car)) && slab(dx*s-dz*c,x*s-z*c,halfLength(car)) &&
            slab(from[2]-car.y-.8f,to[2]-from[2],.8f) && lo<closest) {
            closest=lo; struck=&car;
            kind=Spark;
        }
    }
    Point surface{origin.x+(ped.x-origin.x)*closest,from[2]+(to[2]-from[2])*closest,
                  origin.z+(ped.z-origin.z)*closest};
    if (intersection) *intersection=surface;
    if (closest<1 && report) {
        if (struck) {
            if (onDuty(*struck)) reportCrime(weapon.selected ? Crime::ShootCop : Crime::AssaultCop,-1-int(struck-cars));
            int loss=weapon.selected ? guns[weapon.selected].damage : 5;
            struck->playerDamage=true;
            if (weapon.selected && !bike(*struck)) {
                float c=cosf(struck->yaw),s=sinf(struck->yaw);
                float x=surface.x-struck->x,z=surface.z-struck->z;
                for (unsigned k=LF;k<=RR;k++) {
                    auto p=rig(*struck).pivot[k];
                    float u=x*c+z*s-p.x,v=z*c-x*s-p.z,h=surface.y-struck->y-p.y;
                    if (fabsf(u)>.32f || v*v+h*h>.37f*.37f) continue;
                    unsigned bit=1u<<(k-LF);
                    if (vehicle_action::puncture(struck->flats,bit)) sfx::play(sfx::Crash,.44f,1.6f);
                    impact(surface,Dust);
                    weapon.hit=.18f;
                    return false;
                }
            }
            panelHit(*struck,surface,false);
            struck->condition=vehicle_action::afterHit(struck->condition,loss);
        }
        float t=fmaxf(0,closest-.005f);
        impact({origin.x+(ped.x-origin.x)*t,from[2]+(to[2]-from[2])*t,origin.z+(ped.z-origin.z)*t},kind);
    }
    return closest>=1;
}
bool visible(const Actor& p) { return clearShot({p.x,p.y,p.z}); }
Actor* floorTarget(float heading) {
    Actor* best=nullptr;
    float range=melee::REACH+.3f;
    float sn=sinf(heading),cs=cosf(heading);
    for (auto& p:people) {
        if (!p.model || !prone(p) || fabsf(p.y-hero.y)>1.f) continue;
        float x=p.x-hero.x,z=p.z-hero.z,along=x*sn-z*cs;
        if (!combat_rules::floorReach(along,x*cs+z*sn,range) || !visible(p)) continue;
        best=&p;
        range=fabsf(along);
    }
    return best;
}
Actor* acquire(float heading,float range,float cone,bool standing=false) {
    auto origin=shotOrigin();
    Actor* best=nullptr;
    float score=1e9f;
    for (auto& p:people) {
        if (!p.model || p.health<=0 || (standing && p.knocked) || fabsf(p.y-focus().y)>2) continue;
        float dx=p.x-origin.x,dz=p.z-origin.z,d=distance(dx,dz);
        if (d>range || d<.01f) continue;
        float error=fabsf(angle(atan2f(dx,-dz)-heading));
        float rank=d+error*range-(target==&p ? 2.f : 0);
        if (error>cone || rank>=score || !visible(p)) continue;
        best=&p; score=rank;
    }
    return best;
}
void fight(Controls,float,bool);
// Separate the temper roll from route selection, as in PC pedestrians.cpp.
unsigned seed=17;
unsigned roll(unsigned limit) {
    seed=1664525*seed+1013904223;
    return (seed>>8)%limit;
}
struct Reward {
    Actor item;
    float life;
    unsigned amount;
};
Reward rewards[12];
void drop(const Actor& p,unsigned model,unsigned amount,float side) {
    if (!amount) return;
    auto* slot=rewards;
    for (auto& r:rewards) if (r.life<slot->life) slot=&r;
    auto& a=slot->item;
    a={};
    a.model=model;
    a.x=p.x; a.y=p.y; a.z=p.z;
    moveTerrain(a.x,a.y,a.z,side,0,0,false);
    a.y+=.32f;
    slot->life=30;
    slot->amount=amount;
}
void collect(float dt) {
    for (auto& r:rewards) if (r.life>0) {
        auto& a=r.item;
        r.life-=dt;
        a.yaw=angle(a.yaw+dt*2);
        if (r.life>29.25f || driver || door.car || !hero.health ||
            fabsf(a.y-hero.y)>1.4f || separation(hero,a)>1) continue;
        if (a.model==Cash) weapon.money=unsigned(fminf(999999,weapon.money+r.amount));
        else {
            auto& reserve=weapon.selected==Pistol ? weapon.reserve : inventory[Pistol].reserve;
            if (reserve==99) continue;
            reserve=unsigned(fminf(99,reserve+r.amount));
            if (!weapon.selected) weapon.reserve=reserve;
        }
        r.life=0;
    }
}
void respond(Actor& p,bool shots,bool struck) {
    if (!p.model || p.health<=0) return;
    if (struck || !p.hostile) p.hostile=(struck && p.brave && (!shots || p.rounds)) || (shots && p.rounds);
    p.alert=p.hostile ? 14 : 6;
    p.wait=fmaxf(p.wait,struck ? 1.15f : .85f);
    if (struck) p.swing=0;
}
void hurt(int amount) {
    if (hero.health<=0 || hero.reaction || driver || door.car) return;
    hero.health=hero.health>amount ? hero.health-amount : 0;
    weapon.health=hero.health;
    hero.reaction=.001f;
    pendingDoor=false;
    jumpTime=lift=0; jumping=false;
    fight({},0,false);
    pedmove::reset(motion);
}
// Match the unskilled rider impulse threshold in pc_car. Finish the
// substep before changing focus so subsequent contacts use the right body.
void eject(Actor& a,Velocity v) {
    float impactSpeed=a.impactSpeed;
    driver=nullptr;
    ride=0;
    hero.x=a.x; hero.y=a.y; hero.z=a.z; hero.yaw=a.yaw; hero.speed=0;
    hurt(int(lroundf(vehicle_damage::fallDamage(impactSpeed*12,true))));
    float side=a.lean<0 ? -1.f : 1.f;
    tumble={.001f,.58f*v.x+side*2*cosf(a.yaw),.58f*v.z+side*2*sinf(a.yaw),a.height+.38f,2.5f};
    a.height=a.vertical=a.pitch=a.pitchRate=a.lean=a.impactSpeed=0;
    a.recoil=.65f;
    a.speed*=.35f;
    a.lateral*=.35f;
    active=previous={}; remaining=0;
}
void bailOut(Actor& a,Point out,int side) {
    auto v=velocity(a);
    float speed=distance(a.speed,a.lateral);
    driver=nullptr; ride=0;
    hero.x=out.x; hero.y=out.y; hero.z=out.z; hero.yaw=a.yaw; hero.speed=0;
    // A clean rollout locks input through get-up without a fixed HP loss.
    hero.reaction=.001f;
    pedmove::reset(motion);
    tumble={.001f,.68f*v.x+side*cosf(a.yaw),.68f*v.z+side*sinf(a.yaw),.12f,1.1f,
            bike(a) ? BikeFall : side<0 ? RollLeft : RollRight};
    a.pitch=a.pitchRate=a.lean=0;
    a.recoil=fminf(4,speed/5);
    if (!bike(a)) sfx::play(sfx::DoorOpen,.47f);
}
void pullDriver(Actor& car) {
    auto& p=people[8+(&car-cars)];
    crimes.forget(2+int(&p-people));
    car.occupied=false;
    reportCrime(Crime::Theft,-1-int(&car-cars));
    p={}; p.model=2; p.displaced=true;
    p.x=door.out.x; p.z=door.out.z; p.y=door.out.y; p.yaw=car.yaw;
    float c=cosf(car.yaw),s=sinf(car.yaw);
    moveTerrain(p.x,p.y,p.z,c*dir.landing.x-s*dir.landing.z,s*dir.landing.x+c*dir.landing.z,car.yaw,false);
    p.jacked=.001f;
    p.brave=peds::fightsBack(dir.temper[p.model],roll(100));
    respond(p,false,true);
    sfx::play(sfx::PedHit,.45f);
}
void slideRider(float dt) {
    auto& f=tumble;
    f.time+=dt;
    f.vertical-=9.81f*dt;
    f.height=fmaxf(0,f.height+f.vertical*dt);
    float speed=distance(f.vx,f.vz);
    if (speed>.01f) {
        float drag=f.height ? 2 : 16;
        float scale=fmaxf(0,1-dt*drag/speed);
        // Clip the slide against other vehicles, permitting movement out
        // of an existing overlap with the bike we just left.
        for (auto& b:cars) if (b.model && fabsf(hero.y+f.height-b.y)<1.6f) {
            float s=sinf(b.yaw),c=cosf(b.yaw),x=hero.x-b.x,z=hero.z-b.z;
            float u=x*c+z*s,w=x*s-z*c;
            float du=(f.vx*c+f.vz*s)*dt,dw=(f.vx*s-f.vz*c)*dt;
            float width=halfWidth(b)+.21f,length=halfLength(b)+.21f;
            if (fabsf(u+du)>=width || fabsf(w+dw)>=length) continue;
            if (fabsf(u)>=width) { f.vx-=c*du/dt; f.vz-=s*du/dt; }
            if (fabsf(w)>=length) { f.vx-=s*dw/dt; f.vz+=c*dw/dt; }
        }
        if (moveTerrain(hero.x,hero.y,hero.z,f.vx*dt,f.vz*dt,hero.yaw,false,f.height)) scale=0;
        f.vx*=scale; f.vz*=scale;
    }
}
// CExplosion::AddExplosion (EXPLOSION_CAR), matching pc_heavy::vehicleBlast.
float blastPower(const Actor& source,const Actor& other) {
    float dx=other.x-source.x,dy=other.y-source.y,dz=other.z-source.z;
    float r2=dx*dx+dy*dy+dz*dz;
    if (r2>=vehicle_action::BlastRadius*vehicle_action::BlastRadius) return 0;
    float from[]={source.x,-source.z,source.y+.9f},to[]={other.x,-other.z,other.y+.9f};
    col::Hit wall;
    if (r2>.01f && col::castSegment(from,to,wall) && wall.t<.98f) return 0;
    return vehicle_action::blastPower(sqrtf(r2));
}
void blast(Actor& a) {
    float gain=1/(1+.095f*separation(a,focus())),pan=panOf(a);
    sfx::play(sfx::Explosion,gain*.75f,1,pan);
    sfx::play(sfx::BlastBass,gain*.41f,1,pan);
    if (a.playerDamage) {
        if (a.model==Cash+Grenade) reportCrime(Crime::Explosion,1);
        else reportCrime(Crime::Wreck,-1-int(&a-cars));
    }
    if (a.model==Patrol) units[&a-cars-4].deployed=true;

    // Resolve the seat before detaching the player. While driving the
    // hidden pedestrian still has the coordinates of the entry point.
    const bool seated=driver==&a || (door.car==&a && door.exiting && door.action!=Stage::Close);
    int loss=seated ? vehicle_action::occupantDamage(hero.health,0) : int(blastPower(a,focus())+.5f);
    if (seated || door.car==&a || (loss>=hero.health && (driver || door.car))) {
        if (driver) {
            hero.x=driver->x; hero.y=driver->y; hero.z=driver->z; hero.yaw=driver->yaw;
            driver=nullptr;
        }
        if (door.car) door.car->hinge=0;
        door={}; ride=0;
    }
    if (loss && hero.health) {
        if (driver || door.car) {
            hero.health-=loss;
            weapon.health=hero.health;
        } else {
            hero.reaction=0;
            hurt(loss);
        }
    }
    for (auto& p:people) if (p.model && p.health>0) {
        int amount=int(blastPower(a,p)+.5f);
        if (!amount) continue;
        p.health=p.health>amount ? p.health-amount : 0;
        p.reaction=.001f; p.speed=p.swing=0;
        p.yaw=atan2f(a.x-p.x,p.z-a.z);
        if (!p.health && target==&p) { target=nullptr; weapon.locked=false; }
        if (p.health) respond(p,true,a.playerDamage);
    }
    for (auto& b:cars) if (&b!=&a && b.model && !b.wreck) {
        int amount=vehicle_action::blastDamage(blastPower(a,b));
        if (!amount) continue;
        b.condition=vehicle_action::afterHit(b.condition,amount);
        b.playerDamage|=a.playerDamage;
    }
}
void explode(Actor& a) {
    if (a.wreck) return;
    a.wreck=vehicle_action::WreckSeconds;
    a.occupied=false;
    a.condition=0;
    a.speed=a.lateral=a.recoil=a.spin=a.hinge=0;
    blast(a);
}
float plumeTime;
void fires(float dt) {
    plumeTime=fmodf(plumeTime+dt,60);
    // Age all fires before applying blast damage so slot order cannot
    // advance the next car's countdown in the same frame.
    for (auto& a:cars) if (a.model) {
        if (a.wreck>0) {
            a.wreck-=dt;
            if (a.wreck<=0) {
                if (a.model==Patrol) {
                    unsigned i=&a-cars-4;
                    // A deployed officer can outlive the wreck. Keep the
                    // unit slot until the officer leaves the active area.
                    if (people[6+i].model && separation(people[6+i],focus())<32) {
                        a.wreck=.5f;
                        continue;
                    }
                    if (target==&people[6+i]) { target=nullptr; weapon.locked=false; }
                    people[6+i]={}; units[i]={};
                }
                a={};
            }
        } else if (a.model!=BMX && a.condition<vehicle_action::FireThreshold)
            vehicle_action::advanceFire(a.burn,dt,float(vehicle_action::FuseSeconds));
        else a.burn=0;
    }
    for (auto& a:cars) if (a.model && !a.wreck && a.burn>=vehicle_action::FuseSeconds) explode(a);
    float volume=0,pan=0;
    for (auto& a:cars) if (a.model && a.burn && (!a.wreck || a.wreck>16)) {
        float d=separation(a,focus());
        float gain=.38f*fmaxf(0,1-d/32)/(1+.16f*d);
        if (gain>volume) { volume=gain; pan=panOf(a); }
    }
    sfx::play(sfx::FireLoop,volume,1,pan,5);
}
void plume(const Actor& a,const Camera& c) {
    if (!a.model || a.model==BMX || a.condition>=600 || (a.wreck && a.wreck<10)) return;
    float dx=a.x-c.x,dz=a.z-c.z;
    if (dx*dx+dz*dz>45*45) return;
    float s=sinf(a.yaw),co=cosf(a.yaw);
    float x=a.x+1.55f*s,z=a.z-1.55f*co;
    float t=plumeTime+float(&a-cars)*.17f;
    for (int j=0;j<6;j++) {
        float age=fmodf(t*.75f+j/6.f,1);
        float drift=.25f*sinf(t*4+j)+age*.5f;
        effect(c,{x+drift-s*age*.18f*a.speed,a.y+1.05f+age*(a.burn ? 3.2f : 1.5f),
                  z+co*age*.18f*a.speed},Smoke,(1-age)*(a.burn ? 1.f : .45f));
    }
    if (!a.burn || (a.wreck && a.wreck<=16)) return;
    for (int j=0;j<10;j++) {
        float age=fmodf(t*2+j*.1f,1),side=.47f*sinf(j*2.4f+t*3);
        effect(c,{x+side*co+.16f*sinf(j*4.f),a.y+1+age*1.15f,z+side*s+.15f*cosf(j*3.f)},Flame,1-age);
    }
    if (a.wreck>19.35f) {
        float life=(a.wreck-19.35f)/.65f;
        for (int j=0;j<9;j++) {
            float r=(1-life)*2.4f;
            effect(c,{a.x+r*cosf(j*2.4f),a.y+.8f+r*(.3f+j%3*.4f),a.z+r*sinf(j*2.4f)},Blast,life);
        }
    }
}
bool respondStep(Actor& p,float dt,const Point* doorGoal=nullptr) {
    if (!p.alert) return false;
    bool officer=p.model==Cop;
    auto& victim=focus();
    float d=separation(victim,p);
    p.alert=fmaxf(0,p.alert-dt);
    if (!p.alert || (!officer && ((!p.displaced && (driver || door.car)) || d>13)) || !hero.health || fabsf(p.y-victim.y)>2) {
        p.alert=p.swing=0; p.hostile=false;
        return false;
    }
    bool ranged=p.rounds && p.hostile && (!officer || (wanted()>=2 && !driver && !door.car));
    bool fightingCar=p.displaced && driver && !bike(*driver) && fabsf(driver->speed)<1;
    float reach=fightingCar ? 1.85f : ranged ? 10.f : 1.35f;
    p.wait=fmaxf(0,p.wait-dt);
    float heading=atan2f(victim.x-p.x,p.z-victim.z);
    if (p.swing>0) {
        float duration=dir.duration[p.shooting ? Fire : Punch];
        float impact=duration*.42f;
        if (p.swing<impact && p.swing+dt>=impact) {
            if (p.shooting) {
                --p.rounds; p.flash=.075f;
                fireSound(Pistol,.75f/(1+.12f*d),panOf(p));
            } else if (d<=reach+.15f) sfx::play(sfx::Punch,.45f);
            if (d<=reach+.15f && fabsf(angle(heading-p.yaw))<.75f && visible(p)) {
                if (fightingCar && driver->condition>0) {
                    panelHit(*driver,{p.x,p.y+1,p.z},false);
                    driver->condition=vehicle_action::afterHit(driver->condition,4);
                } else hurt(p.shooting ? (officer ? 7 : 12) : 9);
            }
        }
        p.swing+=dt;
        if (p.swing>=duration) p.swing=0;
        return true;
    }
    if ((!officer || ranged) && p.hostile && d<=reach && visible(p)) {
        p.speed=0; p.yaw=heading;
        if (!p.wait) {
            p.swing=.001f; p.shooting=ranged;
            // CTaskSimpleFightingControl, scaled by the PED fight rate.
            p.wait=2*(.25f+roll(100)*.01f)/(.3f+dir.fightRate[p.model]*.0175f);
        }
        return true;
    }
    if (doorGoal) heading=atan2f(doorGoal->x-p.x,p.z-doorGoal->z);
    if (officer && !visible(p)) {
        // Walk along the nearest side to the bumper before cutting across.
        for (auto& b:cars) if (b.model && &b!=driver && separation(p,b)<3.6f) {
            float c=cosf(b.yaw),s=sinf(b.yaw);
            float x=(p.x-b.x)*c+(p.z-b.z)*s,z=(p.z-b.z)*c-(p.x-b.x)*s;
            float tx=(victim.x-b.x)*c+(victim.z-b.z)*s,tz=(victim.z-b.z)*c-(victim.x-b.x)*s;
            if (fabsf(z)<2.9f && x*tx<fabsf(x)*1.3f && fabsf(x)>1) {
                float dx=copysignf(1.55f,x)-x,dz=copysignf(3.1f,tz)-z;
                heading=atan2f(c*dx-s*dz,-s*dx-c*dz);
                break;
            }
        }
    }
    p.yaw=angle(heading+(p.hostile ? 0 : 3.141593f)+p.detour);
    p.speed=officer ? 4.7f : p.hostile ? 3.15f : 4.5f;
    float step=p.speed*dt,dx=step*sinf(p.yaw),dz=-step*cosf(p.yaw);
    bool blocked=false;
    for (auto& b:cars) if (b.model && fabsf(p.y-b.y)<2) {
        float x=p.x+dx-b.x,z=p.z+dz-b.z,c=cosf(b.yaw),s=sinf(b.yaw);
        if (fabsf(x*c+z*s)<halfWidth(b)+.27f && fabsf(x*s-z*c)<halfLength(b)+.3f && distance(x,z)<separation(p,b)) blocked=true;
    }
    for (auto& b:people) if (&b!=&p && b.model && b.health>0 &&
        distance(p.x+dx-b.x,p.z+dz-b.z)<fminf(.6f,separation(p,b))) blocked=true;
    if (blocked || moveTerrain(p.x,p.y,p.z,dx,dz,p.yaw,false)) {
        // Try the other shoulder when the current side is also obstructed.
        p.detour=p.detour>1.f ? -1.55f : 1.55f;
    }
    else {
        p.phase=fmodf(p.phase+step/dir.model[p.model].run.stride,1);
        p.detour=approach(p.detour,0,dt*2);
    }
    return true;
}
void damage(Actor* p,int amount,bool knock=false) {
    if (weapon.selected && weapon.selected!=Silenced) for (auto& other:people) {
        if (&other!=p && other.model && other.health>0 && !other.alert &&
            separation(focus(),other)<12 && visible(other)) respond(other,true,false);
    }
    if (!p) return;
    reportCrime(p->model==Cop ? (weapon.selected ? Crime::ShootCop : Crime::AssaultCop)
                              : (weapon.selected ? Crime::Shooting : Crime::Assault),2+int(p-people));
    respond(*p,weapon.selected,true);
    p->health=p->health>amount ? p->health-amount : 0;
    // A floor hit extends the hold without replaying the fall from standing.
    bool down=p->knocked;
    p->knocked=down || knock;
    p->reaction=down ? dir.duration[Fall] : .001f;
    p->swing=0;
    p->speed=0;
    p->yaw=atan2f(focus().x-p->x,p->z-focus().z);
    weapon.hit=.17f;
    if (p->health<=0) { target=nullptr; weapon.locked=false; }
}
struct Projectile {
    Actor item;
    Point velocity;
    float fuse,blast;
};
Projectile grenades[3];
float throwSpeed;

void launch() {
    for (auto& g:grenades) if (!g.fuse && !g.blast) {
        auto& a=g.item;
        a={}; a.model=Cash+Grenade; a.playerDamage=true;
        a.x=hero.x; a.y=hero.y+1.5f; a.z=hero.z;
        g.velocity={throwSpeed*sinf(yaw),3.4f,-throwSpeed*cosf(yaw)};
        g.fuse=2.5f;
        --weapon.ammo;
        sfx::play(sfx::Swipe,.4f);
        return;
    }
}
void projectiles(float dt) {
    for (auto& g:grenades) {
        g.blast=fmaxf(0,g.blast-dt);
        if (!g.fuse) continue;
        auto& a=g.item;
        auto& v=g.velocity;
        for (float left=fminf(dt,g.fuse);left>0;) {
            float h=fminf(left,1.f/60);
            left-=h;
            v.y-=9.81f*h;
            float from[]={a.x,-a.z,a.y},to[]={a.x+h*v.x,-a.z-h*v.z,a.y+h*v.y};
            col::Hit hit;
            if (col::castSegment(from,to,hit)) {
                float dot=v.x*hit.nx-v.z*hit.ny+v.y*hit.nz;
                float pad=dot>0 ? -.035f : .035f;
                a.x=hit.x+pad*hit.nx; a.z=-hit.y-pad*hit.ny; a.y=hit.z+pad*hit.nz;
                v={.55f*v.x-.81f*dot*hit.nx,.55f*v.y-.81f*dot*hit.nz,.55f*v.z+.81f*dot*hit.ny};
                if (fabsf(hit.nz)>.8f && fabsf(v.y)<.4f) { v={}; break; }
            } else {
                bool blocked=false;
                for (auto& b:cars) if (b.model && to[2]>b.y && to[2]<b.y+1.6f) {
                    float x=to[0]-b.x,z=-to[1]-b.z,s=sinf(b.yaw),c=cosf(b.yaw);
                    if (fabsf(x*c+z*s)<halfWidth(b) && fabsf(x*s-z*c)<halfLength(b)) {
                        if (a.y>=b.y+1.6f) v.y=-.26f*v.y;
                        else { v.x*=-.3f; v.z*=-.3f; }
                        blocked=true;
                        break;
                    }
                }
                if (!blocked) { a.x=to[0]; a.z=-to[1]; a.y=to[2]; }
            }
            a.yaw+=h*9;
        }
        g.fuse=fmaxf(0,g.fuse-dt);
        if (!g.fuse) { blast(a); g.blast=.45f; }
    }
}
void scatter() {
    unsigned pellets=combat_rules::pellets(guns[weapon.selected].type);
    float s=sinf(yaw),c=cosf(yaw);
    float slope=target ? (target->y-hero.y-.24f)/fmaxf(.1f,separation(hero,*target)) : 0;
    unsigned hits[sizeof people/sizeof *people]={};
    for (unsigned k=0;k<pellets;k++) {
        float radius=.05f*sqrtf(float(k)/pellets);
        float side=radius*cosf(k*2.4f),up=slope+radius*sinf(k*2.4f);
        float depth=shotRange();
        Actor* nearest=nullptr;
        for (auto& p:people) if (p.model && p.health>0) {
            float x=p.x-hero.x,z=p.z-hero.z,d=x*s-z*c;
            if (d<=0 || d>depth || fabsf(x*c+z*s-side*d)>.31f ||
                fabsf(hero.y+.42f+up*d-p.y)>.70f) continue;
            nearest=&p; depth=d;
        }
        Point end={hero.x+(s+c*side)*depth,hero.y+.24f+up*depth,hero.z+(s*side-c)*depth};
        if (clearShot(end,true) && nearest) ++hits[nearest-people];
    }
    bool any=false;
    for (auto& p:people) if (unsigned count=hits[&p-people]) {
        impact({p.x,p.y+1.18f,p.z},Contact);
        damage(&p,combat_rules::damage(guns[weapon.selected],count));
        any=true;
    }
    if (!any) damage(nullptr,0);
}
Camera camera();
// Trace the reticle first, then verify the shot from the shooter so an
// offset shoulder camera cannot shoot around cover.
void fireManual() {
    Camera eye=camera();
    Point start{eye.x,eye.y,eye.z};
    float s=sinf(yaw),c=cosf(yaw),cp=cosf(aimPitch),sp=sinf(aimPitch);
    unsigned hits[sizeof people/sizeof *people]={};
    unsigned pellets=combat_rules::pellets(guns[weapon.selected].type);
    for (unsigned k=0;k<pellets;k++) {
        float radius=.05f*sqrtf(float(k)/pellets);
        float side=radius*cosf(k*2.4f),up=radius*sinf(k*2.4f);
        Point ray{s*(cp-up*sp)+c*side,sp+up*cp,-c*(cp-up*sp)+s*side};
        float depth=shotRange()+eyeDistance;
        Actor* victim=nullptr;
        for (auto& p:people) if (p.model && p.health>0) {
            float x=p.x-eye.x,z=p.z-eye.z;
            float t=(x*ray.x+z*ray.z)/(ray.x*ray.x+ray.z*ray.z);
            if (t<=eyeDistance || t>=depth || distance(x-t*ray.x,z-t*ray.z)>.31f ||
                fabsf(eye.y+t*ray.y-p.y-.94f)>.92f) continue;
            victim=&p; depth=t;
        }
        Point end{eye.x+depth*ray.x,eye.y+depth*ray.y-1.18f,eye.z+depth*ray.z},hit;
        if (!clearShot(end,false,&start,&hit)) {
            victim=nullptr;
            end={hit.x+.03f*ray.x,hit.y+.03f*ray.y-1.18f,hit.z+.03f*ray.z};
        }
        if (clearShot(end,true) && victim) {
            ++hits[victim-people];
            impact(hit,Contact);
        }
    }
    bool any=false;
    for (auto& p:people) if (hits[&p-people]) {
        damage(&p,combat_rules::damage(guns[weapon.selected],hits[&p-people]));
        any=true;
    }
    if (!any) damage(nullptr,0);
}
void fight(Controls in,float dt,bool enabled) {
    if (!enabled || !in.aim || driver || in.swap || !weapon.selected || weapon.selected==Grenade) freeAim=false;
    else if (in.freeAim && !freeAim) {
        freeAim=true;
        aimPitch=0;
    }
    if (freeAim) {
        yaw=angle(yaw+in.side*fabsf(in.side)*dt*2.25f);
        aimPitch=fmaxf(-1.25f,fminf(1.25f,aimPitch+in.forward*fabsf(in.forward)*dt*1.55f));
    }
    weapon.hit=fmaxf(0,weapon.hit-dt);
    weapon.flash=fmaxf(0,weapon.flash-dt);
    cooldown=fmaxf(0,cooldown-dt);
    if (cooldown<.00001f) cooldown=0;
    if (!enabled || (in.swap && !cooldown)) {
        if (enabled) select(Weapon((unsigned(weapon.selected)+(in.swap>0 ? 1u : WeaponCount-1u))%WeaponCount));
        weapon.aiming=weapon.locked=weapon.reloading=contact=false;
        combo=melee::MOVE_GROUND; stompTarget=nullptr;
        target=nullptr;
        actionTime=cooldown=0;
        if (!enabled) return;
    }
    if (weapon.reloading) {
        actionTime+=dt;
        if (actionTime+.00001f>=reloadDuration()) {
            unsigned transfer=combat_rules::magazine(weapon.reserve,guns[weapon.selected].capacity);
            weapon.reserve-=transfer; weapon.ammo=transfer;
            weapon.reloading=false; actionTime=0;
            return;
        }
    }
    const bool sprint=!driver && in.fast && (in.side || in.forward) && !crouching;
    weapon.aiming=in.aim && !weapon.reloading && !sprint;
    const float range=shotRange();
    float heading=driver ? driveBy.heading() : yaw;
    auto origin=shotOrigin();
    target=weapon.aiming && combat_rules::assisted(false,freeAim) ? acquire(heading,weapon.selected ? range : 2.f,driver ? .2f : .85f,!weapon.selected) : nullptr;
    weapon.locked=target!=nullptr;
    if (target) heading=atan2f(target->x-origin.x,origin.z-target->z);
    if (!driver) yaw=heading;
    if (!driver && (weapon.aiming || in.attack || cooldown>0)) hero.yaw=yaw;
    if (weapon.selected) {
        if (weapon.selected==Grenade) {
            if (contact && cooldown<=.55f*dir.duration[Throw]) { launch(); contact=false; }
            if (!cooldown && in.attack && weapon.ammo) {
                contact=true;
                // Keep the range when R is released during the wind-up.
                throwSpeed=target ? .86f*separation(hero,*target) : 9;
                cooldown=dir.duration[Throw];
            }
            return;
        }
        if (weapon.reloading || cooldown>0) return;
        if (!weapon.ammo && weapon.reserve) {
            weapon.reloading=true;
            sfx::play(rifle(weapon.selected) ? sfx::RifleReload : shotgun(weapon.selected) ? sfx::ShellReload : sfx::Reload,.48f);
            actionTime=0;
        } else if (weapon.ammo && combat_rules::trigger(in.attack,false,sprint,driver!=nullptr,in.aim,enabled)) {
            auto spec=guns[weapon.selected];
            --weapon.ammo;
            fireSound(weapon.selected,1,0);
            cooldown=spec.interval/60.f;
            weapon.flash=.075f;
            if (freeAim) { fireManual(); return; }
            if (shotgun(weapon.selected)) { scatter(); return; }
            Actor* victim=target ? target : acquire(heading,range,.04f);
            if (victim) impact({victim->x-.18f*sinf(heading),victim->y+1.18f,victim->z+.18f*cosf(heading)},Contact);
            else clearShot({origin.x+range*sinf(heading),origin.y-1.18f,origin.z-range*cosf(heading)},true);
            damage(victim,spec.damage);
        }
    } else {
        if (in.attack && !cooldown) {
            sfx::play(sfx::Swipe,.34f);
            stompTarget=floorTarget(hero.yaw);
            combo=stompTarget ? unsigned(melee::MOVE_GROUND) : combo<2 ? combo+1 : 0;
            strike=stompTarget ? Stomp : combo==2 ? Finisher : Punch+combo;
            strikeLength=cooldown=melee::chainTicks(melee::move(0,combo))/60.f;
            contact=true;
        } else if (!cooldown) combo=melee::MOVE_GROUND;
        const auto& hit=melee::move(0,combo);
        if (contact && strikeLength-cooldown+.00001f>=melee::hitTicks(hit)/60.f) {
            contact=false;
            auto victim=stompTarget ? (floorTarget(hero.yaw)==stompTarget ? stompTarget : nullptr)
                                    : acquire(hero.yaw,1.65f,.85f,true);
            if (victim) sfx::play(sfx::Punch,.57f);
            else if (!stompTarget && !clearShot({hero.x+1.55f*sinf(hero.yaw),hero.y-.18f,hero.z-1.55f*cosf(hero.yaw)},true))
                sfx::play(sfx::Crash,.27f,1.15f);
            damage(victim,hit.damage,melee::knocksDown(0,combo));
        }
    }
}
const Node* paths(bool car) { return graph+(car ? 0 : dir.roads); }
unsigned next(const Node& node,unsigned previous,const Node* nodes) {
    unsigned best=0;
    float score=-1e9f;
    for (auto link:node.link) {
        if (!link) break;
        auto& n=nodes[link-1];
        float x=n.x-node.x,z=n.y-node.y;
        float d=distance(x,z);
        if (d<2) continue;
        float value=d;
        if (previous) {
            auto& prev=nodes[previous-1];
            value=link==previous ? -1e8f : ((node.x-prev.x)*x+(node.y-prev.y)*z)/d;
        }
        if (value>score) { score=value; best=link; }
    }
    return best;
}
void spawn(Actor& a,bool car,unsigned slot) {
    crimes.forget(car ? -1-int(slot) : 2+int(slot));
    auto& origin=focus();
    auto nodes=paths(car);
    unsigned count=car ? dir.roads : dir.total-dir.roads;
    float best=1e9f;
    a={};
    float bearing=yaw+(slot%2 ? -1 : 1)*(.35f+slot*.6f);
    float range=car ? 19+slot*8 : 16+slot*4;
    float x=origin.x+range*sinf(bearing),z=origin.z-range*cosf(bearing);
    for (unsigned i=0;i<count;i++) {
        auto& n=nodes[i];
        if (!n.link[0]) continue;
        float dx=n.x*.125f-x,dz=-n.y*.125f-z;
        float d=dx*dx+dz*dz;
        if (d>=best || fabsf(n.z*.125f-origin.y)>10) continue;
        bool occupied=false;
        for (unsigned j=0;j<(car ? 4u : 6u);j++) {
            auto& other=car ? cars[j] : people[j];
            if (&a!=&other && other.model && distance(n.x*.125f-other.x,-n.y*.125f-other.z)<(car ? 8 : 3)) occupied=true;
        }
        if (occupied) continue;
        unsigned link=next(n,0,nodes);
        if (!link) continue;
        best=d;
        a.occupied=car;
        a.from=i+1; a.to=link;
        a.x=n.x*.125f; a.z=-n.y*.125f; a.y=n.z*.125f;
        a.yaw=atan2f(float(nodes[link-1].x-n.x),float(nodes[link-1].y-n.y));
        a.model=(car ? PedCount : 1)+slot%3;
    }
    if (!car && a.model) {
        a.brave=a.model==1 || peds::fightsBack(dir.temper[a.model],roll(100));
        a.rounds=a.model==1 && !roll(3) ? 17 : 0;
        a.cash=roll(31);
    }
}
void runOver(Actor& a) {
    float speed=distance(a.speed,a.lateral);
    if (speed<1) return;
    float s=sinf(a.yaw),c=cosf(a.yaw);
    for (auto& p:people) {
        if (!p.model || !p.health || p.reaction || fabsf(p.y-a.y)>1.6f) continue;
        float dx=p.x-a.x,dz=p.z-a.z;
        if (fabsf(dx*c+dz*s)>halfWidth(a)+.16f || fabsf(dx*s-dz*c)>halfLength(a)+.15f) continue;
        auto v=velocity(a);
        if (dx*v.x+dz*v.z<=0) continue;
        p.health=int(fmaxf(0,p.health-speed*10));
        p.speed=p.swing=0; p.reaction=.001f;
        p.yaw=atan2f(-v.x,v.z);
        if (p.health) respond(p,true,true);
        reportCrime(p.model==Cop ? Crime::RunOverCop : Crime::HitAndRun,2+int(&p-people));
        sfx::play(sfx::PedHit,.55f);
        a.speed*=.94f; a.lateral*=.94f;
        impact({p.x,p.y+.8f,p.z},Contact);
    }
}
void follow(Actor& a,bool car,unsigned slot,float dt) {
    if (car && a.wreck) return;
    if (car && a.burn>0 && &a!=driver && !a.recoil) {
        a.speed=approach(a.speed,0,dt*9);
        a.to=0;
        if (a.speed && separation(a,focus())<12) roll(a,dt);
        return;
    }
    if (car && a.model && &a!=driver && a.recoil>0) {
        a.recoil=fmaxf(0,a.recoil-dt);
        roll(a,dt);
        a.lateral=approach(a.lateral,0,dt*12);
        a.speed=approach(a.speed,0,dt*5);
        if (!a.recoil) {
            a.lateral=0;
            if (!a.to || !a.condition || a.speed<0) a.speed=0;
        }
        return;
    }
    if (car && bike(a)) return; // Parked slots never become path traffic.
    if (car && !a.condition && separation(a,focus())<=95) { a.speed=0; return; }
    if (!car && a.reaction>0) {
        a.reaction+=dt;
        if (a.health<=0) {
            if (!a.dropped && a.reaction>=dir.duration[Fall]) {
                a.dropped=true;
                float side=a.cash && a.rounds ? .48f : 0;
                drop(a,Cash,a.cash,-side);
                drop(a,Colt,a.rounds,side);
            }
            if (a.reaction>8) a={};
            return;
        }
        if (a.knocked) {
            if (a.reaction<dir.duration[Fall]+FloorTime+dir.duration[GetUp]) return;
            a.knocked=false;
        } else if (a.reaction<dir.duration[Hit]) return;
        a.reaction=0;
    }
    if (a.displaced && a.jacked>0) {
        a.jacked+=dt;
        if (a.jacked<.45f+dir.duration[GetUp]) return;
        a.jacked=0;
    }
    if (a.model==Cop || (!car && respondStep(a,dt))) return;
    if (a.displaced) {
        if (separation(a,focus())>40) a={};
        return;
    }
    if (&a==driver || &a==door.car || (a.model && !a.to && separation(a,focus())<=95)) return;
    if (!a.model || separation(a,focus())>95) {
        if (tick%60==slot+(car ? 0 : 6)) spawn(a,car,slot);
        return;
    }
    auto nodes=paths(car);
    auto& n=nodes[a.to-1];
    float dx=n.x*.125f-a.x,dz=-n.y*.125f-a.z;
    float d=distance(dx,dz);
    if (d<.35f) {
        unsigned target=next(n,a.from,nodes);
        a.from=a.to; a.to=target;
        return;
    }
    float speed=car ? 7.f+slot : 1.22f+.08f*slot;
    if (car && a.flats) speed*=.48f;
    auto blocked=[&](const Actor& b,float radius) {
        float x=b.x-a.x,z=b.z-a.z;
        return x*dx+z*dz>0 && distance(x,z)<radius && fabsf(x*dz-z*dx)<d*(car ? 1.8f : 1.35f);
    };
    if (!driver && blocked(hero,car ? 4 : 1)) speed=0;
    for (auto& b:cars) if (&b!=&a && b.model && blocked(b,car ? 6 : 2.8f)) speed=0;
    a.speed=approach(a.speed,speed,dt*(car ? 12 : 4));
    float move=fminf(a.speed*dt,d);
    float nextYaw=a.yaw+angle(atan2f(dx,-dz)-a.yaw)*fminf(1,dt*6);
    // Route traffic follows nodes directly and may cross another lane
    // while turning. Check both bumpers before committing a path step.
    if (car) for (auto& b:cars) {
        if (&b==&a || !b.model || fabsf(a.y-b.y)>2 || separation(a,b)>6) continue;
        float ax=sinf(nextYaw),az=-cosf(nextYaw),bx=sinf(b.yaw),bz=-cosf(b.yaw);
        float la=bike(a) ? .65f : 1.5f,lb=bike(b) ? .65f : 1.5f;
    for (float i:{-la,0.f,la}) for (float j:{-lb,0.f,lb}) {
            float x=a.x-b.x-j*bx,z=a.z-b.z-j*bz;
            float nx=x+i*ax+dx*move/d,nz=z+i*az+dz*move/d;
            if (nx*nx+nz*nz>=4.16f) continue;
            x+=i*sinf(a.yaw); z-=i*cosf(a.yaw);
            if (nx*nx+nz*nz<x*x+z*z) { a.speed=0; return; }
        }
    }
    a.yaw=nextYaw;
    a.x+=dx*move/d; a.z+=dz*move/d;
    a.y+=(n.z*.125f-a.y)*move/d;
    if (car) a.phase=fmodf(a.phase+move/.35f,6.283185f);
    else a.phase=fmodf(a.phase+move/dir.model[a.model].walk.stride,1);
}
// CCarCtrl::GenerateOneRandomCar and CWanted, with a bounded local
// search. Each node stores the next hop back toward the suspect.
struct Route { unsigned node,parent; };
unsigned roadsNear(const Actor& suspect,Route* route) {
    float best=42*42;
    unsigned count=0;
    for (unsigned i=0;i<dir.roads;i++) {
        const auto& n=graph[i];
        float x=n.x*.125f-suspect.x,z=-n.y*.125f-suspect.z;
        float score=x*x+z*z;
        if (score<best && n.link[0] && fabsf(n.z*.125f-suspect.y)<5) {
            best=score;
            route[0]={i,0}; count=1;
        }
    }
    for (unsigned i=0;i<count && count<RouteBudget;i++) {
        for (unsigned link:graph[route[i].node].link) {
            if (!link || count==RouteBudget) break;
            unsigned j=0;
            while (j<count && route[j].node!=link-1) ++j;
            if (j==count) route[count++]={link-1,i};
        }
    }
    return count;
}
bool dispatch(Actor& car,Unit& unit) {
    if (car.model) return false;
    Route route[RouteBudget];
    auto& suspect=focus();
    Actor goal=suspect;
    if (driver) {
        float lead=pursuit::roadLead(distance(suspect.speed,suspect.lateral));
        auto v=velocity(suspect);
        goal.x+=lead*v.x; goal.z+=lead*v.z;
    }
    unsigned count=roadsNear(goal,route);
    float best=1e6f;
    for (unsigned i=1;i<count;i++) {
        auto& n=graph[route[i].node];
        float x=n.x*.125f,z=-n.y*.125f;
        float dx=x-suspect.x,dz=z-suspect.z,d=distance(dx,dz);
        if (d<32 || d>78 || fabsf(n.z*.125f-suspect.y)>6) continue;
        float ahead=(dx*sinf(view.yaw)-dz*cosf(view.yaw))/d;
        float score=fabsf(d-48)+(ahead>.55f ? 80 : 0);
        if (score>=best) continue;
        bool clear=true;
        for (auto& b:cars) if (b.model && distance(b.x-x,b.z-z)<8) clear=false;
        if (!clear) continue;
        best=score;
        crimes.forget(-1-int(&car-cars));
        crimes.forget(8+int(&car-cars-4));
        car={}; car.model=Patrol; car.x=x; car.z=z; car.y=n.z*.125f;
        auto& next=graph[route[route[i].parent].node];
        car.yaw=atan2f(next.x-n.x,next.y-n.y);
        car.speed=9;
        unit.next=unit.hops=0;
        for (unsigned j=i;j;j=route[j].parent) unit.path[unit.hops++]=route[route[j].parent].node;
    }
    if (!car.model) return false;
    unit.mission=pursuit::chooseMission(wanted(),roll(4));
    return true;
}
void chase(Actor& car,Unit& u,float dt,unsigned level) {
    auto& a=focus();
    float d=separation(car,a);
    const float speed=driver ? distance(a.speed,a.lateral) : a.speed;
    const bool stop=!driver || speed<2;
    const float cruise=pursuit::cruiseSpeed(level,rig(car).limit/50.f);
    float desired=pursuit::chaseSpeed(cruise,level,hypotf(d,a.y-car.y),driver!=nullptr,speed);
    while (u.hops) {
        auto& n=graph[u.path[u.next]];
        if (distance(n.x*.125f-car.x,-n.y*.125f-car.z)>2) break;
        ++u.next; --u.hops;
    }
    float dx=a.x-car.x,dz=a.z-car.z;
    const bool direct=!u.hops || d<=14;
    if (!direct) {
        auto& n=graph[u.path[u.next]];
        dx=n.x*.125f-car.x; dz=-n.y*.125f-car.z;
        car.y=approach(car.y,n.z*.125f,dt*4);
    } else if (!stop) {
        auto v=velocity(a);
        float lead=pursuit::intercept(d,desired,speed,false);
        if (u.mission==pursuit::HandbrakeStop && d<10 && dx*v.x+dz*v.z<0) desired=0;
        dx+=v.x*lead; dz+=v.z*lead;
    }
    float error=angle(atan2f(dx,-dz)-car.yaw);
    if (stop) {
        desired=pursuit::approachSpeed(desired,d,driver!=nullptr,direct,1);
        if (d<=(driver ? 9.f : 7.f)) desired=error=0;
    }
    car.yaw=angle(car.yaw+approach(0,error,dt*2.3f));
    const float sn=sinf(car.yaw),cs=cosf(car.yaw);
    for (const auto& other:cars) {
        if (!other.model || &other==&car || (&other==driver && direct)) continue;
        float x=other.x-car.x,z=other.z-car.z;
        desired=veh::yieldSpeed(desired,x*sn-z*cs,x*cs+z*sn,other.y-car.y,6,2.25f);
    }
    if (car.flats) desired*=.48f;
    if (fabsf(error)>1) desired=fminf(4,desired);
    car.speed=approach(car.speed,desired,dt*(desired<car.speed ? 22 : 7));
    if (d>12) {
        car.x+=sinf(car.yaw)*car.speed*dt; car.z-=cosf(car.yaw)*car.speed*dt;
        car.phase=fmodf(car.phase+car.speed*dt/.35f,6.283185f);
    } else {
        car.y=ground(car.x,car.y,car.z);
        roll(car,dt);
    }
}
void police(float dt) {
    policeFraction+=dt*60;
    const int ticks=int(policeFraction);
    policeFraction-=ticks;
    unsigned level=hero.health ? wanted() : 0;
    auto active=[](unsigned i) {
        const auto& car=cars[4+i];
        const auto& cop=people[6+i];
        return car.model && &car!=driver && car.condition && (!units[i].deployed || (cop.model && cop.health));
    };
    for (unsigned i=0;i<2;i++) {
        auto& u=units[i];
        auto& car=cars[4+i];
        auto& cop=people[6+i];
        auto& a=focus();

        if (!car.model) {
            // Reserve the first empty slot for the initial dispatch. A
            // commandeered car still occupies its slot but no longer counts.
            bool backup=active(1-i) || (i && !cars[4].model);
            const bool needed=level>=(backup ? 2u : 1u);
            u.delay.update(ticks,needed,false);
            u.retry=needed ? std::max(0,u.retry-ticks) : 0;
            if (!u.retry && u.delay.patrol(backup ? 1 : 0) && !dispatch(car,u)) u.retry=60;
            continue;
        }
        bool occupied=&car==driver || &car==door.car;
        float d=separation(car,a);
        bool hidden=(car.x-a.x)*sinf(view.yaw)-(car.z-a.z)*cosf(view.yaw)<0;
        if (!occupied && pursuit::retire(PatrolRange,d,u.stuck,hidden) && (!cop.model || separation(cop,a)>40)) {
            if (target==&cop) { target=nullptr; weapon.locked=false; }
            car={}; cop={}; u={}; continue;
        }
        if (car.recoil>0 && !occupied) follow(car,true,0,dt);
        if (cop.model && cop.reaction>0) {
            u.hold={};
            follow(cop,false,0,dt);
            continue;
        }
        if (!level || !hero.health) {
            u.hold={}; u.slow=u.stuck=0;
            if (!occupied && !car.recoil) car.speed=0;
            cop.alert=cop.speed=cop.swing=0; cop.hostile=false;
            if (!occupied && d>32 && (!cop.model || separation(cop,a)>32)) {
                if (target==&cop) { target=nullptr; weapon.locked=false; }
                car={}; cop={}; u={};
            }
            continue;
        }
        if (!u.deployed) {
            if (occupied || car.recoil>0) { u.slow=u.stuck=0; continue; }
            if (car.condition) chase(car,u,dt,level);
            else car.speed=0;
            const float speed=distance(car.speed,car.lateral);
            u.stuck=speed<2 ? u.stuck+ticks : 0;
            u.slow=pursuit::confirm(u.slow,ticks,driver!=nullptr,distance(a.speed,a.lateral));
            if (separation(car,a)>13 || !pursuit::dismount(!car.condition,driver!=nullptr,false,u.slow,u.stuck,
                                   separation(car,a),car.y-a.y,speed)) continue;
            Point out;
            int side=(a.x-car.x)*cosf(car.yaw)+(a.z-car.z)*sinf(car.yaw)>0 ? 1 : -1;
            if (!doorPoint(car,side,out) && !doorPoint(car,-side,out)) continue;
            car.speed=car.lateral=0;
            u.deployed=true; u.slow=u.stuck=0;
            cop={}; cop.model=Cop; cop.x=out.x; cop.y=out.y; cop.z=out.z;
            cop.brave=true; cop.rounds=17; cop.wait=1.25f;
        }
        if (!cop.model) continue;
        float range=separation(cop,a);
        if (range>14 || fabsf(cop.y-a.y)>2) {
            u.hold={};
            cop.speed=cop.swing=0;
            if (!occupied && range>24 && d>24 && car.condition) {
                cop={}; u.deployed=false; u.hops=0;
            }
            continue;
        }
        Point goal{a.x,a.y,a.z};
        if (driver) {
            const auto offset=doorOffset(a,-1);
            goal.x+=offset.x; goal.z+=offset.z;
        }
        const bool driving=driver!=nullptr;
        float dx=goal.x-cop.x,dz=goal.z-cop.z;
        if (!door.car && !jumping && arrest::stationary(driving,driving ? distance(a.speed,a.lateral) : a.speed) &&
            u.hold.inReach(driving,dx,dz,goal.y-cop.y) && visible(cop)) {
            cop.speed=cop.swing=0; cop.yaw=atan2f(dx,-dz);
            if (u.hold.advance(driving,ticks)) { busted=2.8f; return; }
        } else {
            u.hold={};
            cop.hostile=true; cop.alert=2;
            respondStep(cop,dt,driving ? &goal : nullptr);
        }
    }
}
// Interpolate the hand on the same timeline as the skinned vertices.
// The original weapon basis is X forward, Y left, Z up. The static mesh
// has already been converted to PSP axes (X,Z,-Y).
void heldGun(Actor& a,Weapon id,const Wrist& hand,float flash,const Camera& c) {
    auto& place=a.parts[0];
    float* m=place.matrix;
    const auto base=a.place.matrix;
    for (int i=0;i<4;i++) {
        int row=i==1 ? 2 : i==2 ? 1 : i;
        const auto* r=hand.basis+3*row;
        for (int j=0;j<3;j++) {
            float v=r[0]*base[j]+r[1]*base[4+j]+r[2]*base[8+j];
            m[4*i+j]=i==3 ? base[12+j]+v : i==2 ? -v : v;
        }
        m[4*i+3]=i==3;
    }
    auto& model=dir.model[Cash+id];
    static const Record tex{0,8192,0,64,64};
    for (unsigned i=model.first;i<model.first+model.count;i++) {
        auto& b=dir.part[i];
        submit(place,reinterpret_cast<const Vertex*>(data+b.vertices),{b.count,0,b.colour},
               reinterpret_cast<const uint16_t*>(data+b.indices),&tex,b.pixels ? data+b.pixels : nullptr);
    }
    if (flash>0 && id!=Silenced) {
        auto p=dir.muzzle[id];
        auto axis=[&](int j) { return m[12+j]+(p.x+.05f)*m[j]+p.z*m[4+j]-p.y*m[8+j]; };
        effect(c,{axis(0),axis(1),axis(2)},Flash,flash/.075f);
    }
}
void render(Actor& a,const Camera& c) {
    if (!a.model && &a!=&hero) return;
    float dx=a.x-c.x,dz=a.z-c.z;
    // The rider's on-foot coordinates still point at the mounting spot.
    // Never cull either half of the controlled vehicle by that position.
    if (&a!=&hero && &a!=driver) {
        if (dx*dx+dz*dz>65*65) return;
        float s=sinf(c.yaw),co=cosf(c.yaw);
        float f=(dx*s-dz*co)*cosf(c.pitch)+(a.y+.9f-c.y)*sinf(c.pitch);
        float radius=a.model>=PedCount ? 3.3f : 1.6f;
        if (f < -radius || fabsf(dx*co+dz*s)>1.07f*f+1.47f*radius) return;
    }
    auto& m=dir.model[a.model];
    unsigned phase=m.frames==1 || fabsf(a.speed)<.1f ? 0 : 1+unsigned(a.phase*Steps);

    bool armed=(a.model==1 || a.model==Cop) && a.hostile && a.health>0 && (a.rounds || (a.swing && a.shooting));
    float driverFrame=-1;
    if (a.seated) {
        phase=DriverSeat;
        if (a.jacked>0) {
            float t=a.jacked*dir.duration[PullOut];
            driverFrame=Jacked+(t<.9f ? t/.9f : 1+(t-.9f)*5);
            driverFrame=fminf(driverFrame,StandUp-1);
        }
    } else if (a.displaced && a.jacked>0 && !a.reaction) {
        driverFrame=StandUp-1+smooth(a.jacked,0,.45f)+
                    smooth(a.jacked,.45f,.45f+dir.duration[GetUp])*(DriverEnd-1-StandUp);
    } else if (a.model && a.reaction>0) {
        unsigned k=a.health<=0 || a.knocked ? Fall : Hit;
        float pose=fminf(1,a.reaction/dir.duration[k]);
        // Civilian meshes have a fall strip but no separate get-up strip.
        if (a.knocked && a.health>0 && !prone(a))
            pose=fmaxf(0,1-(a.reaction-dir.duration[Fall]-FloorTime)/dir.duration[GetUp]);
        phase=PedHit+(k-Hit)*NpcSteps+unsigned(pose*(NpcSteps-1));
    } else if (a.swing>0) {
        phase=(a.shooting ? PedFire : PedPunch)+unsigned(a.swing/dir.duration[a.shooting ? Fire : Punch]*(NpcSteps-1));
    } else if (armed && !a.speed) {
        phase=PedFire+1;
    } else if (a.alert && a.speed>0) {
        phase=PedRun+unsigned(a.phase*NpcSteps);
    }
    float s=sinf(a.yaw),co=cosf(a.yaw);
    float y=a.y;
    if (!a.seated && a.model<Cash && &a!=&focus() && separation(a,focus())<8) y=ground(a.x,y,a.z);
    bool acting=&a==&hero && door.car && door.action!=Stage::Approach;
    if (acting) y=door.car->y+rig(*door.car).pivot[0].y+.350f;
    float matrix[]={co,0,s,0, 0,1,0,0, -s,0,co,0, a.x,y+.015f,a.z,1};
    memcpy(a.place.matrix,matrix,sizeof matrix);
    bool vehicle=a.model>=PedCount && a.model<Cash;
    bool mounted=&a==&hero && driver && (bike(*driver) || driveBy.active());
    if (bike(a)) {
        auto m=a.place.matrix;
        // Keep the shadow on the road and the supporting wheel centre fixed.
        if (distance(dx,dz)<26) {
            auto& footprint=a.parts[Right];
            memcpy(footprint.matrix,m,sizeof a.place.matrix);
            shadow(footprint,false);
        }
        leanMatrix(m,a.lean);
        auto p=rig(a).pivot[a.pitch<0 ? LF : LR];
        float sn=sinf(a.pitch),cs=cosf(a.pitch);
        for (int j=0;j<3;j++) {
            float up=m[4+j],back=m[8+j];
            m[4+j]=cs*up+sn*back;
            m[8+j]=cs*back-sn*up;
            m[12+j]+=p.y*(up-m[4+j])+p.z*(back-m[8+j]);
        }
        m[13]+=a.height;
    }
    if (vehicle) articulate(a);
    if (mounted || (acting && bike(*door.car))) {
        auto& b=mounted ? *driver : *door.car;
        auto seat=rig(b).pivot[0];
        auto m=a.place.matrix;
        memcpy(m,b.place.matrix,sizeof a.place.matrix);
        for (int j=0;j<3;j++) {
            float origin=j==0 ? a.x : j==1 ? a.y+1.01f : a.z;
            float seated=m[12+j]+m[4+j]*(seat.y+.06f)+m[8+j]*seat.z;
            if (!bike(b)) seated-=seat.x*m[j];
            m[12+j]=origin+(seated-origin)*ride;
        }
    }
    if (!a.seated && !acting && !mounted && !bike(a) && a.model<Cash && distance(dx,dz)<26) shadow(a.place,vehicle);
    Wrist wrist{};
    unsigned used=0;
    static const Record tex{0,8192,0,64,64};
    static const Record burnt{0,128,0,8,8};
    alignas(64) static constexpr auto soot=[] {
        std::array<uint16_t,64> pixels{};
        for (unsigned i=0;i<64;i++) pixels[i]=0xf000+0x111*(2+(i*37u%17u)%3);
        return pixels;
    }();
    for (unsigned i=m.first;i<m.first+m.count;i++) {
        auto& b=dir.part[i];
        const auto ids=reinterpret_cast<const uint16_t*>(data+b.indices);
        const void* pixels=b.pixels ? data+b.pixels : nullptr;
        Batch batch{b.count,0,b.colour};
        if (vehicle) {
            unsigned part=b.component;
            bool damaged=part>=BentLeft;
            if (damaged) {
                constexpr unsigned normal[]={Left,Right,Hood,Glass};
                part=normal[part-BentLeft];
            }
            if (part==Left || part==Right || part==Hood || part==Glass) {
                if (a.wreck || damaged!=bool(a.panels&(1u<<part))) continue;
            }
            body(part && part<Components ? a.parts[part] : a.place,reinterpret_cast<const BodyVertex*>(data+b.vertices),batch,ids,a.wreck ? &burnt : &tex,a.wreck ? soot.data() : pixels);
            continue;
        }
        const auto base=reinterpret_cast<const Vertex*>(data+b.vertices);
        const Vertex* vertices=base+phase*b.stride;
        if (driverFrame>=0 && used+b.stride<=DriverVertices) {
            // One interpolated driver pose per traffic slot. GU reads these
            // buffers asynchronously, so they cannot alias the player pose.
            alignas(64) static Vertex poses[4][DriverVertices];
            unsigned slot=a.seated ? unsigned(&a-seats) : unsigned(&a-people-8);
            auto out=poses[slot]+used;
            unsigned first=unsigned(driverFrame),last=first+1<DriverEnd ? first+1 : first;
            float t=driverFrame-first;
            for (unsigned j=0;j<b.stride;j++) {
                auto v=base[first*b.stride+j],w=base[last*b.stride+j];
                if (a.displaced && first==StandUp-1) {
                    v.x-=dir.landing.x; v.z-=dir.landing.z;
                }
                out[j]={v.u,v.v,v.x+t*(w.x-v.x),v.y+t*(w.y-v.y),v.z+t*(w.z-v.z)};
            }
            publish(out,b.stride*sizeof(Vertex));
            vertices=out;
            used=(used+b.stride+15)&~15u;
        }
        if (!a.model && used+b.stride<=3072) {
            Sample current(active,b.stride),prior(previous,b.stride);
            float weight=remaining>0 ? remaining/transition : 0;
            bool fighting=weapon.reloading || cooldown>0 || (weapon.aiming && weapon.selected);
            if (mounted || acting || jumping || fighting || hero.reaction || crouching) {
                unsigned k=acting ? clipIndex() : Jump;
                float t=acting ? clipTime() : jumpTime;
                if (mounted) {
                    bool moving=fabsf(driver->speed)>.4f;
                    k=driver->model==BMX ? (moving ? Pedal : BMXStill) : (moving ? NrgRide : NrgStill);
                    t=k==Pedal ? driver->cadence : 0;
                    if (driveBy.active()) {
                        int side=driveBy.side();
                        k=bike(*driver) ? (side<0 ? BikeLeft : side>0 ? BikeRight : BikeFront) :
                            (side<0 ? CarLeft : CarRight);
                        t=weapon.reloading ? 0 : driveBy.pose;
                    } else if (driver->height>0) {
                        k=Bunny;
                        t=fminf(1,driver->height/.55f);
                    } else if (driver->pitch<-.02f) {
                        k=driver->model==BMX ? BmxForward : NrgForward;
                        t=-driver->pitch/rig(*driver).stoppie;
                    } else if (driver->pitch>.02f) {
                        k=driver->model==BMX ? BmxBack : NrgBack;
                        t=.55f*driver->pitch/rig(*driver).wheelie;
                    }
                } else if (tumble.time) {
                    bool rising=hero.health && tumble.time>dir.duration[tumble.clip];
                    k=rising ? GetUp : tumble.clip;
                    t=fminf(1,(tumble.time-(rising ? dir.duration[tumble.clip] : 0))/dir.duration[k]);
                } else if (hero.reaction) {
                    k=hero.health ? Hit : Fall;
                    t=fminf(1,hero.reaction/dir.duration[k]);
                } else if (weapon.reloading) { k=reloadClip(); t=actionTime/reloadDuration(); }
                else if (fighting && weapon.selected) {
                    auto id=weapon.selected;
                    k=id==Grenade ? Throw : rifle(id) ? RifleFire : id==Shotgun ? ShellFire : shotgun(id) ? ShortFire : Fire;
                    if (id==Grenade) t=cooldown ? 1-cooldown/dir.duration[k] : 0;
                    else if (k!=Fire) t=cooldown ? 1-cooldown*60/guns[id].interval : 0;
                    else t=.28f+(cooldown>0 ? .30f*(1-cooldown*60/guns[id].interval) : 0);
                }
                else if (fighting) { k=strike; t=(strikeLength-cooldown)/dir.duration[k]; }
                else if (!acting && jumping) { k=jumpClip; t=jumpPhase; }
                else if (!acting && crouching) { k=active.gait==Idle ? Duck : DuckMove; t=active.phase; }
                const unsigned last=samples(k)-1;
                float f=fminf(1,fmaxf(0,t))*last;
                unsigned frame=actionStart(k);
                current.left=(frame+unsigned(f))*b.stride;
                current.right=f>=last ? current.left : current.left+b.stride;
                current.t=f-unsigned(f);
                weight=0;
            }
            // Keep the baked firing pose, wrist and muzzle on the same pitch.
            float tilt=freeAim && weapon.aiming ? aimPitch : 0;
            float sn=sinf(tilt),cs=cosf(tilt);
            auto rotate=[&](float& y,float& z,float pivot,float weight) {
                float up=y-pivot,back=z;
                y+=weight*((cs-1)*up-sn*back);
                z+=weight*(sn*up+(cs-1)*back);
            };
            if (!used && weapon.selected) {
                auto sample=[&](const Sample& pose,int k) {
                    float v=dir.hand[pose.left/b.stride].basis[k];
                    return v+(dir.hand[pose.right/b.stride].basis[k]-v)*pose.t;
                };
                for (int k=0;k<12;k++) {
                    float v=sample(current,k);
                    wrist.basis[k]=v+(sample(prior,k)-v)*weight;
                }
                if (tilt) for (int k=0;k<12;k+=3)
                    rotate(wrist.basis[k+1],wrist.basis[k+2],k==9 ? 1.35f : 0,1);
            }
            for (unsigned j=0;j<b.stride;j++) {
                auto mix=[&](float Vertex::*axis) {
                    float v=current.value(base+j,axis);
                    return weight>0 ? v+(prior.value(base+j,axis)-v)*weight : v;
                };
                blended[used+j]={base[j].u,base[j].v,mix(&Vertex::x),mix(&Vertex::y)+lift+(&a==&hero ? tumble.height : 0),mix(&Vertex::z)};
            }
            if (tilt) for (unsigned j=0;j<b.stride;j++) {
                auto& v=blended[used+j];
                rotate(v.y,v.z,1.35f,smooth(v.y,.9f,1.3f));
            }
            publish(blended+used,b.stride*sizeof(Vertex));
            vertices=blended+used;
            used=(used+b.stride+15)&~15u;
        }
        submit(a.place,vertices,batch,ids,&tex,pixels);
    }
    if (!a.model && (!mounted || driveBy.active()) && !tumble.time && hero.health && weapon.selected && !door.car && !jumping &&
        (weapon.selected!=Grenade || (weapon.ammo && (!cooldown || contact))))
        heldGun(a,weapon.selected,wrist,weapon.flash,c);
    if (armed) heldGun(a,Pistol,dir.hand[wristBase(a.model)+phase],a.flash,c);
}
Camera camera() {
    auto& a=door.car ? *door.car : focus();
    float x=hero.x+(a.x-hero.x)*ride,z=hero.z+(a.z-hero.z)*ride;
    float pivot=hero.y+1.15f+(a.y-hero.y-.05f)*ride+lift*.45f+a.height*.45f;
    float d=(4.3f+3.3f*ride)*(zoom==1 ? 1.3f : zoom==2 ? .75f : 1);

    float heading=behind ? angle(yaw+3.141593f) : yaw;
    Camera goal{x-sinf(heading)*d*cosf(pitch),pivot-d*sinf(pitch),z+cosf(heading)*d*cosf(pitch),heading,pitch};
    if (driver && driveBy.active()) {
        auto origin=shotOrigin();
        float h=driveBy.heading();
        if (target) h=atan2f(target->x-origin.x,origin.z-target->z);
        float side=driveBy.side() ? 1.65f : .95f;
        goal={origin.x-3.2f*sinf(h)+side*cosf(h),origin.y+.95f,origin.z+3.2f*cosf(h)+side*sinf(h)};
        float t=cameraClearance(origin.x,origin.y,origin.z,goal);
        float cx=origin.x+(goal.x-origin.x)*t,cz=origin.z+(goal.z-origin.z)*t;
        float dx=target ? target->x-cx : origin.x+13*sinf(h)-cx;
        float dz=target ? target->z-cz : origin.z-13*cosf(h)-cz;
        eyeDistance=t*3.2f;
        float dy=target ? target->y+1.18f-origin.y : 0;
        return {cx,origin.y+.95f*t,cz,atan2f(dx,-dz),atan2f(dy-.95f*t,distance(dx,dz))};
    }
    if (freeAim && !behind) {
        float s=sinf(yaw),c=cosf(yaw),back=1.85f*cosf(aimPitch);
        pivot=hero.y+1.42f;
        goal={x-s*back+.72f*c,pivot+.22f-1.85f*sinf(aimPitch),z+c*back+.72f*s};
        float t=cameraClearance(x,pivot,z,goal);
        eyeDistance=1.85f*t;
        return {x+t*(goal.x-x),pivot+t*(goal.y-pivot),z+t*(goal.z-z),yaw,aimPitch};
    }
    if (!behind && (weapon.aiming || (weapon.selected && cooldown>0))) {
        pivot=hero.y+1.42f;
        float depth=target ? separation(*target,hero) : 13.f;
        goal={x-sinf(heading)*2.1f+.90f*cosf(heading),pivot+.31f,z+cosf(heading)*2.1f+.90f*sinf(heading)};
        float t=cameraClearance(x,pivot,z,goal);
        eyeDistance=2.1f*t;
        float dx=depth*sinf(heading)-(goal.x-x)*t,dz=-depth*cosf(heading)-(goal.z-z)*t;
        float dy=(target ? target->y+1.18f-pivot : 0)-.31f*t;
        return {x+(goal.x-x)*t,pivot+.31f*t,z+(goal.z-z)*t,atan2f(dx,-dz),atan2f(dy,distance(dx,dz))};
    }
    float t=cameraClearance(x,pivot,z,goal);
    eyeDistance=d*t;
    return {x+(goal.x-x)*t,pivot+(goal.y-pivot)*t,z+(goal.z-z)*t,heading,goal.pitch};
}
}

bool open(const char* path) {
    FILE* f=fopen(path,"rb");
    if (!f) return false;
    bool ok=fread(&dir,sizeof dir,1,f)==1 && dir.magic==Signature && dir.size<=MaxBytes &&
        fread(data,1,dir.size,f)==dir.size && crc32(0,data,dir.size)==dir.checksum;
    fclose(f);
    auto valid=[](unsigned offset,uint64_t length){return offset%16==0 && offset+length<=dir.size;};
    if (!ok || dir.parts>384 || !dir.roads || dir.roads>=dir.total || !valid(dir.nodes,14ull*dir.total)) return false;
    if (!valid(dir.radar,768*768*2) || !valid(dir.letters,8192) || !valid(dir.busted,8192) || !valid(dir.digits,8192)) return false;
    for (unsigned offset:dir.icons) if (!valid(offset,8192)) return false;
    for (auto& wrist:dir.hand) for (float v:wrist.basis) if (!(fabsf(v)<6)) return false;
    for (auto p:dir.muzzle) if (!(fabsf(p.x)<2 && fabsf(p.y)<2 && fabsf(p.z)<2)) return false;
    if (!(dir.duckStride>0 && dir.duckStride<10)) return false;
    if (!(dir.roadGrip>0 && dir.roadGrip<20)) return false;
    if (!(fabsf(dir.landing.x)<5 && fabsf(dir.landing.z)<5)) return false;
    for (float t:dir.duration) if (!(t>0 && t<6)) return false;
    for (unsigned id : {BMX,NRG}) {
        float angle=dir.rig[id-PedCount].wheelie;
        float stop=dir.rig[id-PedCount].stoppie;
        const auto& h=dir.rig[id-PedCount];
        if (!(stop>0 && stop<1 && angle>0 && angle<1 &&
              h.wheelieStability>0 && h.wheelieStability<=2 &&
              h.stoppieStability>0 && h.stoppieStability<=2)) return false;
    }
    for (auto& h:dir.rig) {
        if (!(h.accel>0 && h.brake>0 && h.limit>0 && h.reverse>0 && h.gears>=1 && h.gears<=6 && h.gears==int(h.gears) && h.gearTop>0 && h.gearTop<500 && h.grip>0 &&
              h.brakeBias>=0 && h.brakeBias<=1 && h.tractionBias>=0 && h.tractionBias<=1 &&
              h.mass>=100 && h.mass<10000 && h.loss>0 && h.loss<=1 && h.damage>0 && h.damage<10 &&
              h.lock>0 && h.lock<1.5f && h.pivot[LR].z-h.pivot[LF].z>1)) return false;
        handling::transmission(ratios[&h-dir.rig],int(h.gears),h.gearTop,-h.reverse,h.accel,h.handlingFlags);
        for (auto p:h.pivot) if (!(fabsf(p.x)<5 && fabsf(p.y)<5 && fabsf(p.z)<5)) return false;
    }
    graph=reinterpret_cast<const Node*>(data+dir.nodes);
    for (unsigned i=0;i<dir.total;i++) for (auto link:graph[i].link)
        if (link>(i<dir.roads ? dir.roads : dir.total-dir.roads)) return false;
    for (unsigned i=0;i<Models;i++) {
        auto& m=dir.model[i];
        auto good=[](Motion t){return t.stride>.1f && t.stride<10 && t.duration>.1f && t.duration<5;};
        if ((i<PedCount && (!good(m.walk) || !good(m.run))) || (!i && (!good(m.sprint) || !(m.idle.duration>.1f && m.idle.duration<10)))) return false;
        if (m.frames!=(i>=PedCount ? 1 : (i ? pedFrames(i) : HeroFrames)) || !m.count ||
            m.first>=dir.parts || m.count>dir.parts-m.first) return false;
        unsigned driverVertices=0;
        for (unsigned j=m.first;j<m.first+m.count;j++) {
            auto& b=dir.part[j];
            if (i==2) {
                if (b.stride>DriverVertices) return false;
                driverVertices+=(b.stride+15)&~15u;
                if (driverVertices>DriverVertices) return false;
            }
            if (b.component>=MeshCount || !b.count || b.count>65535 || b.count%3 || !valid(b.indices,b.count*2ull) ||
                b.vertices%4 || b.vertices+uint64_t(i>=PedCount && i<Cash ? sizeof(BodyVertex) : sizeof(Vertex))*m.frames*b.stride>dir.size || (b.pixels && !valid(b.pixels,8192))) return false;
            auto ids=reinterpret_cast<const uint16_t*>(data+b.indices);
            for (unsigned k=0;k<b.count;k++) if (ids[k]>=b.stride) return false;
        }
    }
    for (auto& sample:dir.samples)
        if (!sample.length || sample.rate<4000 || sample.rate>48000 || !valid(sample.offset,2ull*sample.length)) return false;
    sfx::init(dir.samples,data);
    publish(data,dir.size);
    reset();
    return true;
}
void reset() {
    driveBy={}; freeAim=false; stopToExit=false; rollingExit={};
    balance={};
    sfx::reset();
    driver=nullptr;
    for (unsigned i=1;i<WeaponCount;i++) {
        unsigned size=guns[i].capacity;
        inventory[i]={size,size>17 ? 99u : size*4};
    }
    inventory[Grenade].reserve=0;
    for (auto& g:grenades) g={};
    for (auto& fx:impacts) fx={};
    for (auto& u:units) u={};
    busted=plumeTime=policeFraction=0;
    crimes={}; crimeTime=0; crimeFraction=0;
    minutes=720; fraction=0; chaos=0;
    weapon={Fists,false,false,false,17,68,0,0,100,0};
    for (auto& r:rewards) r={};
    target=nullptr; strike=Punch; combo=melee::MOVE_GROUND; stompTarget=nullptr; actionTime=cooldown=0; contact=false;
    tumble={};
    crouching=false;
    pendingDoor=behind=false; door={}; ride=jumpTime=lift=0; jumping=false; duckCommand=0; zoom=0;
    pedmove::reset(motion);
    active=previous={}; transition=remaining=0;
    tick=0; yaw=0; pitch=-.19f;
    hero={}; hero.x=2495; hero.y=12.5f; hero.z=1667;
    for (auto& a:people) a={};
    for (auto& a:cars) a={};
    auto& parked=cars[0];
    parked.model=PedCount; parked.x=hero.x+2.35f; parked.z=hero.z; parked.y=hero.y;
    for (unsigned i=0;i<2;i++) {
        auto& b=cars[6+i];
        b.model=i ? NRG : BMX;
        b.x=hero.x-3.1f; b.y=hero.y; b.z=hero.z+(i ? 2.f : -2.f);
    }
    for (unsigned i=1;i<4;i++) spawn(cars[i],true,i);
    for (unsigned i=0;i<6;i++) spawn(people[i],false,i);
    view=camera();
}
#ifndef __PSP__
void combatForTest(float dx,float dz,bool cover,bool wall) {
    reset();
    if (wall) {
        hero.x=2519; hero.y=13.5f; yaw=1.5707963f;
    }
    for (auto& a:people) a={};
    for (auto& a:cars) a={};
    auto& p=people[0];
    p.model=1; p.x=hero.x+dx; p.y=hero.y; p.z=hero.z+dz;
    if (cover) {
        cars[0].model=PedCount; cars[0].x=hero.x+dx/2; cars[0].z=hero.z+dz/2; cars[0].y=hero.y;
    }
}
void prepareOpponent(bool brave,unsigned rounds,int hp) {
    auto& p=people[0];
    p.brave=brave; p.rounds=rounds; p.cash=20;
    hero.health=hp; weapon.health=hp;
}
float rangeForTest() { return separation(people[0],hero); }
unsigned dropsForTest() {
    unsigned count=0;
    for (auto& r:rewards) if (r.life>0) ++count;
    return count;
}
bool proneForTest() { return prone(people[0]); }
int healthForTest() { return people[0].health; }
// Host regression fixture for the narrow parking space beside a Ganton wall.
unsigned chaosForTest() { return chaos; }
void wantedFixture(unsigned points) { chaos=points; }
void patrolForTest() {
    reset();
    for (auto& c:cars) c={};
    for (auto& p:people) p={};
    chaos=220;
    const float step=1.f/60;
    auto& car=cars[4];
    auto& second=cars[5];
    auto& unit=units[0];
    // Force a failed road search. A retry must not advance a stale path.
    const float home=hero.x;
    hero.x=10000;
    for (int i=0;i<360;i++) police(step);
    assert(!car.model && unit.retry==60 && !unit.hops);
    hero.x=home;
    for (int i=0;i<59;i++) police(step);
    assert(!car.model);
    police(step);
    assert(car.model==Patrol && unit.hops && !unit.next);
    // A stationary queue blocks the road. Removing it must resume pursuit.
    car.x=hero.x; car.z=hero.z+42; car.y=hero.y; car.yaw=0; car.speed=0;
    unit.hops=0;
    auto& obstacle=cars[1];
    obstacle=car; obstacle.model=PedCount; obstacle.z-=5;
    for (int i=0;i<90;i++) police(step);
    assert(!car.speed && unit.stuck==90 && !unit.deployed);
    obstacle.y+=4;
    for (int i=0;i<20;i++) police(step);
    assert(car.speed>0 && !unit.stuck);
    obstacle={};
    // Both reserved slots in use. Reject another dispatch without mutating
    // either vehicle. The player can keep a patrol car past the cull range.
    second=car; second.x+=4;
    assert(!dispatch(car,unit) && !dispatch(second,units[1]));
    assert(car.model==Patrol && second.model==Patrol);
    driver=&second;
    car.x=second.x+100;
    unit.hold.advance(false,40);
    unit.deployed=true;
    auto& cop=people[6];
    cop.model=Cop; cop.x=car.x; cop.z=car.z; cop.y=car.y;
    target=&cop; weapon.locked=true;
    police(step);
    assert(!car.model && !cop.model && !target && !weapon.locked && !unit.hold.ticks && !unit.deployed);
    assert(driver==&second && second.model==Patrol);
    // An interrupted driver's arrest must start from zero.
    reset();
    for (auto& c:cars) c={};
    for (auto& p:people) p={};
    chaos=100;
    driver=&cars[0]; *driver=hero; driver->model=PedCount;
    car=*driver; car.model=Patrol; car.z+=7;
    unit.deployed=true;
    auto offset=doorOffset(*driver,-1);
    cop.model=Cop; cop.x=driver->x+offset.x; cop.y=driver->y; cop.z=driver->z+offset.z;
    for (int i=0;i<119;i++) police(step);
    assert(!busted && unit.hold.ticks==119);
    driver->lateral=.4f;
    police(step);
    assert(!busted && !unit.hold.ticks);
    driver->lateral=0;
    for (int i=0;i<40;i++) police(3*step);
    assert(busted);
    reset();
}
void commandeerForTest() {
    driver=&cars[4];
    ride=1;
}
bool backupActive() { return cars[5].model==Patrol; }
float policeRange(bool foot) {
    auto& a=foot ? people[6] : cars[4];
    return a.model ? separation(a,focus()) : -1;
}
void fireFixture(bool seated) {
    reset();
    for (auto& p:people) p={};
    for (auto& c:cars) c={};
    auto& source=cars[0];
    source.model=PedCount;
    source.x=hero.x; source.y=hero.y; source.z=hero.z-(seated ? 0 : 11);
    if (seated) {
        source.condition=249;
        driver=&source;
        ride=1;
        return;
    }
    cars[1]=source;
    cars[1].x+=3;
    // Keep crossing traffic clear of the line of fire.
    for (int i=2;i<4;i++) {
        cars[i]=source;
        cars[i].x+=i*12;
    }
    select(Eagle);
}
void blastPedForTest() {
    auto& p=people[0];
    p={}; p.model=2;
    p.x=cars[0].x-2; p.y=cars[0].y; p.z=cars[0].z;
}
bool wreckForTest(unsigned i) { return cars[i].wreck>0; }
void drivingFixture(float speed,float gap,float heading) {
    reset();
    driver=&cars[0];
    driver->speed=speed;
    if (gap<0) driver->yaw=1.5707963f;
    ride=1;
    for (auto& p:people) p={};
    for (auto& b:cars) if (&b!=driver) b={};
    if (gap>0) {
        auto& b=cars[1];
        b.model=PedCount+1; b.x=driver->x; b.z=driver->z-gap;
        b.y=driver->y; b.yaw=heading;
    }
}
void clearTrafficForTest() {
    for (int i=1;i<4;i++) {
        cars[i]={}; cars[i].model=PedCount;
        cars[i].x=hero.x+30+i*8; cars[i].z=hero.z;
    }
}
void bikeFixture(unsigned model,float speed,float gap) {
    drivingFixture(speed,gap,0);
    driver->model=model;
    hero.x-=100;
}
const vw_place* riderForTest() { return &hero.place; }
Point stuntForTest() { return driver ? Point{driver->pitch,driver->height,driver->speed} : Point{tumble.time,hero.x,hero.z}; }
void theftFixture() {
    reset();
    for (auto& p:people) p={};
    for (int i=1;i<8;i++) cars[i]={};
    cars[0].occupied=true;
    select(Pistol);
}
bool displacedForTest() { return !cars[0].occupied && people[8].displaced && people[8].model; }
Point carForTest() { return {cars[0].x,cars[0].yaw,cars[0].z}; }
Point wheelForTest() {
    auto& a=cars[0];
    auto p=rig(a).pivot[RF];
    return {a.x-p.z,a.y+p.y,a.z+p.x};
}
unsigned flatsForTest() { return cars[0].flats; }
Point steeringForTest(unsigned model,float speed,float side,bool hand=false) {
    Actor a{};
    a.model=model;
    Controls keys{};
    keys.side=side; keys.brake=hand;
    // Hold longitudinal speed fixed to isolate steering from acceleration.
    for (int i=0;i<60;i++) {
        a.speed=speed;
        drive(a,keys,1.f/120);
    }
    return {a.wheelAngle,a.yaw,a.lateral};
}
void handlingForTest() {
    Controls in{};
    in.side=1;
    Actor car{};
    car.model=PedCount;
    const auto& gears=ratios[0];
    const int n=int(rig(car).gears);
    for (int i=1;i<n;i++) {
        const float middle=.5f*(gears[i].up+gears[i+1].down);
        assert(handling::shift(gears,n,i,1,middle)==i);
        assert(handling::shift(gears,n,i+1,1,middle)==i+1);
        assert(handling::shift(gears,n,i,1,gears[i].up+.01f)==i+1);
        assert(handling::shift(gears,n,i+1,0,gears[i+1].down-.01f)==i);
    }
    for (float speed:{6.f,14.f,28.f,-5.f}) {
        car={}; car.model=PedCount; car.speed=speed;
        for (int i=0;i<18;i++) drive(car,in,1.f/60);
        float radius=fabsf(car.speed/car.spin);
        printf("PSP Greenwood %.0f m/s radius %.2f m\n",speed,radius);
        // PC_TEST_STEER, same Greenwood, 18 ticks from straight ahead.
        const float reference=speed==6 ? 6.73f : speed==14 ? 11.92f : speed==28 ? 34.79f : 6.61f;
        assert(fabsf(radius-reference)<reference*.1f);
    }
    for (bool hand:{false,true}) {
        car={}; car.model=PedCount; car.speed=12;
        in={}; in.brake=hand; in.forward=hand ? 0 : -1;
        float metres=0;
        for (int i=0;i<240 && car.speed>.5f;i++) {
            drive(car,in,1.f/60);
            metres+=fabsf(car.speed)/60;
        }
        printf("PSP Greenwood 12 m/s %s brake %.2f m\n",hand ? "hand" : "foot",metres);
        assert(car.speed<=.5f && fabsf(metres-(hand ? 5.97f : 3.32f))<.25f);
    }
    for (unsigned model:{BMX,NRG}) for (int sign:{1,-1}) {
        car={}; car.model=model;
        in={}; in.forward=in.pull=sign;
        int ticks=0;
        do { car.speed=10; ++ticks; } while (!drive(car,in,1.f/60) && ticks<90);
        printf("PSP %u %s fall at %d ticks\n",model,sign>0 ? "wheelie" : "stoppie",ticks);
        assert(ticks==(sign<0 ? 46 : model==BMX ? 49 : 47));
    }
}
float flatPullForTest(unsigned mask) {
    Actor a{};
    a.model=PedCount; a.speed=10; a.flats=mask;
    for (int i=0;i<30;i++) drive(a,{},1.f/60);
    return a.yaw;
}
void damageFixture() {
    theftFixture();
    auto& car=cars[0];
    car.x=hero.x; car.z=hero.z-6; car.yaw=1.5707963f;
    car.occupied=false;
}
bool panelsForTest() {
    auto& a=cars[0];
    for (unsigned id=PedCount;id<=Patrol;id++) {
        unsigned mask=0;
        auto& m=dir.model[id];
        for (unsigned j=m.first;j<m.first+m.count;j++) mask|=1u<<dir.part[j].component;
        for (unsigned k:{Left,Right,Hood,Glass,BentLeft,BentRight,BentHood,BrokenGlass})
            if (!(mask&(1u<<k))) return false;
    }
    a.yaw=0;
    dent(a,11,{a.x,a.y+1,a.z-2});
    dent(a,5,{a.x-1,a.y+1,a.z});
    dent(a,5,{a.x+1,a.y+1,a.z});
    return a.panels==((1u<<Hood)|(1u<<Glass)|(1u<<Left)|(1u<<Right));
}
void driveByFixture(unsigned model,int side,bool cover) {
    bikeFixture(model,0,0);
    clearTrafficForTest();
    select(Pistol);
    auto& p=people[0];
    p.model=1; p.x=driver->x+side*7; p.z=driver->z-(side ? 0 : 7); p.y=driver->y;
    if (cover) {
        cars[1].x=driver->x+side*3.5f;
        cars[1].z=driver->z;
        cars[1].y=driver->y;
    }
}
void balanceForTest(bool front,float seconds,float metres,bool crash) {
    Actor a{};
    a.speed=10; a.pitch=front ? -.35f : .35f;
    balance.sample(a,metres,seconds);
    a.pitch=0;
    a.impactSpeed=crash ? 10 : 0;
    balance.sample(a,0,.016f);
    balance.sample(a,0,.016f);
}
float leanForTest() { return driver ? driver->lean : 0; }
void movementFixture() {
    reset();
    // Hold all ambient slots off the replay path, independent of spawn RNG.
    for (auto& p:people) { p={}; p.model=1; p.x=hero.x+25; p.y=hero.y; p.z=hero.z; }
    for (auto& a:cars) { a={}; a.model=PedCount; a.x=hero.x+25; a.y=hero.y; a.z=hero.z; }
    stepCount=0;
}
Point movementForTest() { return {hero.z,lift,float(stepCount)}; }
bool crouchingForTest() { return crouching; }
Point motionForTest(unsigned index) {
    auto& a=cars[index];
    return {a.speed,a.lateral,float(a.condition)};
}
void parkForTest(float x,float y,float z) {
    reset();
    driver=&cars[0];
    driver->x=x; driver->y=y; driver->z=z;
    driver->yaw=3.14159265f;
    ride=1;
}
#endif
const Combat& combat() { return weapon; }
bool driving() { return driver!=nullptr; }
Hud hud(float angle,uint16_t* radar) {
    const auto& a=focus();
    const auto* atlas=reinterpret_cast<const uint16_t*>(data+dir.radar);
    // Inverse rotate screen coordinates into the north-up SA map.
    const float scale=(driver ? 180.f : 110.f)*.128f/30;
    float c=cosf(angle)*scale,s=sinf(angle)*scale;
    float u=(a.x+3000)*.128f,v=(a.z+3000)*.128f;
    for (int y=0;y<64;y++) {
        float dx=u-31.5f*c-(y-31.5f)*s,dz=v-31.5f*s+(y-31.5f)*c;
        for (int x=0;x<64;x++,dx+=c,dz+=s) {
            int r=(2*x-63)*(2*x-63)+(2*y-63)*(2*y-63);
            uint16_t pixel=r>4096 ? 0 : 0xf111;
            if (r<3600) pixel=dx>=0 && dx<768 && dz>=0 && dz<768 ?
                atlas[int(dz)*768+int(dx)] : 0xf964;
            radar[(y/8*8+x/8)*64+y%8*8+x%8]=pixel;
        }
    }
    return {data+dir.icons[weapon.selected],data+dir.digits,minutes,wanted(),unsigned(a.condition),a.yaw-angle,busted ? data+dir.busted : nullptr,
            data+dir.letters,balance.shown};
}
void advanceClock(float dt) {
    crimeFraction+=dt*1000;
    crimeTime+=uint32_t(crimeFraction);
    crimeFraction-=uint32_t(crimeFraction);
    fraction+=dt;
    while (fraction>=1) {
        fraction-=1;
        minutes=(minutes+1)%1440;
        if (chaos && !policeNear(18)) {
            const auto region=weather::findRegion(focus().x,-focus().z);
            const bool remote=region==weather::REGION_DEFAULT || region==weather::REGION_DESERT;
            chaos=wanted_rules::decay(chaos,1,remote,driver && driver->model==Patrol);
        }
    }
    crimes.update(crimeTime,applyCrime);
}
Camera update(Controls in,float dt) {
    if (busted>0) {
        balance={};
        busted-=dt;
        if (busted<=0) {
            unsigned cash=weapon.money,time=minutes;
            reset();
            minutes=(time+360)%1440;
            weapon.money=cash>100 ? cash-100 : 0;
            for (auto& ammo:inventory) ammo={};
            weapon.ammo=weapon.reserve=0;
        }
        return view;
    }
    advanceClock(dt);
    if (hero.reaction>0) {
        hero.reaction+=dt;
        if (!hero.health && hero.reaction>=3) {
            select(Fists);
            Ammo saved[WeaponCount];
            memcpy(saved,inventory,sizeof saved);
            auto previous=weapon;
            unsigned time=minutes;
            reset();
            minutes=time;
            memcpy(inventory,saved,sizeof saved);
            weapon.money=previous.money;
            weapon.ammo=previous.ammo; weapon.reserve=previous.reserve;
            return view;
        }
        float recovery=tumble.time ? dir.duration[tumble.clip]+dir.duration[GetUp] : dir.duration[Hit];
        if (hero.health && hero.reaction>=recovery) { hero.reaction=0; tumble={}; }
        else in={};
    }
    for (auto& fx:impacts) fx.life=fmaxf(0,fx.life-dt);
    for (auto& p:people) p.flash=fmaxf(0,p.flash-dt);
    ++tick;
    yaw=angle(yaw+in.turn*dt*2.5f);
    pitch=fmaxf(-1.12f,fminf(.35f,pitch+in.tilt*dt));
    auto& centre=focus();
    bool ready=streamTerrain(centre.x,centre.y,centre.z);
    centre.y=ground(centre.x,centre.y,centre.z);
    behind=in.behind;
    if (in.centre) { yaw=centre.yaw; pitch=-.19f; }
    if (in.cycle) zoom=(zoom+1)%3;
    if (driver!=rollingExit.car) rollingExit={};
    if (!driver) stopToExit=false;
    if (stopToExit) {
        if (in.enter || distance(driver->speed,driver->lateral)<1) {
            in.enter=!in.enter;
            stopToExit=false;
        } else {
            in.forward=in.side=0;
            in.brake=true;
        }
    }
    if (rollingExit.car) in={};
    driveBy.update(in,dt);
    if (!door.car && !jumping && !cooldown && !weapon.reloading) pendingDoor|=in.enter;
    if (pendingDoor && ready) {
        pendingDoor=false;
        requestDoor();
    }
    if (rollingExit.car) in={};
    const bool free=!driver && !door.car && !jumping && !cooldown && !weapon.reloading && !hero.reaction && ready;
    crouching=pedmove::crouch(crouching,in.duck,!driver && !door.car && !hero.reaction &&
        !jumping && !in.aim && !in.attack && !weapon.reloading && !cooldown,in.fast,in.jump);
    if (free && in.jump) {
        jumpClip=active.gait!=Idle && pedmove::launchRight(active.phase) ? JumpRight : Jump;
        jumpTime=0;
        jumping=true;
    }
    // A streaming stall or look-back must not allow firing ahead of the
    // next shot, or cancel an almost complete magazine change.
    if (!ready || behind) {
        in.attack=in.aim=false;
        contact=false;
    }
    fight(in,dt,(!driver || driveBy.active()) && !door.car && !jumping && !hero.reaction);
    if (tumble.time) {
        if (ready) {
            int steps=1+int(dt*60);
            for (int i=0;i<steps;i++) slideRider(dt/steps);
        }
    } else if (door.car) {
        if (ready) stepDoor(dt);
    } else {
        auto& a=focus();
        Gait gait=Idle;
        if (driver) {
            if (!in.look && !in.turn) yaw=angle(yaw+angle(a.yaw-yaw)*dt*4);
        } else {
            if (weapon.aiming || weapon.reloading || cooldown>0) in.side=in.forward=0;
            // Map the analog stick to the PC walk modifier and use the same
            // input_bridge heading convention (PSP Z is negative world Y).
            bool walk=crouching || (!in.fast && distance(in.side,in.forward)<.6f);
            float heading=-a.yaw;
            pedmove::Input stick{in.side*128,in.forward*128,walk,true,-yaw};
            bool moving=pedmove::steer(motion,stick,dt,heading);
            a.yaw=-heading;
            gait=pedmove::gait(moving,walk,in.fast);
            a.speed=pedmove::speed(gait);
            if (crouching && dt>0) {
                // Match the desktop 60 Hz ramp even on a 20 Hz render frame.
                const int ticks=std::max(1,int(dt*60+.5f));
                float scale=0;
                for (int i=0;i<ticks;i++) {
                    duckCommand=pedmove::duckCommand(duckCommand,moving ? 1.f : 0.f,dt/ticks);
                    scale+=pedmove::duckStrideScale(duckCommand);
                }
                a.speed=dir.duckStride/dir.duration[DuckMove]*(scale/ticks);
                if (a.speed>0) gait=Walk;
            } else duckCommand=0;
            if (jumping) advanceJump(dt,gait>=Run,in.fast);
        }
        int steps=driver ? 1+int(dt*60) : 1;
        float sub=dt/steps;
        for (int i=0;i<steps;i++) {
            if (driver) {
                if (!ready) break;
                a.impactSpeed=0;
                if (drive(a,in,sub)) {
                    balance={};
                    a.impactSpeed=fmaxf(4,fabsf(a.speed)*.65f);
                    eject(a,velocity(a));
                    break;
                }
                in.hop=false;
                auto before=velocity(a);
                for (auto& b:cars) if (b.model && &b!=driver) collide(a,b,sub);
                float oldX=a.x,oldZ=a.z;
                roll(a,sub);
                if (bike(a)) balance.sample(a,distance(a.x-oldX,a.z-oldZ),sub);
                if (a.impactSpeed*12>75) { eject(a,before); break; }
                runOver(a);
                continue;
            }
            float x=a.x+sinf(a.yaw)*sub*a.speed,z=a.z-cosf(a.yaw)*sub*a.speed;
            bool blocked=!ready;
            for (auto& b:cars) if (b.model && &b!=driver && fabsf(a.y-b.y)<2) {
                float dx=x-b.x,dz=z-b.z,s=sinf(b.yaw),co=cosf(b.yaw);
                float r=.22f;
                if (fabsf(dx*co+dz*s)<halfWidth(b)+r && fabsf(dx*s-dz*co)<halfLength(b)+r &&
                    distance(dx,dz)<separation(a,b)) blocked=true;
            }
            for (auto& b:people) if (b.model && b.health>0 && fabsf(a.y-b.y)<1.6f) {
                float d=distance(x-b.x,z-b.z);
                if (d<.58f && d<separation(a,b)) blocked=true;
            }
            if (!blocked) blocked=moveTerrain(a.x,a.y,a.z,x-a.x,z-a.z,a.yaw,false,lift);
            if (blocked) a.speed=0;
            animate(blocked ? Idle : gait,dt);
            if (blocked) break;
        }
    }

    if (rollingExit.car && ready && driver==rollingExit.car) {
        rollingExit.ticks+=dt*60;
        Point out;
        const bool saddle=bike(*driver);
        if (!doorPoint(*driver,rollingExit.side,out)) rollingExit={};
        else if (rollingExit.ticks>=vehicle_action::releaseTicks(saddle)) {
            bailOut(*driver,out,rollingExit.side);
            rollingExit={};
        }
    }
    for (unsigned i=0;i<4;i++) follow(cars[i],true,i,dt);
    for (unsigned i=0;i<6;i++) follow(people[i],false,i,dt);
    for (unsigned i=8;i<12;i++) if (people[i].model) follow(people[i],false,i,dt);
    projectiles(dt);
    for (unsigned i=6;i<8;i++) if (cars[i].recoil>0 || cars[i].burn) follow(cars[i],true,i,dt);
    fires(dt);
    if (ready) police(dt);
    if (busted) sfx::reset();
    else vehicleSounds(in.brake);
    collect(dt);
    if (!driver || busted || !driver->condition) driveBy.cancel();
    if (!driver || !bike(*driver)) balance={};
    view=camera();
    return view;
}
void draw() {
    const auto& c=view;
    for (auto& a:cars) render(a,c);
    for (unsigned i=0;i<2;i++) {
        auto& a=cars[4+i];
        if (a.model && a.condition && !units[i].deployed && wanted()) {
            float side=tick%24<12 ? -.43f : .43f;
            effect(c,{a.x+side*cosf(a.yaw),a.y+1.65f,a.z+side*sinf(a.yaw)},side<0 ? RedLamp : BlueLamp,1);
        }
    }
    for (unsigned i=0;i<4;i++) {
        auto& a=cars[i];
        if (!a.occupied || !a.condition || separation(a,focus())>24) continue;
        auto& p=seats[i];
        p.model=2; p.seated=true; p.yaw=a.yaw;
        p.jacked=door.car==&a && door.action==Stage::Pull ? door.t : 0;
        auto seat=rig(a).pivot[0];
        if (p.jacked>0) {
            p.x=door.out.x; p.y=door.out.y; p.z=door.out.z;
            render(p,c);
            continue;
        }
        float side=-seat.x;
        p.x=a.x+side*cosf(a.yaw)-seat.z*sinf(a.yaw);
        p.z=a.z+side*sinf(a.yaw)+seat.z*cosf(a.yaw);
        p.y=a.y+seat.y-.12f;
        render(p,c);
    }
    for (auto& a:people) render(a,c);
    for (auto& r:rewards) if (r.life>0) render(r.item,c);
    if ((!driver || bike(*driver) || driveBy.active()) && eyeDistance>.65f) render(hero,c);
    for (auto& g:grenades) {
        auto& a=g.item;
        if (g.fuse) render(a,c);
        if (g.blast) effect(c,{a.x,a.y+.45f,a.z},Blast,g.blast/.45f);
    }
    for (auto& a:cars) plume(a,c);
    for (auto& fx:impacts) if (fx.life>0) effect(c,fx.at,fx.kind,fx.life/.18f);
}
}
