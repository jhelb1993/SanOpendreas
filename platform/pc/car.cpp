#include "game/vehicle_damage.h"
#include "platform/pc/checkpoints.h"
#include "game/sprint_energy.h"
#include "game/world.h"
#include "game/scm_vm.h"
#include "platform/pc/fight.h"
#include "src/multiplayer/session.h"
#include "platform/pc/street.h"
#include "platform/pc/heavy.h"
#include "platform/pc/parachute.h"
#include "platform/pc/jetpack.h"
#include "platform/pc/vehicle_pose.h"
#include "platform/pc/weapons.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/police.h"
#include "platform/pc/police_chase.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/car.h"
#include "platform/pc/bike_steering.h"
#include "platform/pc/tyre_effects.h"
#include "platform/pc/audio.h"
#include "engine/input_bits.h"
#include "game/player.h"
#include "platform/pc/scm.h"
#include "game/scm_rules.h"
#include "game/collision.h"
#include "game/contact_geometry.h"
#include "game/road_props.h"
#include "game/waterlevel.h"
#include "game/skidmarks.h"
#include "game/vehicle_environment.h"
#include "game/weather.h"
#include <math.h>
#include <initializer_list>
#include <stdio.h>

namespace pc_car {
Car cars[Capacity]{};
int selected;
static vehicle_environment::Lighting lighting{12,0,0};
static float blink,effects;
float effectTime() { return effects; }
static void lightClock(unsigned hour,unsigned minute,float dt) {
    effects+=dt;
    lighting=vehicle_environment::lighting(hour,minute,weather::g.foggyness,weather::g.wetRoads);
    blink=fmodf(blink+dt,.512f);
}
bool flashPhase() { return blink<.25f; }
bool Car::signal() const {
    return health && (siren || (!occupied && pc_police::pursuitMission(mission) && pc_police::driver(int(this-cars)+1)));
}
bool Car::headlights() const {
    // Model previews may use a temporary car outside the pool.
    const auto offset=reinterpret_cast<uintptr_t>(this)-reinterpret_cast<uintptr_t>(cars);
    const unsigned slot=offset<sizeof(cars) ? unsigned(offset/sizeof(Car)) : 0;
    return health && !pc_scm::rules().vehicleBlackout &&
        (alarm ? blink>=.256f : lightControl.enabled(lighting.automatic(slot),engineOn(),false));
}
namespace {
constexpr float Step=1.f/60.f;
float accumulator,orbit;

float towards(float value,float target,float delta) {
    return value+fmaxf(-delta,fminf(delta,target-value));
}
void point(const Car& c,float right,float front,float& x,float& y) {
    const float s=sinf(c.heading),co=cosf(c.heading);
    x=c.x+right*co-front*s;
    y=c.y+right*s+front*co;
}

}

// Four tyre probes follow the road. Reject unsupported drops and submerged
// road surfaces until the desktop vehicle controller has buoyancy.
bool settle(Car& c) {
    const auto& model=modelFor(c.type);
    float heights[4];
    const float s=sinf(c.heading),co=cosf(c.heading);
    for (int i=0;i<4;i++) {
        const auto& w=model.wheel[i];
        float x=c.x+w[0]*co-w[1]*s,y=c.y+w[0]*s+w[1]*co,level;
        col::Hit h;
        if (!col::groundAt(x,y,c.z+.25f,c.z-2,h) || h.nz<.68f ||
            (water::levelAt(x,y,level) && h.z<level-.45f)) return false;
        heights[i]=h.z;
        c.surface[i]=h.surface;
    }
    float z=(heights[0]+heights[1]+heights[2]+heights[3])*.25f+model.rideHeight;
    if (fabsf(z-c.z)>.48f) return false;
    c.vertical=c.pitchRate=c.rollRate=0;
    c.contacts=model.bike() ? 5 : 15;
    c.groundZ=z-model.rideHeight;
    c.supported=false;
    const auto& spring=model.handling.suspension;
    for (float& t:c.travel) t=spring[4]+(spring[3]-spring[4])*.25/spring[0];
    c.pitch=atan2f(heights[0]+heights[1]-heights[2]-heights[3],2*model.wheelbase);
    c.roll=atan2f(heights[0]+heights[2]-heights[1]-heights[3],3.64f);
    if (model.bike()) {
        c.roll=0;
        c.pitch=atan2f(heights[0]-heights[2],model.wheelbase);
        c.coast=0;
    }
    c.z=z;
    return true;
}

namespace {
using contacts::Vec;

// Impulses change the velocities, but the chassis axes stay fixed until
// the integrator advances the pose. Reuse only the axes across wheel hits.
struct Heading {
    float s,co;
    explicit Heading(const Car& c) : s(sinf(c.heading)),co(cosf(c.heading)) {}
    Vec linear(const Car& c) const {
        return {c.lateral*co-c.speed*s,c.lateral*s+c.speed*co,c.vertical};
    }
};

// Match the renderer's heading, pitch, roll order in SA world coordinates.
struct Frame {
    Vec right,forward,up,centre;
    Heading heading;
    explicit Frame(const Car& c) : heading(c) {
        float s=heading.s,co=heading.co,p=sinf(c.pitch),q=cosf(c.pitch);
        Vec x{co,s,0},z{s*p,-co*p,q};
        forward={-s*q,co*q,p};
        right=x*cosf(c.roll)-z*sinf(c.roll);
        up=x*sinf(c.roll)+z*cosf(c.roll);
        const auto& com=modelFor(c.type).handling.com;
        centre=rotate(com[0],com[1],com[2]+(c.occupied ? c.balanceZ : 0));
    }
    Vec rotate(float x,float y,float z) const { return right*x+forward*y+up*z; }
};
Vec origin(const Car& c) { return {c.x,c.y,c.z}; }
Vec velocityAt(const Car& c,Vec arm,const Heading& heading) {
    const float s=heading.s,co=heading.co;
    Vec angular{co*c.pitchRate-s*c.rollRate,s*c.pitchRate+co*c.rollRate,c.yawRate};
    return heading.linear(c)+angular.cross(arm);
}
Vec velocityAt(const Car& c,Vec arm) { return velocityAt(c,arm,Heading(c)); }
float inverseMass(const Car& c,Vec arm,Vec normal) {
    const auto& h=modelFor(c.type).handling;
    Vec lever=arm.cross(normal);
    return 1/h.mass+lever.dot(lever)/h.turn_mass;
}
void applyImpulse(Car& c,Vec arm,Vec impulse,const Heading& heading) {
    const auto& h=modelFor(c.type).handling;
    Vec dv=impulse*(1/h.mass),turn=arm.cross(impulse)*(1/h.turn_mass);
    const float s=heading.s,co=heading.co;
    c.speed+=dv.y*co-dv.x*s;
    c.lateral+=dv.x*co+dv.y*s;
    c.vertical+=dv.z;
    c.yawRate+=turn.z;
    c.pitchRate+=turn.x*co+turn.y*s;
    c.rollRate+=turn.y*co-turn.x*s;
}

void applyImpulse(Car& c,Vec arm,Vec impulse) { applyImpulse(c,arm,impulse,Heading(c)); }

struct BodyHit {
    Car* car{};
    Vec normal,aArm,bArm;
    float closing{};
};
struct BodyContacts {
    // One representative manifold per nearby chassis. Keep the strongest
    // four initial contacts without allocating or repeating the sphere scan.
    static constexpr unsigned Limit=4;
    BodyHit hits[Limit]{};
    unsigned count{};
    void add(BodyHit hit) {
        unsigned index=0;
        while (index<count && hits[index].closing>=hit.closing) ++index;
        if (index>=Limit) return;
        if (count<Limit) ++count;
        for (unsigned i=count-1;i>index;--i) hits[i]=hits[i-1];
        hits[index]=hit;
    }
};
// Weight overlapping sphere pairs by squared penetration. Average equivalent
// bumper contacts so a square hit doesn't spin around the first corner.
Car* collider(const Car& c,const Car& ignore,BodyContacts* contacts,const Car* only=nullptr) {
    if (c.noCollision) return nullptr;
    Car* target=nullptr;
    const auto& a=modelFor(c.type).body;
    for (auto& b:cars) {
        if ((only && &b!=only) || !b.exists || !b.inArea(world::area()) || b.noCollision || &b==&ignore) continue;
        const auto& other=modelFor(b.type).body;
        const float reach=a.bound_radius+other.bound_radius;
        const Vec separation=origin(b)-origin(c);
        if (separation.dot(separation)>reach*reach) continue;
        if (mp_playing() && (mp_game::ghostCars() || mp_game::coupled(int(&ignore-cars),int(&b-cars)))) continue;
        if (!mp_playing() && pc_scm::coupledRail(ignore,b)) continue;
        Frame fa(c),fb(b);
        Vec centres[DFF_MAX_BODY_SPHERES];
        for (unsigned j=0;j<other.count;j++) {
            const auto& t=other.spheres[j];
            centres[j]=origin(b)+fb.rotate(t.x,t.y,t.z);
        }
        float weight=0;
        Vec normal{},point{};
        for (unsigned i=0;i<a.count;i++) {
            const auto& s=a.spheres[i];
            Vec centre=origin(c)+fa.rotate(s.x,s.y,s.z);
            for (unsigned j=0;j<other.count;j++) {
                Vec d=centres[j]-centre;
                float radius=s.r+other.spheres[j].r;
                if (d.dot(d)>=radius*radius) continue;
                float length=d.length(),depth=radius-length;
                if (length<.0001f) continue;
                if (!contacts && depth>0) return &b;
                Vec n=d*(1/length);
                float w=depth*depth;
                normal=normal+n*w;
                point=point+(centre+n*(s.r-depth*.5f))*w;
                weight+=w;
            }
        }
        if (weight<=0) continue;
        if (!contacts) return &b;
        // When thin bumper spheres cross between steps, their centres
        // exchange sides. A reversed normal would let the cars pass through
        // or pull them back together while separating (also after 099A).
        const Vec between=origin(b)+fb.centre-origin(c)-fa.centre;
        if (normal.dot(between)<=0) normal=between;
        const float length=normal.length();
        if (length<=0) continue;
        const Vec n=normal*(1/length);
        point=point*(1/weight);
        const Vec aArm=point-origin(c)-fa.centre,bArm=point-origin(b)-fb.centre;
        const float closing=(velocityAt(c,aArm,fa.heading)-velocityAt(b,bArm,fb.heading)).dot(n);
        // Keep separating overlaps as well. Another contact can turn one
        // into an approaching pair during this same resolution pass.
        contacts->add({&b,n,aArm,bArm,closing});
        if (closing>0) target=&b;
    }
    return target;
}
}

bool touching(const Car& a,const Car& b) {
    return collider(a,a,nullptr,&b)!=nullptr;
}

bool overlaps(const Car& c,const Car& ignore) {
    return collider(c,ignore,nullptr)!=nullptr;
}

void repair(Car& c) {
    c.scars={};
    c.health=1000;
    c.flooding=0;
    c.rotorCooldown=0;
    c.rolloverThirds=0;
    c.mods.engineBroken=false;
    c.ignition=Car::Ignition::Auto;
    c.damaged=c.missing=c.burst=c.freeDoors=c.brokenLights=0;
    for (auto& depth:c.dents) depth=0;
    c.burnTicks=c.wreckTicks=0;
    c.playerDamage=false;
    for (auto& d:c.doors) d=0;
}

void setDoor(Car& c,int i,float ratio) {
    if (unsigned(i)>=6 || !isfinite(ratio) || (c.missing&Doors[i])) return;
    c.doors[i]=fmaxf(0,fminf(1,ratio));
    if (!c.doors[i]) c.freeDoors&=~(1u<<i);
}

bool burning(const Car& c) {
    return c.wreckTicks || (c.health>0 && pc_scm::rules().carBurning({c.rules},c.health,c.playerDamage));
}

// Shared by CAutomobile::BlowUpCar, SCM 020B and the network bridge.
// CWorld::TriggerExplosionSectorList applies a turn force at the nearest
// point of the vehicle bounds. Convert the original per-tick force to SI rates.
void blastTurn(Car& c,const float* source,float radius,float strength,bool victim) {
    if (c.held() || c.noCollision || !(radius>0 && strength>0)) return;
    const auto& m=modelFor(c.type);
    const Frame frame(c);
    const Vec offset=Vec{source[0],source[1],source[2]}-origin(c);
    const Vec axes[]={frame.right,frame.forward,frame.up};
    float local[3],nearest[3];
    for (int i=0;i<3;++i) {
        local[i]=offset.dot(axes[i]);
        nearest[i]=fminf(m.body.upper[i],fmaxf(m.body.lower[i],local[i]));
    }
    Vec point=frame.rotate(nearest[0],nearest[1],nearest[2]);
    Vec away=point-offset;
    if (away.length()<.001f) {
        int axis=0; float closest=1.e10f;
        for (int i=0;i<3;++i) {
            const float low=local[i]-m.body.lower[i],high=m.body.upper[i]-local[i];
            if (fminf(low,high)<closest) { axis=i; closest=fminf(low,high); }
        }
        nearest[axis]=local[axis]-m.body.lower[axis]<m.body.upper[axis]-local[axis] ? m.body.lower[axis] : m.body.upper[axis];
        point=frame.rotate(nearest[0],nearest[1],nearest[2]);
        away=point-offset;
    }
    const float distance=away.length();
    if (distance<.001f || distance>=radius) return;
    Vec normal=away*(1.f/distance);
    if (normal.z<0) normal.z=-.2f;
    else if (normal.z>0 && normal.z<.2f) normal.z+=.2f;
    float force=fminf(1.f,2.f*(radius-distance)/radius)*fminf(1.f,m.handling.mass/3000.f)*strength;
    if (victim) force*=.2f;
    const Vec arm=point-frame.centre;
    const float moving=velocityAt(c,arm).dot(normal)/50.f;
    if (moving>force*3.f) force=fmaxf(0.f,force-moving);
    const Vec turn=arm.cross(normal*(force*50.f/fmaxf(1.f,m.handling.turn_mass)));
    c.yawRate+=turn.z;
    c.pitchRate+=turn.x*frame.heading.co+turn.y*frame.heading.s;
    c.rollRate+=turn.y*frame.heading.co-turn.x*frame.heading.s;
    if (!c.occupied && force>0) c.coast=70;
}

void explode(Car& c) {
    if (c.wreckTicks) return;
    pc_audio::event(c,aeveh::EV_EXPLOSION);
    c.health=0;
    c.burnTicks=0;
    c.wreckTicks=vehicle_action::WreckSeconds*60;
    c.power=0;
    c.boosting=false;
    if (!(c.rules&scm::EntityRules::HideDamage)) c.damaged|=Hood|Front|Glass;
    if (magnitude(c)>.1f) c.coast=60;
    // Mark the source wreck before applying area damage. Online the
    // server owns explosion events and occupant health.
    if (!mp_playing()) {
        int h=int(&c-cars)+1;
        // CDarkel::RegisterCarBlownUpByPlayer. The wreck guard above
        // ensures repeat explosions cannot credit the same vehicle twice.
        if (c.playerDamage) {
            auto& game=pc_scm::runtime();
            const auto& m=modelFor(c.type);
            game.modelKills.add(m.ide.id);
            game.frenzyEvent(m.ide.id,int(game.damage.cause[game.damage.key(scm::Parent::Car,h)])-1,true,m.bike());
        }
        pc_scm::remoteWreck(h);
        pc_heavy::vehicleBlast(h);
    }
}

// Snapshot the still-attached mesh once, including its current hinge angle.
void removePart(Car& c,unsigned bit,bool debris) {
    if (c.missing&bit) return;
    if (debris) detachPart(c,bit);
    c.missing|=bit;
    c.damaged|=bit;
    for (int i=0;i<6;i++) if (Doors[i]==bit) {
        c.doors[i]=0;
        c.freeDoors&=~(1u<<i);
    }
}

// CDamageManager::ProgressDoorDamage includes bonnet and boot.
// A broken latch stays loose even if the hinge swings back to zero.
static void hitHinge(Car& c,int i,bool severe) {
    const unsigned part=Doors[i];
    if (c.missing&part) return;
    if (vehicle_action::mark(c.damaged,part)) {
        setDoor(c,i,0);
    } else if (severe) {
        if (!(c.freeDoors&(1u<<i))) {
            c.freeDoors|=1u<<i;
            setDoor(c,i,fmaxf(.35f,c.doors[i]));
        } else {
            // One chance in eight per subsequent hard hit. Keep the
            // damage sequence independent of population and traffic RNG.
            static uint32_t seed=1;
            seed=1664525u*seed+1013904223u;
            if (!(seed>>29)) removePart(c,part,true);
        }
    }
}

void stepDamageVisuals() {
    stepDebris();
    for (auto& c:cars) if (c.exists) {
        if (c.freeDoors) for (int i=0;i<6;i++) if (c.freeDoors&(1u<<i)) {
            float tilt=i<2 ? -.15f : (i&1 ? -1.f : 1.f)*sinf(c.roll);
            float delta=(tilt+(i ? -c.speed : c.speed)/50.f)*.08f;
            float angle=c.doors[i]+fmaxf(-.035f,fminf(.035f,delta));
            if (c.damaged&Doors[i]) c.doors[i]=fmaxf(0,fminf(1,angle));
            else setDoor(c,i,angle);
        }
    }
}

void stepDamage() {
    stepDamageVisuals();
    for (auto& c:cars) if (c.exists) {
        if (c.wreckTicks) { --c.wreckTicks; continue; }
        // CAutomobile::VehicleDamage, four health points per 50 Hz tick.
        // Preserve the final point until the existing fire countdown expires.
        if (!c.occupied && !c.noCollision && c.health>1 && c.upZ()<0 &&
            !(c.rules&scm::EntityRules::NoRolloverDamage) &&
            pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Collision)) {
            c.rolloverThirds+=10;
            c.health-=c.rolloverThirds/3;
            c.rolloverThirds%=3;
            if (c.health<1) c.health=1;
        }
        if (modelFor(c.type).boat() && (c.health<250 || c.upZ()<0 || c.flooding>0) &&
            waterState(c)!=WaterState::Dry) {
            if (!c.occupied && !c.contacts && c.flooding<1) c.coast=70;
            c.burnTicks=0;
            continue;
        }
        if (!burning(c)) { c.burnTicks=0; continue; }
        vehicle_action::advanceFire(c.burnTicks,1u,vehicle_action::FuseSeconds*60u);
    }
    // Age all fuses before a blast can ignite a later pool slot.
    for (auto& c:cars) if (c.exists && !c.wreckTicks && c.burnTicks>=vehicle_action::FuseSeconds*60u) {
        if (c.playerDamage) {
            const auto& model=modelFor(c.type);
            pc_street::report(wanted_rules::wreck(model.ide.id,model.rotor() || model.plane()),-1-int(&c-cars));
        }
        explode(c);
    }
}

// CBike::DamageKnockOffRider. Solver impulses are in kg m/s, while
// damage intensity uses a 50 Hz velocity. Defer dismount until both
// contact impulses have been applied. Each client owns its local rider.
constexpr float MinCycleImpact=5.f;
static void riderHit(Car& c,Vec normal,float deltaSpeed,bool passenger=false,float closing=MinCycleImpact) {
    // Ignore parking-speed contacts, including solver impulses amplified
    // by the small bicycle mass. A fast car can still knock off a stopped rider.
    if (modelFor(c.type).ide.type==vehdata::VEH_BMX && fminf(deltaSpeed,closing)<MinCycleImpact) return;
    const bool local=c.occupied && c.stage==Stage::Free && &c==&current();
    if (mp_playing() && (!local || mp_game::passenger()!=passenger)) return;
    const Frame frame(c);
    const float up=normal.dot(frame.up);
    const bool sanchez=modelFor(c.type).ide.id==468;
    const float longitudinal=normal.dot(frame.forward);
    const float vertical=normal.z>=.85f && fabsf(longitudinal)>.85f ? normal.z : 0.f;
    const float forward=fabsf(longitudinal)*(c.upZ()<0 ? 5.f : .6f+7*vertical*vertical)*(sanchez ? .65f : 1.f);
    const float other=fabsf(normal.dot(frame.right))*.45f+fmaxf(0,up)*.05f*(sanchez ? .75f : 1.f)
                      -fminf(0,up)*1.5f;
    const float skill=local ? pc_scm::bikeSkill() : 0.f;
    const float weight=forward*(longitudinal>0 ? 1-.6f*skill : 1.f)+other;
    const float force=deltaSpeed*(local ? 12.f*(1-.5f*skill) : 16.f)*weight;
    if (force<=75 || (local && pc_scm::rules().stayOnBike)) return;
    if (!mp_playing()) {
        const int bike=int(&c-cars)+1;
        // CBike::DamageKnockOffRider checks both seats before ejecting either.
        const int seats[]={pc_ped::occupant(bike,-1),pc_ped::occupant(bike,0)};
        for (int actor:seats) if (actor) {
            auto* p=pc_ped::scriptActor(actor);
            if (p && p->stayOnBike) return;
        }
        auto fall=[&](int actor,float hp,unsigned rules,float weakness) {
            if (!scm::EntityRules{uint16_t(rules)}.allows(scm::EntityRules::Collision)) return;
            const int loss=int(lroundf(vehicle_damage::fallDamage(force,actor==1,weakness)));
            if (!loss) return;
            auto& history=pc_scm::runtime().damage;
            history.record(scm::Parent::Char,actor,scm::Parent::Car,bike);
            history.setCause(scm::Parent::Char,actor,scm::Fall);
            if (actor==1) player::g.health=fmaxf(0,hp-loss);
            else pc_ped::setHealth(actor,int(fmaxf(0,hp-loss)));
        };
        for (int actor:seats) if (actor) {
            auto* p=pc_ped::scriptActor(actor);
            if (!p || !p->health) continue;
            pc_ped::dismount(actor);
            fall(actor,p->health,p->rules,pc_ped::defencePercent(p->model)*.01f);
            if (!p->health) continue;
            p->event.begin(8);
            p->bikeFall=true;
            p->launch={vx(c)*.65f+normal.x*2,vy(c)*.65f+normal.y*2,2.5f,true};
        }
        if (local && !c.knockOffSpeed) fall(1,player::g.health,pc_scm::rules().player.flags,1);
    }
    if (local) c.knockOffSpeed=fmaxf(magnitude(c),fminf(12,deltaSpeed*.5f));
}

void passengerImpact(Car& c,const float* delta) {
    const Vec change{delta[0],delta[1],delta[2]};
    const float speed=change.length();
    if (speed>1 && speed<150 && modelFor(c.type).bike())
        riderHit(c,change*(1.f/speed),speed,true);
}

// CAutomobile::VehicleDamage. Convert the solver impulse to the game's
// 50 Hz units. Handling data already includes the 2000 / mass factor.
static void impact(Car& c,Vec direction,Vec point,float impulse,Car& owner,const Car* source) {
    const auto& h=modelFor(c.type).handling;
    if (!c.occupied && (c.rules&scm::EntityRules::NoRolloverDamage) && c.upZ()<0) return;
    const float intensity=impulse/50;
    const float threshold=vehicle_damage::threshold(h.mass);
    if (!c.health || intensity<=threshold || !(h.damage_mult>0)) return;
    const bool player=source && source->occupied;
    const int sourceModel=source ? modelFor(source->type).ide.id : 0;
    const float damage=vehicle_damage::healthLoss(intensity,h.mass,h.damage_mult,c.occupied,player,
        owner.rules&scm::EntityRules::Strong,modelFor(c.type).ide.id,sourceModel);
    const int loss=int(fminf(65535,damage));
    bool visual=false;
    if (!reportImpact(owner,source,visual)) return;
    pc_audio::event(owner,aeveh::EV_CRASH,intensity);
    c.playerDamage=player;
    // Let the existing engine fire timer handle a fatal collision.
    if (sourceModel==432 && !c.occupied && loss>=c.health && !mp_playing()) {
        explode(c);
        return;
    }
    c.health=vehicle_action::afterHit(c.health,loss);
    if (modelFor(c.type).bike()) return; // no car panels or doors
    if (!visual) return;
    using vehicle_damage::Part;
    const Frame frame(c);
    const float front=direction.dot(frame.forward),side=direction.dot(frame.right);
    const float top=direction.dot(frame.up);
    const Vec local=point-origin(c);
    // A roof or floor strike must not masquerade as a rear bumper impact.
    if (fabsf(top)>fmaxf(fabsf(front),fabsf(side))) {
        if (top>0 && intensity>h.mass*.2f && component(intensity,Part::Glass)) c.damaged|=Glass;
        return;
    }
    // Keep the DFF damage stages. Add a bounded displacement only to
    // the struck component, without modifying shared meshes or COL data.
    auto dent=[&](unsigned part,float limit) {
        if (c.missing&part) return;
        auto& depth=c.dent(part);
        const float severity=fminf(1,(intensity-threshold)/(h.mass*.35f));
        depth=uint8_t(fminf(limit,depth+limit*severity)+.5f);
    };
    const unsigned bumper=front>0 ? Front : Rear;
    if (fabsf(front)>=fabsf(side)) {
        if (!component(intensity,Part::Panel)) return;
        if (intensity>h.mass*.35f && (c.damaged&bumper) && !(c.missing&bumper)) {
            removePart(c,bumper,true);
        }
        vehicle_action::mark(c.damaged,bumper);
        dent(bumper,14);
        if (intensity>h.mass*.2f) {
            c.brokenLights|=front>0 ? (local.dot(frame.right)<0 ? 1 : 4) : 64;
            if (front>0 && component(intensity,Part::Glass)) c.damaged|=Glass;
            if (front>0 && !component(intensity,Part::Hood)) return;
            hitHinge(c,front>0 ? 0 : 1,intensity>h.mass*.35f);
            dent(front>0 ? Hood : Trunk,6);
            float lateral=local.dot(frame.right);
            if (fabsf(lateral)>.5f)
                c.damaged|=front>0 ? (lateral<0 ? WingLF : WingRF) : (lateral<0 ? WingLR : WingRR);
        }
    } else {
        bool forward=local.dot(frame.forward)>=0 || modelFor(c.type).ide.id==401;
        if (intensity>h.mass*.35f)
            vehicle_action::puncture(c.burst,1u<<((side<0 ? 0 : 2)+(forward ? 0 : 1)),
                                     c.rules&scm::EntityRules::ProtectTyres);
        if (!c.access.canDamageDoors() || !component(intensity,Part::Door)) return;
        const int index=(forward ? 2 : 4)+(side>=0);
        hitHinge(c,index,intensity>h.mass*.35f);
        dent(Doors[index],7);
    }

}

// CPhysical::ApplyFriction. Use contact velocities after the normal
// impulse, including spin. Never reverse slip or exceed the friction limit.
static void friction(Car& a,Vec aArm,Vec normal,float push,Car* b=nullptr,Vec bArm={},uint8_t surface=63) {
    Vec relative=velocityAt(a,aArm);
    if (b) relative=relative-velocityAt(*b,bArm);
    Vec slide=relative-normal*relative.dot(normal);
    const float speed=slide.length();
    if (speed<.0001f) return;
    const Vec tangent=slide*(1/speed);
    const float aScale=b ? a.collisionScale() : 1.f;
    float inverse=inverseMass(a,aArm,tangent)*aScale;
    const float bScale=b && !b->held() ? b->collisionScale() : 0.f;
    if (bScale>0) inverse+=inverseMass(*b,bArm,tangent)*bScale;
    if (inverse<=0) return;
    const Vec impulse=tangent*fminf(bodyFriction(surface)*push,speed/inverse);
    applyImpulse(a,aArm,impulse*(-aScale));
    if (bScale>0) applyImpulse(*b,bArm,impulse*bScale);
}

// CPhysical::ApplyCollision. The proposed transform is rolled back on
// impact. Resolve the impulses on the two persistent bodies.
static void resolveContact(Car& c,const BodyHit& hit) {
    Car* b=hit.car;
    const Vec n=hit.normal;
    const Vec aArm=hit.aArm,bArm=hit.bArm;
    const float closing=hit.closing;
    // Low-speed resting contacts should not bounce indefinitely.
    // CAutomobile sets elasticity to 0.05. SET_CAR_HEAVY doubles
    // both effective collision masses without changing handling.cfg.
    const float restitution=.05f*fminf(1,closing/3);
    const float aScale=c.collisionScale(),bScale=b->held() ? 0.f : b->collisionScale();
    const float push=(1+restitution)*closing/
        (inverseMass(c,aArm,n)*aScale+inverseMass(*b,bArm,n)*bScale);
    if (closing>3) {
        const Vec point=origin(*b)+Frame(*b).centre+bArm;
        impact(c,n,point,push,c,b);
        impact(*b,n*(-1),point,push,*b,&c);
    }
    if (modelFor(c.type).bike())
        riderHit(c,n*(-1),push*aScale/modelFor(c.type).handling.mass,false,closing);
    if (modelFor(b->type).bike())
        riderHit(*b,n,push*bScale/modelFor(b->type).handling.mass,false,closing);
    applyImpulse(c,aArm,n*(-push*aScale));
    if (bScale>0) applyImpulse(*b,bArm,n*(push*bScale));
    friction(c,aArm,n,push,b,bArm);
    if (!c.occupied) c.coast=70;
    if (!b->occupied && !b->held()) b->coast=70;
    if (n.z<-.35f) c.supported=true;
    if (n.z>.35f) b->supported=true;
}

bool contact(const Car& next,Car& c) {
    BodyContacts contacts{};
    collider(next,c,&contacts);
    bool resolved=false;
    // Re-evaluate the closing speeds after each impulse. Each pair applies
    // damage at most once per step, and separating pairs remain untouched.
    for (unsigned pass=0;pass<contacts.count;++pass) {
        BodyHit* best=nullptr;
        for (unsigned i=0;i<contacts.count;++i) {
            auto& hit=contacts.hits[i];
            if (!hit.car) continue;
            if (resolved) hit.closing=(velocityAt(c,hit.aArm)-velocityAt(*hit.car,hit.bArm)).dot(hit.normal);
            if (hit.closing>0 && (!best || hit.closing>best->closing)) best=&hit;
        }
        if (!best) break;
        resolveContact(c,*best);
        best->car=nullptr;
        resolved=true;
    }
    return resolved;
}

namespace {
// CVehicle::SpecialEntityCalcCollisionSteps uses 0.2 m for player cars
// and 0.15 m for player bikes at speed. Retain our smaller-distance
// safety probes and account for the rotating body's outermost spheres.
constexpr unsigned MaxCollisionSteps=32;
float collisionSpacing(const Car& c,const Model& model) {
    float spacing=c.occupied ? (model.bike() ? .15f : .2f) : .28f;
    for (unsigned i=0;i<model.body.count;++i) {
        const float radius=model.body.spheres[i].r;
        if (radius>0) spacing=fminf(spacing,fmaxf(.08f,radius));
    }
    return spacing;
}
float collisionReach(const Car& c,const Model& model) {
    const auto& com=model.handling.com;
    return model.body.bound_radius+fabsf(float(com[0]))+
        fabsf(float(com[1]))+fabsf(float(com[2])+c.balanceZ);
}
bool pooled(const Car& car) {
    const auto offset=reinterpret_cast<uintptr_t>(&car)-reinterpret_cast<uintptr_t>(cars);
    return offset<sizeof(cars) && offset%sizeof(Car)==0;
}
}

// Probe a specialized vehicle's proposed motion without rerunning its
// engine, wheelie balance, or flight controls in each collision sample.
bool sweepContact(const Car& start,const Car& end,Car& moving,float fraction) {
    if (moving.noCollision || !pooled(moving) || !(fraction>0)) return false;
    fraction=fminf(1,fraction);
    const auto& model=modelFor(moving.type);
    const Vec delta=origin(end)-origin(start);
    const float yaw=remainderf(end.heading-start.heading,6.2831853f);
    const float pitch=remainderf(end.pitch-start.pitch,6.2831853f);
    const float roll=remainderf(end.roll-start.roll,6.2831853f);
    const float distance=delta.length()+collisionReach(moving,model)*(fabsf(yaw)+fabsf(pitch)+fabsf(roll));
    const unsigned count=unsigned(fminf(MaxCollisionSteps,fmaxf(1,ceilf(distance*fraction/collisionSpacing(moving,model)))));
    const float worldX=vx(end),worldY=vy(end);
    const float endSine=sinf(end.heading),endCosine=cosf(end.heading);
    const float angularX=endCosine*end.pitchRate-endSine*end.rollRate;
    const float angularY=endSine*end.pitchRate+endCosine*end.rollRate;
    for (unsigned i=1;i<=count;++i) {
        const float t=fraction*float(i)/count;
        Car sample=end;
        sample.x=start.x+delta.x*t;
        sample.y=start.y+delta.y*t;
        sample.z=start.z+delta.z*t;
        sample.heading=start.heading+yaw*t;
        sample.pitch=start.pitch+pitch*t;
        sample.roll=start.roll+roll*t;
        // Interpolation must not rotate the velocity already calculated
        // by the specialized controller.
        const float sine=sinf(sample.heading),cosine=cosf(sample.heading);
        sample.speed=worldY*cosine-worldX*sine;
        sample.lateral=worldX*cosine+worldY*sine;
        sample.pitchRate=angularX*cosine+angularY*sine;
        sample.rollRate=angularY*cosine-angularX*sine;
        if (contact(sample,moving)) return true;
    }
    return false;
}

// Sweep the full COL sphere hull of a specialized vehicle, including wing
// and tail spheres. Translational rays are continuous; rotation is split
// by the same travel limit as pair collision. Upward floor contacts are
// handled by the existing landing, suspension and buoyancy paths.
bool sweepWorldHull(const Car& start,const Car& end,col::Hit& hit) {
    if (end.noCollision || !col::available()) return false;
    const auto& model=modelFor(end.type);
    const Vec delta=origin(end)-origin(start);
    const float yaw=remainderf(end.heading-start.heading,6.2831853f);
    const float pitch=remainderf(end.pitch-start.pitch,6.2831853f);
    const float roll=remainderf(end.roll-start.roll,6.2831853f);
    const float rotateTravel=collisionReach(end,model)*(fabsf(yaw)+fabsf(pitch)+fabsf(roll));
    if (delta.length()+rotateTravel<.001f) return false;
    const unsigned steps=unsigned(fminf(MaxCollisionSteps,fmaxf(1,ceilf(rotateTravel/collisionSpacing(end,model)))));
    const float reach=collisionReach(end,model)+.1f;
    const float aPos[]={start.x,start.y,start.z},bPos[]={end.x,end.y,end.z};
    int32_t lo[3],hi[3];
    for (int k=0;k<3;++k) {
        lo[k]=int32_t(floorf((fminf(aPos[k],bPos[k])-reach)*128));
        hi[k]=int32_t(ceilf((fmaxf(aPos[k],bPos[k])+reach)*128));
    }
    col::focus(lo,hi);
    Car previous=start;
    bool found=false;
    hit.t=1;
    for (unsigned i=1;i<=steps;++i) {
        const float t=float(i)/steps;
        Car next=end;
        next.x=start.x+delta.x*t; next.y=start.y+delta.y*t; next.z=start.z+delta.z*t;
        next.heading=start.heading+yaw*t; next.pitch=start.pitch+pitch*t; next.roll=start.roll+roll*t;
        const Frame fromFrame(previous),toFrame(next);
        auto sweep=[&](Vec local) {
            const Vec from=origin(previous)+fromFrame.rotate(local.x,local.y,local.z);
            const Vec to=origin(next)+toFrame.rotate(local.x,local.y,local.z);
            const float a[]={from.x,from.y,from.z},b[]={to.x,to.y,to.z};
            col::Hit candidate;
            if (!col::castSegment(a,b,candidate) || candidate.nz>.45f) return;
            const Vec n{candidate.nx,candidate.ny,candidate.nz};
            if ((to-from).dot(n)>=-1.e-5f) return;
            candidate.t=(float(i-1)+candidate.t)/steps;
            if (!found || candidate.t<hit.t) { hit=candidate; found=true; }
        };
        if (!model.body.count) sweep({});
        for (unsigned j=0;j<model.body.count;++j) {
            const auto& sphere=model.body.spheres[j];
            const Vec centre{sphere.x,sphere.y,sphere.z};
            sweep(centre);
            for (float sign:{-1.f,1.f}) {
                sweep(centre+Vec{sign*sphere.r,0,0});
                sweep(centre+Vec{0,sign*sphere.r,0});
                sweep(centre+Vec{0,0,sign*sphere.r});
            }
        }
        if (found) break;
        previous=next;
    }
    col::unfocus();
    return found;
}

// cBuoyancy::SimpleCalcBuoyancy and CAutomobile/CBike::ProcessBuoyancy.
// Sample the rotated COL footprint. Water contact (02BF) can precede
// the immersion level at which the driver reports a drowned vehicle.
WaterState waterState(const Car& c) {
    float level;
    if (!water::levelAt(c.x,c.y,level)) return WaterState::Dry;
    if (c.rules&scm::EntityRules::Watertight) return WaterState::Dry;
    const auto& m=modelFor(c.type);
    const auto& body=m.body;
    Vec lo{body.lower[0],body.lower[1],body.lower[2]};
    Vec hi{body.upper[0],body.upper[1],body.upper[2]};
    if (m.ide.id==417) { lo.y*=.4f; hi.y*=1.15f; }
    else if (m.ide.id==460) {
        lo.x*=.3f; hi.x*=.3f; lo.y=-.6f*hi.y; hi.y*=1.4f; lo.z-=.1f;
    } else if (m.rotor()) {
        lo.y=-hi.y; hi.z=-1.1f*lo.z; lo.z*=.85f;
    }
    const float height=hi.z-lo.z;
    if (!(height>0)) return WaterState::Dry;
    const Frame frame(c);
    float depth=0;
    for (int i=0;i<3;i++) for (int j=0;j<3;j++) {
        Vec offset=frame.rotate(lo.x+(hi.x-lo.x)*(.5f*i),lo.y+(hi.y-lo.y)*(.5f*j),0);
        float surface=level;
        if (!water::levelAt(c.x+offset.x,c.y+offset.y,surface)) continue;
        depth+=fminf(height,fmaxf(0,surface-c.z-offset.z-lo.z));
    }
    if (depth<=0) return WaterState::Dry;
    if (m.boat() && c.flooding>=1 && c.z+hi.z<level) return WaterState::Drowning;
    if (m.boat() || (m.ide.id==539 && c.occupied && c.upZ()>.3f)) return WaterState::Touching;
    // Handling buoyancy is mass * 0.8 / percentSubmerged, normalized
    // by mass / 125. Models heavier than their buoyancy use the 1.05 correction.
    const int percent=m.handling.submerged;
    if (percent<=0) return WaterState::Touching;
    const float ratio=depth/(9*height)*(percent>100 ? 1.05f : 100.f/percent);
    if ((m.ide.id==417 || m.ide.id==447) && ratio<3 && (c.upZ()>-.5f || ratio<.6f))
        return WaterState::Touching;
    const bool bike=m.bike();
    const int mask=bike ? 5 : 15;
    const bool partial=(c.contacts&mask)!=mask;
    const bool drowned=bike ? ratio>.8f || (partial && ratio>.4f)
                            : ratio>=1 || (partial && ratio>.6f);
    return drowned ? WaterState::Drowning : WaterState::Touching;
}

namespace {
// CPhysical::ApplyCollisionAlt. Resolve the complete displacement from
// COL, including roof and underbody contacts, then limit sliding friction.
bool blocked(Car& c,Car* moving=nullptr) {
    if (moving ? contact(c,*moving) : overlaps(c,current())) return true;
    roadprops::Impact hit{int(vx(c)*4096/50),int(vy(c)*4096/50),float(modelFor(c.type).handling.mass)};
    const auto& body=modelFor(c.type).body;
    Frame frame(c);
    float worst=0;
    Vec hitNormal{},hitPoint{};
    for (unsigned i=0;i<body.count;i++) {
        const auto& sphere=body.spheres[i];
        Vec offset=frame.rotate(sphere.x,sphere.y,sphere.z);
        Vec centre=origin(c)+offset;
        int32_t pos[]={int(centre.x*128),int(centre.y*128),int(centre.z*128)},out[3];
        uint8_t surface=0;
        const int radius=int(sphere.r*128);
        if (!col::sphereContactCu(pos,radius,out,surface,-1,moving ? &hit : nullptr)) {
            // At rest gravity moves the body less than one COL unit per
            // step. Probe one unit below without pushing or damaging props.
            if (moving && !c.contacts && !c.supported && fabsf(c.vertical)<.5f && frame.up.z<.35f) {
                --pos[2];
                if (col::sphereContactCu(pos,radius,out,surface) && out[2]>0) c.supported=true;
            }
            continue;
        }
        if (!moving) return true;
        Vec shift{out[0]/128.f,out[1]/128.f,out[2]/128.f};
        Vec n=shift*(1/shift.length());
        if (n.z>.35f) c.supported=true;
        c.x+=shift.x; c.y+=shift.y; c.z+=shift.z;
        Vec arm=offset-n*sphere.r-frame.centre;
        Vec velocity=velocityAt(c,arm);
        float closing=-velocity.dot(n);
        if (closing<=0) continue;
        float push=1.05f*closing/inverseMass(c,arm,n);
        applyImpulse(c,arm,n*push);
        friction(c,arm,n,push,nullptr,{},surface);
        if (closing>3 && push>worst) {
            worst=push;
            hitNormal=n;
            hitPoint=origin(c)+offset-n*sphere.r;
        }
    }
    if (worst && moving) impact(c,hitNormal*(-1),hitPoint,worst,*moving,nullptr);
    if (hit.resistance) {
        float loss=hit.resistance>=1000 ? .88f : .94f;
        c.speed*=loss; c.lateral*=loss;
    }
    return false;
}

// CPhysical::ApplyTurnSpeed. Rotate the whole basis about the centre of
// mass, keeping linear and angular velocity fixed in world space. Use
// Rodrigues' formula to keep the basis orthogonal through compound spins.
void advancePose(Car& c,float dt) {
    c.z+=c.vertical*dt;
    const float s=sinf(c.heading),co=cosf(c.heading);
    const Vec omega{co*c.pitchRate-s*c.rollRate,s*c.pitchRate+co*c.rollRate,c.yawRate};
    const float rate=omega.length();
    if (rate<1.e-7f) return;
    const Frame frame(c);
    const Vec axis=omega*(1/rate);
    const float angle=rate*dt,sine=sinf(angle),cosine=cosf(angle);
    auto rotate=[&](Vec v) {
        return v*cosine+axis.cross(v)*sine+axis*(axis.dot(v)*(1-cosine));
    };
    const Vec shift=frame.centre-rotate(frame.centre);
    c.x+=shift.x;
    c.y+=shift.y;
    c.z+=shift.z;
    const Vec f=rotate(frame.forward),r=rotate(frame.right),up=rotate(frame.up);
    const float horizontal=hypotf(f.x,f.y);
    // At vertical pitch the heading is ambiguous. Choose the equivalent
    // Euler representation closest to the previous heading for the camera.
    float turn=horizontal<1.e-6f ? 0 : atan2f(-co*f.x-s*f.y,co*f.y-s*f.x);
    float sign=1;
    if (fabsf(turn)>1.57079633f) {
        turn-=copysignf(3.14159265f,turn);
        sign=-1;
    }
    c.heading=remainderf(c.heading+turn,6.2831853f);
    c.pitch=atan2f(f.z,sign*horizontal);
    const Vec right{cosf(c.heading),sinf(c.heading),0};
    c.roll=atan2f(up.dot(right),r.dot(right));
    const float ct=cosf(turn),st=sinf(turn);
    float speed=c.speed,pitchRate=c.pitchRate;
    c.speed=speed*ct-c.lateral*st;
    c.lateral=c.lateral*ct+speed*st;
    c.pitchRate=pitchRate*ct+c.rollRate*st;
    c.rollRate=c.rollRate*ct-pitchRate*st;
}

void integrate(Car& car,float grip) {
    const auto& model=modelFor(car.type);
    const float reach=collisionReach(car,model);
    const float spacing=collisionSpacing(car,model);
    float remaining=Step;
    car.supported=false;
    for (unsigned i=0;i<MaxCollisionSteps && remaining>1.e-6f;++i) {
        // A contact can accelerate a previously slow vehicle. Recompute
        // the maximum travel for the remaining time after every impulse,
        // rather than using the speed captured at the start of the tick.
        const float movement=hypotf(magnitude(car),car.vertical)+
            reach*hypotf(hypotf(car.yawRate,car.pitchRate),car.rollRate);
        const float dt=movement>0 ? fminf(remaining,spacing/movement) : remaining;
        if (!(dt>0)) break;
        // After a glancing hit, retry with its outgoing velocity, but do
        // not let that retry travel farther than the collision spacing.
        float consumed=dt;
        for (int attempt=0;attempt<2;attempt++) {
            const float travel=hypotf(magnitude(car),car.vertical)+
                reach*hypotf(hypotf(car.yawRate,car.pitchRate),car.rollRate);
            consumed=travel>0 ? fminf(consumed,spacing/travel) : consumed;
            Car next=car;
            next.lateral=towards(car.lateral,0,grip*consumed);
            next.x+=vx(next)*consumed;
            next.y+=vy(next)*consumed;
            advancePose(next,consumed);
            if (blocked(next,&car)) continue;
            next.spin=remainderf(car.spin+2*next.speed*consumed/model.ide.wheel_front,6.2831853f);
            car=next;
            break;
        }
        // If the budget is exhausted after an extreme scripted impulse,
        // discard the unprocessed time instead of moving through unchecked space.
        remaining-=consumed;
    }
}

// cTransmission::CalculateDriveAcceleration, using SI units at 60 Hz.
float driveAcceleration(Car& c,const Model& model,int gas,float v) {
    const auto& h=model.handling;
    if (v<h.max_reverse*50 || v>h.max_vel*50) return 0;
    if (c.gear>h.gears) c.gear=h.gears;
    const int old=c.gear;
    c.gear=handling::shift(model.gears,h.gears,c.gear,gas,v);
    const auto& g=model.gears[c.gear];
    // A shift clears the handling cheat and skips inertia for this tick.
    const bool nitro=c.boosting && old==c.gear;
    float thrust=g.accel*gas*Step*(nitro ? 2.f : 1.f);
    const int driven=h.drive=='4' ? 15 : h.drive=='F' ? 3 : 12;
    if (!(c.contacts&driven)) {
        // TRANSMISSION_FREE_ACCELERATION, with a 50 Hz reference tick.
        if (gas && h.engine_inertia>0)
            c.engineRatio=fminf(1,c.engineRatio+.1f*50*Step/h.engine_inertia);
        c.power=.1f;
        return 0;
    }
    if (old!=c.gear) return thrust;
    float offset=h.max_vel*50/(3*h.gears);
    float ratio=c.gear==0 ? (offset-v)/(offset-g.down) :
                c.gear==1 ? (offset+v)/(offset+g.up) : (v-g.down)/(g.up-g.down);
    float response=fmaxf(.1f,fminf(1,1-(ratio-c.engineRatio)*h.engine_inertia*(nitro ? .5f : 1.f)));
    c.engineRatio=ratio;
    c.power+=.15f*(response-c.power);
    return thrust*c.power;
}

// CAutomobile::ProcessSuspension. Work in metres with the game's gravity
// of 0.008 per 50 Hz tick squared. Positive pitch lifts the front, positive
// roll lowers the right. Keep the ground queries separate from the forces.
struct WheelContact {
    Vec normal,arm,point;
    float load;
};

bool suspension(Car& c,const Model& model,WheelContact (&wheels)[4]) {
    const auto& h=model.handling;
    const auto& spring=h.suspension;
    const float span=spring[3]-spring[4];
    const Frame frame(c);
    const float axis=frame.up.z;
    const float forward=c.speed*cosf(c.pitch)+c.vertical*sinf(c.pitch);
    const bool hydraulic=(c.mods.hydraulics() || (h.handling_flags&0x20000)) && fabsf(forward)<7.5f;
    const float springScale=hydraulic && (h.handling_flags&0x10000) ? 1.5f : 1.f;
    float support[4]{};
    float bottom=0;
    unsigned stops=0;
    unsigned sampled=0;
    c.contacts=0;
    for (int i=0;i<4;i++) {
        const auto& w=model.wheel[i];
        const float radius=.5f*(i<2 ? model.ide.wheel_front : model.ide.wheel_rear);
        // Move both spring limits together, keeping the original stroke.
        const float lift=c.mods.lift[(i%2)*2+i/2]/1024.f;
        const float upper=spring[3]-lift,lower=spring[4]-lift;
        // CAutomobile::SetupSuspensionLines / ProcessEntityCollision.
        // Cast along the spring, including the tyre radius below full droop.
        c.travel[i]=lower;
        if (axis<.35f) continue;
        const Vec start=origin(c)+frame.rotate(w[0],w[1],w[2]+upper);
        const float length=span+radius;
        const Vec end=start-frame.up*length;
        const float a[]={start.x,start.y,start.z},b[]={end.x,end.y,end.z};
        float level;
        col::Hit ground;
        if (!col::castSegment(a,b,ground) || ground.nz<.35f ||
            (water::levelAt(ground.x,ground.y,level) && ground.z<level-.45f)) continue;
        const bool burst=c.burst&(1u<<((i%2)*2+i/2));
        const float sink=burst ? 0 : sandSink(ground.surface,radius,forward,weather::g.wetRoads,h.handling_flags);
        const float compression=(1-ground.t)*length-sink;
        if (compression<=0) continue;
        Vec normal{ground.nx,ground.ny,ground.nz};
        normal=normal*(1/normal.length());
        const float alignment=frame.up.dot(normal);
        if (alignment<=0) continue;
        if (!sampled++ || ground.z>c.groundZ) c.groundZ=ground.z;
        c.contacts|=1u<<i;
        c.surface[i]=ground.surface;
        c.travel[i]=fminf(upper,lower+compression);
        if (compression>span) {
            stops|=1u<<i;
            // Project the excess stroke onto the road plane, then lift
            // vertically without shifting the car across the slope.
            bottom=fmaxf(bottom,(compression-span)*alignment/normal.z);
        }
        const float stress=(c.travel[i]-lower)/span;
        const float bias=i<2 ? spring[5] : 1-spring[5];
        const float force=stress*spring[0]*bias;
        const Vec point{ground.x,ground.y,ground.z};
        // CAutomobile::ProcessCarWheelPair uses twice the axle bias.
        // Dampers affect chassis velocity, not the tyre adhesion multiplier.
        wheels[i]={normal,point-origin(c)-frame.centre,point,fminf(2,8*force)};
        support[i]=force*40*Step*h.mass*springScale*(c.heavy ? .75f : 1.f);
    }
    // An extended spring is not a reason to stop integrating gravity.
    // Keep crossing short gaps, but guard missing COL and submerged roads.
    if (!sampled) {
        col::Hit below;
        float level;
        if (!col::available() || !col::inWindow(c.x,c.y)) return false;
        if (col::groundAt(c.x,c.y,c.z,c.z-80,below)) {
            if (water::levelAt(c.x,c.y,level) && below.z<level-.45f && c.z<level+.5f) return false;
            c.groundZ=below.z;
        } else if (c.z<c.groundZ-30) return false;
    }
    // CPhysical::ApplySpringCollisionAlt. Apply each reaction at the
    // actual contact patch, including the torque from banked surfaces.
    c.vertical-=20*Step*mp_game::gravityScale();
    for (int i=0;i<4;i++) if (support[i]>0)
        applyImpulse(c,wheels[i].arm,wheels[i].normal*support[i],frame.heading);
    // CPhysical::ApplySpringDampening. Sample all dampers before applying
    // their impulses so left and right wheels see the same chassis motion.
    const float level=hydraulic ? fminf(.1f,spring[1]) : spring[1];
    const float damping=fminf(.25f,level*50*Step*(c.heavy ? 2.f : 1.f));
    float damper[4]{};
    for (int i=0;i<4;i++) if (support[i]>0) {
        auto& w=wheels[i];
        const float speed=velocityAt(c,w.arm,frame.heading).dot(w.normal);
        damper[i]=fmaxf(-.999f*support[i],-speed*damping/inverseMass(c,w.arm,w.normal));
    }
    for (int i=0;i<4;i++) if (damper[i])
        applyImpulse(c,wheels[i].arm,wheels[i].normal*damper[i],frame.heading);
    if (stops) {
        // Resolve full compression at the patch, not at the centre of mass.
        // A nose-first landing must let the rear continue descending. For
        // simultaneous contacts, iterate projected impulses in both orders.
        float impulse[4]{},inverse[4]{};
        for (int i=0;i<4;++i) if (stops&(1u<<i))
            inverse[i]=inverseMass(c,wheels[i].arm,wheels[i].normal);
        for (int pass=0;pass<12;pass++) {
            float largest=0;
            for (int j=0;j<4;j++) {
                const int i=(pass&1) ? 3-j : j;
                if (!(stops&(1u<<i))) continue;
                const auto& w=wheels[i];
                const float closing=-velocityAt(c,w.arm,frame.heading).dot(w.normal);
                const float change=fmaxf(-impulse[i],closing/inverse[i]);
                impulse[i]+=change;
                largest=fmaxf(largest,fabsf(change));
                applyImpulse(c,w.arm,w.normal*change,frame.heading);
            }
            if (largest<h.mass*.0001f) break;
        }
        c.z+=bottom;
    }
    return true;
}

// CVehicle::AddSingleWheelParticles. Scripted skidmarks have no effect on
// traction, smoke or sound. Only the physical contact patch can emit them.
void tyreTrail(const Car& c,int i,Vec point,float intensity) {
    if (intensity>0) tyres::slip(point.x,point.y,point.z,intensity,c.heading,(i&1) ? 1.f : -1.f);
    if (magnitude(c)<=(c.mods.forceSkids ? .15f : 1.5f)) return;
    const auto& ide=modelFor(c.type).ide;
    const float width=.3f*(i<2 ? ide.wheel_front : ide.wheel_rear);
    const int type=skidSurface(c.surface[i]);
    skid::registerOne(unsigned(&c-cars)*4+i,point.x,point.y,point.z,
                      -sinf(c.heading),cosf(c.heading),width,unsigned(type)<3 ? skid::Type(type) : skid::DEFAULT);
}

void forcedTrafficTrails() {
    for (const auto& c:cars) {
        if (!c.exists || c.occupied || !c.mods.forceSkids || magnitude(c)<=.15f ||
            !col::inWindow(c.x,c.y)) continue;
        const Frame frame(c);
        for (int i=0;i<4;i++) if (c.contacts&(1<<i)) {
            const auto& w=modelFor(c.type).wheel[i];
            Vec hub=origin(c)+frame.rotate(w[0],w[1],w[2]+c.travel[i]);
            col::Hit ground;
            if (col::groundAt(hub.x,hub.y,hub.z+.1f,hub.z-.65f,ground))
                tyreTrail(c,i,{hub.x,hub.y,ground.z},0);
        }
    }
}

// Match the DS wheel speed relaxation while spinning or off the ground.
void rotateWheel(Car& c,int i,bool locked,bool freeSpin,int gas,float along,float radius) {
    float& rate=c.wheelRate[i];
    if (locked) rate=0;
    else if (freeSpin && gas) rate+=(gas*30.f-rate)*.1f;
    else if (!(c.contacts&(1<<i))) rate*=.95f;
    else rate=along/radius;
    c.wheelSpin[i]=remainderf(c.wheelSpin[i]+Step*rate,6.2831853f);
}

// CAutomobile::ProcessAI. Apply only angular impulses around the local
// chassis axes. Convert the 0.02 rad/tick limit to rad/s. Opposite input
// may arrest a fast spin, but the controls never clamp collision momentum.
Vec airControl(const Car& c,const Frame& frame,Vec omega,uint32_t held,float steer,bool hand) {
    const auto& h=modelFor(c.type).handling;
    const float impulse=.0007f*2500*Step*fminf(1,3000.f/h.turn_mass);
    auto torque=[&](Vec axis,float direction) {
        float room=1.f-direction*omega.dot(axis);
        return axis*(direction*fmaxf(0,fminf(room,impulse)));
    };
    Vec turn{};
    if (hand) turn=torque(frame.up,steer);
    else if (!(held&SA_INPUT_UP)) turn=torque(frame.forward,-steer);
    if (!(held&SA_INPUT_UP)) {
        int pitch=!!(held&SA_INPUT_NOSE_UP)-!!(held&SA_INPUT_NOSE_DOWN);
        turn=turn+torque(frame.right,pitch);
    }
    return turn;
}

// CAutomobile::ProcessCarWheelPair / CVehicle::ProcessWheel. Resolve all
// contacts against the same starting velocity. A locked wheel opposes its
// full contact motion, leaving little lateral force to keep the rear in line.
void drive(uint32_t held,float steer=0) {
    auto& c=current();
    const auto& model=modelFor(c.type);
    const auto& h=model.handling;
    updateBalance(c,steer);
    c.boosting=false;
    if (c.mods.hydraulics() && c.engineOn()) {
        const bool horn=held&SA_INPUT_HORN;
        if (horn && !c.hydraulicHeld) c.hydraulicHigh=!c.hydraulicHigh;
        c.hydraulicHeld=horn;
        const int tilt=!!(held&SA_INPUT_NOSE_UP)-!!(held&SA_INPUT_NOSE_DOWN);
        if (horn || tilt) c.scriptedLift=false;
        for (int i=0;i<4 && !c.scriptedLift;i++) {
            auto& level=c.mods.lift[i];
            const int target=(tilt ? (i%2 ? tilt<0 : tilt>0) : c.hydraulicHigh) ? 240 : 0;
            level+=int(fmaxf(-12,fminf(18,target-level)));
        }
    } else {
        c.hydraulicHeld=c.hydraulicHigh=false;
        c.mods.lower();
    }
    WheelContact wheels[4]{};
    if (!suspension(c,model,wheels)) {
        c.speed=c.lateral=c.yawRate=c.vertical=c.pitchRate=c.rollRate=0;
        return;
    }
    softGroundResistance(c,weather::g.wetRoads);
    const int contacts=(c.contacts&1)+((c.contacts>>1)&1)+((c.contacts>>2)&1)+(c.contacts>>3);
    const float share=contacts ? 1.f/contacts : 0;
    const bool scripted=pc_scm::rules().controls.brakeCar;
    const bool hand=(held&SA_INPUT_JUMP) && !(h.handling_flags&0x10);
    const bool lockRear=hand && !(h.handling_flags&0x40);
    const Frame frame(c);
    const Vec motion{vx(c),vy(c),c.vertical};
    const float forward=motion.dot(frame.forward),right=motion.dot(frame.right);
    const bool running=c.engineOn();
    const int pedal=!!(held&SA_INPUT_UP)-!!(held&SA_INPUT_DOWN);
    const bool burnout=!scripted && !hand && running && fabsf(forward)<.5f &&
                       (held&SA_INPUT_UP) && (held&SA_INPUT_DOWN);
    const bool braking=scripted || burnout || handling::braking(pedal,forward);
    c.brakeLights=braking || hand;
    const int gas=burnout ? 1 : braking || !running ? 0 : pedal;
    c.rawSteer=handling::steer(c.rawSteer,steer,Step);
    float lock=h.steering_lock*.017453293f;
    c.steerRear(h.handling_flags,hand,lock*c.rawSteer*fabsf(c.rawSteer),50*Step);
    c.steer=handling::wheelAngle(c.rawSteer,lock,forward,right,tyreGrip(1,0)*h.traction_mult,hand,c.contacts&5);
    c.boosting=gas>0 && (held&SA_INPUT_PRIMARY) && !(held&SA_INPUT_DOWN) &&
               c.mods.fitted[8] && c.mods.boost(false);
    const float thrust=running ? driveAcceleration(c,model,gas,forward) : 0;
    const float brake=braking ? handling::acceleration(h.brake_decel)*Step : 0;
    Vec delta{},turn{};
    const Vec rightAxis{cosf(c.heading),sinf(c.heading),0};
    const Vec forwardAxis{-rightAxis.y,rightAxis.x,0};
    if (!contacts && !c.supported && !scripted && c.health) {
        const Vec omega=rightAxis*c.pitchRate+forwardAxis*c.rollRate+Vec{0,0,c.yawRate};
        turn=airControl(c,frame,omega,held,steer,hand);
    }
    const float frontAngle=c.wheelAngle(h.handling_flags,true);
    const float rearAngle=c.wheelAngle(h.handling_flags,false);
    const float sinAngle[]={sinf(frontAngle),sinf(rearAngle)};
    const float cosAngle[]={cosf(frontAngle),cosf(rearAngle)};
    const float inertia=h.turn_mass/h.mass;
    for (int i=0;i<4;i++) {
        const bool front=i<2,driven=h.drive=='4' || h.drive==(front ? 'F' : 'R');
        const float radius=.5f*(front ? model.ide.wheel_front : model.ide.wheel_rear);
        const bool flat=c.burst&(1u<<((i%2)*2+i/2));
        const unsigned bit=1u<<i;
        if (!(c.contacts&bit)) {
            c.locked&=~bit;
            c.sliding&=~bit;
            c.spinning&=~bit;
            rotateWheel(c,i,(!front && lockRear) || braking,driven,gas,0,radius);
            continue;
        }
        // CAutomobile::ProcessCarWheelPair projects the forward vector
        // into each contact plane before applying steering.
        const auto& wheel=wheels[i];
        Vec f=frame.forward-wheel.normal*frame.forward.dot(wheel.normal);
        float length=f.length();
        if (length<.0001f) continue;
        f=f*(1/length);
        Vec r=f.cross(wheel.normal);
        const int axle=i/2;
        const Vec alongAxis=f*cosAngle[axle]-r*sinAngle[axle];
        const Vec acrossAxis=r*cosAngle[axle]+f*sinAngle[axle];
        const Vec velocity=velocityAt(c,wheel.arm,frame.heading);
        const float along=velocity.dot(alongAxis),across=velocity.dot(acrossAxis);
        const float bias=front ? h.traction_bias : 1-h.traction_bias;
        float grip=tyreGrip(c.surface[i],weather::g.wetRoads,h.handling_flags)*h.traction_mult*handling::ContactGrip*Step*
                   (2*bias)*wheel.load*(flat ? .5f : 1.f);
        if (!front && driven && !lockRear) {
            if (burnout) grip=0;
            else if (!c.mods.fitted[8] && !(h.handling_flags&0x80000)) grip*=c.tyreTemperature;
        }
        const bool wasSkidding=(c.sliding|c.locked)&bit;
        if (wasSkidding) grip*=h.traction_loss;
        if ((c.spinning&bit) && gas) grip*=.8f;
        float stop=handling::axleForce(brake,h.brake_bias,front);
        if (!front && lockRear) stop=100;
        if (!front && driven && burnout) stop=0;
        const bool wheelBraking=stop!=0;
        const bool powered=driven && thrust && !wheelBraking;
        // Wheel friction is a per-frame impulse in ProcessWheel. Scale the
        // 30 Hz reference (APP_MAX_FPS) to our fixed 60 Hz tick to avoid excessive drag.
        if (!gas && !stop) {
            const float friction=h.mass<500 ? .1f : model.ide.id==441 ? .2f : 1.f;
            stop=friction*.9f*50*30*Step/h.mass;
        }
        const bool locked=stop>grip && fabsf(along)>.25f;
        float longitudinal=powered ? thrust : -along*share;
        float side=-across*share;
        if (powered) side=fmaxf(-grip,fminf(grip,side));
        else if (stop<=grip) longitudinal=fmaxf(-stop,fminf(stop,longitudinal));
        const float demand=hypotf(longitudinal,side);
        const bool slip=demand>grip;
        const bool spin=slip && powered && fabsf(longitudinal)>grip*(front && along>7.5f ? .6f : .3f);
        if (slip) {
            if (spin && !wasSkidding) grip*=h.traction_loss*.8f;
            longitudinal*=grip/demand;
            side*=grip/demand;
        }
        // ProcessCarWheelPair clears reverse wheelspin after resolving
        // this tick's force. Do not carry its grip loss into the next tick.
        const bool reverseSpin=spin && gas<0;
        c.sliding=(c.sliding&~bit)|(slip && !reverseSpin ? bit : 0);
        c.spinning=(c.spinning&~bit)|(spin && !reverseSpin ? bit : 0);
        c.locked=(c.locked&~bit)|(locked ? bit : 0);
        const float rolling=flat ? -.003f*along : 0;
        const Vec force=alongAxis*(longitudinal+rolling)+acrossAxis*side;
        delta=delta+force;
        // CPhysical::GetMass. Anti-dive affects the torque only.
        const float anti=h.suspension[6]*(wheelBraking ? 1.f : powered ? .5f : 0.f);
        const Vec torqueForce=force-alongAxis*(longitudinal*anti);
        const Vec torque=wheel.arm.cross(torqueForce);
        const float force2=torqueForce.dot(torqueForce);
        if (force2>0) turn=turn+torque*(1/(inertia+torque.dot(torque)/force2));
        rotateWheel(c,i,locked,spin && !reverseSpin,gas,along,radius);
        const float scrub=fabsf(along-radius*c.wheelRate[i]);
        const float drift=slip ? fabsf(across) : 0;
        const float skidSpeed=fmaxf(drift,(locked || spin) ? scrub : 0);
        const bool sliding=drift>3 || (locked && scrub>1.5f) || (spin && !reverseSpin && scrub>1);
        if (sliding || c.mods.forceSkids)
            tyreTrail(c,i,wheel.point,sliding ? fminf(1,skidSpeed*.12f) : 0);
    }
    // CAutomobile::ProcessCarWheelPair applies a steering torque while
    // the driven rear wheels spin against the stationary front axle.
    if (burnout && (c.spinning&12)) {
        const float arm=(wheels[2].arm+wheels[3].arm).dot(forwardAxis)*.5f;
        turn.z-=arm*fminf(1,3000.f/h.turn_mass)*.002f*2500*Step*c.steer;
    }
    if (burnout && (c.spinning&12)) c.tyreTemperature=fminf(3,c.tyreTemperature+Step*.05f);
    else if (c.tyreTemperature>1) c.tyreTemperature=1+(c.tyreTemperature-1)*powf(.995f,50*Step);
    const float df=delta.dot(forwardAxis),dr=delta.dot(rightAxis);
    c.vertical+=delta.z;
    const float dw=turn.z,dp=turn.dot(rightAxis),db=turn.dot(forwardAxis);
    c.speed+=df;
    c.lateral+=dr;
    applyAirResistance(c);
    c.yawRate=(c.yawRate+dw)*.99f;
    // Suppress sub-0.1 degree/s yaw from uneven COL normals only when
    // all four intact tyres are rolling straight without slipping.
    if (!steer && fabsf(c.rawSteer)<.005f && fabsf(c.rearSteer)<.00001f &&
        c.contacts==15 && !c.burst && !c.sliding && !c.locked &&
        fabsf(c.yawRate)<.00174533f) c.yawRate=0;
    c.pitchRate=(c.pitchRate+dp)*.99f;
    c.rollRate=(c.rollRate+db)*.99f;
    if ((!gas || burnout) && c.contacts && magnitude(c)<.025f && fabsf(c.yawRate)<.025f)
        c.speed=c.lateral=c.yawRate=0;
    integrate(c,0);
    if (c.contacts==15 && fabsf(c.vertical)<.02f &&
             fabsf(c.pitchRate)<.01f && fabsf(c.rollRate)<.01f)
        c.vertical=c.pitchRate=c.rollRate=0;
}
}

// CVehicle::ProcessWheel and the DS wheelPair path. Combine the two
// suspension lines of each bike wheel into one lateral contact impulse.
// Both patches see the same pre-impulse velocity, including yaw at the hub.
static float bikeContacts(Car& c,const Model& m,float authority,bool brake) {
    const auto& h=m.handling;
    const float inertia=h.turn_mass/h.mass;
    const float share=(c.contacts&5)==5 ? .5f : 1.f;
    float forward=0,right=0,turn=0;
    unsigned sliding=0;
    for (int wheel:{0,2}) {
        const unsigned bit=1u<<wheel;
        if (!(c.contacts&bit)) continue;
        const bool front=wheel==0;
        const float arm=m.wheel[wheel][1]-h.com[1];
        const float angle=front ? c.steer*authority : 0;
        const float sn=sinf(angle),cs=cosf(angle);
        const float slip=(c.lateral-arm*c.yawRate)*cs+c.speed*sn;
        const float bias=front ? h.traction_bias : 1-h.traction_bias;
        float grip=tyreGrip(c.surface[wheel],weather::g.wetRoads,h.handling_flags)*
                   h.traction_mult*handling::ContactGrip*Step*2*bias;
        if (c.burst&scm::tyreMask(front ? 4 : 5)) grip*=.5f;
        if (c.sliding&bit) grip*=h.traction_loss;
        if (!front && brake) grip*=.3f;
        const float demand=-slip*share;
        if (fabsf(demand)>grip) sliding|=bit;
        const float impulse=fmaxf(-grip,fminf(grip,demand));
        forward+=impulse*sn;
        right+=impulse*cs;
        const float lever=arm*cs;
        turn-=lever*impulse/(inertia+lever*lever);
    }
    c.sliding=sliding;
    c.yawRate=(c.yawRate+turn)*.99f;
    // Preserve world momentum as the chassis turns under the rider.
    const float delta=c.yawRate*Step,cs=cosf(delta),sn=sinf(delta);
    const float x=c.lateral+right,y=c.speed+forward;
    c.speed=y*cs-x*sn;
    c.lateral=x*cs+y*sn;
    return right/Step;
}

// CBike::ProcessControl, CBoat::ProcessControl and CVehicle::FlyingControl.
// Shared 60 Hz online simulation, in metres and seconds like the road solver.
void specialStep(Car& c,uint32_t held,float turn) {
    const Model& m=modelFor(c.type);
    const Car start=c;
    const auto& h=m.special;
    auto limit=[](float x,float lo,float hi) { return fmaxf(lo,fminf(hi,x)); };
    auto follow=[](float& value,float target,float rate) { value+=(target-value)*rate*Step; };
    const int throttle=!!(held&SA_INPUT_UP)-!!(held&SA_INPUT_DOWN);
    const int tilt=!!(held&SA_INPUT_NOSE_UP)-!!(held&SA_INPUT_NOSE_DOWN);
    const bool power=c.engineOn();
    const bool scripted=m.plane() && !c.occupied && c.scriptThrottle>=0;
    const float gas=power ? (scripted ? c.scriptThrottle : throttle) : 0;
    const float top=limit(m.handling.max_vel*50,10,100);
    const float speed=fabsf(c.speed);
    const bool brake=held&SA_INPUT_JUMP;
    if (m.bike()) {
        c.rawSteer=handling::steer(c.rawSteer,turn,Step);
        if (speed<.01f*handling::Hz && !turn && fabsf(c.rawSteer)<.005f)
            c.steer*=powf(.96f,handling::Hz*Step);
        else
            c.steer=bikeWheelAngle(m,c.rawSteer,c.speed,c.roll,c.contacts!=0,c.surface[0]);
    } else follow(c.steer,turn,5);
    float pitch=0,roll=0,yaw=0,gravity=-9.81f;
    float waterZ=0;
    const bool wet=m.boat() && water::levelAt(c.x,c.y,waterZ);
    const float priorPitch=c.pitch;
    if (m.ide.type==vehdata::VEH_BMX) c.power=c.contacts && gas>0 && !brake ? 1.f : 0.f;
    const bool balancing=m.bike() && c.contacts && c.occupied;
    if (m.bike()) {
        if (c.contacts) {
            float accel=limit(m.gears[1].accel,4,14);
            const float decel=handling::acceleration(m.handling.brake_decel);
            handling::Balance state{1,0,false};
            if (balancing) {
                const handling::Bike bike{limit(h[10],15,55)*handling::Rad,limit(-h[11],15,50)*handling::Rad,
                    limit(h[13],0,2),limit(h[14],0,2),handling::speed(m.handling.max_flat)};
                state=handling::balance(bike,c.pitch,c.pitchRate,c.speed,throttle<0 ? -1.f : gas,
                                        tilt,turn,brake,decel,Step);
                if (state.fell) {
                    if (!pc_scm::rules().stayOnBike && (m.ide.type!=vehdata::VEH_BMX || speed>=MinCycleImpact))
                        c.knockOffSpeed=fmaxf(4,speed);
                    c.pitch=limit(c.pitch,-bike.stoppie,bike.wheelie);
                    c.pitchRate=0;
                }
            }
            const bool stop=brake || state.brake || handling::braking(throttle,c.speed);
            c.brakeLights=stop;
            const float drag=state.brake ? state.brake : stop ? decel : .45f;
            c.speed=towards(c.speed+Step*(stop ? 0 : gas*accel),0,Step*(drag+accel*speed*speed/(top*top)));
            c.speed=fmaxf(-4,c.speed);
            const float lateralAccel=bikeContacts(c,m,state.steering,brake);
            const float lean=sinf(limit(h[4],25,65)*handling::Rad);
            const float target=asinf(limit(lateralAccel/9.81f,-lean,lean));
            const float retain=powf(limit(h[6],0,1),handling::Hz*Step);
            roll=c.roll*retain+target*(1-retain);
        } else pitch=c.pitch+tilt*.18f;
        // A released upright bike runs on until it slows or tips over.
        if (c.occupied || !c.coast || speed<4.f || fabsf(c.roll)>.85f) {
            if (c.stage!=Stage::JumpOut) c.rearJump=false;
        }
        if (!c.occupied && c.coast && !c.rearJump) {
            roll=c.roll<0 ? -1.34f : 1.34f;
            c.speed=towards(c.speed,0,Step*6);
            c.lateral=towards(c.lateral,0,Step*6);
        }
        c.spin=remainderf(c.spin+c.speed*Step/fmaxf(.2f,m.ide.wheel_front*.5f),6.2831853f);
    } else if (m.boat()) {
        // CBoat::ProcessControl. Reduce displacement as the hull fills.
        if (wet && c.z<waterZ+.85f) {
            const bool capsized=c.upZ()<0;
            if (c.health<250 || capsized)
                c.flooding=fminf(1,c.flooding+Step*(c.health ? .25f : .5f));
            else if (c.flooding<1) c.flooding=towards(c.flooding,0,Step*.5f);
            const float buoyancy=1-c.flooding;
            const float plane=limit(speed*speed*h[3]*.00006f,0,.45f)*buoyancy;
            gravity=limit((waterZ+.08f+plane-c.z)*32+9.81f,0,28)*buoyancy
                    -9.81f-c.vertical*(7-3*c.flooding);
            if (capsized) roll=c.roll;
            c.speed=towards(c.speed,0,Step*c.flooding*speed*2);
            float thrust=limit(h[0]*12,3,15);
            c.speed+=Step*gas*thrust;
            c.speed=towards(c.speed,0,Step*(.12f+speed*limit((1-h[8])*50,.025f,.35f)+thrust*speed*speed/(top*top)));
            c.speed=fmaxf(-top*.3f,c.speed);
            follow(c.lateral,0,limit((1-h[7])*50,1,12));
            yaw=c.steer*limit(c.speed*.14f,-.85f,.85f);
            roll=limit(yaw*c.speed*.018f,-.32f,.32f);
            pitch=plane*.26f+gas*.045f;
        } else if (c.supported) c.speed=towards(c.speed,0,Step*9);
    } else if (m.rotor()) {
        // CHeli::ProcessControl. A streamed airborne helicopter starts
        // at operating RPM. Ground starts must spin up before lifting.
        const float target=power ? c.rotorLimit() : 0;
        if (!c.contacts && !c.rotorRPM && !c.vertical && !c.rotorCooldown) c.rotorRPM=target;
        c.rotorRPM=towards(c.rotorRPM,target,Step*(power ? .65f : .4f));
        c.spin=remainderf(c.spin+35*c.rotorRPM*Step,6.2831853f);
        if (c.rotorCooldown) --c.rotorCooldown;
        if (c.health && !c.noCollision && !c.rotorCooldown && c.rotorRPM>.35f && m.rotorRadius>0) {
            const Frame frame(c);
            const auto& hub=m.rotorHub;
            const Vec center=origin(c)+frame.rotate(hub[0],hub[1],hub[2]);
            const float start[]={center.x,center.y,center.z};
            for (int i=0;i<4;i++) {
                const float phase=c.spin+i*1.57079633f;
                const Vec tip=center+frame.rotate(m.rotorRadius*cosf(phase),m.rotorRadius*sinf(phase),0);
                const float end[]={tip.x,tip.y,tip.z};
                col::Hit blade;
                if (!col::castSegment(start,end,blade)) continue;
                c.rotorCooldown=30;
                bool visual=false;
                if (reportImpact(c,nullptr,visual)) {
                    c.health=c.health>300 ? c.health-300 : 1;
                    c.rotorRPM*=.55f;
                    pc_audio::event(c,aeveh::EV_CRASH,m.handling.mass);
                }
                break;
            }
        }
        const float lift=c.rotorRPM*c.rotorRPM;
        const float climb=limit(h[0]*18,6,18);
        pitch=tilt*.48f*lift;
        roll=c.steer*.32f*lift;
        yaw=c.steer*1.25f*lift;
        gravity+=lift*limit(9.81f+(gas*climb-c.vertical)*2.5f,0,21.81f);
        follow(c.speed,-sinf(c.pitch)*top,1.15f*lift);
        follow(c.lateral,0,1.6f*lift);
    } else {
        float thrust=limit(h[0]*18,4,24);
        float cruise=fmaxf(40,top);
        float liftSpeed=limit(24*sqrtf(.02f/fmaxf(h[9],.005f)),14,36);
        float air=limit(c.speed/liftSpeed,0,1);
        // CPlane::ProcessControl. High incidence separates the airflow
        // even at cruise speed. Recover by lowering the nose.
        const float incidence=c.pitch-atan2f(c.vertical,fmaxf(1,c.speed));
        const float stall=limit((fabsf(incidence)-.38f)/.55f,0,1);
        const float lift=air*air*(1-.85f*stall);
        c.rotorRPM=towards(c.rotorRPM,power ? .3f+.7f*fmaxf(0,gas) : 0,Step);
        c.spin=remainderf(c.spin+32*c.rotorRPM*Step,6.2831853f);
        c.speed+=Step*(thrust*fmaxf(0,gas)-9.81f*sinf(c.pitch)*lift);
        c.speed=towards(c.speed,0,Step*(thrust*speed*speed/(cruise*cruise)+stall*air*5+
            (c.contacts && (brake || throttle<0) ? 12 : 0)));
        pitch=tilt*limit(fabsf(h[7])*1800,.35f,.75f)*air;
        if (!c.contacts) pitch=pitch*(1-stall)-(1-lift)*.55f;
        roll=c.contacts ? 0 : c.steer*limit(fabsf(h[5])*350,.45f,1.15f)*air;
        yaw=c.contacts ? c.steer*limit(c.speed*.13f,0,.8f) : 9.81f*limit(tanf(c.roll),-3,3)*lift/fmaxf(speed,10);
        gravity+=lift*(9.81f*cosf(c.roll)+limit((sinf(c.pitch)*c.speed-c.vertical)*2,-12,20));
        follow(c.lateral,0,3);
    }
    if (!balancing) follow(c.pitchRate,(pitch-c.pitch)*5,10);
    if (balancing) c.rollRate=(roll-c.roll)/Step;
    else follow(c.rollRate,(roll-c.roll)*6,12);
    if (!m.bike() || !c.contacts) follow(c.yawRate,yaw,7);
    if (!balancing) c.pitch+=Step*c.pitchRate;
    c.roll+=Step*c.rollRate;
    c.heading=remainderf(c.heading+Step*c.yawRate,6.2831853f);
    applyAirResistance(c);
    c.vertical+=Step*(gravity-9.81f*(mp_game::gravityScale()-1.f));
    float a[]={c.x,c.y,c.z},b[]={c.x+Step*vx(c),c.y+Step*vy(c),c.z+Step*c.vertical};
    col::Hit hit;
    if (m.bike() && !c.noCollision) {
        // Test the leading wheel against walls, then the proposed body
        // against other vehicles using the same impulse solver as cars.
        const float d=m.wheel[c.speed<0 ? 2 : 0][1]*cosf(c.pitch);
        float nose[]={b[0]-sinf(c.heading)*d,b[1]+cosf(c.heading)*d,b[2]};
        if (col::castSegment(a,nose,hit) && hit.nz<.45f) {
            Vec n{hit.nx,hit.ny,hit.nz};
            float closing=-(vx(c)*n.x+vy(c)*n.y+c.vertical*n.z);
            if (closing>0) {
                if (&c==&current()) riderHit(c,n,closing);
                if (&c==&current() && closing>3)
                    impact(c,n*(-1),{hit.x,hit.y,hit.z},closing*m.handling.mass,c,nullptr);
                c.speed+=1.1f*closing*(n.y*cosf(c.heading)-n.x*sinf(c.heading));
                c.lateral+=1.1f*closing*(n.x*cosf(c.heading)+n.y*sinf(c.heading));
                return;
            }
        }
    }
    Car proposed=c;
    proposed.x=b[0]; proposed.y=b[1]; proposed.z=b[2];
    const bool hullHit=!m.bike() && sweepWorldHull(start,proposed,hit);
    const bool worldHit=hullHit || (!c.noCollision && col::castSegment(a,b,hit));
    if (!c.noCollision && pooled(c)) {
        // A body beyond the first world hit must not receive an impulse.
        if (sweepContact(start,proposed,c,worldHit ? hit.t : 1.f)) return;
    }
    if (hullHit) {
        // Stop the swept transform at contact and resolve the actual hull
        // impact at its lever arm instead of reversing the whole vehicle.
        const Vec n{hit.nx,hit.ny,hit.nz};
        c.x=start.x+(proposed.x-start.x)*hit.t+.01f*n.x;
        c.y=start.y+(proposed.y-start.y)*hit.t+.01f*n.y;
        c.z=start.z+(proposed.z-start.z)*hit.t+.01f*n.z;
        const Vec linear=Heading(c).linear(c);
        const float angularX=cosf(c.heading)*c.pitchRate-sinf(c.heading)*c.rollRate;
        const float angularY=sinf(c.heading)*c.pitchRate+cosf(c.heading)*c.rollRate;
        c.heading=start.heading+remainderf(proposed.heading-start.heading,6.2831853f)*hit.t;
        c.pitch=start.pitch+remainderf(proposed.pitch-start.pitch,6.2831853f)*hit.t;
        c.roll=start.roll+remainderf(proposed.roll-start.roll,6.2831853f)*hit.t;
        const float sn=sinf(c.heading),co=cosf(c.heading);
        c.speed=linear.y*co-linear.x*sn;
        c.lateral=linear.x*co+linear.y*sn;
        c.pitchRate=angularX*co+angularY*sn;
        c.rollRate=angularY*co-angularX*sn;
        const Frame frame(c);
        const Vec point{hit.x,hit.y,hit.z};
        const Vec arm=point-origin(c)-frame.centre;
        const float closing=-velocityAt(c,arm).dot(n);
        if (closing>0) {
            const float push=1.05f*closing/inverseMass(c,arm,n);
            applyImpulse(c,arm,n*push);
            friction(c,arm,n,push,nullptr,{},hit.surface);
            if (closing>3) impact(c,n*(-1),point,push,c,nullptr);
        }
        return;
    }
    if (worldHit) {
        c.speed*=-.15f;
        c.lateral=0;
        c.vertical=0;
        return;
    }
    const bool planted=c.contacts!=0;
    c.contacts=0;
    c.supported=wet && fabsf(b[2]-waterZ)<.7f;
    // Lift the chassis about the supporting wheel during a stunt.
    const float lift=m.bike() ? -m.wheel[c.pitch>0 ? 2 : 0][1]*sinf(c.pitch) : 0;
    const float clearance=m.boat() ? .32f : m.rideHeight+lift-(m.plane() ? .45f*c.gearTravel/90.f : 0);
    // An idle rotor holds altitude even when the streamed spawn is a
    // few centimetres above the skids. Settle onto the pad at rest only.
    // Lowering a raised axle also lowers the model origin. Keep the
    // pivot wheel planted without snapping across an actual ledge.
    const float descent=m.bike() && planted ? fmaxf(0,-m.wheel[priorPitch>0 ? 2 : 0][1]*sinf(priorPitch)-lift) : 0;
    const float tolerance=m.rotor() && !throttle && speed<.5f && fabsf(c.vertical)<.25f ? .16f : .01f+descent;
    if (!c.noCollision && col::groundAt(b[0],b[1],c.z+.25f,b[2]-clearance-tolerance-.02f,hit) &&
        hit.nz>.45f && b[2]<=hit.z+clearance+tolerance && c.vertical<=0) {
        b[2]=hit.z+clearance;
        c.groundZ=hit.z;
        if ((m.rotor() || m.plane()) && c.vertical<-5 && c.health)
            impact(c,{0,0,-1},{hit.x,hit.y,hit.z},(-c.vertical-4)*m.handling.mass,c,nullptr);
        c.vertical=0;
        c.supported=true;
        c.contacts=m.bike() ? (c.pitch>.16f ? 4 : c.pitch<-.16f ? 1 : 5) : 15;
    }
    if (m.bike() && c.contacts) {
        // Probe both patches on slopes and ledges. A wheelie still lifts
        // the front contact even when the ground is within spring travel.
        for (int i:{0,2}) {
            float d=m.wheel[i][1]*cosf(c.pitch);
            float x=b[0]-sinf(c.heading)*d, y=b[1]+cosf(c.heading)*d;
            col::Hit wheel;
            if (!col::groundAt(x,y,b[2],b[2]-clearance-.28f,wheel))
                c.contacts&=~(1u<<i);
            else c.surface[i]=wheel.surface;
        }
        c.supported=c.contacts!=0;
    }
    c.x=b[0]; c.y=b[1]; c.z=b[2];
    c.engineRatio=m.rotor() || m.plane() ? c.rotorRPM : limit(speed/top,0,1);
}

// CAutomobile::ProcessAI. Previous wheel contacts feed the 500 ms delay
// and one-second ramp. Steering is positive left on this backend.
void updateBalance(Car& car,float steer) {
    car.balanceZ=0;
    if (!car.occupied || car.noCollision || __builtin_popcount(car.contacts)>=3) {
        car.balanceTicks=0;
        return;
    }
    if (car.balanceTicks<90) ++car.balanceTicks;
    if (car.balanceTicks<=30) return;
    const float scale=.08f*modelFor(car.type).roofZ;
    if (car.upZ()<=-.4f) car.balanceZ=-.5f*scale;
    else car.balanceZ=scale*steer*(sinf(car.roll)>=0 ? 1.f : -1.f)*(car.balanceTicks-30)/30.f;
}

// CAutomobile::DoSoftGroundResistance. One sand contact affects the
// chassis once. Remove only motion parallel to the chassis floor.
void softGroundResistance(Car& car,float wet) {
    const auto flags=modelFor(car.type).handling.handling_flags;
    bool sand=false;
    for (int i=0;i<4;i++)
        if ((car.contacts&(1<<i)) && sandSurface(car.surface[i])) { sand=true; break; }
    if (!sand) return;
    const Frame frame(car);
    const Vec velocity{vx(car),vy(car),car.vertical};
    const Vec plane=velocity-frame.up*velocity.dot(frame.up);
    const float speed=plane.length();
    float drag=.005f*50*Step;
    if (speed>15) drag*=15/speed*fmaxf(.2f,1-speed/25);
    if (wet>.2f) drag*=1.2f-wet;
    drag*=flags&0x200000 ? .3f : flags&0x100000 ? .6f : 1.f;
    const float s=sinf(car.heading),co=cosf(car.heading);
    car.speed-=drag*(plane.y*co-plane.x*s);
    car.lateral-=drag*(plane.x*co+plane.y*s);
    car.vertical-=drag*plane.z;
}

// CPhysical::ApplyAirResistance. Use the magnitude of the entire velocity
// vector. The shared SCM host stores 088B as a per-car Q8 multiplier.
void applyAirResistance(Car& car) {
    const auto& h=modelFor(car.type).handling;
    const float air=h.drag<=.01 ? h.drag : h.drag*.0005f;
    const float speed=sqrtf(car.speed*car.speed+car.lateral*car.lateral+car.vertical*car.vertical);
    const float scale=(256+car.mods.dragDelta)/256.f;
    const float drag=powf(fmaxf(0,1-air*scale*speed/50),50*Step);
    car.speed*=drag;
    car.lateral*=drag;
    car.vertical*=drag;
}

// The route planner owns planar movement. Feed its acceleration into the
// same suspension as the player without applying engine forces twice.
bool trafficSuspension(Car& next,const Car& previous) {
    if (modelFor(next.type).bike() || (!previous.contacts && !previous.vertical && !previous.pitchRate && !previous.rollRate))
        return settle(next);
    Car body=next;
    body.z=previous.z;
    body.pitch=previous.pitch;
    WheelContact wheels[4]{};
    const auto& model=modelFor(body.type);
    if (!suspension(body,model,wheels)) return false;
    float lever=(model.rideHeight+model.handling.com[2])*model.handling.mass/model.handling.turn_mass;
    body.pitchRate=(body.pitchRate+(next.speed-previous.speed)*lever)*.99f;
    body.rollRate=(body.rollRate+next.speed*remainderf(next.heading-previous.heading,6.2831853f)*lever)*.99f;
    body.yawRate=0;
    advancePose(body,Step);
    body.x=next.x;
    body.y=next.y;
    body.heading=next.heading;
    body.speed=next.speed;
    body.lateral=next.lateral;
    softGroundResistance(body,weather::g.wetRoads);
    next=body;
    return true;
}

// 099A follows the DS scripted motion path. Preserve velocity and spin
// while bypassing gravity, road probes and contact generation.
void freeMotion(Car& car) {
    car.balanceZ=car.balanceTicks=0;
    car.contacts=car.locked=car.sliding=car.spinning=0;
    car.supported=false;
    car.x+=vx(car)*Step;
    car.y+=vy(car)*Step;
    advancePose(car,Step);
}

void coastStep(Car& car) {
    if (modelFor(car.type).specialized()) {
        specialStep(car,0);
        if (car.flooding>=1 && waterState(car)==WaterState::Drowning) {
            car.coast=0;
            car.speed=car.lateral=car.vertical=0;
            return;
        }
        if (car.coast && !--car.coast && ((!car.contacts && !car.supported) ||
            magnitude(car)>.2f || fabsf(car.vertical)>.1f || (car.flooding>0 && !car.contacts) ||
            (car.scriptThrottle>0 && car.engineOn()))) car.coast=1;
        return;
    }
    WheelContact wheels[4]{};
    if (hypotf(car.x-player::g.x,car.y-player::g.y)<10 && suspension(car,modelFor(car.type),wheels)) {
        softGroundResistance(car,weather::g.wetRoads);
        car.rollRate*=.99f;
        car.pitchRate*=.99f;
    } else car.vertical=car.pitchRate=car.rollRate=0;
    car.speed=towards(car.speed,0,Step*4);
    car.yawRate=towards(car.yawRate,0,Step*2.8f);
    applyAirResistance(car);
    integrate(car,7);
    if (--car.coast==0) {
        if ((!car.traffic || !car.health) && magnitude(car)>.2f) car.coast=1;
        if (!car.contacts && car.supported) {
            car.speed=0;
            car.traffic=false;
        }
        if (fabsf(car.vertical)>1 || fabsf(car.rollRate)+fabsf(car.pitchRate)>.5f) car.coast=1;
    }
    if (!car.coast) {
        car.yawRate=car.lateral=0;
        if (!car.traffic || car.speed<0 || !car.health) car.speed=0;
    }
}

namespace {
void camera(pc_world_view& view,float turn,float look,float dt,bool aiming) {
    const auto& car=current();
    orbit=(turn || aiming) ? remainderf(orbit+turn*dt,6.2831853f) : towards(orbit,0,dt*1.8f);
    // Keep the direction of travel in view as the rear steps out.
    const float slip=car.speed>0 ? atan2f(car.lateral,fmaxf(5,car.speed)) : 0;
    view.yaw=orbit-car.heading+.6f*slip;
    pc_world_move(&view,0,0,0,-look,0,dt);
    view.pitch=fmaxf(aiming ? pc_weapons::DriveByPitchMin : .08f,fminf(.9f,view.pitch));
    // Keep the full combination in view, including a box trailer's roof.
    float tow=mp_playing() ? mp_game::towLength() : 0;
    if (tow && !aiming) view.pitch=fmaxf(view.pitch,.32f);
    const auto& m=modelFor(car.type);
    const auto& rules=pc_scm::rules();
    const auto& tweak=rules.presentation.tweak;
    const bool offline=!mp_playing() && !mp_connecting();
    const bool custom=offline && tweak.model && tweak.model==m.ide.id;
    const int mode=offline ? rules.carCamera : 2;
    const float zoom=mode==0 ? .55f : mode==1 ? .78f : mode==3 ? 1.35f : 1.f;
    const float pivot[]={car.x,car.y,car.z+(custom ? tweak.altitude : tow ? 1.75f : .85f)};
    float distance=custom ? tweak.distance : zoom*(m.plane() || m.rotor() ? 16.f : m.boat() ? 11.f : 7.8f);
    if (custom && !look && !aiming) view.pitch=tweak.angle;
    if (tow) distance=fmaxf(distance,10.f+tow);
    float back=distance*cosf(view.pitch);
    // Keep the eye above the road. Rotating the full chase boom below
    // the horizon would put the camera inside the car on a ground hit.
    float rise=distance*sinf(view.pitch);
    if (aiming) rise=fmaxf(-.5f,rise);
    const float goal[]={car.x-back*sinf(view.yaw),car.y-back*cosf(view.yaw),pivot[2]+rise};
    col::Hit h;
    float t=col::castCamera(pivot,goal,h) ? fmaxf(.02f,h.t-.035f) : 1;
    view.x=pivot[0]+t*(goal[0]-pivot[0]);
    view.y=pivot[1]+t*(goal[1]-pivot[1]);
    view.z=pivot[2]+t*(goal[2]-pivot[2]);
    view.draw_actor=nullptr;
}
}

void orbitCamera(pc_world_view& view) {
    orbit=remainderf(view.yaw+current().heading,6.2831853f);
    camera(view,0,0,0,pc_weapons::driving());
}

// Approximate horizontal support patches from the model COL spheres.
// Keep the bonnet and boot below the roof so a jump can reach them.
static bool supports(const Car& car) {
    return car.exists && !car.noCollision && !car.occupied && car.health>0 &&
        car.upZ()>.65f && !modelFor(car.type).bike();
}
void deckOffset(int handle,float (&local)[3],float x,float y,float z) {
    const Car& car=cars[handle-1];
    Frame f(car);
    Vec delta=Vec{x,y,z}-origin(car);
    local[0]=delta.dot(f.right); local[1]=delta.dot(f.forward); local[2]=delta.dot(f.up);
}
// CWeapon::FireInstantHit / CVehicle::BurstTyre. Use the same dummies,
// steering and suspension travel as the renderer. DFF wheels are FL FR RL RR.
unsigned traceTyre(const Car& car,const float* local,const float* direction,float& depth) {
    const auto& m=modelFor(car.type);
    if (m.boat() || m.rotor() || m.plane()) return 0;
    unsigned mask=0;
    for (int i=0;i<4;i+=m.bike() ? 2 : 1) {
        const float radius=.5f*(i<2 ? m.ide.wheel_front : m.ide.wheel_rear);
        if (radius<=.05f) continue;
        const auto& hub=m.wheel[i];
        float angle=car.wheelAngle(m.handling.handling_flags,i<2);
        float c=cosf(angle),s=sinf(angle),u=local[0]-hub[0],v=local[1]-hub[1];
        float x=c*u+s*v,y=c*v-s*u,z=local[2]-hub[2]-(m.bike() ? 0.f : car.travel[i]);
        float width=radius*(m.bike() ? .26f : .38f);
        float t=0;
        if (!direction) {
            // Allow for quantization and suspension movement between peers.
            if (fabsf(x)>width+.035f || hypotf(y,z)>radius+.055f) continue;
        } else {
            float dx=c*direction[0]+s*direction[1],dy=c*direction[1]-s*direction[0],dz=direction[2];
            float end=depth;
            if (fabsf(dx)<.00001f) {
                if (fabsf(x)>width) continue;
            } else {
                t=fmaxf(t,-x/dx-width/fabsf(dx));
                end=fminf(end,-x/dx+width/fabsf(dx));
            }
            if (t>end) continue;
            float a=dy*dy+dz*dz,b=y*dy+z*dz,q=y*y+z*z-radius*radius;
            if (a<1.e-10f) {
                if (q>0) continue;
            } else {
                float disc=b*b-a*q;
                if (disc<0) continue;
                t=fmaxf(t,(-b-sqrtf(disc))/a);
                if (t>end || t>(-b+sqrtf(disc))/a) continue;
            }
        }
        depth=t;
        mask=scm::tyreMask(m.bike() ? 4+i/2 : (i%2)*2+i/2);
        if (!direction) break;
    }
    return mask;
}

bool traceBody(const Car& car,const float* from,const float* direction,float& range) {
    const Frame frame(car);
    const auto& body=modelFor(car.type).body;
    const Vec offset=origin(car)-Vec{from[0],from[1],from[2]};
    const Vec ray{direction[0],direction[1],direction[2]};
    bool hit=false;
    for (unsigned i=0;i<body.count;++i) {
        const auto& b=body.spheres[i];
        const Vec centre=offset+frame.rotate(b.x,b.y,b.z);
        const float along=centre.dot(ray);
        if (along < -b.r || along > range+b.r) continue;
        const Vec lateral=centre-ray*along;
        const float disc=b.r*b.r-lateral.dot(lateral);
        if (disc<0) continue;
        const float extent=sqrtf(disc);
        if (along+extent<0 || along-extent>range) continue;
        range=fmaxf(0,along-extent);
        hit=true;
    }
    return hit;
}
void deckPoint(const Car& car,const float (&local)[3],float& x,float& y,float& z) {
    Vec pos=origin(car)+Frame(car).rotate(local[0],local[1],local[2]);
    x=pos.x; y=pos.y; z=pos.z;
}
bool deckPoint(int handle,const float (&local)[3],float& x,float& y,float& z) {
    if (handle<1 || handle>Capacity || !supports(cars[handle-1])) return false;
    deckPoint(cars[handle-1],local,x,y,z);
    return true;
}
static float deckHeight(const Car& car,float x,float y) {
    const Frame f(car);
    const auto& body=modelFor(car.type).body;
    float high=-1e6f;
    for (unsigned k=0;k<body.count;k++) {
        const auto& b=body.spheres[k];
        const Vec centre=origin(car)+f.rotate(b.x,b.y,b.z);
        Vec delta{x-centre.x,y-centre.y,0};
        delta.z=(b.r-delta.dot(f.up))/f.up.z;
        float r=b.r+.08f;
        if (fabsf(delta.dot(f.right))<=r && fabsf(delta.dot(f.forward))<=r)
            high=fmaxf(high,centre.z+delta.z);
    }
    return high;
}
int deckAt(float x,float y,float top,float& floor) {
    int handle=0;
    for (int i=0;i<Capacity;i++) {
        const auto& car=cars[i];
        if (!car.exists || fabsf(x-car.x)>16 || fabsf(y-car.y)>16 || !supports(car)) continue;
        float high=deckHeight(car,x,y);
        if (high>=floor && high<=top) { floor=high; handle=i+1; }
    }
    return handle;
}

static void separateFrom(const Car& car,float& x,float& y,float z) {
    if (!car.exists || car.noCollision || car.occupied || z>car.z+1.1f || z<car.z-2.3f) return;
    // The rotated 1.36 x 3.1 half-extents fit a 3.39 m radius.
    const float u=x-car.x,v=y-car.y;
    if (u*u+v*v>3.39f*3.39f) return;
    float s=sinf(car.heading),c=cosf(car.heading);
    float side=u*c+v*s,front=v*c-u*s;
    // The expanded car box overlaps both neighbours in rows of parked bikes.
    const bool bike=modelFor(car.type).bike();
    const float width=bike ? .62f : 1.36f, length=bike ? 1.5f : 3.1f;
    float dx=width-fabsf(side),dy=length-fabsf(front);
    if (dx<=0 || dy<=0) return;
    if (dx<dy) side=copysignf(width,side);
    else front=copysignf(length,front);
    x=car.x+side*c-front*s;
    y=car.y+side*s+front*c;
}

void separate(float& x,float& y,float z) {
    for (const auto& car:cars) separateFrom(car,x,y,z);
}

// The pedestrian avoidance box extends beyond the bonnet. During a
// jump use the actual support footprint so the box cannot repel landings.
void separateWalker(float& x,float& y,float z,float oldX,float oldY,int deck,bool airborne) {
    for (int i=0;i<Capacity;i++) {
        const auto& car=cars[i];
        if (!car.exists || fabsf(x-car.x)>16 || fabsf(y-car.y)>16) continue;
        if ((airborne || deck==i+1) && supports(car) && modelFor(car.type).body.count) {
            constexpr float step=.38f;
            if (deckHeight(car,x,y)>z+step && deckHeight(car,oldX,oldY)<=z+step) {
                x=oldX; y=oldY;
            }
        } else separateFrom(car,x,y,z);
    }
}

int Model::passengers() const { return int(mp::Vehicle::capacity(ide.id)); }
float& Car::entryDoor() { return doors[modelFor(type).doorIndex(doorSeat,side)]; }

void seatPoint(const Model& m,unsigned seat,float (&at)[3]) {
    // CPed::GetSeatPositionInVehicle and CPed::SetPedPositionInCar.
    // Seats beyond the first three passengers use the front dummy.
    const bool tandem=m.bike() || m.ide.type==2;
    const bool rear=seat==2 || seat==3 || (seat==1 && tandem);
    const auto& base=rear ? m.rearSeat : m.seat;
    at[0]=seat==2 || (!seat && !m.boat() && !m.bike()) ? base[0] : -base[0];
    at[1]=base[1]+(m.vanRear(seat) && seat==2 ? .6f : 0.f);
    at[2]=base[2];
}
void entryPoint(const Model& m,unsigned seat,int side,float (&at)[3]) {
    if (m.bus() || m.vanRear(seat)) {
        // CVehicleAnimGroup::ComputeAnimDoorOffsets takes the last root key.
        const auto clip=vehicleClip(m,PC_ENTER_L,seat);
        s32 offset[3],q[4];
        if (anim::clipRootPose(clip,anim::objectDuration(clip),offset,q)) {
            const auto& anchor=m.bus() ? m.seat : m.rearSeat;
            at[0]=side*(fabsf(anchor[0])+float(m.handling.seat_offset)+offset[0]/4096.f);
            at[1]=anchor[1]-offset[1]/4096.f;
            at[2]=anchor[2]-offset[2]/4096.f;
            return;
        }
    }
    // CTaskComplexEnterCarAsDriver. Standard PED door offsets.
    seatPoint(m,m.bus() ? 0 : seat,at);
    at[0]=side*(m.bike() ? .79f : m.boat() ? 2.3f : fabsf(at[0])+.951f);
    at[1]-=m.bike() ? .12f : .486f;
    at[2]+=.350f;
}
void poseOffset(const Model& m,unsigned seat,int side,int motion,float phase,float (&at)[3]) {
    if (motion==PC_SEATED) { seatPoint(m,seat,at); return; }
    entryPoint(m,seat,side,at);
    if (m.bus() || m.vanRear(seat)) {
        const bool enter=motion==PC_ENTER_L || motion==PC_ENTER_R;
        const bool exit=motion==PC_EXIT_L || motion==PC_EXIT_R;
        const bool shut=motion==PC_SHUT_L || motion==PC_SHUT_R;
        if (!enter && !exit && !shut) return;
        const float t=enter ? phase : exit ? 1-phase : 1.f;
        const auto clip=vehicleClip(m,motion,seat);
        s32 start[3],end[3],q[4],sit[3]{};
        if (!anim::clipRootStart(clip,start) ||
            !anim::clipRootPose(clip,anim::objectDuration(clip),end,q)) return;
        anim::clipRootStart(vehicleClip(m,PC_SEATED,seat),sit);
        float dest[3];
        seatPoint(m,m.bus() && seat ? 1 : seat,dest);
        for (int i=0;i<3;i++)
            at[i]+=(dest[i]+sit[i]/4096.f-at[i])*t-(start[i]+(end[i]-start[i])*phase)/4096.f;
        return;
    }
    if (!m.specialized() || m.rotor()) return;
    // Preserve the curved IFP trajectory and correct its endpoints to the
    // actual model seat and the standing (or swimming) position.
    const auto clip=vehicleClip(m,motion,seat);
    s32 start[3],end[3],q[4],sit[3]{};
    if (!anim::clipRootStart(clip,start) ||
        !anim::clipRootPose(clip,anim::objectDuration(clip),end,q)) return;
    anim::clipRootStart(vehicleClip(m,PC_SEATED,seat),sit);
    float dest[3];
    seatPoint(m,seat,dest);
    at[2]=m.boat() ? -.21f : 1.04f-m.rideHeight;
    const bool exit=motion==PC_EXIT_L || motion==PC_EXIT_R;
    float t=exit ? 1-phase : phase;
    for (int i=0;i<3;i++)
        at[i]+=(dest[i]+sit[i]/4096.f-at[i])*t-(start[i]+(end[i]-start[i])*phase)/4096.f;
    // Vortex starts on land. From the water, lift over the gunwale
    // before transferring weight to the seat, and reverse on exit.
    if (m.boat()) at[2]+=4*t*(1-t)*1.12f;
}
void doorPoint(const Car& c,float (&at)[3]) {
    poseOffset(modelFor(c.type),c.doorSeat,c.side,pc_actor_motion(),pc_actor_phase(),at);
}

namespace {
struct Landing { float x,y,z; };
struct Approach {
    Landing points[3];
    int index,count,side;
};
Approach route;
Landing landing;
int action;
int exitTicks;
float exitSpeed;

bool clearLanding(const Car& c,Landing& out) {
    col::Hit h;
    const float a[]={c.x,c.y,c.z+.3f},b[]={out.x,out.y,c.z+.3f};
    if (col::castSegment(a,b,h) || !col::groundAt(out.x,out.y,c.z+.3f,c.z-1.6f,h) || h.nz<.65f) return false;
    out.z=h.z;
    float u=out.x,v=out.y;
    for (const auto& other:cars) if (&other!=&c) separateFrom(other,u,v,out.z);
    if (u!=out.x || v!=out.y) return false;
    for (float z:col::PED_SPHERE_Z) {
        float p[]={out.x,out.y,out.z+z},normal[3];
        uint8_t surface;
        if (col::sphereContact(p,col::PED_RADIUS,normal,surface)) return false;
    }
    return true;
}

bool clearRear(const Car& c,Landing& out) {
    const auto& m=modelFor(c.type);
    const float rear=m.wheel[2][1]-.5f*m.ide.wheel_rear-col::PED_RADIUS-.12f;
    point(c,0,rear,out.x,out.y);
    return clearLanding(c,out);
}

bool clearDoor(const Car& c,int side,Landing& out,unsigned place=0) {
    const auto& m=modelFor(c.type);
    float at[3];
    entryPoint(m,place,side,at);
    point(c,at[0],at[1],out.x,out.y);
    return clearLanding(c,out);
}

bool releaseRider(Car& car) {
    const float speed=car.knockOffSpeed;
    car.knockOffSpeed=car.riderDelay=0;
    if (!speed || !car.occupied || car.stage!=Stage::Free) return false;
    const unsigned seat=mp_playing() ? mp_game::seat() : 0;
    int side=car.roll<0 ? -1 : 1;
    if (seat) side=-side;
    Landing at{};
    if (!clearDoor(car,side,at,seat)) {
        side=-side;
        if (!clearDoor(car,side,at,seat)) at={car.x,car.y,mp_playing() ? car.z-modelFor(car.type).rideHeight : car.groundZ};
    }
    if (mp_playing()) {
        if (!seat) mp_game::drive(vx(car),vy(car),0,0);
        mp_game::leaveCar();
    }
    car.occupied=false;
    if (!seat) {
        car.coast=70;
        car.rearJump=false;
        car.rollRate=side*2.f;
    }
    pc_actor_tick(side<0 ? PC_ROLLOUT_L : PC_ROLLOUT_R,0);
    pc_walk_rollout(at.x,at.y,at.z,speed,0,44);
    pc_scm::sampleStunt(false);
    return true;
}

void begin(Stage stage,int motion) {
    if ((stage==Stage::Open || stage==Stage::Leave || stage==Stage::JumpOut) && !modelFor(current().type).bike() && !modelFor(current().type).boat()) pc_audio::event(current(),aeveh::EV_DOOR_OPEN);
    if (current().stage==Stage::Shut || current().stage==Stage::Close)
        pc_audio::event(current(),aeveh::EV_DOOR_CLOSE);
    if (stage==Stage::Free && current().occupied && current().engineOn() &&
        modelFor(current().type).ide.type!=vehdata::VEH_BMX) pc_audio::event(current(),aeveh::EV_START_ENGINE);
    current().stage=stage;
    action=motion;
    pc_actor_tick(motion,0);
}

bool leave(bool immediate,bool manual=false,bool forced=false) {
    auto& c=current();
    if (!immediate && !forced && !c.access.canPlayerExit()) return false;
    const auto& aircraft=modelFor(c.type);
    if (!immediate && c.stage==Stage::Free && (aircraft.plane() || aircraft.rotor())) {
        col::Hit floor;
        float level;
        if (!col::groundAt(c.x,c.y,c.z,c.z-6.f,floor) && (!water::levelAt(c.x,c.y,level) || c.z-level>6.f)) {
            float x,y;
            point(c,(mp_playing() && mp_game::seat()%2 ? 1.f : -1.f)*2.4f,0,x,y);
            c.occupied=false;
            pc_chute::bail(x,y,c.z-1.5f,c.heading,c.speed,c.vertical);
            return true;
        }
    }
    if (mp_playing() && modelFor(c.type).boat() && magnitude(c)<=1) {
        float x,y,level;
        for (int side:{1,-1}) {
            point(c,side*2.3f,0,x,y);
            if (water::levelAt(x,y,level)) {
                c.doorSeat=mp_game::seat();
                c.side=side;
                landing={x,y,level-1.25f};
                if (immediate) { c.occupied=false; pc_walk_resume(x,y,level); }
                else begin(Stage::Leave,side<0 ? PC_EXIT_L : PC_EXIT_R);
                return true;
            }
        }
    }
    // CVehicle::CanPedJumpOutCar uses squared horizontal speed at 50 Hz.
    // Scripted exits keep their normal stop requirement.
    const float speed2=c.speed*c.speed+c.lateral*c.lateral;
    if (manual && c.stage==Stage::Free && !c.shuffleTicks &&
        (!aircraft.specialized() || aircraft.bike()) &&
        vehicle_action::canRoll(c.speed,c.lateral,aircraft.bike(),aircraft.bike() && mp_playing() &&
            !mp_game::seat() && mp_game::occupant(selected+1,0))) {
        const int seat=mp_playing() ? mp_game::seat() : c.doorSeat;
        const int preferred=aircraft.doorSide(seat);
        const bool rear=aircraft.bike() && c.speed>0;
        for (int side:{preferred,-preferred}) {
            if (side!=preferred && seat && aircraft.bus()) break;
            if (rear) {
                if (!clearRear(c,landing)) return false;
            } else if (!clearDoor(c,side,landing,seat)) continue;
            c.side=side;
            c.doorSeat=seat;
            exitTicks=0;
            exitSpeed=sqrtf(speed2+c.vertical*c.vertical);
            c.rearJump=rear;
            begin(Stage::JumpOut,side<0 ? PC_ROLLOUT_L : PC_ROLLOUT_R);
            return true;
        }
        return false;
    }
    if (c.stage!=Stage::Free || c.shuffleTicks || (!forced && (magnitude(c)>1 || (!c.contacts && !c.supported && !(mp_playing() && mp_game::passenger())) ||
        fabsf(c.vertical)>1 || fabsf(c.pitchRate)+fabsf(c.rollRate)>1))) return false;
    if (mp_playing()) c.doorSeat=mp_game::seat();
    const int preferred=modelFor(c.type).doorSide(c.doorSeat);
    for (int side:{preferred,-preferred}) {
        if (side!=preferred && c.doorSeat && modelFor(c.type).bus()) break;
        if (!clearDoor(c,side,landing,c.doorSeat)) continue;
        c.side=side;
        c.speed=c.steer=c.rearSteer=c.lateral=c.yawRate=c.power=0;
        c.vertical=c.pitchRate=c.rollRate=0;
        c.coast=0;
        // The standing door animation would put the actor below the road
        // on an overturned car. Use the checked clear landing directly.
        if (immediate || cosf(c.roll)*cosf(c.pitch)<.65f) {
            c.occupied=false;
            pc_walk_resume(landing.x,landing.y,landing.z);
        } else begin(Stage::Leave,side<0 ? PC_EXIT_L : PC_EXIT_R);
        return true;
    }
    return false;
}

void boardStep() {
    auto& c=current();
    auto& p=player::g;
    bool left=c.side<0;
    if ((!c.occupied && c.stage!=Stage::Close && !c.access.canEnter(true)) ||
        !c.health || (c.entryTimeout>=0 && c.entryTimeout--==0)) {
        cancelBoard();
        return;
    }
    if (c.stage==Stage::JumpOut) {
        // CTaskSimpleCarJumpOut::ProcessPed and CVehicle::ProcessOpenDoor.
        const auto& model=modelFor(c.type);
        const bool saddle=model.bike() || model.ide.type==2;
        if (!c.doorSeat && !c.playback && !col::nearPending()) {
            if (model.bike()) specialStep(c,0);
            else drive(0);
        }
        if (mp_playing()) mp_game::drive(vx(c),vy(c),0,0);
        pc_actor_tick(action,Step);
        const float elapsed=++exitTicks*Step;
        const float release=vehicle_action::releaseTime(saddle);
        if (!saddle) c.entryDoor()=fmaxf(c.entryDoor(),fminf(1,(elapsed-.01f)/.09f));
        // Recheck the door at the moving vehicle, not at the input position.
        if (!(c.rearJump ? clearRear(c,landing) : clearDoor(c,c.side,landing,c.doorSeat))) {
            cancelBoard();
            return;
        }
        float at[3],sx,sy;
        seatPoint(model,c.doorSeat,at);
        point(c,at[0],at[1],sx,sy);
        const float t=c.rearJump ? vehicle_action::smooth(elapsed,0,release) : fminf(1,elapsed/release);
        p.x=sx+(landing.x-sx)*t;
        p.y=sy+(landing.y-sy)*t;
        p.z=landing.z;
        // Clear the saddle and rear tyre, then meet the rollout on the ground.
        if (c.rearJump) p.z+=4*t*(1-t)*(.32f+model.rideHeight*.5f);
        p.heading=c.heading;
        if (exitTicks<vehicle_action::releaseTicks(saddle)) return;
        c.stage=vehicle_action::finish(c.stage,false,saddle,false).next;
        c.occupied=false;
        if (!c.doorSeat) c.coast=70;
        if (!saddle) c.entryDoor()=1;
        if (mp_playing()) mp_game::leaveCar();
        pc_walk_rollout(p.x,p.y,p.z,exitSpeed,exitTicks,saddle ? 44 : 27);
        return;
    }
    if (c.stage==Stage::Approach) {
        auto& target=route.points[route.index];
        float dx=target.x-p.x,dy=target.y-p.y;
        float d=hypotf(dx,dy);
        if (d>.04f) {
            p.heading=atan2f(-dx,dy);
            p.speed=2.4f;
            p.x+=dx*.04f/d; p.y+=dy*.04f/d;
            p.z+=(target.z-p.z)*.04f/d;
            pc_actor_tick(PC_WALK,Step);
            return;
        }
        p.x=target.x; p.y=target.y; p.z=target.z;
        if (++route.index<route.count) return;
        p.speed=0; p.heading=c.heading;
        const auto& m=modelFor(c.type);
        const auto next=vehicle_action::finish(c.stage,false,m.specialized() && !m.rotor(),false).next;
        if (next==Stage::Enter) begin(next,left ? PC_ENTER_L : PC_ENTER_R);
        else begin(next,left ? PC_OPEN_L : PC_OPEN_R);
        return;
    }
    pc_actor_tick(action,Step);
    float t=pc_actor_phase();
    const auto& model=modelFor(c.type);
    const bool direct=model.specialized() && !model.rotor();
    if (!model.bike() && !model.boat()) c.entryDoor()=vehicle_action::hinge(c.stage,t,c.entryDoor());
    if (model.plane() && c.stage==Stage::Enter) c.entryDoor()=vehicle_action::smooth(t,0,.22f)-vehicle_action::smooth(t,.76f,1);
    if (t<1) return;
    const bool claimed=!c.doorSeat && (mp_playing() ? c.remoteDriver :
        c.traffic || pc_ped::occupant(selected+1,-1));
    const auto transition=vehicle_action::finish(c.stage,claimed,direct,!left && !c.doorSeat);
    if (transition.seat==vehicle_action::Seat::Reject) { cancelBoard(); return; }
    switch (transition.next) {
    case Stage::Pull:
        if (mp_playing() && !c.doorSeat && c.remoteDriver) {
            if (!left || magnitude(c)>1.5f) cancelBoard();
            else begin(Stage::Pull,PC_PULL);
            return;
        }
        if (!mp_playing()) {
            // Recheck the seat after opening. A mission may have changed
            // the driver's protection during the approach.
            if (!pc_ped::pullDriver(selected,landing.x,landing.y,landing.z,c.heading)) {
                cancelBoard();
                return;
            }
            c.traffic=false;
            pc_street::report(pc_street::Crime::Theft,-1-selected);
            for (int seat=0;seat<model.passengers();seat++) {
                int actor=pc_ped::occupant(selected+1,seat);
                const auto* passenger=actor ? pc_ped::lookup(actor) : nullptr;
                if (passenger && !(passenger->rules&(scm::EntityRules::StayWhenJacked|scm::EntityRules::NeverLeave)))
                    pc_ped::leaveSeat(actor);
            }
        }
        begin(Stage::Pull,PC_PULL);
        return;
    case Stage::Enter:
        begin(Stage::Enter,left ? PC_ENTER_L : PC_ENTER_R);
        return;
    case Stage::Shut:
        begin(Stage::Shut,left ? PC_SHUT_L : PC_SHUT_R);
        return;
    case Stage::Shuffle:
        begin(Stage::Shuffle,PC_SHUFFLE);
        return;
    default: break;
    }
    if (transition.seat==vehicle_action::Seat::Take) {
        if (direct) c.entryDoor()=0;
        if (mp_playing() && !mp_game::finishBoard()) {
            c.stage=Stage::Free;
            pc_walk_resume(landing.x,landing.y,landing.z);
            return;
        }
        c.entryTimeout=-1;
        c.occupied=true;
        if (model.boat()) pc_walk_resume(c.x,c.y,c.z);
        begin(Stage::Free,PC_SEATED);
        return;
    }
    if (transition.seat==vehicle_action::Seat::Release) {
        if (mp_playing()) mp_game::leaveCar();
        c.occupied=false;
        p.x=landing.x; p.y=landing.y; p.z=landing.z;
        if (transition.next==Stage::Close) { begin(Stage::Close,left ? PC_CLOSE_L : PC_CLOSE_R); return; }
        c.entryDoor()=0;
    }
    c.stage=Stage::Free;
    pc_walk_resume(landing.x,landing.y,landing.z);
}
}

bool exitCar() { return leave(true); }
// CTaskSimpleCarJumpOut. Scripted ejection does not require the manual
// jump speed threshold. The recording retains control until door release.
bool scriptBailout() {
    auto& c=current();
    const auto& model=modelFor(c.type);
    if (!c.occupied || c.stage!=Stage::Free || magnitude(c)<3 || (model.specialized() && !model.bike())) return false;
    int side=model.doorSide(c.doorSeat);
    if (!clearDoor(c,side,landing,c.doorSeat)) {
        side=-side;
        if (!clearDoor(c,side,landing,c.doorSeat)) return false;
    }
    c.side=side;
    exitTicks=0;
    exitSpeed=magnitude(c);
    c.rearJump=false;
    begin(Stage::JumpOut,side<0 ? PC_ROLLOUT_L : PC_ROLLOUT_R);
    return true;
}
bool dragDriver(float x,float y,float z) {
    auto& c=current();
    const auto& model=modelFor(c.type);
    Landing out{};
    if (!c.occupied || c.stage!=Stage::Free || c.hornHeld || !c.health || magnitude(c)>1.5f ||
        model.specialized() || model.bus() || !c.access.canEnter(true) ||
        (pc_scm::rules().player.flags&(scm::EntityRules::StayWhenJacked|scm::EntityRules::NoDrag|scm::EntityRules::NeverLeave)) ||
        !clearDoor(c,-1,out) || hypotf(x-out.x,y-out.y)>1.25f || fabsf(z-out.z-.9f)>1.2f) return false;
    // Leave space for the person pulling the driver out where possible.
    Landing back=out;
    back.x+=.85f*sinf(c.heading);
    back.y-=.85f*cosf(c.heading);
    if (clearLanding(c,back)) out=back;
    mp_game::leaveCar();
    c.occupied=false;
    pc_walk_resume(out.x,out.y,out.z);
    player::g.heading=c.heading;
    pc_walk_jacked();
    return true;
}
}

extern "C" int pc_vehicle_step(pc_world_view* view) {
    using namespace pc_car;
    if (!pc_audio::loadStep()) return 0;
    if (!pc_weapons::loadStep(view->world)) return 0;
    if (!loadScriptVehicles(view->world)) return 0;
    int result=load(view->world);
    if (!result) return 0;
    auto& p=player::g;
    float x=p.x,y=p.y+4.5f;
    col::Hit ground;
    if (result<0 || !col::groundAt(x,y,p.z+2,p.z-3,ground) ||
        !startScript(*view,x,y,ground.z+modelFor(0).rideHeight) || !settle(current()) || blocked(current())) {
        fprintf(stderr,"Greenwood unavailable, continuing on foot.\n");
        pc_vehicle_close(view);
        return -1;
    }
    view->draw_vehicle=draw;
    return 1;
}

extern "C" void pc_vehicle_close(pc_world_view* view) {
    using namespace pc_car;
    pc_weapons::close();
    pc_audio::close();
    tyres::close();
    view->draw_vehicle=nullptr;
    stopScript();
    unload();
    for (auto& c:cars) c={};
    selected=0;
    accumulator=orbit=0;
}

// CTaskSimpleFight contact / CAutomobile::VehicleDamage. A fist can
// dent the body but never tears off parts or bursts tyres like a crash.
bool pc_fight::strikeCar(int attacker,float x,float y,float z,float heading,float reach,int damage) {
    using namespace pc_car;
    const float ray[]={-sinf(heading),cosf(heading),0};
    float best=fminf(1.18f,reach);
    int slot=-1;
    for (float drop : {0.f,.24f}) {
        float from[]={x,y,z-drop},to[]={x+ray[0]*best,y+ray[1]*best,z-drop};
        col::Hit wall;
        float limit=col::castSegment(from,to,wall) ? best*wall.t : best;
        for (int i=0;i<Capacity;i++) {
            const auto& c=cars[i];
            if (!c.exists || c.noCollision || !c.health || modelFor(c.type).specialized()) continue;
            if (traceBody(c,from,ray,limit) && limit<best) { best=limit; slot=i; }
        }
    }
    if (slot<0) return false;
    auto& c=cars[slot];
    const bool local=attacker==1;
    if (mp_playing()) {
        const auto& g=mp_game::radarSession();
        if (g.protectedVehicle(g.cars[slot].id,local ? g.id : unsigned(attacker-1001))) return true;
    }
    pc_audio::event(c,aeveh::EV_BODY_HIT);
    if (!pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Melee,local)) return true;
    int loss=damage>1 ? damage/2 : 1;
    if (mp_playing()) {
        if (c.health>1) mp_game::heavyCar(slot,loss>=c.health ? c.health-1 : loss,attacker);
    } else c.health=c.health>loss ? c.health-loss : 1;
    c.playerDamage=local;
    auto& log=pc_scm::runtime().damage;
    log.record(scm::Parent::Car,slot+1,scm::Parent::Char,attacker);
    log.setCause(scm::Parent::Car,slot+1,0);
    if (c.rules&scm::EntityRules::HideDamage) return true;
    const auto& m=modelFor(c.type);
    float dx=x+best*ray[0]-c.x,dy=y+best*ray[1]-c.y;
    float lateral=dx*cosf(c.heading)+dy*sinf(c.heading);
    float along=dy*cosf(c.heading)-dx*sinf(c.heading);
    unsigned part;
    if (along>m.wheel[0][1]) part=Front;
    else if (along<m.wheel[2][1]) part=Rear;
    else {
        if (!c.access.canDamageDoors()) return true;
        bool rear=m.hasRearSeat && along<(m.seat[1]+m.rearSeat[1])*.5f;
        part=Doors[(rear ? 4 : 2)+(lateral>0)];
    }
    if (!(c.missing&part)) {
        auto& dent=c.dent(part);
        if (dent<6) ++dent;
        if (dent>=3) c.damaged|=part;
    }
    return true;
}

// A driver must be pulled out on the left. If the player approached on
// the other side, try a clear walk around one end of the stopped car.
static bool approach(const pc_car::Car& c,int side,pc_car::Approach& path,int place=0) {
    using namespace pc_car;
    const auto& p=player::g;
    path={};
    const int handle=int(&c-cars)+1;
    const bool occupied=!place && (mp_playing() ? c.remoteDriver : c.traffic || pc_ped::occupant(handle,-1));
    if (occupied && (modelFor(c.type).specialized() || (!mp_playing() && !pc_ped::canTakeDriverSeat(handle)))) return false;
    path.side=place ? modelFor(c.type).doorSide(place) : occupied ? -1 : side;
    bool around=side!=path.side;
    path.count=around ? 3 : 1;
    if (!clearDoor(c,path.side,path.points[path.count-1],place)) return false;
    for (int end:{-1,1}) {
        Landing prev={p.x,p.y,p.z};
        bool clear=true;
        for (int i=0;i<path.count;i++) {
            auto& next=path.points[i];
            col::Hit hit;
            if (i<path.count-1) {
                point(c,(i ? -side : side)*1.65f,end*fmaxf(3.35f,modelFor(c.type).wheelbase*.5f+2.5f),next.x,next.y);
                if (!col::groundAt(next.x,next.y,c.z+.3f,c.z-1.6f,hit) || hit.nz<.65f) {
                    clear=false;
                    break;
                }
                next.z=hit.z;
            }
            float a[]={prev.x,prev.y,prev.z+1},b[]={next.x,next.y,next.z+1};
            if (col::castSegment(a,b,hit)) { clear=false; break; }
            prev=next;
        }
        if (clear) return true;
        if (!around) break;
    }
    return false;
}

void pc_car::cancelBoard() {
    auto& c=current();
    c.shuffleTicks=0;
    c.entryTimeout=-1;
    if (c.stage==Stage::Free) return;
    c.entryDoor()=0;
    if (mp_playing()) mp_game::cancelBoard();
    if (c.occupied) begin(Stage::Free,PC_SEATED);
    else {
        c.stage=Stage::Free;
        player::g.speed=0;
        pc_actor_tick(PC_IDLE,0);
    }
}
void pc_car::scriptLeave(bool forced) {
    if (current().occupied && current().stage==Stage::Free) {
        current().shuffleTicks=0;
        if (!leave(false,forced,forced) && forced) {
            // No safe door. Honour the removal even when both exits are blocked.
            auto& c=current();
            c.occupied=false;
            pc_walk_resume(c.x,c.y,c.z+modelFor(c.type).roofZ+.1f);
        }
        if (!current().occupied && mp_playing()) mp_game::leaveCar();
    }
}
bool pc_car::scriptBoard(int car,int place,int timeout,bool warp) {
    if (car<1 || car>Capacity || place<0) return false;
    auto& c=cars[car-1];
    if (!c.exists || !c.health || (!mp_playing() && place>modelFor(c.type).passengers())) return false;
    auto& p=player::g;
    if (warp) {
        if (mp_playing() && !mp_game::warpSeat(car-1,place)) return false;
        cancelBoard();
        current().occupied=false;
        selected=car-1;
        c.occupied=true;
        c.doorSeat=place;
        p.x=c.x; p.y=c.y; p.z=c.z; p.heading=c.heading; p.speed=0;
        begin(Stage::Free,PC_SEATED);
        return true;
    }
    if (current().occupied || timeout==0 || magnitude(c)>1.5f) return false;
    const int side=(p.x-c.x)*cosf(c.heading)+(p.y-c.y)*sinf(c.heading)<0 ? -1 : 1;
    Approach path{};
    if (!approach(c,side,path,place)) return false;
    cancelBoard();
    if (mp_playing() && !mp_game::startBoard(car-1,place)) return false;
    selected=car-1;
    orbit=accumulator=0;
    route=path;
    landing=route.points[route.count-1];
    c.side=route.side;
    c.doorSeat=place;
    c.entryTimeout=timeout<0 ? -1 : int((int64_t(timeout)*60+999)/1000);
    c.stage=Stage::Approach;
    return true;
}

static int nearDoor(pc_car::Approach& chosen,int* passengerSeat=nullptr) {
    using namespace pc_car;
    const auto& p=player::g;
    if (current().occupied || current().stage!=Stage::Free) return -1;
    int nearest=-1;
    // CLocalPlayer::ProcessPassengerEntry measures from the vehicle centre.
    float best=passengerSeat ? 8.f : 2.2f;
    for (int i=0;i<Capacity;i++) {
        const auto& car=cars[i];
        if (car.ignoreEntry || (car.exists && modelFor(car.type).train()) || !car.inArea(world::area()) || !car.exists || !car.health || !car.access.canEnter(true) || magnitude(car)>1.5f || fabsf(p.z-car.z)>1.6f) continue;
        if (!mp_playing() && !pc_ped::canTakeDriverSeat(i+1)) continue;
        float lateral=(p.x-car.x)*cosf(car.heading)+(p.y-car.y)*sinf(car.heading);
        int side=lateral<0 ? -1 : 1;
        float x,y;
        const auto& m=modelFor(car.type);
        if (m.bus()) {
            float door[3];
            entryPoint(m,side>0 ? 1 : 0,side,door);
            point(car,door[0],door[1],x,y);
        } else point(car,side*1.3f,.15f,x,y);
        float d=hypotf(p.x-x,p.y-y);
        int place=0;
        if (passengerSeat) {
            d=hypotf(hypotf(p.x-car.x,p.y-car.y),p.z+.9f-car.z);
            if (d>=best) continue;
            place=mp_game::freeSeat(i,true);
            if (place<1) continue;
        }
        if (mp_playing() && m.boat() && d<=best) {
            float pos[3],level;
            entryPoint(m,place,side,pos);
            Landing edge{};
            point(car,pos[0],pos[1],edge.x,edge.y);
            if (!water::levelAt(edge.x,edge.y,level)) continue;
            edge.z=level-1.25f;
            chosen={}; chosen.side=side; chosen.count=1; chosen.points[0]=edge;
            if (passengerSeat) *passengerSeat=place;
            nearest=i; best=d;
            continue;
        }
        if (player::isSwimming()) continue;
        Approach candidate;
        if (d>best) continue;
        // A narrow alley can leave the nearer mounting point inside a wall.
        // Test the other side with the same clearance and path checks.
        if (approach(car,side,candidate,place) ||
            (m.bike() && !mp_playing() && !passengerSeat && approach(car,-side,candidate,place))) {
            if (passengerSeat) *passengerSeat=place;
            nearest=i; best=d; chosen=candidate;
        }
    }
    return nearest;
}

extern "C" int pc_vehicle_near() { pc_car::Approach path; return nearDoor(path)>=0; }
extern "C" int pc_vehicle_busy() { return pc_car::current().stage!=pc_car::Stage::Free; }

extern "C" void pc_play_move(pc_world_view* view,const pc_actions* input,uint32_t held,float turn,float look,float dt) {
    if (mp_spectating() || mp_pending_ground()) return;
    if (checkpoints::step(unsigned(fminf(.1f,fmaxf(0,dt))*1000+.5f))) return;
    if (mp_dead()) {
        if (input->jump && !mp_typing() && !mp_modal()) mp_choose_class();
        return;
    }
    pc_actions filtered{};
    // SWITCH_WORLD_PROCESSING suspends actors, not the script that resumes them.
    if (!mp_playing() && !mp_connecting() && (!pc_scm::rules().processWorld || pc_scm::runtime().tripBusy())) {
        pc_car::updateScript(unsigned(fminf(.1f,fmaxf(0,dt))*1000+.5f));
        return;
    }
    const bool playingCut=pc_scm::cutsceneInput(held&(SA_INPUT_PAUSE|SA_INPUT_JUMP|SA_INPUT_PRIMARY));
    // Keep the hidden spawn out of free movement while MAIN loads the
    // first camera. Falling onto streamed ground would emit a landing.
    if (playingCut || pc_scm::startingStory()) {
        pc_car::updateScript(unsigned(fminf(.1f,fmaxf(0,dt))*1000+.5f));
        pc_audio::update(*view,0);
        return;
    }
    if (mp_playing() ? !mp_game::controllable() : pc_scm::runtime().activePanel()!=nullptr) {
        turn=look=0;
        input=&filtered;
        held=0;
    } else if (mp_playing() && mp_game::specialAction()!=2 && mp_game::handleProp(input->attack,input->interact)) {
        filtered=*input;
        filtered.attack=filtered.aim=filtered.interact=0;
        // 0812: the standing BAR clip owns the whole body for one sip.
        // Keep camera movement, gravity and collision response active.
        if (mp_game::drinking()) {
            filtered.world_x=filtered.world_y=0;
            filtered.jump=filtered.sprint=0;
        }
        input=&filtered;
    } else if (mp_playing() &&
        (mp_game::specialAction()==24 || mp_game::specialAction()==25)) {
        filtered=*input;
        filtered.sprint=filtered.jump=filtered.attack=filtered.aim=0;
        input=&filtered;
    }
    if (player::isClimbing() || (player::isSwimming() && !mp_playing())) {
        filtered=*input;
        filtered.interact=filtered.aim=filtered.duck=0;
        input=&filtered;
    }
    if (!mp_playing() && pc_scm::rules().playerCombat.jetpack && !pc_jetpack::active())
        pc_jetpack::controls(0,true);
    if (pc_jetpack::active()) {
        const bool control=mp_playing() ? mp_game::controllable() && !mp_typing() && !mp_modal() : pc_scm::controlEnabled();
        const bool standing=!player::inAir() && !player::isSwimming() && player::g.speed<.1f;
        pc_jetpack::controls(control ? held : 0,control && standing && input->interact);
        filtered=control ? *input : pc_actions{};
        filtered.interact=filtered.jump=filtered.duck=filtered.sprint=0;
        if (!pc_jetpack::canShoot(player::g.weaponType)) filtered.attack=filtered.aim=0;
        input=&filtered;
    }
    pc_weapons::beginFrame(*input,dt);
    using namespace pc_car;
    dt=fminf(.1f,fmaxf(0,dt));
    if (pc_scm::jumpActive()) dt*=.3f;
    lightClock(view->clock.hour,view->clock.minute,dt);
    streamTuning(view->world);
    if (!current().occupied || current().stage!=Stage::Free || current().doorSeat)
        pc_scm::sampleStunt(false);
    if (mp_playing()) {
        if (current().stage==Stage::Free && !current().knockOffSpeed && input->interact && !mp_typing() && !player::isDown() && !player::inAir() && !player::isClimbing()) {
            if (current().occupied) {
                if (input->aim) mp_game::switchSeat();
                else if (leave(false,true)) {
                    if (!current().occupied) mp_game::leaveCar();
                    view->yaw=-current().heading;
                    view->pitch=.18f;
                }
            } else {
                int seat=-1;
                int slot=nearDoor(route,input->aim ? &seat : nullptr);
                if (slot>=0 && !input->aim) seat=mp_game::freeSeat(slot,false);
                if (seat>=0) {
                    auto& target=cars[slot];
                    const bool reachable=target.upZ()>.65f || modelFor(target.type).bike();
                    if (reachable && mp_game::startBoard(slot,seat)) {
                        if (!seat && modelFor(target.type).bike()) target.roll=target.rollRate=0;
                        selected=slot;
                        orbit=accumulator=0;
                        view->pitch=.23f;
                        target.doorSeat=seat;
                        landing=route.points[route.count-1];
                        target.side=route.side;
                        if (modelFor(target.type).boat()) {
                            player::g.heading=target.heading;
                            begin(Stage::Enter,target.side<0 ? PC_ENTER_L : PC_ENTER_R);
                        } else target.stage=Stage::Approach;
                    }
                }
            }
        }
        auto& c=current();
        if (c.stage!=Stage::Free) {
            const bool jumping=c.stage==Stage::JumpOut;
            col::update(c.x,c.y,c.z);
            accumulator+=dt;
            while (accumulator>=Step && c.stage!=Stage::Free) {
                accumulator-=Step;
                boardStep();
            }
            if (c.stage!=Stage::Free) {
                pc_walk_camera(view,turn,look,dt);
                if (modelFor(c.type).boat()) {
                    const float angle=c.heading+c.side*1.05f;
                    view->x=c.x+5.5f*sinf(angle);
                    view->y=c.y-5.5f*cosf(angle);
                    view->z=c.z+2.3f;
                    view->yaw=-angle;
                    view->pitch=.31f;
                }
                if (c.stage!=Stage::Approach && c.stage!=Stage::JumpOut) view->draw_actor=nullptr;
                return;
            }
            // Only the remainder of the release frame belongs to the walker.
            if (jumping && !c.occupied) dt=accumulator;
            accumulator=0;
        }
        if (!c.occupied) { pc_walk_move(view,input,turn,look,dt); return; }
        col::update(c.x,c.y,c.z);
        bool passenger=mp_game::passenger();
        const bool blockSteering=passenger || mp_typing() || c.knockOffSpeed ||
            (mp_playing() && !mp_game::controllable());
        float steeringX=input->steering_x;
        if (passenger || mp_typing() || c.knockOffSpeed) { held=0; steeringX=0; }
        if (c.riderDelay>0) c.riderDelay-=dt;
        if (c.knockOffSpeed && c.riderDelay<=0 && releaseRider(c)) {
            accumulator=0;
            pc_walk_camera(view,turn,look,dt);
            return;
        }
        int steps=0;
        accumulator+=dt;
        while (accumulator>=Step) {
            ++steps;
            steeringX=mp_game::steeringInput(input->steering_x,blockSteering || c.knockOffSpeed);
            if (!passenger && !col::nearPending()) {
                if (c.scriptMotion && mp_game::driveTrain(!!(held&SA_INPUT_UP)-!!(held&SA_INPUT_DOWN),held&SA_INPUT_JUMP)) {
                    // The rail controller owns the entire consist.
                } else if (modelFor(c.type).specialized()) specialStep(c,held,-steeringX);
                else drive(held,-steeringX);
                // RPC 154 can overtake unreliable driver sync. Keep sending
                // the damaged bike at the normal rate for a short handoff.
                if (c.knockOffSpeed && c.riderDelay<=0 && mp_game::occupant(selected+1,0)) {
                    const unsigned interval=mp_game::radarSession().sendInterval(true);
                    c.riderDelay=fminf(.25f,fmaxf(.15f,3.f*(interval*.001f+Step)));
                    held=0;
                    steeringX=0;
                }
                if (c.knockOffSpeed && c.riderDelay<=0 && releaseRider(c)) {
                    accumulator=0;
                    pc_walk_camera(view,turn,look,dt);
                    return;
                }
                float x=vx(c),y=vy(c);
                if (mp_game::enforceBounds(c.x,c.y,c.z,x,y,c.vertical)) {
                    c.speed=y*cosf(c.heading)-x*sinf(c.heading);
                    c.lateral=x*cosf(c.heading)+y*sinf(c.heading);
                }
                mp_game::stuntStep();
            }
            accumulator-=Step;
        }
        auto& p=player::g;
        p.x=c.x; p.y=c.y; p.z=c.z; p.heading=c.heading; p.speed=magnitude(c);
        pc_actor_tick(PC_SEATED,dt);
        camera(*view,turn,look,dt,input->aim && !input->interact);
        pc_weapons::vehicleTick(*view,*input,steps);
        int axis=lroundf(128*steeringX);
        int keys=(c.boosting && !passenger ? 4 : 0)|(held&SA_INPUT_HORN ? 2 : 0)|(held&SA_INPUT_UP ? 8 : 0)|(held&SA_INPUT_DOWN ? 32 : 0)|(held&SA_INPUT_JUMP ? 128 : 0);
        mp_game::drive(vx(c),vy(c),axis,keys);
        return;
    }
    if (player::g.health<=0 || wasted()) {
        pc_actor_tick(current().occupied ? PC_SEATED : PC_DOWN,dt);
        if (!current().occupied) pc_walk_camera(view,0,0,dt);
        const unsigned ms=unsigned(dt*1000+.5f);
        if (view->draw_vehicle) updateScript(ms);
        else advanceDeath(*view,ms);
        pc_audio::update(*view,0);
        return;
    }
    if (pc_police::detained) {
        updateScript(unsigned(dt*1000+.5f));
        pc_audio::update(*view,0);
        return;
    }
    pc_police::stream(view->world);
    if (view->draw_vehicle) streamTraffic(view->world,view->low_end);
    pc_ped::streamScripts(view->world);
    mp_game::stepScripts(dt);
    pc_actions allowed=*input;
    const bool controlsBlocked=!pc_scm::controlEnabled() || pc_scm::rules().playerFrozen;
    if (controlsBlocked) {
        allowed={};
        held=0;
        turn=look=0;
    } else {
        const auto& controls=pc_scm::rules().controls;
        if (!controls.enterExit) allowed.interact=0;
        if (!controls.jump) allowed.jump=0;
        if (!controls.sprint) allowed.sprint=0;
        if (!controls.fire) allowed.attack=0;
    }
    if (!mp_playing() && !mp_connecting() && scriptWalk(allowed,dt)) { held=0; allowed.steering_x=0; }
    if (pc_scm::remoteCar()) {
        allowed.interact=allowed.attack=allowed.aim=0;
        if ((held&SA_INPUT_JUMP) && pc_scm::rules().controls.rcDetonate) {
            current().playerDamage=true;
            explode(current());
            updateScript(unsigned(dt*1000+.5f));
            return;
        }
    }
    input=&allowed;
    current().hornHeld=current().occupied && !current().doorSeat && (held&SA_INPUT_HORN);
    if (input->interact && !player::isDown() && !player::inAir() && !player::isClimbing() && current().stage==Stage::Free) {
        if (current().occupied) {
            if (leave(false,true)) { view->yaw=-current().heading; view->pitch=.18f; }
        } else if (int i=nearDoor(route); i>=0 && (cars[i].upZ()>.65f || modelFor(cars[i].type).bike()) && settle(cars[i])) {
            selected=i;
            landing=route.points[route.count-1];
            current().side=route.side;
            current().doorSeat=0;
            auto& target=current();
            target.speed=target.steer=target.lateral=target.yawRate=target.power=0;
            target.coast=0;
            target.balanceZ=target.balanceTicks=0;
            target.engineRatio=target.rawSteer=target.rearSteer=0;
            target.gear=1;
            target.sliding=target.spinning=target.locked=0;
            for (float& angle:target.wheelSpin) angle=target.spin;
            current().stage=Stage::Approach;
            orbit=accumulator=0;
            view->pitch=.23f;
        }
    }
    auto& car=current();
    if (car.occupied || car.stage!=Stage::Free) {
        auto& p=player::g;
        col::update(p.x,p.y,p.z);
    }
    int steps=0;
    float walkDt=dt;
    if (view->draw_vehicle || view->draw_peds) {
        accumulator+=dt;
        while (accumulator>=Step) {
            ++steps;
            // CPlayerPed::ProcessControl restores sprint energy in non-BMX vehicles.
            if (car.occupied && modelFor(car.type).ide.type!=10)
                player::sprintEnergy.tick(false,false,false);
            if (car.stage!=Stage::Free) {
                const bool jumping=car.stage==Stage::JumpOut;
                boardStep();
                if (jumping && !car.occupied) walkDt=accumulator-Step;
            } else if (car.occupied && car.shuffleTicks) {
                if (!--car.shuffleTicks) ++car.doorSeat;
            }
            else if (car.occupied && car.doorSeat) {
                if (!car.traffic && car.coast) coastStep(car);
            }
            else if (car.occupied && (car.held() || car.order.driver==1)) { /* SCM owns motion. */ }
            else if (car.occupied && car.noCollision) freeMotion(car);
            else if (car.occupied && !col::nearPending()) {
                const float axis=mp_game::steeringInput(allowed.steering_x,controlsBlocked);
                if (modelFor(car.type).specialized()) specialStep(car,held,-axis);
                else drive(held,-axis);
                pc_scm::sampleStunt(true);
            }
            if (view->draw_vehicle) {
                trafficStep(view->low_end);
                forcedTrafficTrails();
                tyres::tick(view->low_end);
            }
            if (car.knockOffSpeed && releaseRider(car)) walkDt=accumulator-Step;
            if (view->draw_peds) pc_ped::tick(view->low_end);
            accumulator-=Step;
        }
    }
    if (car.stage!=Stage::Free) {
        pc_walk_camera(view,turn,look,dt);
        if (car.stage!=Stage::Approach && car.stage!=Stage::JumpOut) view->draw_actor=nullptr;
    } else if (car.occupied) {
        auto& p=player::g;
        p.x=car.x; p.y=car.y; p.z=car.z; p.heading=car.heading; p.speed=magnitude(car);
        pc_actor_tick(car.shuffleTicks ? PC_SHUFFLE : PC_SEATED,dt);
        camera(*view,turn,look,dt,input->aim);
        pc_weapons::vehicleTick(*view,*input,steps);
    } else pc_walk_move(view,input,turn,look,walkDt);
    if (view->draw_vehicle) updateScript(unsigned(dt*1000+.5f));
    pc_audio::update(*view,held);
}

// CEventVehicleHitAndRun. Sweep the player's collision spheres against a
// standing capsule before AI movement, including stationary gun tasks.
void pc_street::vehicleContacts() {
    using namespace pc_car;
    auto& c=current();
    if (!c.exists || !c.occupied || c.doorSeat || c.noCollision || c.stage!=Stage::Free) return;
    Vec velocity{vx(c),vy(c),c.vertical};
    float speed=velocity.length();
    if (speed<3) return;
    const auto& body=modelFor(c.type).body;
    Frame frame(c);
    Vec travel=velocity*(1.f/60);
    const float len2=travel.dot(travel);
    for (int h=2;h<pc_police::Officer+pc_police::Capacity;h++) {
        auto* a=pc_ped::scriptActor(h);
        if (!a || !a->health || a->car || a->motion==pc_ped::Hurt || a->motion==pc_ped::Pulled ||
            fabsf(a->x-c.x)>10 || fabsf(a->y-c.y)>10 || fabsf(a->z-c.z)>5 ||
            (a->rules & (scm::EntityRules::Invulnerable|scm::EntityRules::Collision)) ||
            pc_scm::mountedCar(h)==selected+1) continue;
        Vec pos{a->x,a->y,a->z};
        if ((pos-origin(c)).dot(velocity)<-speed) continue;
        for (unsigned j=0;j<body.count;j++) {
            auto& b=body.spheres[j];
            Vec d=origin(c)+frame.rotate(b.x,b.y,b.z)-pos;
            d=d-travel*fmaxf(0,fminf(1,d.dot(travel)/len2));
            d.z-=fmaxf(.32f,fminf(a->duck ? .8f : 1.42f,d.z));
            float r=b.r+col::PED_RADIUS;
            if (d.dot(d)>r*r) continue;
            int damage=int(fminf(200,(speed-2)*9.f));
            pc_ped::scriptHit(h,damage,false,speed>=12 ? scm::RunOver : scm::Rammed);
            pc_audio::event(c,aeveh::EV_PED_HIT,speed);
            c.speed*=.96f;
            break;
        }
    }
}
