#include "platform/pc/weapons.h"
#include "platform/pc/multiplayer.h"
#include "game/world.h"
#include "game/zones.h"
#include "platform/pc/scm.h"
#include "game/scm_vm.h"
#include "platform/pc/police.h"
#include "platform/pc/police_chase.h"
#include "platform/pc/radar.h"
#include "game/arrest.h"
#include "game/dispatch.h"
#include "platform/pc/population.h"
#include "game/collision.h"
#include "game/player.h"
#include "game/police_stations.h"

namespace pc_police {
bool ready,detained;
Patrol patrols[Capacity];
static veh::Dispatch delay;
static int retry;
static bool withdrawing;
static unsigned bikeTicks;
static bool onBikes;
bool bikeShift() {
    auto& p=player::g;
    return onBikes && pc_scm::rules().copsOnBikes && p.wantedLevel<3 &&
           zones::cityAt(p.x,p.y,p.z)!=0;
}

int Patrol::actor() const { return Officer+int(this-patrols); }
int driver(int car) {
    if (car>0) for (auto& patrol:patrols) if (patrol.unit==car && !patrol.passenger) return patrol.actor();
    return 0;
}
int partner(int car,int seat) {
    if (car>0) for (auto& patrol:patrols) if (patrol.unit==car && patrol.passenger==seat+1) return patrol.actor();
    return 0;
}
float Patrol::distance() const { return hypotf(cop.x-player::g.x,cop.y-player::g.y); }

int Patrol::skin() const {
    int slot=pc_ped::cachedSkin(cop.model);
    return slot<0 ? Skin : slot;
}

void Patrol::motion(pc_ped::Motion m) {
    pc_ped::animate(skin(),m,pose,cop.motion!=m || !pose.duration);
    cop.motion=m;
}

void Patrol::dismiss() {
    if (unit && !passenger) {
        auto& c=pc_car::cars[unit-1];
        c.mission=0;
        c.traffic=false;
        c.speed=0;
        if (distance()>90) c={};
    }
    if (cop.model) pc_ped::forget(actor());
    *this={};
}

static bool floorAt(float x,float y,float& z) {
    col::Hit hit;
    if (!col::groundAt(x,y,z+1,z-1.6f,hit) || hit.nz<.6f) return false;
    z=hit.z;
    return true;
}

bool Patrol::clear(float x,float y,float z) const {
    float a[]={cop.x,cop.y,cop.z+1},b[]={x,y,z+1};
    col::Hit h;
    return !col::castSegment(a,b,h);
}

// CWanted::NumOfHelisRequired. Aircraft have independent response clocks
// and use the same vehicle pool, damage, engine audio and weapon traces.
struct Flight {
    int handle,cooldown,age;
    float angle;
    pc_ped::State gunner;
    pc_car::Car* aircraft() const {
        if (!handle) return nullptr;
        auto& c=pc_car::cars[handle-1];
        return c.exists && c.type==Heli && !c.occupied ? &c : nullptr;
    }
};
static Flight air[2];
int flights() { return int(air[0].aircraft()!=nullptr)+int(air[1].aircraft()!=nullptr); }
static void airSupport(bool pursue) {
    using namespace pc_car;
    const auto& p=player::g;
    int count=pursue && !world::area() && pc_scm::rules().pursuitHeli(p.wantedLevel) &&
        !pc_pop::noCops(p.x,p.y) ? (p.wantedLevel==3 ? 1 : 2) : 0;
    for (int i=0;i<2;++i) {
        auto& f=air[i];
        auto* c=f.aircraft();
        bool required=i<count;
        if (!c) {
            if (f.handle) { f={}; f.cooldown=60*15; }
            if (!required) { f.age=0; continue; }
            if (!pc_scm::rules().streaming) continue;
            if (f.cooldown) { --f.cooldown; continue; }
            if (++f.age<int(veh::Dispatch::Air)+i*360 || !available(Heli)) continue;
            f.age-=60;
            int slot=pc_car::Capacity-1;
            while (slot>0 && (cars[slot].exists || slot==selected)) --slot;
            if (!slot) continue;
            for (int j=0;j<12;++j) {
                float a=(j+i*6)*.52359878f;
                float x=p.x+115*cosf(a),y=p.y+115*sinf(a),z=p.z+42+i*12;
                if (!offCamera(x,y,z,12)) continue;
                resetDamage(slot);
                c=&cars[slot];
                *c={}; c->type=Heli; c->exists=c->remoteDriver=true;
                c->x=x; c->y=y; c->z=z; c->heading=atan2f(x-p.x,p.y-y);
                f.handle=slot+1; f.age=0; f.angle=a;
                f.gunner.car=f.handle;
                f.gunner.weapons.give(31,1000);
                break;
            }
            continue;
        }
        ++f.age;
        float dx=c->x-p.x,dy=c->y-p.y,r=hypotf(dx,dy);
        if (!c->health || world::area() || r>250 || (!required && r>100 && offCamera(c->x,c->y,c->z,12))) {
            *c={}; f={}; f.cooldown=15*60;
            continue;
        }
        if (c->rotorLimit()<.75f) {
            specialStep(*c,0);
            continue;
        }
        c->rotorRPM=c->rotorLimit();
        c->spin=fmodf(c->spin+.52f*c->rotorRPM,6.2831853f);
        if (!required) {
            c->x+=dx/fmaxf(1,r)*.45f; c->y+=dy/fmaxf(1,r)*.45f; c->z+=.12f;
            if (c->z>p.z+120) { *c={}; f={}; }
            continue;
        }
        f.angle+=i ? -.004f : .004f;
        float x=p.x+cosf(f.angle)*32,y=p.y+sinf(f.angle)*32;
        if (current().occupied) { x+=vx(current()); y+=vy(current()); }
        float u=x-c->x,v=y-c->y,dist=hypotf(u,v);
        float k=fminf(.025f,.75f/fmaxf(1,dist));
        float a[]={c->x,c->y,c->z},b[]={c->x+u*k*15,c->y+v*k*15,c->z};
        col::Hit obstacle;
        if (col::castSegment(a,b,obstacle)) c->z+=.2f;
        else {
            c->x+=u*k; c->y+=v*k;
            c->z+=fmaxf(-.1f,fminf(.15f,(p.z+26+i*12-c->z)*.02f));
        }
        c->heading=atan2f(dx,-dy);
        c->speed=dist*k*60;
        // Short bursts with a break between passes. The shared trace rejects
        // covered targets and respects SCM damage immunity.
        if (f.age>240 && f.age%360<54 && r<48 && p.wantedLevel>=4) {
            auto& s=f.gunner;
            s.x=c->x; s.y=c->y; s.z=c->z-1;
            pc_weapons::shootAt(s,0,current().occupied ? -selected-1 : 1,p.x,p.y,p.z+(current().occupied ? 0.f : .85f),true);
        }
    }
}

void standDown() {
    for (auto& f:air) {
        if (auto* c=f.aircraft()) *c={};
        f={};
    }
    for (auto& patrol:patrols) if (patrol.cop.model) patrol.dismiss();
    delay={}; retry=0; detained=false; withdrawing=false;
}
void reset() { standDown(); ready=false; bikeTicks=0; onBikes=false; }
bool nearby() {
    for (const auto& patrol:patrols)
        if (patrol.cop.model && patrol.cop.health && patrol.distance()<18 &&
            fabsf(patrol.cop.z-player::g.z)<5) return true;
    return false;
}

int create(float x,float y,float z) {
    for (auto& patrol:patrols) if (!patrol.cop.model) {
        patrol.cop={Model,x,y,z,0,0,pc_ped::Idle};
        patrol.cop.weapons.give(22,17);
        patrol.motion(pc_ped::Idle);
        return patrol.actor();
    }
    return 0;
}

void Patrol::leave() {
    if (!unit) return;
    auto& c=pc_car::cars[unit-1];
    for (int attempt=0;attempt<2;++attempt) {
        int side=(passenger%2 ? 1 : -1)*(attempt ? -1 : 1);
        float offset=passenger>=2 ? -1.6f : 0;
        float width=c.type==Bike ? .95f : c.type==Rhino ? 2.5f : 1.65f;
        float x=c.x+side*width*cosf(c.heading)-offset*sinf(c.heading);
        float y=c.y+side*width*sinf(c.heading)+offset*cosf(c.heading),z=c.z;
        if (!floorAt(x,y,z) || !clear(x,y,z)) continue;
        if (!passenger) { c.traffic=false; c.mission=0; c.speed=0; }
        passenger=0;
        unit=0;
        wait=0; // The retry timer only applies while still seated.
        cop.x=x; cop.y=y; cop.z=z;
        motion(pc_ped::Idle);
        break;
    }
}

void Patrol::hurt(int hp) {
    if (hp<=0 && unit) {
        const auto& c=pc_car::cars[unit-1];
        cop.x=c.x; cop.y=c.y; cop.z=c.z;
        passenger=unit=0;
    }
    cop.health=hp>0 ? hp : 0;
    if (!cop.health) { combat.jetpack=false; cop.special=0; }
    hold={};
    wait=cop.health ? 24 : 360;
    motion(cop.health ? pc_ped::Hurt : pc_ped::Down);
}

void draw(const unsigned char light[3]) {
    for (auto& patrol:patrols) if (patrol.cop.model && !patrol.unit &&
        world::visibleInArea(patrol.cop.area,world::area()) && !mp_game::drawScriptPose(patrol.actor(),light))
        pc_ped::render(patrol.skin(),patrol.cop,patrol.pose,light);
}

void release() {
    auto& p=player::g;
    scm::RestartPoint destination{};
    auto& restarts=pc_scm::runtime().restarts();
    if (!restarts.choose(true,p.x,p.y,p.heading,3,destination)) {
        destination=scm::k_police[0];
        for (const auto& s:scm::k_police)
            if (s.distance2(p.x,p.y)<destination.distance2(p.x,p.y)) destination=s;
    }
    auto& c=pc_car::current();
    if (c.occupied) { c.occupied=false; c.speed=c.lateral=c.yawRate=c.power=0; }
    standDown();
    p.heading=destination.heading;
    if (pc_scm::runtime().restarts().arrestPenalties) pc_weapons::reset(false);
    p.health=p.maxHealth;
    col::resetScene();
    pc_walk_resume(destination.x,destination.y,destination.z);
}

void tick() {
    using namespace pc_car;
    const auto& p=player::g;
    if (!ready || detained) return;
    for (auto& patrol:patrols) patrol.cop.event.advance(1);
    // CStreaming::StreamCopModels alternates bike and car shifts.
    if (p.wantedLevel>=3 || !pc_scm::rules().copsOnBikes) onBikes=false;
    if (bikeTicks) --bikeTicks;
    else if (p.wantedLevel<3 && pc_scm::rules().copsOnBikes) {
        onBikes=!onBikes;
        bikeTicks=1800+delay.now%1200;
    }
    bool pursuing=wanted();
    airSupport(pursuing);
    if (!pursuing) {
        if (!delay.ground && !withdrawing) return;
        if (mp_playing() || world::area() || !p.health) { standDown(); return; }
        // Lose the siren and radar immediately. Visible cruisers go back
        // to their lane instead of disappearing when the last star fades.
        delay={}; retry=0; withdrawing=false;
        for (auto& patrol:patrols) if (patrol.cop.model) {
            auto& s=patrol.cop;
            if (patrol.unit) {
                auto& c=cars[patrol.unit-1];
                if (!c.exists) { patrol.dismiss(); continue; }
                c.mission=0;
                s.x=c.x; s.y=c.y; s.z=c.z;
            } else if (s.health) {
                s.aiming=false; s.speed=0;
                patrol.motion(pc_ped::Idle);
            }
            patrol.chasing=false;
            patrol.hold={};
            patrol.slowTicks=0;
            if (patrol.distance()>180 || (patrol.distance()>18 && offCamera(s.x,s.y,s.z,5)))
                patrol.dismiss();
            else withdrawing=true;
        }
        return;
    }
    if (withdrawing) {
        for (auto& patrol:patrols) if (patrol.cop.model && patrol.cop.health) {
            if (!patrol.unit) patrol.chasing=true;
            else if (!patrol.passenger) cars[patrol.unit-1].mission=BlockFar;
        }
        withdrawing=false;
    }
    delay.update(1,true,false);
    int active=0,vehicles=0;
    for (auto& patrol:patrols) if (patrol.cop.model) {
        patrol.advance();
        if (detained) return;
        if (patrol.cop.model) {
            ++active;
            if (patrol.unit && !patrol.passenger) ++vehicles;
        } else if (retry<5*60) retry=5*60;
    }
    if (retry && --retry) return;
    const auto limit=limits[p.wantedLevel>6 ? 6 : p.wantedLevel];
    if (!pc_scm::rules().streaming || world::area() || active>=limit.officers || !delay.patrol(0) || pc_pop::noCops(p.x,p.y)) return;
    // Keep dismounted cruisers in the local budget. An officer getting
    // out shouldn't immediately summon another vehicle to the same street.
    for (int i=0;i<pc_car::Capacity;i++) {
        auto& c=cars[i];
        if (c.exists && groundUnit(c.type) && !c.occupied && !driver(i+1) &&
            hypotf(c.x-p.x,c.y-p.y)<65) ++vehicles;
    }
    // Backups arrive less frequently at low wanted levels. Only one route
    // can be pending until the SCM driver's creation event is processed.
    retry=(p.wantedLevel<=2 ? 10 : p.wantedLevel<=4 ? 7 : 5)*60;
    Car spawn{};
    if (vehicles<limit.cars && plan(spawn) && dispatch(spawn)) return;
    // Don't drop a foot patrol alongside a moving car. If the road is
    // temporarily unsuitable, let the first car approach from another lane.
    if (!current().occupied && (vehicles>=limit.cars || delay.now>=12*60)) {
        // Probe inward to the 14 m collision window on narrow streets.
        for (int r=24;r>=14;r-=5) for (int i=0;i<16;i++) {
            float angle=(i+active*5)*.39269908f;
            float x=p.x+r*cosf(angle),y=p.y+r*sinf(angle),z=p.z;
            // A sidewalk may be below a raised plaza or station entrance.
            col::Hit ground;
            if (pc_pop::noCops(x,y) || !col::groundAt(x,y,z+1,z-4,ground) || ground.nz<.6f) continue;
            z=ground.z;
            if (!offCamera(x,y,z+1,2)) continue;
            bool clear=true;
            for (auto& other:patrols) if (other.cop.model && hypotf(x-other.cop.x,y-other.cop.y)<8) clear=false;
            for (auto& car:cars) if (car.exists && hypotf(x-car.x,y-car.y)<4) clear=false;
            if (clear && callFoot(x,y,z)) return;
        }
    }
    retry=60;
}

void Patrol::advance() {
    cop.aiming=false;
    if (pc_ped::recoveryStep(cop,skin(),pose)) return;
    if (cop.frozen && cop.health) { cop.speed=0; motion(pc_ped::Idle); return; }
    if (unit) { combat.jetpack=false; cop.special=0; cop.jetFall=0; }
    else if (pc_ped::jetStep(cop,combat,skin(),pose)) {
        hold={};
        if (distance()>65) dismiss();
        return;
    }
    using namespace pc_car;
    const auto& p=player::g;
    if (unit) {
        auto& c=cars[unit-1];
        cop.x=c.x; cop.y=c.y; cop.z=c.z;
        const float range=distance();
        if (!c.exists || pursuit::retire({145,200},range,passenger ? 0 : stuck,
                (range>145 || (stuck>480 && range>30)) && offCamera(c.x,c.y,c.z,5))) {
            dismiss();
            return;
        }
        if (passenger) {
            // A single driver controls the car. The partner follows through
            // the same SCM exit and foot pursuit tasks once the driver leaves.
            if (!driver(unit) && !wait) { dismount(actor(),unit); wait=15; }
            if (wait) --wait;
            return;
        }
        if (magnitude(c)<2) ++stuck;
        else stuck=0;
        // CCarAI::UpdateCarAI. A momentary brake tap must not empty a cruiser.
        const auto& target=current();
        slowTicks=pursuit::confirm(slowTicks,1,target.occupied,magnitude(target),c.mission==RamClose);
        if (!wait && pursuit::dismount(!c.health,target.occupied,target.upZ()<0,
                                       slowTicks,stuck,range,c.z-p.z,magnitude(c))) {
            dismount(actor(),unit);
            wait=15;
        }
        if (wait) --wait;
        return;
    }
    if (wait) {
        anim::advance(pose,1);
        if (!--wait && !cop.health) dismiss();
        return;
    }
    if (distance()>65) { dismiss(); return; }
    if (!chasing) { approachTicks=0; return; }
    // CSetPiece::Update gives a foot officer an initial approach target.
    if (approachTicks>0 && distance()>3) {
        --approachTicks;
        const float dx=approachX-cop.x,dy=approachY-cop.y,d=hypotf(dx,dy);
        if (d>.5f) {
            float x=cop.x+dx/d*.075f,y=cop.y+dy/d*.075f,z=cop.z;
            separate(x,y,z);
            col::pushSphere(x,y,z+.8f,col::PED_RADIUS);
            if (floorAt(x,y,z)) {
                cop.x=x; cop.y=y; cop.z=z;
                cop.heading=atan2f(-dx,dy); cop.speed=4.5f;
                motion(pc_ped::Run);
                return;
            }
        }
    }
    approachTicks=0;
    const auto& car=current();
    float x=p.x,y=p.y,z=p.z;
    bool driving=car.occupied;
    if (driving) {
        const auto& model=modelFor(car.type);
        float side=-fabsf(model.seat[0])-.951f,front=model.seat[1]-.486f;
        x+=side*cosf(car.heading)-front*sinf(car.heading);
        y+=side*sinf(car.heading)+front*cosf(car.heading);
        z-=model.rideHeight;
    }
    float dx=x-cop.x,dy=y-cop.y,d=hypotf(dx,dy);
    cop.heading=atan2f(-dx,dy);
    // CTaskSimpleArrestPed. A moving target can break the hold.
    if (!pc_vehicle_busy() && !player::isSwimming() &&
        arrest::stationary(driving,driving ? magnitude(car) : p.speed) &&
        hold.inReach(driving,dx,dy,z-cop.z) && clear(x,y,z)) {
        cop.speed=0;
        motion(pc_ped::Idle);
        if (hold.advance(driving,1) && arrestPlayer()) detained=true;
        return;
    }
    hold={};
    if (!driving && p.wantedLevel>=2 && pc_weapons::engage(cop,actor(),d)) {
        motion(pc_ped::Idle);
        return;
    }
    if (d<.65f) { motion(pc_ped::Idle); return; }
    cop.speed=5.2f;
    float nx=cop.x+dx/d*cop.speed/60,ny=cop.y+dy/d*cop.speed/60,nz=cop.z;
    for (const auto& other:patrols) {
        if (&other==this || !other.cop.model || other.unit || !other.cop.health) continue;
        float u=nx-other.cop.x,v=ny-other.cop.y,r=hypotf(u,v);
        if (r>0 && r<.7f) { nx+=u*(.7f/r-1); ny+=v*(.7f/r-1); }
    }
    separate(nx,ny,nz);
    col::pushSphere(nx,ny,nz+.8f,col::PED_RADIUS);
    if (floorAt(nx,ny,nz)) {
        cop.x=nx; cop.y=ny; cop.z=nz;
    }
    motion(pc_ped::Run);
}
}
