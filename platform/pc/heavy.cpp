#include "platform/pc/script_world.h"
#include "platform/pc/street.h"
#include "platform/pc/heavy.h"
#include "platform/pc/ground_light.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/weapons.h"
#include "platform/pc/police.h"
#include "platform/pc/scm.h"
#include "game/player.h"
#include "game/world.h"
#include "game/particles.h"
#include "game/collision.h"
#include "game/scm_vm.h"
#include "audio/aeaudio.h"
#include "audio/aepedaudio.h"
#include "audio/aesoundmanager.h"
#include "audio/audioengine.h"
#include <GL/gl.h>
#include <cmath>
#include <initializer_list>

namespace pc_heavy {
namespace {
struct Vec {
    float x,y,z;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(float k) const { return {x*k,y*k,z*k}; }
    float dot(Vec b) const { return x*b.x+y*b.y+z*b.z; }
    float length() const { return sqrtf(dot(*this)); }
    Vec unit() const { return *this*(1/fmaxf(.001f,length())); }
};
bool cast(Vec a,Vec b,col::Hit& hit) {
    float start[]={a.x,a.y,a.z},end[]={b.x,b.y,b.z};
    return col::castSegment(start,end,hit);
}
// Cosmetic pool independent of the explosive projectile budget. A pellet
// gets a short impact but only the primary ray ejects a case.
struct Round {
    Vec start,end,normal,casePos,velocity;
    float age;
    unsigned kind;
    bool active,eject,shell,bounced;
};
Round rounds[32]{};
unsigned nextRound;
void stepRound(Round& r) {
    constexpr float dt=1.f/60;
    r.age+=dt;
    if (r.age>1.1f || (!r.eject && r.age>.32f)) { r.active=false; return; }
    if (!r.eject) return;
    r.velocity.z-=9.81f*dt;
    Vec next=r.casePos+r.velocity*dt;
    col::Hit wall;
    if (cast(r.casePos,next,wall)) {
        Vec n{wall.nx,wall.ny,wall.nz};
        if (r.bounced) { r.eject=false; return; }
        r.bounced=true;
        r.velocity=(r.velocity-n*(1.55f*r.velocity.dot(n)))*.63f;
        next=Vec{wall.x,wall.y,wall.z}+n*.015f;
    }
    r.casePos=next;
}
struct Projectile {
    int owner,type,life,target,attached,model;
    Vec pos,velocity,offset;
    bool stuck;
    float radius;
};
Projectile shots[48]{};
float elapsed;
Vec center(const pc_car::Car& c) { return {c.x,c.y,c.z}; }
Vec rotate(Vec v,float heading) {
    float s=sinf(heading),c=cosf(heading);
    return {c*v.x-s*v.y,s*v.x+c*v.y,v.z};
}
template<class F> void actors(F f) {
    const auto& p=player::g;
    if (p.health>0) f(1,Vec{p.x,p.y,p.z+.9f});
    if (mp_playing()) {
        for (int i=0;i<mp_game::capacity();i++) {
            auto* a=mp_game::actor(i);
            if (a && a->health>0) f(mp_game::actorHandle(i),Vec{a->x,a->y,a->z+.9f});
        }
    } else for (int h=2;h<pc_police::Officer+pc_police::Capacity;h++) {
        auto* a=pc_ped::lookup(h);
        if (a && a->health>0) f(h,Vec{a->x,a->y,a->z+.9f});
    }
}
// CExplosion::AddExplosion and CFireManager. Apply each pulse only once.
// In multiplayer only the shooter and the affected local player report it.
void damage(const Projectile& b,int wreck=0) {
    const bool flame=b.type==37;
    const float radius=b.radius>0 ? b.radius : 8;
    const float source[]={b.pos.x,b.pos.y,b.pos.z};
    const float blastForce=300.f;
    if (!flame && !mp_playing()) pc_scm::blastObjects(source[0],source[1],source[2],radius,blastForce,b.owner==1);
    auto power=[&](Vec pos) {
        Vec d=pos-b.pos;
        float r=d.length();
        if (flame) {
            float along=d.dot(b.velocity);
            if (along<0 || along>5.1f || (d-b.velocity*along).length()>.55f+along*.17f) return 0.f;
        } else if (r>=radius) return 0.f;
        col::Hit wall;
        if (cast(b.pos,pos,wall) && wall.t<.98f) return 0.f;
        return flame ? 12.f : vehicle_action::blastPower(r,radius);
    };
    actors([&](int h,Vec pos) {
        if ((flame && h==b.owner) || (mp_playing() && h!=1 && b.owner!=1)) return;
        // CVehicle::KillPedsInVehicle. Seat membership wins over stale
        // animation coordinates, occlusion and normal distance falloff.
        if (wreck && mp_playing()) {
            // Each client resolves only its own received damage.
            if (h!=1) return;
            if (pc_car::cars[wreck-1].occupied) {
                mp_game::heavyImpact(0,1,scm::Blast,vehicle_action::occupantDamage(0,0,true));
                return;
            }
        } else if (wreck) {
            auto* patrol=pc_police::officer(h);
            const auto* s=pc_ped::lookup(h);
            bool inside=h==1 ? pc_car::cars[wreck-1].occupied :
                        patrol ? patrol->unit==wreck : s && s->car==wreck;
            if (inside) {
                int lethal=h==1 ? int(ceilf(player::g.health+player::g.armour)) :
                                  vehicle_action::occupantDamage(s->health,s->armour);
                pc_ped::scriptHit(h,lethal,false,scm::Blast,b.owner);
                return;
            }
        }
        int hp=int(power(pos)+.5f);
        if (!hp) return;
        if (mp_playing()) mp_game::heavyImpact(b.owner,h,b.type,hp);
        else pc_ped::scriptHit(h,hp,true,b.type,b.owner);
    });
    for (int i=0;i<pc_car::Capacity;i++) {
        auto& c=pc_car::cars[i];
        if (!c.exists || !c.health || !pc_scm::rules().allowsCar({c.rules},scm::EntityRules::proofFor(b.type),b.owner==1)) continue;
        if (wreck && mp_playing()) {
            if (!c.occupied || mp_game::passenger()) continue;
            int loss=vehicle_action::blastDamage(power(center(c)));
            c.health=vehicle_action::afterHit(c.health,loss);
            continue;
        }
        float strength=power(center(c));
        if (flame) {
            const auto& body=pc_car::modelFor(c.type).body;
            for (unsigned j=0;j<body.count && !strength;j++) {
                auto& v=body.spheres[j];
                strength=power(center(c)+rotate({v.x,v.y,v.z},c.heading));
            }
        }
        int hp=flame ? int(strength*3) : vehicle_action::blastDamage(strength);
        if (!hp) continue;
        if (mp_playing()) { mp_game::heavyCar(i,hp,b.owner); continue; }
        if (!flame) pc_car::blastTurn(c,source,radius,blastForce);
        // Fire and secondary vehicle blasts ignite nearby engines.
        // Never recurse through a whole row of parked cars in one frame.
        c.health=c.health>hp ? c.health-hp : (flame || wreck ? 1 : 0);
        c.playerDamage=b.owner==1;
        auto& log=pc_scm::runtime().damage;
        log.record(scm::Parent::Car,i+1,scm::Parent::Char,b.owner);
        log.setCause(scm::Parent::Car,i+1,b.type);
        if (!c.health) pc_car::explode(c);
    }
}
constexpr int FlameEvent=3700;
float flameTime;
void sound(Vec pos,int bank,int id,int event=-1) {
    if (!audio::enabled()) return;
    aesound::Params p{};
    p.owner=aesound::OWNER_WEAPON;
    p.event=event;
    p.bank=bank; p.id=id;
    p.x=pos.x; p.y=pos.y; p.z=pos.z;
    p.rollOff=bank==ae::BANK_GENRL_EXPLOSIONS ? 4.f : 1.f;
    p.volume=-5.f;
    aesound::play(p);
}
void explode(Projectile& b,bool audible=true) {
    if (b.type!=51 && !mp_playing())
        pc_scm::runtime().effects.recordExplosion(b.pos.x,b.pos.y,b.pos.z,b.type==39 ? 0 : 2,0);
    if (b.owner==1 && b.type!=51 && !mp_playing())
        pc_street::report(pc_street::Crime::Explosion,1);
    if (audible) sound(b.pos,ae::BANK_GENRL_EXPLOSIONS,3);
    damage(b);
    b.type=51;
    b.stuck=false;
    b.life=18;
    b.attached=0;
}
void step(Projectile& b) {
    if (b.stuck) {
        if (b.attached) {
            const auto& c=pc_car::cars[b.attached-1];
            if (c.exists && c.type==b.model) b.pos=center(c)+rotate(b.offset,c.heading);
            else b.attached=0;
        }
        return;
    }
    if (!--b.life || b.type==51 || b.type==37) return;
    if (b.target) {
        const auto& car=pc_car::cars[b.target-1];
        if (car.exists && car.type==b.model && car.health) {
            Vec dir=(center(car)-b.pos).unit();
            b.velocity=(b.velocity+dir*5.f).unit()*48.f;
        } else b.target=0;
    }
    if (b.type==39) b.velocity.z-=9.81f/60*mp_game::gravityScale();
    Vec delta=b.velocity*(1.f/60);
    col::Hit wall;
    bool hit=cast(b.pos,b.pos+delta,wall);
    float t=hit ? wall.t : 1.f;
    int vehicle=0;
    auto sphere=[&](Vec pos,float radius,int slot) {
        Vec d=b.pos-pos;
        float a=delta.dot(delta),k=delta.dot(d),q=k*k-a*(d.dot(d)-radius*radius);
        if (q<0 || a<.000001f) return;
        float root=sqrtf(q);
        if (root<k) return;
        float at=fmaxf(0,(-k-root)/a);
        if (at<t) { hit=true; t=at; vehicle=slot; }
    };
    for (int i=0;i<pc_car::Capacity;i++) {
        auto& c=pc_car::cars[i];
        if (!c.exists || c.noCollision || (center(c)-b.pos).length()>20) continue;
        const auto& body=pc_car::modelFor(c.type).body;
        for (unsigned j=0;j<body.count;j++) {
            auto& v=body.spheres[j];
            sphere(center(c)+rotate({v.x,v.y,v.z},c.heading),v.r+.06f,i+1);
        }
    }
    if (b.type!=39) actors([&](int h,Vec pos) {
        if (h==b.owner) return;
        for (int i=-1;i<=1;i++) sphere(pos+Vec{0,0,i*.5f},.38f,0);
    });
    b.pos=b.pos+delta*t;
    if (!hit) return;
    b.pos=b.pos-b.velocity.unit()*.06f;
    if (b.type!=39) { explode(b); return; }
    b.stuck=true;
    b.attached=vehicle;
    if (vehicle) {
        const auto& c=pc_car::cars[vehicle-1];
        b.offset=rotate(b.pos-center(c),-c.heading);
        b.model=c.type;
    }
}
}
void vehicleBlast(int car) {
    const auto& c=pc_car::cars[car-1];
    Projectile event{};
    event.pos=center(c);
    event.radius=vehicle_action::BlastRadius; // CExplosion::AddExplosion, EXPLOSION_CAR (4)
    event.owner=!mp_playing() && c.playerDamage ? 1 : 0;
    if (!mp_playing() && !event.owner) {
        const auto& history=pc_scm::runtime().damage;
        for (int actor=2;actor<pc_police::Officer+pc_police::Capacity;++actor)
            if (pc_ped::lookup(actor) && history.matches(scm::Parent::Car,car,scm::Parent::Char,actor)) {
                event.owner=actor; break;
            }
    }
    event.type=scm::Blast;
    if (!mp_playing()) {
        const float source[]={event.pos.x,event.pos.y,event.pos.z};
        pc_car::blastTurn(pc_car::cars[car-1],source,event.radius,300.f,true);
    }
    event.life=18;
    pc_scm::runtime().effects.recordExplosion(c.x,c.y,c.z,4,world::area());
    if (!mp_playing() || !mp_spectating()) damage(event,car);
    for (auto& b:shots) if (!b.life) { b=event; break; }
}
void blast(float x,float y,float z,bool audible,int type,float radius,bool server) {
    // CExplosion::AddExplosion radii indexed by eExplosionType.
    static constexpr float radii[]={9,6,10,10,9,9,25,25,10,10,10,3,3};
    Projectile event{};
    event.radius=radius>0 ? fminf(100,radius) : unsigned(type)<13 ? radii[type] : 8;
    event.pos={x,y,z};
    event.owner=server ? 0 : 1;
    event.type=51;
    explode(event,audible);
    for (auto& b:shots) if (!b.life) { b=event; break; }
}
void detonate(int actor) {
    for (auto& b:shots) if (b.life && b.owner==actor && b.type==39) explode(b);
}
unsigned activeShots() {
    unsigned count=0;
    for (const auto& r:rounds) if (r.active) ++count;
    return count;
}
void shot(int weapon,const float* from,const float* to,unsigned kind,bool eject) {
    if (weapon && (weapon<22 || (weapon>34 && weapon!=38))) return;
    // Secondary pellets do not consume extra mixer voices.
    const bool audible=audio::enabled() && (eject || !weapon);
    if (!particles::enabled && !audible) return;
    Vec a{from[0],from[1],from[2]},b{to[0],to[1],to[2]};
    float distance=(b-a).length();
    if (!(distance>.001f && std::isfinite(distance))) return;
    Vec dir=(b-a)*(1/distance);
    Round r{};
    r.active=true;
    r.start=a;
    r.end=b;
    r.normal=dir*(-1);
    r.kind=kind;
    // BulletSync type zero can end at a wall or in empty air. Only
    // generate chips at actual geometry, including remote object hits.
    col::Hit wall;
    bool surface=kind!=2 && cast(a,b+dir*.025f,wall);
    if (surface) {
        r.end={wall.x,wall.y,wall.z};
        r.normal={wall.nx,wall.ny,wall.nz};
        r.kind=pc_car::sandSurface(wall.surface) ? 5 : 3;
    }
    if (audible && r.kind) {
        const aeped::Pos pos{r.end.x,r.end.y,r.end.z};
        if (r.kind==1) aeped::bulletHitPed(pos);
        else aeped::bulletHitSurface(pos,surface ? wall.surface : 0,r.kind==2);
    }
    if (!particles::enabled) return;
    auto& slot=rounds[nextRound++%32];
    r.eject=eject && weapon;
    if (r.eject) {
        const Vec side=Vec{dir.y,-dir.x,0}.unit();
        r.shell=weapon>=25 && weapon<=27;
        r.casePos=a+dir*fminf(.48f,distance*.5f)+side*.16f;
        r.velocity=side*(1.55f+.17f*(nextRound%5))-dir*.48f+Vec{0,0,1.25f+.18f*(nextRound%4)};
    }
    slot=r;
}
void clear(int actor) {
    if (!actor && flameTime>0) {
        aesound::cancelEvent(FlameEvent,aesound::OWNER_WEAPON);
        flameTime=0;
    }
    if (!actor) {
        elapsed=0; nextRound=0;
        for (auto& r:rounds) r={};
    }
    for (auto& b:shots) if (!actor || b.owner==actor) b={};
}
bool projectileIn(const scm::FireRegion& box) {
    for (const auto& b:shots)
        if (b.life>0 && box.contains(b.pos.x,b.pos.y,b.pos.z)) return true;
    return false;
}
bool sample(int actor,float* xyz,int& type,int& life) {
    for (const auto& b:shots) if (b.life && b.owner==actor) {
        xyz[0]=b.pos.x; xyz[1]=b.pos.y; xyz[2]=b.pos.z;
        type=b.type; life=b.life;
        return true;
    }
    return false;
}
void fire(int actor,int type,const float* origin,float yaw,float pitch,unsigned ageMs) {
    if (type==40) {
        sound({origin[0],origin[1],origin[2]},ae::BANK_GENRL_WEAPONS,49);
        if (actor==1 && !mp_playing()) pc_scm::runtime().useDetonator();
        else detonate(actor);
        return;
    }
    Vec dir{sinf(yaw)*cosf(pitch),cosf(yaw)*cosf(pitch),-sinf(pitch)};
    // Reserve room for moving shots even if a player never detonates.
    if (type==39) {
        int count=0;
        for (const auto& b:shots) if (b.life && b.type==39) ++count;
        if (count>=32) return;
    }
    for (auto& b:shots) if (!b.life) {
        b={};
        b.owner=actor;
        b.type=type;
        b.pos={origin[0],origin[1],origin[2]};
        b.life=type==37 ? 9 : 180;
        if (type==37) {
            if (audio::enabled() && !aesound::playing(FlameEvent,aesound::OWNER_WEAPON))
                sound(b.pos,ae::BANK_GENRL_EXPLOSIONS,0,FlameEvent);
            flameTime=.16f;
            b.velocity=dir;
            damage(b);
            return;
        }
        if (type!=39) sound(b.pos,ae::BANK_GENRL_WEAPONS,68);
        b.velocity=dir*(type==39 ? 12.f : 48.f);
        if (type==39) b.velocity.z+=3.f;
        if (type==36 && !mp_playing()) {
            float best=.95f;
            for (int i=0;i<pc_car::Capacity;i++) {
                const auto& c=pc_car::cars[i];
                if (!c.exists || !c.health || c.noCollision) continue;
                Vec d=center(c)-b.pos;
                float alignment=d.unit().dot(dir);
                col::Hit wall;
                if (alignment<=best || d.length()>55 || cast(b.pos,center(c),wall)) continue;
                best=alignment;
                b.target=i+1;
                b.model=c.type;
            }
        }
        // Foot and aim sync arrive separately. Replay the time spent
        // waiting for aim through the normal collision and damage path.
        unsigned ticks=(ageMs>100 ? 100 : ageMs)*60/1000;
        while (ticks-- && b.life && !b.stuck && b.type!=51) step(b);
        return;
    }
}
void update(float seconds) {
    if (flameTime>0 && (flameTime-=seconds)<=0)
        aesound::cancelEvent(FlameEvent,aesound::OWNER_WEAPON);
    elapsed+=fminf(.1f,fmaxf(0,seconds))*60;
    while (elapsed>=1) {
        elapsed-=1;
        for (auto& r:rounds) if (r.active) stepRound(r);
        for (auto& b:shots) if (b.life) step(b);
    }
}
// Low-poly two-tone bursts, shared by GL, Vita and Citro3D.
static void burst(Vec p,float size,bool hot) {
    glColor3ub(255,hot ? 221 : 87,hot ? 65 : 12);
    for (int i=0;i<8;i++) {
        float a=i*.785398f,b=a+.785398f;
        for (int side:{-1,1}) {
            glVertex3f(p.x,p.z+side*size,-p.y);
            glVertex3f(p.x+size*cosf(a),p.z,-p.y+size*sinf(a));
            glVertex3f(p.x+size*cosf(b),p.z,-p.y+size*sinf(b));
        }
    }
}
// Script FX use VM slots directly. KILL_FX_SYSTEM_NOW therefore leaves
// no cached sprite behind if the same slot is reused in the next frame.
static bool scriptFx(const scm::WorldEffects::Slot& s) {
    return s.kind!=scm::WorldEffects::Free && (s.playing || s.remaining) &&
           (s.area==13 || s.area==world::area());
}
static void drawRounds() {
    if (!particles::enabled) return;
    const auto& effects=pc_scm::runtime().effects;
    bool visible=false;
    for (const auto& r:rounds) if (r.active) { visible=true; break; }
    if (!visible) for (const auto& p:effects.puffs) if (p.life) { visible=true; break; }
    const bool offline=!mp_playing() && !mp_connecting();
    if (offline && !visible) for (const auto& s:effects.slots)
        if (s.kind>=scm::WorldEffects::Smoke && scriptFx(s)) { visible=true; break; }
    if (!visible) return;
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBegin(GL_TRIANGLES);
    auto vertex=[](Vec p) { glVertex3f(p.x,p.z,-p.y); };
    auto streak=[&](Vec a,Vec b,float width) {
        for (Vec edge:{Vec{width,0,0},Vec{0,width,width}}) {
            vertex(a-edge); vertex(a+edge); vertex(b);
        }
    };
    for (const auto& r:rounds) if (r.active) {
        const float t=r.age;
        if (r.eject) {
            const Vec d{.035f*cosf(38*t),.035f*sinf(38*t),.019f};
            glColor4ub(250,192,83,255);
            streak(r.casePos-d,r.casePos+d,.015f);
            if (r.shell) {
                glColor4ub(175,45,26,255);
                streak(r.casePos,r.casePos+d*1.5f,.017f);
            }
        }
        if (t<.065f) {
            const Vec delta=r.end-r.start;
            float len=delta.length();
            if (len>2) {
                Vec dir=delta.unit();
                float tip=fminf(len,3+900*t);
                glColor4f(1,.88f,.52f,.65f*(1-t/.065f));
                streak(r.start+dir*fmaxf(1,tip-7),r.start+dir*tip,.014f);
            }
        }
        // Vehicle impacts already follow the animated panel in car_model.
        if (!r.kind || r.kind==2 || t>=.3f) continue;
        float fade=1-t/.3f;
        for (int i=0;i<5;i++) {
            Vec v=r.normal*(.8f+.21f*i)+Vec{cosf(i*2.4f),sinf(i*2.4f),.2f*i};
            if (v.dot(r.normal)<0) v=v*(-1);
            Vec p=r.end+v*(.035f+t)-Vec{0,0,4.9f*t*t};
            if (r.kind==1) glColor4f(.55f,.04f,.025f,fade);
            else if (r.kind==5) glColor4f(.8f,.69f,.5f,fade*.7f);
            else glColor4f(.92f,.85f,.71f,fade);
            streak(p,p+v*.052f,(r.kind==5 ? .09f : .045f)*fade);
        }
    }
    using Fx=scm::WorldEffects;
    if (offline) for (const auto& s:effects.slots) {
        if (s.kind<Fx::Smoke || !scriptFx(s)) continue;
        const Vec center{s.x,s.y,s.z};
        const float fade=s.remaining && s.remaining<300 ? s.remaining/300.f : 1.f;
        if (s.kind==Fx::Oil) {
            glColor4f(.08f,.08f,.1f,.8f*fade);
            const Vec p=center+Vec{0,0,.02f},a{.45f,0,0},b{0,.45f,0};
            vertex(p-a); vertex(p+b); vertex(p+a);
            vertex(p-a); vertex(p-b); vertex(p+a);
            continue;
        }
        for (int n=0;n<4;n++) {
            float t=((effects.clock/32+(&s-effects.slots)*9+n*8)&31)/32.f;
            float alpha=fade*(1-t);
            const Vec dir{cosf(n*2.4f),sinf(n*2.4f),0};
            if (s.kind==Fx::Water || s.kind==Fx::Spark) {
                if (s.kind==Fx::Water) glColor4f(.45f,.8f,1,alpha);
                else glColor4f(1,.9f,.35f,alpha);
                Vec p=center+dir*t+Vec{0,0,4*t*(1-t)};
                streak(p,p+dir*.1f+Vec{0,0,.2f-.4f*t},.045f);
            } else {
                if (s.kind==Fx::Smoke) glColor4f(.4f,.4f,.45f,.55f*alpha);
                else glColor4f(.75f,.66f,.5f,.55f*alpha);
                Vec p=center+dir*(.3f*t)+Vec{0,0,t};
                streak(p,p+Vec{0,0,.6f+t},.3f+.5f*t);
            }
        }
    }
    // 058A uses the VM's two short-lived world-space flash sprites.
    for (const auto& p:effects.puffs) {
        if (!p.life || p.area!=world::area() || !p.duration) continue;
        const auto& s=p.sprite;
        glColor4ub(s.r,s.g,s.b,uint8_t(p.alpha*p.life/p.duration));
        Vec center{s.x,s.y,s.z};
        float size=s.size*.5f;
        for (Vec d:{Vec{size,0,0},Vec{0,size,0}}) {
            vertex(center-d); vertex(center+d); vertex(center+Vec{0,0,size});
            vertex(center-d); vertex(center+d); vertex(center-Vec{0,0,size});
        }
    }
    glEnd();
    glPopAttrib();
}
void draw() {
    // CShadows::StoreShadowToBeRendered, SCM 016F. These last one frame
    // and must remain visible even when particles are disabled.
    const auto& fx=pc_scm::runtime().effects;
    for (unsigned i=0;i<fx.shadowCount;i++) {
        const auto& sh=fx.shadows[i];
        const auto& c=sh.sprite;
        col::Hit floor;
        if (sh.texture<1 || sh.texture>6 || !col::groundAt(c.x,c.y,c.z+.5f,c.z-1.f,floor)) continue;
        pc_ground::stamp(pc_ground::Mask(sh.texture),floor,sh.angle,c.size,c.size,
                         c.r/255.f,c.g/255.f,c.b/255.f,sh.alpha/255.f);
    }
    drawRounds();
    if (particles::flames && !mp_playing() && !mp_connecting()) {
        for (const auto& s:fx.slots) {
            if ((s.kind!=scm::WorldEffects::Fire && s.kind!=scm::WorldEffects::Flame) || !scriptFx(s)) continue;
            if (s.kind==scm::WorldEffects::Fire && !s.playing) continue;
            const float scale=.24f+.12f*s.size;
            const float phase=(fx.clock/48+(&s-fx.slots)*7)%16;
            const Vec center{s.x,s.y,s.z+scale};
            glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT);
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_CULL_FACE);
            glBegin(GL_TRIANGLES);
            burst(center,scale,false);
            burst(center+Vec{.08f*sinf(phase),0,scale*(.7f+.04f*phase)},scale*.63f,true);
            glEnd();
            glPopAttrib();
        }
    }
    for (auto& b:shots) if (b.life) {
        if (b.type==39) {
            glPushMatrix();
            glTranslatef(b.pos.x,b.pos.z,-b.pos.y);
            pc_weapons::drawCharge();
            glPopMatrix();
            continue;
        }
        glDisable(GL_TEXTURE_2D);
        glBegin(GL_TRIANGLES);
        if (b.type==51) burst(b.pos,(.35f+(18-b.life)*.15f)*(b.radius>0 ? fminf(b.radius,25)/8 : 1),b.life>10);
        else if (b.type==37) {
            col::Hit wall;
            float range=cast(b.pos,b.pos+b.velocity*5.1f,wall) ? wall.t*5.1f : 5.1f;
            for (int j=1;j<=8;j++) {
                float d=.6f*j+.04f*(9-b.life);
                if (d<range) burst(b.pos+b.velocity*d,.13f+d*.095f,(j+b.life)%2);
            }
        } else {
            burst(b.pos,.15f,true);
            burst(b.pos-b.velocity*.006f,.12f,false);
        }
        glEnd();
        glColor3ub(255,255,255);
        glEnable(GL_TEXTURE_2D);
    }
}
}
