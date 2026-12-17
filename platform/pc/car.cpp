#include "platform/pc/police.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/car.h"
#include "platform/pc/tyre_effects.h"
#include "platform/pc/audio.h"
#include "engine/input_bits.h"
#include "game/player.h"
#include "platform/pc/scm.h"
#include "game/scm_rules.h"
#include "game/collision.h"
#include "game/road_props.h"
#include "game/waterlevel.h"
#include "game/skidmarks.h"
#include "game/weather.h"
#include <math.h>
#include <initializer_list>
#include <stdio.h>

namespace pc_car {
Car cars[Capacity]{};
int selected;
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
    for (int i=0;i<4;i++) {
        float x,y,level;
        point(c,model.wheel[i][0],model.wheel[i][1],x,y);
        col::Hit h;
        if (!col::groundAt(x,y,c.z+.25f,c.z-2,h) || h.nz<.68f ||
            (water::levelAt(x,y,level) && h.z<level-.45f)) return false;
        heights[i]=h.z;
        c.surface[i]=h.surface;
    }
    float z=(heights[0]+heights[1]+heights[2]+heights[3])*.25f+model.rideHeight;
    if (fabsf(z-c.z)>.48f) return false;
    c.vertical=c.pitchRate=c.rollRate=0;
    c.contacts=15;
    c.groundZ=z-model.rideHeight;
    c.supported=false;
    const auto& spring=model.handling.suspension;
    for (float& t:c.travel) t=spring[4]+(spring[3]-spring[4])*.25/spring[0];
    c.pitch=atan2f(heights[0]+heights[1]-heights[2]-heights[3],2*model.wheelbase);
    c.roll=atan2f(heights[0]+heights[2]-heights[1]-heights[3],3.64f);
    c.z=z;
    return true;
}

namespace {
struct Vec {
    float x,y,z;
    Vec operator+(Vec v) const { return {x+v.x,y+v.y,z+v.z}; }
    Vec operator-(Vec v) const { return {x-v.x,y-v.y,z-v.z}; }
    Vec operator*(float k) const { return {x*k,y*k,z*k}; }
    float dot(Vec v) const { return x*v.x+y*v.y+z*v.z; }
    Vec cross(Vec v) const { return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x}; }
    float length() const { return sqrtf(dot(*this)); }
};

// Match the renderer's heading, pitch, roll order in SA world coordinates.
struct Frame {
    Vec right,forward,up,centre;
    explicit Frame(const Car& c) {
        float s=sinf(c.heading),co=cosf(c.heading),p=sinf(c.pitch),q=cosf(c.pitch);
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
Vec velocityAt(const Car& c,Vec arm) {
    float s=sinf(c.heading),co=cosf(c.heading);
    Vec angular{co*c.pitchRate-s*c.rollRate,s*c.pitchRate+co*c.rollRate,c.yawRate};
    return Vec{vx(c),vy(c),c.vertical}+angular.cross(arm);
}
float inverseMass(const Car& c,Vec arm,Vec normal) {
    const auto& h=modelFor(c.type).handling;
    Vec lever=arm.cross(normal);
    return 1/h.mass+lever.dot(lever)/h.turn_mass;
}
void applyImpulse(Car& c,Vec arm,Vec impulse) {
    const auto& h=modelFor(c.type).handling;
    Vec dv=impulse*(1/h.mass),turn=arm.cross(impulse)*(1/h.turn_mass);
    const float s=sinf(c.heading),co=cosf(c.heading);
    c.speed+=dv.y*co-dv.x*s;
    c.lateral+=dv.x*co+dv.y*s;
    c.vertical+=dv.z;
    c.yawRate+=turn.z;
    c.pitchRate+=turn.x*co+turn.y*s;
    c.rollRate+=turn.y*co-turn.x*s;
}

struct BodyHit {
    Vec normal,aArm,bArm;
    float closing;
};
// Weight overlapping sphere pairs by squared penetration. Average equivalent
// bumper contacts so a square hit doesn't spin around the first corner.
Car* collider(const Car& c,const Car& ignore,BodyHit* hit) {
    if (c.noCollision) return nullptr;
    Car* target=nullptr;
    const auto& a=modelFor(c.type).body;
    for (auto& b:cars) {
        if (!b.exists || b.noCollision || &b==&ignore || fabsf(c.z-b.z)>6 ||
            fabsf(c.x-b.x)>7 || fabsf(c.y-b.y)>7) continue;
        const auto& other=modelFor(b.type).body;
        Frame fa(c),fb(b);
        Vec centres[32];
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
                Vec n=d*(1/length);
                float w=depth*depth;
                normal=normal+n*w;
                point=point+(centre+n*(s.r-depth*.5f))*w;
                weight+=w;
            }
        }
        if (weight<=0) continue;
        if (!hit) return &b;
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
        const float closing=(velocityAt(c,aArm)-velocityAt(b,bArm)).dot(n);
        // A separating vehicle must not hide a second approaching one.
        if (closing>hit->closing) {
            *hit={n,aArm,bArm,closing};
            target=&b;
        }
    }
    return target;
}
}

bool overlaps(const Car& c,const Car& ignore) {
    return collider(c,ignore,nullptr)!=nullptr;
}

void repair(Car& c) {
    c.health=1000;
    c.rolloverThirds=0;
    c.mods.engineBroken=false;
    c.ignition=Car::Ignition::Auto;
    c.damaged=c.missing=c.burst=c.freeDoors=0;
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

void stepDamage() {
    stepDebris();
    for (auto& c:cars) if (c.exists) {
        if (c.freeDoors) for (int i=0;i<6;i++) if (c.freeDoors&(1u<<i)) {
            float tilt=i<2 ? -.15f : (i&1 ? -1.f : 1.f)*sinf(c.roll);
            float delta=(tilt+(i ? -c.speed : c.speed)/50.f)*.08f;
            setDoor(c,i,c.doors[i]+fmaxf(-.035f,fminf(.035f,delta)));
        }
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
        if (!burning(c)) { c.burnTicks=0; continue; }
        if (++c.burnTicks>=5*60) {
            pc_audio::event(c,aeveh::EV_EXPLOSION);
            c.health=0;
            c.burnTicks=0;
            c.wreckTicks=20*60;
            c.power=0;
            if (!(c.rules&scm::EntityRules::HideDamage)) c.damaged|=Hood|Front|Glass;
            if (magnitude(c)>.1f) c.coast=60;
        }
    }
}

// CAutomobile::VehicleDamage. Convert the solver impulse to the game's
// 50 Hz units. Handling data already includes the 2000 / mass factor.
static void impact(Car& c,Vec direction,Vec point,float impulse,Car& owner,const Car* source) {
    const auto& h=modelFor(c.type).handling;
    if (!c.occupied && (c.rules&scm::EntityRules::NoRolloverDamage) && c.upZ()<0) return;
    const float intensity=impulse/50;
    const float threshold=h.mass/60;
    if (!c.health || intensity<=threshold || !(h.damage_mult>0)) return;
    const bool player=source && source->occupied;
    const float damage=(intensity-threshold)*h.damage_mult*.6f;
    const int loss=int(fminf(1000,damage/(c.occupied ? 2.f : player ? 1.5f : 4.f)));
    bool visual=false;
    if (!loss || !reportImpact(owner,source,visual)) return;
    pc_audio::event(owner,aeveh::EV_CRASH,intensity);
    c.playerDamage=player;
    // Let the existing engine fire timer handle a fatal collision.
    c.health=loss>=c.health ? 1 : c.health-loss;
    if (!visual) return;
    const Frame frame(c);
    const float front=direction.dot(frame.forward),side=direction.dot(frame.right);
    const float top=direction.dot(frame.up);
    const Vec local=point-origin(c);
    // A roof or floor strike must not masquerade as a rear bumper impact.
    if (fabsf(top)>fmaxf(fabsf(front),fabsf(side))) {
        if (top>0 && intensity>h.mass*.2f) c.damaged|=Glass;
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
        if (intensity>h.mass*.35f && (c.damaged&bumper) && !(c.missing&bumper)) {
            detachPart(c,bumper);
            c.missing|=bumper;
        }
        c.damaged|=bumper;
        dent(bumper,14);
        if (intensity>h.mass*.2f) {
            c.damaged|=front>0 ? Hood|Glass : Trunk;
            dent(front>0 ? Hood : Trunk,6);
            float lateral=local.dot(frame.right);
            if (fabsf(lateral)>.5f)
                c.damaged|=front>0 ? (lateral<0 ? WingLF : WingRF) : (lateral<0 ? WingLR : WingRR);
        }
    } else {
        bool forward=local.dot(frame.forward)>=0 || modelFor(c.type).ide.id==401;
        if (intensity>h.mass*.35f && !(c.rules&scm::EntityRules::ProtectTyres))
            c.burst|=1u<<((side<0 ? 0 : 2)+(forward ? 0 : 1));
        unsigned door=side<0 ? (forward ? LeftFront : LeftRear) : (forward ? RightFront : RightRear);
        if (intensity>h.mass*.35f && (c.damaged&door) && !(c.missing&door)) {
            detachPart(c,door);
            c.missing|=door;
            for (int i=2;i<6;i++) if (Doors[i]==door) {
                c.doors[i]=0;
                c.freeDoors&=~(1u<<i);
            }
        }
        c.damaged|=door;
        dent(door,7);
    }
    if (loss>=230 || c.health<300) c.damaged|=Glass;

}

// CPhysical::ApplyFriction. Use contact velocities after the normal
// impulse, including spin. Never reverse slip or exceed the friction limit.
static void friction(Car& a,Vec aArm,Vec normal,float push,Car* b=nullptr,Vec bArm={}) {
    Vec relative=velocityAt(a,aArm);
    if (b) relative=relative-velocityAt(*b,bArm);
    Vec slide=relative-normal*relative.dot(normal);
    const float speed=slide.length();
    if (speed<.0001f) return;
    const Vec tangent=slide*(1/speed);
    const float aScale=b ? a.collisionScale() : 1.f;
    float inverse=inverseMass(a,aArm,tangent)*aScale;
    if (b) inverse+=inverseMass(*b,bArm,tangent)*b->collisionScale();
    const Vec impulse=tangent*fminf(.25f*push,speed/inverse);
    applyImpulse(a,aArm,impulse*(-aScale));
    if (b) applyImpulse(*b,bArm,impulse*b->collisionScale());
}

// CPhysical::ApplyCollision. The proposed transform is rolled back on
// impact. Resolve the impulses on the two persistent bodies.
bool contact(const Car& next,Car& c) {
    BodyHit hit{};
    Car* b=collider(next,c,&hit);
    if (!b) return false;
    const Vec n=hit.normal;
    const Vec aArm=hit.aArm,bArm=hit.bArm;
    const float closing=hit.closing;
    // Low-speed resting contacts should not bounce indefinitely.
    // CAutomobile sets elasticity to 0.05. SET_CAR_HEAVY doubles
    // both effective collision masses without changing handling.cfg.
    const float restitution=.05f*fminf(1,closing/3);
    const float aScale=c.collisionScale(),bScale=b->collisionScale();
    const float push=(1+restitution)*closing/
        (inverseMass(c,aArm,n)*aScale+inverseMass(*b,bArm,n)*bScale);
    if (closing>3) {
        const Vec point=origin(*b)+Frame(*b).centre+bArm;
        impact(c,n,point,push,c,b);
        impact(*b,n*(-1),point,push,*b,&c);
    }
    applyImpulse(c,aArm,n*(-push*aScale));
    applyImpulse(*b,bArm,n*(push*bScale));
    friction(c,aArm,n,push,b,bArm);
    if (!c.occupied) c.coast=70;
    if (!b->occupied) b->coast=70;
    if (n.z<-.35f) c.supported=true;
    if (n.z>.35f) b->supported=true;
    return true;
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
        friction(c,arm,n,push);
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
    // Bound the travel of the outermost spheres during a fast fall or spin.
    float movement=magnitude(car)+fabsf(car.vertical)+
        3*(fabsf(car.yawRate)+fabsf(car.pitchRate)+fabsf(car.rollRate));
    int steps=int(fminf(16,1+movement*Step/.28f));
    float dt=Step/steps;
    car.supported=false;
    for (int i=0;i<steps;i++) {
        // After a glancing hit, retry once with the outgoing velocity.
        // Keep the remaining substeps even if a second car blocks this one.
        for (int attempt=0;attempt<2;attempt++) {
            Car next=car;
            next.lateral=towards(car.lateral,0,grip*dt);
            next.x+=vx(next)*dt;
            next.y+=vy(next)*dt;
            advancePose(next,dt);
            if (blocked(next,&car)) continue;
            next.spin=remainderf(car.spin+2*next.speed*dt/modelFor(car.type).ide.wheel_front,6.2831853f);
            car=next;
            break;
        }
    }
}

// cTransmission::CalculateDriveAcceleration, using SI units at 60 Hz.
float driveAcceleration(Car& c,const Model& model,int gas,float v) {
    const auto& h=model.handling;
    if (v<h.max_reverse*50 || v>h.max_vel*50) return 0;
    if (c.gear>h.gears) c.gear=h.gears;
    const int old=c.gear;
    while (c.gear<h.gears && v>model.gears[c.gear].up && (c.gear || gas>0)) ++c.gear;
    while (c.gear>0 && v<model.gears[c.gear].down && (c.gear>1 || gas<0)) --c.gear;
    const auto& g=model.gears[c.gear];
    float thrust=g.accel*gas*Step;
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
    float response=fmaxf(.1f,fminf(1,1-(ratio-c.engineRatio)*h.engine_inertia));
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
    const float upper=spring[3],lower=spring[4],span=upper-lower;
    const Frame frame(c);
    const float axis=frame.up.z;
    const float forward=c.speed*cosf(c.pitch)+c.vertical*sinf(c.pitch);
    float support[4]{};
    float bottom=0;
    unsigned stops=0;
    unsigned sampled=0;
    c.contacts=0;
    for (int i=0;i<4;i++) {
        const auto& w=model.wheel[i];
        const float radius=.5f*(i<2 ? model.ide.wheel_front : model.ide.wheel_rear);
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
        support[i]=force*40*Step*h.mass;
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
    c.vertical-=20*Step;
    for (int i=0;i<4;i++) if (support[i]>0)
        applyImpulse(c,wheels[i].arm,wheels[i].normal*support[i]);
    // CPhysical::ApplySpringDampening. Sample all dampers before applying
    // their impulses so left and right wheels see the same chassis motion.
    const float damping=fminf(.25f,spring[1]*50*Step);
    float damper[4]{};
    for (int i=0;i<4;i++) if (support[i]>0) {
        auto& w=wheels[i];
        const float speed=velocityAt(c,w.arm).dot(w.normal);
        damper[i]=fmaxf(-.999f*support[i],-speed*damping/inverseMass(c,w.arm,w.normal));
    }
    for (int i=0;i<4;i++) if (damper[i])
        applyImpulse(c,wheels[i].arm,wheels[i].normal*damper[i]);
    if (stops) {
        // Resolve full compression at the patch, not at the centre of mass.
        // A nose-first landing must let the rear continue descending. For
        // simultaneous contacts, iterate projected impulses in both orders.
        float impulse[4]{};
        for (int pass=0;pass<12;pass++) {
            float largest=0;
            for (int j=0;j<4;j++) {
                const int i=(pass&1) ? 3-j : j;
                if (!(stops&(1u<<i))) continue;
                const auto& w=wheels[i];
                const float closing=-velocityAt(c,w.arm).dot(w.normal);
                const float change=fmaxf(-impulse[i],closing/inverseMass(c,w.arm,w.normal));
                impulse[i]+=change;
                largest=fmaxf(largest,fabsf(change));
                applyImpulse(c,w.arm,w.normal*change);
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
Vec airControl(const Car& c,const Frame& frame,Vec omega,uint32_t held,int steer,bool hand) {
    const auto& h=modelFor(c.type).handling;
    const float impulse=.0007f*2500*Step*fminf(1,3000.f/h.turn_mass);
    auto torque=[&](Vec axis,int direction) {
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
void drive(uint32_t held) {
    auto& c=current();
    const auto& model=modelFor(c.type);
    const auto& h=model.handling;
    const int steer=!!(held&SA_INPUT_LEFT)-!!(held&SA_INPUT_RIGHT);
    updateBalance(c,steer);
    WheelContact wheels[4]{};
    if (!suspension(c,model,wheels)) {
        c.speed=c.lateral=c.yawRate=c.vertical=c.pitchRate=c.rollRate=0;
        return;
    }
    softGroundResistance(c,weather::g.wetRoads);
    const int contacts=(c.contacts&1)+((c.contacts>>1)&1)+((c.contacts>>2)&1)+(c.contacts>>3);
    const float share=contacts ? 1.f/contacts : 0;
    const bool scripted=pc_scm::rules().controls.brakeCar;
    const bool hand=(held&SA_INPUT_JUMP) && !(h.handling_flags&0x40);
    const Frame frame(c);
    const Vec motion{vx(c),vy(c),c.vertical};
    const float forward=motion.dot(frame.forward),right=motion.dot(frame.right);
    const bool running=c.engineOn();
    const int pedal=!!(held&SA_INPUT_UP)-!!(held&SA_INPUT_DOWN);
    const bool burnout=!scripted && !hand && running && fabsf(forward)<.5f &&
                       (held&SA_INPUT_UP) && (held&SA_INPUT_DOWN);
    const bool braking=scripted || burnout || pedal*forward<=-.5f;
    const int gas=burnout ? 1 : braking || !running ? 0 : pedal;
    c.rawSteer+=(steer-c.rawSteer)*(50*Step/5);
    if (!steer && fabsf(c.rawSteer)<.005f) c.rawSteer=0;
    float lock=h.steering_lock*.017453293f;
    const bool counter=c.rawSteer*right<0 && fabsf(right)>2.5f;
    if (forward>.5f && (c.contacts&5) && !hand && !counter)
        lock=fminf(lock,asinf(fminf(1,tyreGrip(1,0)*h.traction_mult*40/(forward*forward))));
    c.steer=lock*c.rawSteer*fabsf(c.rawSteer);
    const float thrust=running ? driveAcceleration(c,model,gas,forward) : 0;
    const float brake=braking ? h.brake_decel*2500*Step : 0;
    Vec delta{},turn{};
    const Vec rightAxis{cosf(c.heading),sinf(c.heading),0};
    const Vec forwardAxis{-rightAxis.y,rightAxis.x,0};
    if (!contacts && !c.supported && !scripted && c.health) {
        const Vec omega=rightAxis*c.pitchRate+forwardAxis*c.rollRate+Vec{0,0,c.yawRate};
        turn=airControl(c,frame,omega,held,steer,hand);
    }
    const float sinAngle=sinf(c.steer),cosAngle=cosf(c.steer);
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
            rotateWheel(c,i,(!front && hand) || braking,driven,gas,0,radius);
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
        const Vec alongAxis=front ? f*cosAngle-r*sinAngle : f;
        const Vec acrossAxis=front ? r*cosAngle+f*sinAngle : r;
        const Vec velocity=velocityAt(c,wheel.arm);
        const float along=velocity.dot(alongAxis),across=velocity.dot(acrossAxis);
        const float bias=front ? h.traction_bias : 1-h.traction_bias;
        float grip=tyreGrip(c.surface[i],weather::g.wetRoads,h.handling_flags)*h.traction_mult*2.5f*Step*
                   (2*bias)*wheel.load*(flat ? .5f : 1.f);
        if (!front && driven && !hand) grip*=burnout ? 0.f : c.tyreTemperature;
        const bool wasSkidding=(c.sliding|c.locked)&bit;
        if (wasSkidding) grip*=h.traction_loss;
        if ((c.spinning&bit) && gas) grip*=.8f;
        float stop=brake*2*(front ? h.brake_bias : 1-h.brake_bias);
        if (!front && hand) stop=100;
        if (!front && driven && burnout) stop=0;
        const bool wheelBraking=stop!=0;
        const bool powered=driven && thrust && !wheelBraking;
        // Wheel friction is a per-frame impulse in ProcessWheel. Scale the
        // 30 Hz reference (APP_MAX_FPS) to our fixed 60 Hz tick to avoid excessive drag.
        if (!gas && !stop) stop=.9f*50*30*Step/h.mass;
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
    if (!c.steer && c.contacts==15 && !c.burst && !c.sliding && !c.locked &&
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

// CAutomobile::ProcessAI. Previous wheel contacts feed the 500 ms delay
// and one-second ramp. Steering is positive left on this backend.
void updateBalance(Car& car,int steer) {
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
    if (!previous.contacts && !previous.vertical && !previous.pitchRate && !previous.rollRate)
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
void camera(pc_world_view& view,float turn,float look,float dt) {
    const auto& car=current();
    orbit=turn ? remainderf(orbit+turn*dt,6.2831853f) : towards(orbit,0,dt*1.8f);
    // Keep the direction of travel in view as the rear steps out.
    const float slip=car.speed>0 ? atan2f(car.lateral,fmaxf(5,car.speed)) : 0;
    view.yaw=orbit-car.heading+.6f*slip;
    pc_world_move(&view,0,0,0,-look,0,dt);
    view.pitch=fmaxf(.08f,fminf(.9f,view.pitch));
    const float pivot[]={car.x,car.y,car.z+.85f};
    float back=7.8f*cosf(view.pitch);
    const float goal[]={car.x-back*sinf(view.yaw),car.y-back*cosf(view.yaw),pivot[2]+7.8f*sinf(view.pitch)};
    col::Hit h;
    float t=col::castSegment(pivot,goal,h) ? fmaxf(.02f,h.t-.035f) : 1;
    view.x=pivot[0]+t*(goal[0]-pivot[0]);
    view.y=pivot[1]+t*(goal[1]-pivot[1]);
    view.z=pivot[2]+t*(goal[2]-pivot[2]);
    view.draw_actor=nullptr;
}
}

static void separateFrom(const Car& car,float& x,float& y,float z) {
    if (!car.exists || car.noCollision || car.occupied || z>car.z+1.1f || z<car.z-2.3f) return;
    float s=sinf(car.heading),c=cosf(car.heading);
    float side=(x-car.x)*c+(y-car.y)*s,front=(y-car.y)*c-(x-car.x)*s;
    float dx=1.36f-fabsf(side),dy=3.1f-fabsf(front);
    if (dx<=0 || dy<=0) return;
    if (dx<dy) side=copysignf(1.36f,side);
    else front=copysignf(3.1f,front);
    point(car,side,front,x,y);
}

void separate(float& x,float& y,float z) {
    for (const auto& car:cars) separateFrom(car,x,y,z);
}

// CTaskComplexEnterCarAsDriver. Original ped.ifp root motion ends at
// (+/- .951, .486, -.350) relative to the approach point.
void doorPoint(const Car& c,float (&at)[3]) {
    const auto& seat=modelFor(c.type).seat;
    at[0]=c.side*(fabsf(seat[0])+.951f);
    at[1]=seat[1]-.486f;
    at[2]=seat[2]+.350f;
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

bool clearDoor(const Car& c,int side,Landing& out) {
    const auto& m=modelFor(c.type);
    point(c,side*(fabsf(m.seat[0])+.951f),m.seat[1]-.486f,out.x,out.y);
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

void begin(Stage stage,int motion) {
    if (stage==Stage::Open || stage==Stage::Leave) pc_audio::event(current(),aeveh::EV_DOOR_OPEN);
    if (current().stage==Stage::Shut || current().stage==Stage::Close)
        pc_audio::event(current(),aeveh::EV_DOOR_CLOSE);
    if (stage==Stage::Free && current().occupied && current().engineOn()) pc_audio::event(current(),aeveh::EV_START_ENGINE);
    current().stage=stage;
    action=motion;
    pc_actor_tick(motion,0);
}

bool leave(bool immediate) {
    auto& c=current();
    if (c.stage!=Stage::Free || magnitude(c)>1 || (!c.contacts && !c.supported) ||
        fabsf(c.vertical)>1 || fabsf(c.pitchRate)+fabsf(c.rollRate)>1) return false;
    for (int side:{-1,1}) {
        if (!clearDoor(c,side,landing)) continue;
        c.side=side;
        c.speed=c.steer=c.lateral=c.yawRate=c.power=0;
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

float smooth(float phase,float start,float end) {
    float t=fminf(1,fmaxf(0,(phase-start)/(end-start)));
    return t*t*(3-2*t);
}

void boardStep() {
    auto& c=current();
    auto& p=player::g;
    bool left=c.side<0;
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
        begin(Stage::Open,left ? PC_OPEN_L : PC_OPEN_R);
        return;
    }
    pc_actor_tick(action,Step);
    float t=pc_actor_phase();
    // The hinge windows match the hand contacts in the DS vehicle tasks.
    if (c.stage==Stage::Open) c.entryDoor()=smooth(t,.2f,.65f);
    if (c.stage==Stage::Shut) c.entryDoor()=1-smooth(t,.15f,.6f);
    if (c.stage==Stage::Leave) c.entryDoor()=smooth(t,0,.3f);
    if (c.stage==Stage::Close) c.entryDoor()=1-smooth(t,.25f,.65f);
    if (t<1) return;
    switch (c.stage) {
    case Stage::Open:
        if (c.traffic) {
            c.traffic=false;
            pc_ped::pullDriver(selected,landing.x,landing.y,landing.z,c.heading);
            begin(Stage::Pull,PC_PULL);
            break;
        }
        begin(Stage::Enter,left ? PC_ENTER_L : PC_ENTER_R);
        break;
    case Stage::Pull: begin(Stage::Enter,PC_ENTER_L); break;
    case Stage::Enter: begin(Stage::Shut,left ? PC_SHUT_L : PC_SHUT_R); break;
    case Stage::Shut:
        if (!left) { begin(Stage::Shuffle,PC_SHUFFLE); break; }
        [[fallthrough]];
    case Stage::Shuffle:
        c.occupied=true;
        begin(Stage::Free,PC_SEATED);
        break;
    case Stage::Leave:
        c.occupied=false;
        p.x=landing.x; p.y=landing.y; p.z=landing.z;
        begin(Stage::Close,left ? PC_CLOSE_L : PC_CLOSE_R);
        break;
    case Stage::Close:
        c.stage=Stage::Free;
        pc_walk_resume(landing.x,landing.y,landing.z);
        break;
    default: break;
    }
}
}

bool exitCar() { return leave(true); }
}

extern "C" int pc_vehicle_step(pc_world_view* view) {
    using namespace pc_car;
    if (!pc_audio::loadStep()) return 0;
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
    pc_audio::close();
    tyres::close();
    view->draw_vehicle=nullptr;
    stopScript();
    unload();
    for (auto& c:cars) c={};
    selected=0;
    accumulator=orbit=0;
}

// A driver must be pulled out on the left. If the player approached on
// the other side, try a clear walk around one end of the stopped car.
static bool approach(const pc_car::Car& c,int side,pc_car::Approach& path) {
    using namespace pc_car;
    const auto& p=player::g;
    path={};
    path.side=c.traffic ? -1 : side;
    bool around=side!=path.side;
    path.count=around ? 3 : 1;
    if (!clearDoor(c,path.side,path.points[path.count-1])) return false;
    for (int end:{-1,1}) {
        Landing prev={p.x,p.y,p.z};
        bool clear=true;
        for (int i=0;i<path.count;i++) {
            auto& next=path.points[i];
            col::Hit hit;
            if (i<path.count-1) {
                point(c,i ? -1.65f : 1.65f,end*3.35f,next.x,next.y);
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

static int nearDoor(pc_car::Approach& chosen) {
    using namespace pc_car;
    const auto& p=player::g;
    if (current().occupied || current().stage!=Stage::Free || player::isSwimming()) return -1;
    int nearest=-1;
    float best=2.2f;
    for (int i=0;i<Capacity;i++) {
        const auto& car=cars[i];
        if (pc_police::driver(i+1) || !car.exists || !car.health || magnitude(car)>1.5f || fabsf(p.z-car.z)>1.6f) continue;
        float lateral=(p.x-car.x)*cosf(car.heading)+(p.y-car.y)*sinf(car.heading);
        int side=lateral<0 ? -1 : 1;
        float x,y;
        point(car,side*1.3f,.15f,x,y);
        float d=hypotf(p.x-x,p.y-y);
        Approach candidate;
        if (d<=best && approach(car,side,candidate)) { nearest=i; best=d; chosen=candidate; }
    }
    return nearest;
}

extern "C" int pc_vehicle_near() { pc_car::Approach path; return nearDoor(path)>=0; }
extern "C" int pc_vehicle_busy() { return pc_car::current().stage!=pc_car::Stage::Free; }

extern "C" void pc_play_move(pc_world_view* view,const pc_actions* input,uint32_t held,float turn,float look,float dt) {
    using namespace pc_car;
    dt=fminf(.1f,fmaxf(0,dt));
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
    pc_actions allowed=*input;
    if (!pc_scm::controlEnabled()) {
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
    input=&allowed;
    if (input->interact && player::g.health>0 && current().stage==Stage::Free) {
        if (current().occupied) {
            if (leave(false)) { view->yaw=-current().heading; view->pitch=.18f; }
        } else if (int i=nearDoor(route); i>=0 && cosf(cars[i].roll)*cosf(cars[i].pitch)>.65f && settle(cars[i])) {
            selected=i;
            landing=route.points[route.count-1];
            current().side=route.side;
            auto& target=current();
            target.speed=target.steer=target.lateral=target.yawRate=target.power=0;
            target.coast=0;
            target.balanceZ=target.balanceTicks=0;
            target.engineRatio=target.rawSteer=0;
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
    if (view->draw_vehicle || view->draw_peds) {
        accumulator+=dt;
        while (accumulator>=Step) {
            if (car.stage!=Stage::Free) boardStep();
            else if (car.occupied && car.noCollision) freeMotion(car);
            else if (car.occupied && !col::nearPending()) drive(held);
            if (view->draw_vehicle) {
                trafficStep(view->low_end);
                forcedTrafficTrails();
                tyres::tick(view->low_end);
            }
            if (view->draw_peds) pc_ped::tick(view->low_end);
            accumulator-=Step;
        }
    }
    if (car.stage!=Stage::Free) {
        pc_walk_camera(view,turn,look,dt);
        if (car.stage!=Stage::Approach) view->draw_actor=nullptr;
    } else if (car.occupied) {
        auto& p=player::g;
        p.x=car.x; p.y=car.y; p.z=car.z; p.heading=car.heading; p.speed=magnitude(car);
        pc_actor_tick(PC_SEATED,dt);
        camera(*view,turn,look,dt);
    } else pc_walk_move(view,input,turn,look,dt);
    if (view->draw_vehicle) updateScript(unsigned(dt*1000+.5f));
    pc_audio::update(*view,held);
}
