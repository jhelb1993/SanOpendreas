#include "platform/pc/weapons.h"
#include "platform/pc/multiplayer.h"
#include "game/world.h"
#include "platform/pc/scm.h"
#include "game/scm_vm.h"
#include "platform/pc/police.h"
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

int Patrol::actor() const { return Officer+int(this-patrols); }
int driver(int car) {
    if (car>0) for (auto& patrol:patrols) if (patrol.unit==car) return patrol.actor();
    return 0;
}
float Patrol::distance() const { return hypotf(cop.x-player::g.x,cop.y-player::g.y); }

void Patrol::motion(pc_ped::Motion m) {
    pc_ped::animate(Skin,m,pose,cop.motion!=m || !pose.duration);
    cop.motion=m;
}

void Patrol::dismiss() {
    if (unit) {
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

void standDown() {
    for (auto& patrol:patrols) if (patrol.cop.model) patrol.dismiss();
    delay={}; retry=0; detained=false;
}
void reset() { standDown(); ready=false; }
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
    for (int side=-1;side<=1;side+=2) {
        float x=c.x+side*1.65f*cosf(c.heading),y=c.y+side*1.65f*sinf(c.heading),z=c.z;
        if (!floorAt(x,y,z) || !clear(x,y,z)) continue;
        c.traffic=false; c.mission=0; c.speed=0;
        unit=0;
        cop.x=x; cop.y=y; cop.z=z;
        motion(pc_ped::Idle);
        break;
    }
}

void Patrol::hurt(int hp) {
    cop.health=hp>0 ? hp : 0;
    if (!cop.health) { combat.jetpack=false; cop.special=0; }
    hold={};
    wait=cop.health ? 24 : 360;
    motion(cop.health ? pc_ped::Hurt : pc_ped::Down);
}

void draw(const unsigned char light[3]) {
    for (auto& patrol:patrols) if (patrol.cop.model && !patrol.unit &&
        world::visibleInArea(patrol.cop.area,world::area()) && !mp_game::drawScriptPose(patrol.actor(),light))
        pc_ped::render(Skin,patrol.cop,patrol.pose,light);
}

void release() {
    auto& p=player::g;
    const auto* station=scm::k_police;
    for (const auto& s:scm::k_police)
        if (s.distance2(p.x,p.y)<station->distance2(p.x,p.y)) station=&s;
    auto& c=pc_car::current();
    if (c.occupied) { c.occupied=false; c.speed=c.lateral=c.yawRate=c.power=0; }
    standDown();
    p.heading=station->heading;
    if (pc_scm::runtime().restarts().arrestPenalties) pc_weapons::reset(false);
    p.health=p.maxHealth;
    col::resetScene();
    pc_walk_resume(station->x,station->y,station->z);
}

void tick() {
    using namespace pc_car;
    const auto& p=player::g;
    if (!ready || detained) return;
    if (!wanted()) {
        if (delay.ground) standDown();
        return;
    }
    delay.update(1,true,false);
    int active=0,vehicles=0;
    for (auto& patrol:patrols) if (patrol.cop.model) {
        patrol.advance();
        if (detained) return;
        if (patrol.cop.model) {
            ++active;
            if (patrol.unit) ++vehicles;
        } else if (retry<5*60) retry=5*60;
    }
    if (retry && --retry) return;
    const auto limit=limits[p.wantedLevel>6 ? 6 : p.wantedLevel];
    if (active>=limit.officers || delay.ground<veh::Dispatch::Police || pc_pop::noCops(p.x,p.y)) return;
    // Keep dismounted cruisers in the local budget. An officer getting
    // out shouldn't immediately summon another vehicle to the same street.
    for (int i=0;i<pc_car::Capacity;i++) {
        auto& c=cars[i];
        if (c.exists && c.type==Cruiser && !c.occupied && !driver(i+1) &&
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
    if (cop.frozen && cop.health) { cop.speed=0; motion(pc_ped::Idle); return; }
    if (unit) { combat.jetpack=false; cop.special=0; cop.jetFall=0; }
    else if (pc_ped::jetStep(cop,combat,Skin,pose)) {
        hold={};
        if (distance()>65) dismiss();
        return;
    }
    using namespace pc_car;
    const auto& p=player::g;
    if (unit) {
        auto& c=cars[unit-1];
        cop.x=c.x; cop.y=c.y; cop.z=c.z;
        if (!c.exists || distance()>145) { dismiss(); return; }
        if (magnitude(c)<2) ++stuck;
        else stuck=0;
        if (stuck>60*8) { dismiss(); return; }
        if ((distance()<14 || (stuck>60*2 && distance()<30)) && magnitude(c)<2 &&
            !wait && (!current().occupied || magnitude(current())<.35f)) {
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
    if (!chasing) return;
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
        (driving ? magnitude(car)<.35f : p.speed<.5f) &&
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
