#include "platform/pc/police.h"
#ifdef __3DS__
#include "platform/3ds/pack.h"
#endif
#include "platform/pc/population.h"
#include "platform/pc/car.h"
#include "game/player.h"
#include "platform/pc/scm.h"
#include "game/scm_rules.h"
#include "platform/pc/road_rules.h"
#include <GL/gl.h>
#include "mem/mem.h"
extern "C" {
#include "tools/portable/pedpath.h"
}
#include <stdio.h>
#include <stdlib.h>

namespace pc_car {
namespace {
struct Node {
    peddata::PathNode p;
    pedpath_link links[15];
    bool signal;
};
struct Area {
    Node* nodes;
    unsigned count;
    float left,right,bottom,top;
};
struct Driver {
    Node *from,*to,*next;
    veh::TrafficRoute route;
    unsigned stopped;
    Junction junction;
    Passing pass;
};
Area areas[64];
Driver drivers[Capacity],pendingPatrol;
unsigned loaded,ticks,seed=1;
unsigned spawnPhase;

struct Head { int id; float x,y,z; };
// CTrafficLights: local lamp centres in the original DFFs.
constexpr Head heads[]={
    {1283,-7.1f,-.47f,2.63f},{1284,-11.f,-.75f,2.5f},{1315,-3.f,-.65f,3.f},
    {1350,-3.24f,-.07f,5.37f},{1351,.09f,-.17f,2.75f},{1352,-.26f,.03f,4.39f}
};
const Head* head(int id) {
    for (const auto& h:heads) if (h.id==id) return &h;
    return nullptr;
}

// Mark junctions once per loaded area, without retaining a second IPL index.
void signals(Area& area,const original_world& world) {
#ifdef __3DS__
    (void)world;
    unsigned count;
    const auto *places=vita::worldPlaces(count);
    for (unsigned i=0;i<count;++i) {
        const auto& in=places[i];
        if (in.model<1283 || in.model>1352) continue;
        const auto* h=head(in.model);
        if (!h) continue;
        // Packed transforms use (east,up,-north), including the basis.
        const auto* m=in.matrix;
        if (m[12]<area.left-32 || m[12]>area.right+32 ||
            -m[14]<area.bottom-32 || -m[14]>area.top+32) continue;
        float x=m[12]+h->x*m[0]-h->y*m[8], y=-m[14]-h->x*m[2]+h->y*m[10], z=m[13]+h->z;
#else
    for (size_t i=0;i<world.instance_count;i++) {
        const auto& in=world.instances[i];
        const auto* t=in.transform;
        if (in.area || t[0]<area.left-32 || t[0]>area.right+32 ||
            t[1]<area.bottom-32 || t[1]>area.top+32) continue;
        auto* h=head(in.model);
        if (!h) continue;
        double m[9];
        ipl_rotation(t[3],t[4],t[5],t[6],m);
        float x=t[0]+h->x*m[0]+h->y*m[3],y=t[1]+h->x*m[1]+h->y*m[4],z=t[2]+h->z;
#endif
        for (unsigned j=0;j<area.count;j++) {
            auto& p=area.nodes[j].p;
            if (p.numLinks<3 || p.flags) continue;
            float dx=x-p.x*.125f,dy=y-p.y*.125f,dz=z-p.z*.125f;
            if (dz>=1 && dz<=9 && dx*dx+dy*dy<=400) area.nodes[j].signal=true;
        }
    }
}

unsigned randomIndex(unsigned n) {
    seed=1664525u*seed+1013904223u;
    return (seed>>8)%n;
}

Node* link(const Node& a,int i,bool emergency=false) {
    auto key=a.links[i];
    if (key.area>=64 || key.node>=areas[key.area].count) return nullptr;
    auto* b=areas[key.area].nodes+key.node;
    return (b->p.flags & (emergency ? 6 : 7)) ? nullptr : b;
}

// CCarCtrl route choice. Prefer straight roads but occasionally turn at junctions.
Node* onward(Node& a,Node& b,bool chase=false) {
    Node* best=nullptr;
    float score=chase ? -10000.f : -2.f;
    float x=b.p.x-a.p.x,y=b.p.y-a.p.y;
    float length=hypotf(x,y);
    for (int i=0;i<b.p.numLinks;i++) {
        Node* n=link(b,i,chase);
        if (!n || n==&a) continue;
        float u=n->p.x-b.p.x,v=n->p.y-b.p.y;
        float len=hypotf(u,v);
        if (len<8) continue;
        float dot=(x*u+y*v)/(length*len);
        if (!chase && dot<-.65f) continue;
        float value=chase ? dot*.25f+(u*(player::g.x-b.p.x*.125f)+v*(player::g.y-b.p.y*.125f))/len
                          : dot+randomIndex(160)*.01f;
        if (value>score) { best=n; score=value; }
    }
    return best;
}

float distance2(float x,float y) {
    x-=player::g.x; y-=player::g.y;
    return x*x+y*y;
}

float elevation(const Driver& d,const Car& car) {
    return d.route.height(d.from->p,d.to->p,car.x,car.y)+
           veh::TrafficRoute::surfaceOffset+modelFor(car.type).rideHeight;
}

void spawn(int slot) {
    const auto& p=player::g;
    unsigned first=randomIndex(64);
    for (unsigned j=0;j<64;j++) {
        auto& area=areas[(first+j)%64];
        if (!area.count || area.left>p.x+125 || area.right<p.x-125 ||
            area.bottom>p.y+125 || area.top<p.y-125) continue;
        unsigned start=randomIndex(area.count);
        for (unsigned i=0;i<area.count;i++) {
            auto& a=area.nodes[(start+i)%area.count];
            if (a.p.flags || !a.p.numLinks || distance2(a.p.x*.125f,a.p.y*.125f)>125*125) continue;
            auto* b=link(a,randomIndex(a.p.numLinks));
            Driver d{};
            if (!b || !d.route.segment(a.p,b->p)) continue;
            d.from=&a; d.to=b; d.next=onward(a,*b);
            if (!d.next) continue;
            Car c{};
            c.x=(a.p.x+b->p.x)*.0625f+d.route.laneX;
            c.y=(a.p.y+b->p.y)*.0625f+d.route.laneY;
            float r=distance2(c.x,c.y);
            if (r<32*32 || r>125*125) continue;
            c.type=randomIndex(pc_police::Cruiser);
            int tries=0;
            while (tries<pc_police::Cruiser && (!modelFor(c.type).ide.id ||
                   pc_scm::rules().traffic.blocked(modelFor(c.type).ide.id))) {
                c.type=(c.type+1)%pc_police::Cruiser;
                ++tries;
            }
            if (tries==pc_police::Cruiser) return;
            c.z=elevation(d,c);
            if (fabsf(c.z-p.z)>16) continue;
            bool clear=true;
            for (const auto& other:cars)
                if (other.exists && hypotf(other.x-c.x,other.y-c.y)<12) clear=false;
            if (!clear) continue;
            c.heading=atan2f(a.p.x-b->p.x,b->p.y-a.p.y);
            c.exists=c.traffic=true;
            c.rules|=scm::EntityRules::ProvidesCover;
            c.speed=4;
            c.paint=1+randomIndex(4);
            c.driverSkin=pc_ped::chooseSkin();
            drivers[slot]=d;
            resetDamage(slot);
            cars[slot]=c;
            return;
        }
    }
}

void advance(int i,float r) {
    auto& c=cars[i];
    auto& d=drivers[i];
    if (!c.health || (c.supported && !c.contacts)) { c.speed=0; ++d.stopped; return; }
    bool chase=c.mission==2 && pc_police::driver(i+1);
    auto& route=d.route;
    float x=route.targetX-c.x,y=route.targetY-c.y;
    // A blended turn can bypass the lane endpoint. Also check its normal plane.
    if (x*x+y*y<9 || x*(route.bx-route.ax)+y*(route.by-route.ay)<=0) {
        if (!d.next) { c.speed=0; ++d.stopped; return; }
        d.junction={}; d.pass={};
        d.from=d.to; d.to=d.next;
        route.segment(d.from->p,d.to->p);
        d.next=onward(*d.from,*d.to,chase);
        x=route.targetX-c.x; y=route.targetY-c.y;
    }
    float remaining=x*x+y*y;
    float bend=route.lookAhead(d.next ? &d.next->p : nullptr,remaining,x,y);
    float wanted=chase ? c.cruise : veh::streetSpeed(i%3)*75;
    wanted*=1-.15f*c.flatCount();
    if (remaining<196) wanted/=1+bend;
    bool east=fabsf(route.laneY)>fabsf(route.laneX);
    if (!chase || c.style!=2) wanted=fminf(wanted,d.junction.limit(ticks,east,d.to->signal,remaining,c.speed));
    if (chase && r<20*20) wanted=fminf(wanted,fmaxf(0,(sqrtf(r)-9)*1.5f));
    float offset=d.pass.steer(c,route,remaining,d.junction.waiting,i%3);
    if (d.pass.target) {
        // Aim at a point a few metres ahead on the parallel lane.
        float rx=route.laneX/1.35f,ry=route.laneY/1.35f;
        float across=(route.targetX-c.x)*rx+(route.targetY-c.y)*ry+offset;
        x=rx*across-ry*5; y=ry*across+rx*5;
    }
    float s=sinf(c.heading),co=cosf(c.heading);
    auto yieldTo=[&](float px,float py,float pz,float gap,float width) {
        float dx=px-c.x,dy=py-c.y;
        float ahead=dy*co-dx*s;
        if (ahead>0 && fabsf(dx*co+dy*s)<width && fabsf(pz-c.z)<2)
            wanted=fminf(wanted,fmaxf(0,(ahead-gap)*1.2f));
    };
    for (const auto& b:cars)
        if (b.exists && !b.noCollision && &b!=&c) {
            if (d.pass.target && !d.pass.returning && &b==&cars[d.pass.target-1]) continue;
            yieldTo(b.x,b.y,b.z,6,2.25f);
        }
    if (!current().occupied) yieldTo(player::g.x,player::g.y,player::g.z,3.5f,1.55f);
    Car next=c;
    float turn=remainderf(atan2f(-x,y)-c.heading,6.2831853f);
    steerTraffic(next,wanted,turn,chase);
    applyAirResistance(next);
    float travel=next.speed/60;
    next.x-=travel*sinf(next.heading);
    next.y+=travel*cosf(next.heading);
    next.z=elevation(d,next);
    next.pitch=atan2f((d.to->p.z-d.from->p.z)*.125f,route.length);
    if (r<100) {
        if (!trafficSuspension(next,c)) next.z=c.z;
    } else {
        next.contacts=0;
        next.roll=next.vertical=next.pitchRate=next.rollRate=0;
        next.supported=false;
    }
    if (!contact(next,c)) {
        next.spin=remainderf(c.spin+2*travel/modelFor(c.type).ide.wheel_front,6.2831853f);
        c=next;
    }
    d.stopped=!d.junction.waiting && c.speed<.1f ? d.stopped+1 : 0;
}
}

bool loadRoads(original_world& world) {
    if (loaded>=64) return true;
    char path[64];
    snprintf(path,sizeof path,"data/Paths/NODES%u.DAT",loaded);
    auto& area=areas[loaded++];
    uint8_t* data=nullptr;
    size_t length=0,count=0;
    pedpath_node* nodes=nullptr;
    const double bounds[]={-4096,-4096,4096,4096};
    if (!gamefiles_read_file(&world.files,path,&data,&length)) return false;
    pedpath_parse(data,length,bounds,1,&nodes,&count);
    free(data);
    if (count && count<=65536)
        area.nodes=(Node*)mem::zalloc(count*sizeof(Node),mem::TAG_WORLD);
    if (area.nodes) {
        area.count=count;
        area.left=area.bottom=4096;
        area.right=area.top=-4096;
        for (unsigned i=0;i<count;i++) {
            auto& n=area.nodes[i];
            const auto& src=nodes[i];
            n.p.x=src.x; n.p.y=src.y; n.p.z=src.z;
            n.p.flags=(src.flags>>5)&7; // closed roads, roadblocks and water
            n.p.numLinks=src.link_count;
            for (int j=0;j<src.link_count;j++) n.links[j]=src.links[j];
            area.left=fminf(area.left,src.x*.125f);
            area.right=fmaxf(area.right,src.x*.125f);
            area.bottom=fminf(area.bottom,src.y*.125f);
            area.top=fmaxf(area.top,src.y*.125f);
        }
        signals(area,world);
    }
    free(nodes);
    return false;
}

void clearRoads() {
    for (auto& area:areas) { mem::free(area.nodes); area={}; }
    for (auto& d:drivers) d={};
    loaded=ticks=spawnPhase=0;
    seed=1;
}

void trafficStep(bool lowEnd) {
    const auto& policy=pc_scm::rules();
    const int limit=int(fminf(Capacity-1,(lowEnd ? 5 : 8)*policy.carDensity+.5f));
    int count=0,slot=-1,farSlot=-1;
    float farthest=35*35;
    stepProps();
    stepDamage();
    pc_police::tick();
    for (int i=0;i<Capacity;i++) {
        auto& c=cars[i];
        if (c.exists && !c.occupied && c.noCollision) {
            freeMotion(c);
            if (c.traffic) ++count;
            continue;
        }
        if (c.exists && !c.occupied && c.stage==Stage::Free && c.coast) {
            coastStep(c);
            if (c.traffic) ++count;
            continue;
        }
        if (!i) continue;
        if (pc_police::driver(i+1)) { advance(i,distance2(c.x,c.y)); continue; }
        if (c.stage!=Stage::Free) { if (c.traffic) ++count; continue; }
        if (c.occupied && c.traffic && c.doorSeat) {
            advance(i,0);
            ++count;
            continue;
        }
        if (c.exists && !c.occupied) {
            float r=distance2(c.x,c.y);
            if (c.traffic) {
                if (r>160*160 || (r>35*35 && drivers[i].stopped>600)) c={};
                else {
                    advance(i,r);
                    ++count;
                    if (r>farthest) { farthest=r; farSlot=i; }
                }
            } else if (drivers[i].from && r>160*160) {
                c={};
                drivers[i]={};
                if (selected==i) selected=0;
            }
        }
        if (!c.exists) { drivers[i]={}; slot=i; }
    }
    if (count>limit && farSlot>=0) {
        cars[farSlot]={};
        drivers[farSlot]={};
    }
    // Preserve the desktop 20-tick cadence at normal density.
    constexpr unsigned period=20*scm::WorldRules::RateUnit;
    if (!policy.carRate) spawnPhase=0;
    else {
        if (!ticks) spawnPhase=period-scm::WorldRules::RateUnit;
        spawnPhase+=policy.carRate;
        if (spawnPhase>=period) {
            spawnPhase-=period;
            if (slot>=0 && count<limit) spawn(slot);
        }
    }
    ++ticks;
}
}

// Called with the placement matrix active, after the original pole mesh.
extern "C" void pc_draw_signal(int id,const float* matrix) {
    using namespace pc_car;
    const auto* h=head(id);
    if (!h) return;
    auto light=veh::trafficPhase(ticks,fabsf(matrix[2])>fabsf(matrix[0]));
    glDisable(GL_TEXTURE_2D);
    if (light==veh::Light::Green) glColor3ub(45,255,82);
    else if (light==veh::Light::Amber) glColor3ub(255,190,12);
    else glColor3ub(255,35,21);
    float z=h->z+(light==veh::Light::Green ? -.26f : light==veh::Light::Red ? .26f : 0);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(h->x,z,-h->y);
    for (int i=0;i<=12;i++) {
        float a=i*6.2831853f/12;
        glVertex3f(h->x+.135f*cosf(a),z+.135f*sinf(a),-h->y);
    }
    glEnd();
}

namespace pc_police {
bool plan(pc_car::Car& spawn) {
    using namespace pc_car;
    if (modelFor(Cruiser).ide.id!=Vehicle || pc_scm::rules().traffic.blocked(Vehicle)) return false;
    bool free=false;
    for (const auto& c:cars) if (!c.exists) free=true;
    if (!free) return false;
    const auto& p=player::g;
    float best=1e6f;
    for (auto& area:areas) {
        if (area.left>p.x+145 || area.right<p.x-145 || area.bottom>p.y+145 || area.top<p.y-145) continue;
        for (unsigned i=0;i<area.count;i++) {
            auto& a=area.nodes[i];
            if ((a.p.flags & 6) || distance2(a.p.x*.125f,a.p.y*.125f)>145*145) continue;
            for (int j=0;j<a.p.numLinks;j++) {
                Node* b=link(a,j,true);
                Driver d{};
                if (!b || !d.route.segment(a.p,b->p)) continue;
                d.from=&a; d.to=b;
                Car c{};
                c.type=Cruiser;
                c.x=(a.p.x+b->p.x)*.0625f+d.route.laneX;
                c.y=(a.p.y+b->p.y)*.0625f+d.route.laneY;
                float r=distance2(c.x,c.y);
                if (r<60*60 || r>120*120) continue;
                c.z=elevation(d,c);
                if (fabsf(c.z-p.z)>6 || !offCamera(c.x,c.y,c.z,5)) continue;
                c.heading=atan2f(a.p.x-b->p.x,b->p.y-a.p.y);
                float toward=(p.y-c.y)*cosf(c.heading)-(p.x-c.x)*sinf(c.heading);
                float score=sqrtf(r)-toward*.82f+fabsf(c.z-p.z);
                if (toward<0 || score>=best || pc_pop::noCops(c.x,c.y)) continue;
                bool clear=true;
                for (auto& other:cars) if (other.exists && hypotf(c.x-other.x,c.y-other.y)<(other.type==Cruiser ? 38 : 10)) clear=false;
                if (!clear) continue;
                d.next=onward(a,*b,true);
                if (!d.next) continue;
                best=score;
                pendingPatrol=d;
                spawn=c;
            }
        }
    }
    return best<1e6f;
}
void assign(Patrol& patrol,int h) {
    using namespace pc_car;
    patrol.unit=h;
    auto& c=cars[h-1];
    drivers[h-1]=pendingPatrol;
    c.paint=5;
    c.speed=7;
    c.traffic=true;
    patrol.cop.motion=pc_ped::Seated;
}
}
