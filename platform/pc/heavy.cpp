#include "platform/pc/street.h"
#include "platform/pc/heavy.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/weapons.h"
#include "platform/pc/police.h"
#include "platform/pc/scm.h"
#include "game/player.h"
#include "game/collision.h"
#include "game/scm_vm.h"
#include "audio/aeaudio.h"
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
void damage(const Projectile& b) {
    const bool flame=b.type==37;
    const float radius=b.radius>0 ? b.radius : 8;
    auto power=[&](Vec pos) {
        Vec d=pos-b.pos;
        float r=d.length();
        if (flame) {
            float along=d.dot(b.velocity);
            if (along<0 || along>5.1f || (d-b.velocity*along).length()>.55f+along*.17f) return 0.f;
        } else if (r>=radius) return 0.f;
        col::Hit wall;
        if (cast(b.pos,pos,wall) && wall.t<.98f) return 0.f;
        return flame ? 12.f : 140.f*(1-r/radius);
    };
    actors([&](int h,Vec pos) {
        if ((flame && h==b.owner) || (mp_playing() && h!=1 && b.owner!=1)) return;
        int hp=int(power(pos)+.5f);
        if (!hp) return;
        if (mp_playing()) mp_game::heavyImpact(b.owner,h,b.type,hp);
        else pc_ped::scriptHit(h,hp,true,b.type,b.owner);
    });
    for (int i=0;i<pc_car::Capacity;i++) {
        auto& c=pc_car::cars[i];
        if (!c.exists || !c.health || !pc_scm::rules().allowsCar({c.rules},scm::EntityRules::proofFor(b.type),b.owner==1)) continue;
        float strength=power(center(c));
        if (flame) {
            const auto& body=pc_car::modelFor(c.type).body;
            for (unsigned j=0;j<body.count && !strength;j++) {
                auto& v=body.spheres[j];
                strength=power(center(c)+rotate({v.x,v.y,v.z},c.heading));
            }
        }
        int hp=int(strength*(flame ? 3 : 9));
        if (!hp) continue;
        if (mp_playing()) { mp_game::heavyCar(i,hp,b.owner); continue; }
        c.health=c.health>hp ? c.health-hp : 0;
        c.playerDamage=b.owner==1;
        auto& log=pc_scm::runtime().damage;
        log.record(scm::Parent::Car,i+1,scm::Parent::Char,b.owner);
        log.setCause(scm::Parent::Car,i+1,b.type);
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
void clear(int actor) {
    if (!actor && flameTime>0) {
        aesound::cancelEvent(FlameEvent,aesound::OWNER_WEAPON);
        flameTime=0;
    }
    if (!actor) elapsed=0;
    for (auto& b:shots) if (!actor || b.owner==actor) b={};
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
void draw() {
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
