#include "game/vehicle_types.h"
#include "platform/pc/script_world.h"
#include "game/world.h"
#include "platform/pc/police.h"
#include "platform/pc/police_chase.h"
#ifdef __3DS__
#include "platform/3ds/pack.h"
#endif
#include "platform/pc/population.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/car.h"
#include "game/player.h"
#include "game/collision.h"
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
    unsigned stopped,legTicks;
    int stars,reverse,barrierTicks;
    unsigned responseTicks;
    float incidentX,incidentY;
    float shuffleX,shuffleY,rideX,rideY;
    bool direct;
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

// CPathFind::SwitchRoadsOffInArea. Preserve the source flags across restores.
bool closed(const Node& node,bool emergency=false) {
    auto path=node.p;
    pc_scm::rules().traffic.paths.apply(path,true);
    return (path.flags & (emergency ? 6 : 7))!=0;
}

Node* link(const Node& a,int i,bool emergency=false) {
    auto key=a.links[i];
    if (key.area>=64 || key.node>=areas[key.area].count) return nullptr;
    auto* b=areas[key.area].nodes+key.node;
    return closed(*b,emergency) ? nullptr : b;
}

// CCarCtrl route choice. Prefer straight roads but occasionally turn at junctions.
Node* onward(Node& a,Node& b,bool chase=false,Car* car=nullptr) {
    Node* best=nullptr;
    float score=chase ? -10000.f : -2.f;
    float x=b.p.x-a.p.x,y=b.p.y-a.p.y;
    float length=hypotf(x,y);
    // A pedestrian can double back after the next link was chosen.
    // Permit the return lane only when the target is well behind the
    // junction. Avoid alternating between two nodes at a blocked corner.
    bool reverse=false;
    if (chase && !current().occupied) {
        float dx=player::g.x-b.p.x*.125f,dy=player::g.y-b.p.y*.125f;
        reverse=dx*x+dy*y<-.8f*length*fmaxf(25,hypotf(dx,dy));
    }
    for (int i=0;i<b.p.numLinks;i++) {
        Node* n=link(b,i,chase);
        if (!n || (n==&a && !reverse)) continue;
        float u=n->p.x-b.p.x,v=n->p.y-b.p.y;
        float len=hypotf(u,v);
        if (len<8) continue;
        if (car && car->avoidTransitions && fabsf(float(n->p.z)-b.p.z)>len*.3f) continue;
        float dot=(x*u+y*v)/(length*len);
        if (!chase && dot<-.65f) continue;
        float value=chase ? dot*.25f+(u*(player::g.x-b.p.x*.125f)+v*(player::g.y-b.p.y*.125f))/len
                          : dot+(car && car->routeRandom.seeded ? car->routeRandom.next()%160 : randomIndex(160))*.01f;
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
            if (!a.p.numLinks || distance2(a.p.x*.125f,a.p.y*.125f)>125*125 || closed(a)) continue;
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
            c.type=chooseTrafficType(randomIndex(65536));
            if (c.type<0) return;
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

bool riotSignals() {
    const auto& p=player::g;
    return veh::riotTraffic(pc_scm::rules().riots,p.x,p.y,p.z) && !mp_playing();
}

// Match the DS path follower. Test the crossing centre, independent of
// lane offsets and the steering lookahead used for turns.
bool crossTraffic(int i,float s,float co,bool signal) {
    const auto* node=drivers[i].to;
    const auto& c=cars[i];
    for (int j=0;j<Capacity;++j) {
        const auto& b=cars[j];
        if (j==i || !b.exists || b.noCollision || !b.inArea(world::area()) || fabsf(b.z-c.z)>3) continue;
        const float dx=b.x-node->p.x*.125f,dy=b.y-node->p.y*.125f;
        const float d2=dx*dx+dy*dy;
        if (d2>121) continue;
        const float bx=-sinf(b.heading),by=cosf(b.heading);
        const bool routed=b.traffic || b.order.driver;
        if (veh::crossingPriority(d2,by*co-bx*s,dx*bx+dy*by,
                routed && drivers[j].junction.committed,
                !signal && routed && drivers[j].to==node && j<i,
                b.occupied && b.speed>2)) return true;
    }
    return false;
}

void advance(int i,float r) {
    auto& c=cars[i];
    auto& d=drivers[i];
    if (!c.health || (c.supported && !c.contacts)) { c.speed=0; ++d.stopped; return; }
    using namespace pc_police;
    const bool chase=pursuitMission(c.mission) && driver(i+1);
    if (d.responseTicks) {
        if (!--d.responseTicks || !c.siren || c.health<250) {
            d.responseTicks=0;
            c.siren=false;
        } else if (hypotf(c.x-d.incidentX,c.y-d.incidentY)<6) {
            if (d.responseTicks>300) d.responseTicks=300;
            c.speed=0;
            return;
        }
    }
    if (d.to && closed(*d.to,chase || d.responseTicks)) { c.speed=0; ++d.stopped; return; }
    if (d.from && d.to && (!d.next || closed(*d.next,chase)))
        d.next=onward(*d.from,*d.to,chase,&c);
    const auto& target=current();
    const auto& p=player::g;
    const bool driving=target.occupied;
    const float speed=chase && driving ? magnitude(target) : p.speed;
    const float tx=driving ? target.x : p.x,ty=driving ? target.y : p.y;
    const float dx=tx-c.x,dy=ty-c.y;
    const float distance=chase ? hypotf(dx,dy) : 0;
    const bool moving=driving && speed>=2;
    const bool pullUp=chase && !moving;
    const float s=sinf(c.heading),co=cosf(c.heading);
    const float forward=dy*co-dx*s;
    if (d.barrierTicks) {
        // Release the cross-lane stop if the player passes, turns away,
        // hits the barrier or loses the required wanted level.
        if (chase && moving && p.wantedLevel>=3 && magnitude(c)<.5f &&
            dx*vx(target)+dy*vy(target)<0 && --d.barrierTicks) return;
        d.barrierTicks=0;
    }
    if (chase) {
        if (d.stars!=p.wantedLevel) {
            d.stars=p.wantedLevel;
            c.cruise=cruiseSpeed(d.stars,modelFor(c.type).handling.max_flat);
        }
        if (driving && modelFor(target.type).bike() && (c.mission==RamFar || c.mission==RamClose))
            c.mission=BlockFar;
        // CCarAI::FindSwitchDistanceClose/Far. Keep the lane route while
        // a wall, a height difference or a blind corner separates the cars.
        bool close=distance<=(d.direct ? (driving ? 50 : 60) : 20);
        // A pedestrian may be behind us after a pass or a sudden exit.
        // Turn back along a clear street instead of following the next
        // junction away. Leave room to complete the turn before rerouting.
        if (pullUp && distance<50 && (forward>.8f*distance || (!driving && forward<0)))
            close=true;
        if (!close && moving && distance<40)
            close=vx(target)*dx+vy(target)*dy<-.65f*speed*distance;
        if (close) {
            float a[]={c.x,c.y,c.z+.45f},b[]={tx,ty,p.z+(driving ? .45f : 1.f)};
            col::Hit wall;
            close=fabsf(a[2]-b[2])<3 && !col::castSegment(a,b,wall);
        }
        if (close!=d.direct) {
            d.direct=close;
            d.pass={}; d.junction={}; d.reverse=0;
            if (c.mission!=HandbrakeStop)
                c.mission=c.mission<=RamClose ? (close ? RamClose : RamFar) : (close ? BlockClose : BlockFar);
        }
    } else { d.direct=false; d.reverse=0; }
    auto& route=d.route;
    float x=route.targetX-c.x,y=route.targetY-c.y;
    // A blended turn can bypass the lane endpoint. Also check its normal plane.
    if (x*x+y*y<9 || x*(route.bx-route.ax)+y*(route.by-route.ay)<=0) {
        if (chase && !driving && !d.direct) d.next=onward(*d.from,*d.to,true);
        if (!d.next && chase) d.next=d.from;
        if (!d.next) { c.speed=0; ++d.stopped; return; }
        d.junction={}; d.pass={};
        d.from=d.to; d.to=d.next;
        route.segment(d.from->p,d.to->p);
        d.next=onward(*d.from,*d.to,chase,&c);
        x=route.targetX-c.x; y=route.targetY-c.y;
    }
    float remaining=x*x+y*y;
    float bend=route.lookAhead(d.next ? &d.next->p : nullptr,remaining,x,y);
    float wanted=chase ? chaseSpeed(c.cruise,p.wantedLevel,hypotf(distance,(driving ? target.z : p.z)-c.z),driving,speed) : c.order.driver ? c.cruise : veh::streetSpeed(i%3)*75;
    if (d.direct) {
        x=dx; y=dy;
        if (moving) {
            // Lead a crossing target. A blocking car aims ahead of the
            // bonnet, a ram mission aims for the vehicle itself.
            float lead=pursuit::intercept(distance,wanted,speed,c.mission==RamClose);
            x+=vx(target)*lead; y+=vy(target)*lead;
            if (c.mission==HandbrakeStop && distance<10 &&
                dx*vx(target)+dy*vy(target)<0) wanted=0;
        }
    } else if (remaining<196) wanted/=1+bend;
    // Use planar stopping distance after the 3D pursuit speed check.
    const bool brakingForExit=pullUp && d.direct;
    if (pullUp) wanted=pursuit::approachSpeed(wanted,distance,driving,d.direct,c.aiTraction);
    wanted*=1-.15f*c.flatCount();
    bool east=fabsf(route.laneY)>fabsf(route.laneX);
    if (d.to->p.numLinks>=3 && !d.direct && !d.responseTicks && c.style!=3) {
        const bool signal=d.to->signal && !riotSignals();
        const bool blocked=!d.junction.committed && remaining<=121 && crossTraffic(i,s,co,signal);
        wanted=fminf(wanted,d.junction.limit(ticks,east,signal && obeySignals(c.style),remaining,blocked));
    } else d.junction={};
    float offset=d.direct || c.convoy ? 0 : d.pass.steer(c,route,remaining,d.junction.waiting,i%3);
    if (!d.direct) {
        const float shift=c.lane.scale(d.pass.target!=0)-1.f;
        x+=route.laneX*shift;
        y+=route.laneY*shift;
    }
    if (!c.convoy && d.pass.target) {
        // Aim at a point a few metres ahead on the parallel lane.
        float rx=route.laneX/1.35f,ry=route.laneY/1.35f;
        float across=(route.targetX-c.x)*rx+(route.targetY-c.y)*ry+offset;
        x=rx*across-ry*5; y=ry*across+rx*5;
    }
    auto yieldTo=[&](float px,float py,float pz,float gap,float width) {
        float dx=px-c.x,dy=py-c.y;
        float ahead=dy*co-dx*s;
        wanted=veh::yieldSpeed(wanted,ahead,dx*co+dy*s,pz-c.z,gap,width);
    };
    for (const auto& b:cars)
        if (b.exists && !b.noCollision && &b!=&c) {
            if (d.direct && driving && &b==&target) continue;
            if (!c.convoy && d.pass.target && !d.pass.returning && &b==&cars[d.pass.target-1]) continue;
            yieldTo(b.x,b.y,b.z,6,2.25f);
        }
    if (!driving && !brakingForExit) yieldTo(player::g.x,player::g.y,player::g.z,3.5f,1.55f);
    Car next=c;
    next.brakeLights=c.speed>wanted+.5f || (d.junction.waiting && wanted==0);
    float turn=remainderf(atan2f(-x,y)-c.heading,6.2831853f);
    if (brakingForExit && distance<=(driving ? 9.f : 7.f)) {
        // Already in arrest range. Hold the heading even when the target
        // passes the bumper or the line trace clips a nearby street prop.
        wanted=turn=0;
        d.reverse=0;
        next.brakeLights=true;
    } else if (d.direct) {
        if (fabsf(turn)>1.1f) wanted=fminf(wanted,6.f);
        if (d.reverse) {
            --d.reverse;
            wanted=-4;
            turn=-turn;
        }
        next.brakeLights=c.speed>wanted+.5f;
    }
    steerTraffic(next,wanted,turn,chase,brakingForExit);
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
    } else if (d.direct && !d.reverse && c.speed>=0) {
        d.reverse=moving && distance<6 ? 3 : 48;
    }
    d.stopped=!d.junction.waiting && c.speed<.1f ? d.stopped+1 : 0;
}

// Find a nearby road link heading towards a distant objective. Cache the
// waypoint for half a second, then reconsider as the lead car changes course.
bool roadLeg(Driver& d,Car& c,float dx,float dy,bool wander) {
    float best=25*25;
    Node *from=nullptr,*to=nullptr;
    const float scale=12/fmaxf(1,hypotf(dx,dy));
    for (const auto& area:areas) {
        if (!area.count || area.left>c.x+25 || area.right<c.x-25 ||
            area.bottom>c.y+25 || area.top<c.y-25) continue;
        for (unsigned i=0;i<area.count;i++) {
            auto& a=area.nodes[i];
            float x=a.p.x*.125f-c.x,y=a.p.y*.125f-c.y;
            if (fabsf(a.p.z*.125f-c.z)>4 || x*x+y*y>625 || closed(a)) continue;
            for (int j=0;j<a.p.numLinks;j++) {
                auto* b=link(a,j);
                if (!b) continue;
                float u=b->p.x*.125f-c.x,v=b->p.y*.125f-c.y;
                float dist=hypotf(u,v);
                if (dist<4 || (!wander && u*dx+v*dy<=0)) continue;
                float score=x*x+y*y-scale*(u*dx+v*dy)/dist;
                if (score<best && hypotf(b->p.x-a.p.x,b->p.y-a.p.y)>=8) {
                    best=score; from=&a; to=b;
                }
            }
        }
    }
    d.from=from; d.to=to;
    if (to) {
        d.route.segment(from->p,to->p);
        if (wander) d.next=onward(*from,*to,false,&c);
    }
    return to!=nullptr;
}

// A rider who has stopped in contact with another bike must be able to
// walk it back out. Reject new contacts and any step towards the blocker.
bool shuffleStep(Car& step,const Car& bike) {
    if (!settle(step)) return false;
    if (!overlaps(step,bike)) return true;
    for (const auto& other:cars) {
        if (&other==&bike || !other.exists || !touching(step,other)) continue;
        if (!touching(bike,other)) return false;
        const float dx=step.x-bike.x,dy=step.y-bike.y;
        if (dx*(bike.x-other.x)+dy*(bike.y-other.y)<=0) return false;
    }
    return true;
}

void advanceOrder(int i) {
    auto& c=cars[i];
    const auto& o=c.order;
    auto& d=drivers[i];
    const auto* driver=pc_ped::lookup(o.driver);
    // TASK_CAR_DRIVE_TO_COORD can direct the player while a script owns control.
    const bool playerDriver=o.driver==1;
    const bool seated=playerDriver
        ? c.occupied && !c.doorSeat && !pc_scm::controlEnabled() && scm::coordinateMission(c.mission)
        : driver && driver->health && driver->car==i+1 && driver->seat==-1 &&
          driver->area==world::area() && (!c.occupied || c.doorSeat);
    if (!c.exists || !c.health || !seated) {
        c.stopOrder();
        return;
    }
    if (c.stage!=Stage::Free || (!playerDriver && driver->frozen) || !c.cruise) { c.speed=0; return; }
    const float s=sinf(c.heading),co=cosf(c.heading);
    if (c.mission==1) {
        if (!d.from && !roadLeg(d,c,-s,co,true)) { c.stopOrder(); return; }
        advance(i,distance2(c.x,c.y));
        return;
    }
    const float from[]={c.x,c.y};
    scm::EscortGoal goal{o.x,o.y,c.cruise};
    const Car* lead=nullptr;
    const bool formation=scm::formationMission(c.mission);
    const bool coords=scm::coordinateMission(c.mission);
    if (coords) {
        const float distance=hypotf(o.x-c.x,o.y-c.y);
        float radius=o.opcode==0x02C2 ? .6f : o.opcode==0x0704 ? 3.f : o.opcode==0x00A7 ? 2.f : 1.f;
        if (distance<radius) { c.stopOrder(); return; }
        goal.speed=fminf(goal.speed,distance);
    } else {
        const auto* person=o.target< -1 ? pc_ped::lookup(-o.target) : nullptr;
        if (o.target< -1 && (!person || !person->health || person->area!=driver->area)) {
            c.stopOrder(); return;
        }
        int ride=o.target>0 ? o.target : person ? person->car : current().occupied ? selected+1 : 0;
        if (ride) lead=&cars[ride-1];
        if ((lead && (lead==&c || !lead->exists || !lead->health)) ||
            (!lead && !person && player::g.health<=0)) { c.stopOrder(); return; }
        const float pos[]={lead ? lead->x : person ? person->x : player::g.x,
                           lead ? lead->y : person ? person->y : player::g.y};
        float heading=lead ? lead->heading : person ? person->heading : player::g.heading;
        const float right[]={cosf(heading),sinf(heading)},forward[]={-right[1],right[0]};
        if (formation && lead) {
            float gap=fmaxf(o.gap,5+.7f*c.speed);
            goal=scm::escortGoal(scm::formationSide(c.mission),from,pos,right,forward,lead->speed/50,gap);
            goal.speed=fminf(goal.speed,c.cruise);
        } else {
            const float velocity[]={lead ? vx(*lead)/50 : 0,lead ? vy(*lead)/50 : 0};
            const int m=c.mission;
            goal=scm::pursuitGoal(m==54 || m==61 ? 15 : m==55 || m==60 ? 16 : m,
                                  from,pos,forward,velocity,c.cruise);
            if (m==60 || m==61) {
                float side=(c.x-goal.x)*right[0]+(c.y-goal.y)*right[1]>=0 ? 5 : -5;
                goal.x+=side*right[0]; goal.y+=side*right[1];
            }
        }
    }
    float x=goal.x-c.x,y=goal.y-c.y;
    if (goal.speed>0 && x*x+y*y>float(c.directDistance)*c.directDistance && c.mission!=9 && c.mission!=14) {
        if (!d.legTicks) { roadLeg(d,c,x,y,false); d.legTicks=30; }
        --d.legTicks;
        if (d.to) {
            float u=d.route.targetX-c.x,v=d.route.targetY-c.y;
            if (u*u+v*v>6 && u*x+v*y>0) { x=u; y=v; }
            else d.legTicks=0;
        }
    } else d.legTicks=0;
    const bool cyclist=coords && modelFor(c.type).ide.type==vehdata::VEH_BMX;
    if (cyclist && !playerDriver && goal.speed>0 && c.engineOn()) {
        // A stopped rider can put a foot down and shuffle sideways. Choose
        // the less crowded side once and keep it until clear of the queue.
        // A rejected contact can leave residual wheel speed on a stationary
        // bike. Measure actual travel and finish the chosen sidestep.
        const float dxRide=c.x-d.rideX,dyRide=c.y-d.rideY;
        d.rideX=c.x; d.rideY=c.y;
        constexpr float minStep=.45f/60;
        if (d.stopped<=60 && dxRide*dxRide+dyRide*dyRide>minStep*minStep) d.stopped=0;
        else if (++d.stopped>60) {
            if (d.stopped==61) {
                float best=-100;
                d.shuffleX=d.shuffleY=0;
                for (int k=0;k<12;k++) {
                    float angle=k*.52359878f;
                    float dx=cosf(angle),dy=sinf(angle);
                    float score=dy*co-dx*s;
                    Car probe=c;
                    for (int j=1;j<=6;j++) {
                        probe.x+=dx*.5f; probe.y+=dy*.5f;
                        if (!shuffleStep(probe,c)) break;
                        score+=1;
                    }
                    if (score<=best) continue;
                    best=score;
                    d.shuffleX=dx*.033f; d.shuffleY=dy*.033f;
                }
            }
            if (d.stopped>=150) { d.stopped=0; d.legTicks=0; }
            Car step=c;
            step.speed=0;
            step.x+=d.shuffleX;
            step.y+=d.shuffleY;
            if (shuffleStep(step,c)) c=step;
            return;
        }
    }
    float obstacle=12,avoid=0;
    for (const auto& b:cars) {
        if (&b==&c || !b.exists || b.noCollision || fabsf(b.z-c.z)>2 || (&b==lead && !formation)) continue;
        float dx=b.x-c.x,dy=b.y-c.y,ahead=dy*co-dx*s;
        // Two cyclists can pass side by side on the same lane.
        const bool bikes=modelFor(c.type).bike() && modelFor(b.type).bike();
        const float side=dx*co+dy*s;
        if (cyclist && ahead>0 && ahead<obstacle && fabsf(side)<(bikes ? 1.f : 2.f) &&
            fabsf(b.speed)<1 && ahead<hypotf(x,y)) {
            // Steer past slow traffic before the following controller stops the
            // bike. Keep contact resolution active throughout the manoeuvre.
            obstacle=ahead;
            avoid=copysignf(atan2f((bikes ? 1.4f : 3.f)-fabsf(side),ahead),side);
            goal.speed=fminf(goal.speed,4.f);
            continue;
        }
        if (ahead>0 && fabsf(side)<(bikes ? .85f : 2.25f))
            goal.speed=fminf(goal.speed,50*scm::followingSpeed(goal.speed/50,ahead,bikes ? 2.f : 5.f,c.speed/50,
                (vy(b)*co-vx(b)*s)/50,c.style,false));
    }
    float turn=goal.speed>0 ? remainderf(atan2f(-x,y)-c.heading,6.2831853f) : 0;
    if (avoid && goal.speed>0 && fabsf(turn)<fabsf(avoid)) turn=avoid;
    if (fabsf(turn)>1.1f) goal.speed=fminf(goal.speed,5);
    Car next=c;
    next.brakeLights=c.speed>goal.speed+.5f;
    steerTraffic(next,goal.speed,turn,true);
    applyAirResistance(next);
    const float travel=next.speed/60;
    next.x-=travel*sinf(next.heading);
    next.y+=travel*cosf(next.heading);
    if (!trafficSuspension(next,c))
        next.z=d.legTicks && d.to ? elevation(d,next) : c.z;
    if (!contact(next,c)) {
        next.spin=remainderf(c.spin+2*travel/modelFor(c.type).ide.wheel_front,6.2831853f);
        c=next;
    }
}
}

// CPathFind::FindNodeClosestToCoors. Keep only the requested nearest
// open road nodes, including elevation to distinguish stacked roads.
bool closestRoad(float x,float y,float z,int rank,float* out) {
    if (rank<1 || rank>16 || world::area()) return false;
    Node* nodes[16]{};
    float distances[16]{};
    int count=0;
    for (const auto& area:areas) {
        if (!area.count || area.left>x+160 || area.right<x-160 ||
            area.bottom>y+160 || area.top<y-160) continue;
        for (unsigned i=0;i<area.count;i++) {
            auto& a=area.nodes[i];
            float dx=a.p.x*.125f-x,dy=a.p.y*.125f-y,dz=a.p.z*.125f-z;
            float d=dx*dx+dy*dy+dz*dz;
            if (d>160*160 || (count==rank && d>=distances[rank-1]) || closed(a)) continue;
            int k=count<rank ? count++ : rank-1;
            while (k && d<distances[k-1]) {
                nodes[k]=nodes[k-1]; distances[k]=distances[k-1]; --k;
            }
            nodes[k]=&a; distances[k]=d;
        }
    }
    if (count<rank) return false;
    const auto& a=*nodes[rank-1];
    out[0]=a.p.x*.125f; out[1]=a.p.y*.125f; out[2]=a.p.z*.125f; out[3]=0;
    for (int j=0;j<a.p.numLinks;j++) if (auto* b=link(a,j)) {
        float dx=b->p.x-a.p.x,dy=b->p.y-a.p.y;
        if (!dx && !dy) continue;
        out[3]=atan2f(-dx,dy)*57.2957795f;
        if (out[3]<0) out[3]+=360;
        break;
    }
    return true;
}

// CStuckCarCheck. Search a real road leg before changing the vehicle.
bool recoverOnRoad(int slot,int nodes) {
    if (slot<0 || slot>=Capacity) return false;
    auto& c=cars[slot];
    if (!c.exists || !c.health || c.stage!=Stage::Free) return false;
    Driver d{};
    const float dx=-sinf(c.heading),dy=cosf(c.heading);
    if (!roadLeg(d,c,dx,dy,true)) return false;
    for (int step=0;step<=nodes && step<=32;step++) {
        const float x=(d.from->p.x+d.to->p.x)*.0625f+d.route.laneX;
        const float y=(d.from->p.y+d.to->p.y)*.0625f+d.route.laneY;
        const float z=d.route.height(d.from->p,d.to->p,x,y)+veh::TrafficRoute::surfaceOffset;
        col::Hit hit;
        bool safe=col::groundAt(x,y,z+3,z-3,hit) && hit.nz>.65f;
        for (const auto& other:cars)
            if (&other!=&c && other.exists && fabsf(other.z-z)<3 && hypotf(other.x-x,other.y-y)<5) safe=false;
        if (safe && (step==nodes || !d.next || step==32)) {
            c.x=x; c.y=y; c.z=hit.z+modelFor(c.type).rideHeight;
            c.heading=atan2f(d.from->p.x-d.to->p.x,d.to->p.y-d.from->p.y);
            c.speed=c.lateral=c.vertical=c.yawRate=c.pitch=c.roll=c.pitchRate=c.rollRate=0;
            c.supported=false; c.contacts=0; c.groundZ=c.z;
            c.coast=0; c.balanceTicks=c.balanceZ=0;
            if (c.traffic || c.order.driver) drivers[slot]=d;
            return true;
        }
        if (!d.next) break;
        d.from=d.to; d.to=d.next;
        if (!d.route.segment(d.from->p,d.to->p)) break;
        d.next=onward(*d.from,*d.to);
    }
    return false;
}

void Car::stopOrder() {
    if (!order.driver) return;
    if ((mission==60 || mission==61) && pc_ped::ordered(order.driver,0x0713))
        pc_ped::cancel(order.driver);
    drivers[this-cars]={};
    order={};
    mission=0;
    speed=0;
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
            n.p.pad=n.p.flags=(src.flags>>5)&7; // closed roads, roadblocks and water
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

// CCarCtrl::GenerateEmergencyServicesCar. Project the incident onto
// directed lanes, leaving an approach distance ahead of the responder.
bool sendUnit(int type,float x,float y,float z) {
    int slot=1;
    while (slot<Capacity && cars[slot].exists) ++slot;
    if (slot==Capacity) return false;
    Driver chosen{};
    Car car{};
    float best=100*100;
    for (auto& area:areas) {
        if (!area.count || area.left>x+100 || area.right<x-100 || area.bottom>y+100 || area.top<y-100) continue;
        for (unsigned i=0;i<area.count;i++) {
            auto& a=area.nodes[i];
            if (closed(a,true)) continue;
            for (int k=0;k<a.p.numLinks;k++) {
                auto* b=link(a,k,true);
                Driver d{};
                if (!b || !d.route.segment(a.p,b->p)) continue;
                float ax=a.p.x*.125f,ay=a.p.y*.125f;
                float dx=b->p.x*.125f-ax,dy=b->p.y*.125f-ay;
                float len=hypotf(dx,dy);
                if (len<8) continue;
                float t=fminf(1.f-7/len,((x-ax)*dx+(y-ay)*dy)/(len*len)-7/len);
                if (t<0) continue;
                float px=ax+t*dx+d.route.laneX,py=ay+t*dy+d.route.laneY;
                float dz=z<=-100 ? 0 : (a.p.z+(b->p.z-a.p.z)*t)*.125f-z;
                float score=(px-x)*(px-x)+(py-y)*(py-y)+9*dz*dz;
                if (score>=best || distance2(px,py)<25) continue;
                bool clear=true;
                for (const auto& c:cars)
                    if (c.exists && hypotf(c.x-px,c.y-py)<6) clear=false;
                if (!clear) continue;
                d.from=&a; d.to=b;
                d.next=onward(a,*b,false);
                if (!d.next) continue;
                chosen=d; best=score;
                car.x=px; car.y=py; car.heading=atan2f(-dx,dy);
            }
        }
    }
    if (!chosen.from) return false;
    car.type=type;
    car.z=elevation(chosen,car);
    car.exists=car.traffic=car.siren=true;
    car.speed=4;
    car.rules|=scm::EntityRules::ProvidesCover;
    car.driverSkin=pc_ped::chooseSkin();
    chosen.incidentX=x; chosen.incidentY=y;
    chosen.responseTicks=900;
    drivers[slot]=chosen;
    resetDamage(slot);
    cars[slot]=car;
    return true;
}

void trafficStep(bool lowEnd) {
    const auto& policy=pc_scm::rules();
    const int limit=int(fminf(Capacity-1,(lowEnd ? 5 : 8)*policy.carDensity+.5f));
    int count=0,slot=-1,farSlot=-1;
    float farthest=35*35;
    stepProps();
    stepDamage();
    pc_police::tick();
    bool tracked[Capacity]{};
    for (const auto& c:cars) if (c.order.target>0) tracked[c.order.target-1]=true;
    for (int i=0;i<Capacity;i++) {
        auto& c=cars[i];
        if (c.exists && (c.held() || !c.inArea(world::area()))) continue;
        if (c.exists && c.released && !tracked[i] && !c.occupied && c.stage==Stage::Free &&
            !c.order.driver && distance2(c.x,c.y)>160*160) {
            resetDamage(i);
            c={};
        }
        if (c.exists && c.temporary.ticks && !c.occupied && c.health) {
            struct Controls { float steer,accel,brake,pitch; bool handbrake; } pad{};
            c.temporary.controls(pad,c.speed/50);
            c.temporary.tick();
            Car next=c;
            next.speed=pad.handbrake ? c.speed*.8f : c.speed+.12f*(pad.accel-pad.brake);
            next.heading+=pad.steer*next.speed*.002f;
            next.x-=sinf(next.heading)*next.speed/60;
            next.y+=cosf(next.heading)*next.speed/60;
            trafficSuspension(next,c);
            if (!contact(next,c)) c=next;
            continue;
        }
        if (c.order.driver) { advanceOrder(i); continue; }
        if (c.exists && c.type==pc_police::Heli) continue;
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
                if (!tracked[i] && (r>160*160 || (r>35*35 && drivers[i].stopped>600))) c={};
                else {
                    advance(i,r);
                    ++count;
                    if (!tracked[i] && r>farthest) { farthest=r; farSlot=i; }
                }
            } else if (!tracked[i] && drivers[i].from && r>160*160) {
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
            if (policy.streaming && slot>=0 && count<limit) spawn(slot);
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
    auto light=veh::visiblePhase(ticks,fabsf(matrix[2])>fabsf(matrix[0]),riotSignals());
    if (light==veh::Light::Off) return;
    glDisable(GL_TEXTURE_2D);
    if (light==veh::Light::Green) glColor3ub(45,255,82);
    else if (light==veh::Light::Amber) glColor3ub(255,190,12);
    else glColor3ub(255,35,21);
    float z=h->z+(light==veh::Light::Green ? -.26f : light==veh::Light::Red ? .26f : 0);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(h->x,z,-h->y);
    // All lights use the same 12-sided fan in pole-local coordinates.
    struct Ring {
        float x[13],z[13];
        Ring() {
            for (int i=0;i<=12;i++) {
                float a=i*6.2831853f/12;
                x[i]=.135f*cosf(a);
                z[i]=.135f*sinf(a);
            }
        }
    };
    static const Ring ring;
    for (int i=0;i<=12;i++) glVertex3f(h->x+ring.x[i],z+ring.z[i],-h->y);
    glEnd();
}

namespace pc_police {
// CCarCtrl::ChoosePoliceCarModel. Ordinary patrols cover missing assets.
int chooseUnit(int stars,unsigned roll) {
    if (stars==6) {
        int type=roll%2 ? Rhino : Barracks;
        if (available(type)) return type;
        if (available(type==Rhino ? Barracks : Rhino)) return type==Rhino ? Barracks : Rhino;
    }
    if (stars==5 && available(Rancher)) return Rancher;
    if (stars==4 && roll%3==2 && available(Enforcer)) return Enforcer;
    if (stars<3 && bikeShift() && available(Bike)) {
        // Keep a two-seat backup available once a beat officer joins.
        for (auto& patrol:patrols) if (patrol.cop.model && !patrol.unit) return Cruiser;
        return Bike;
    }
    return Cruiser;
}

bool scriptedUnit(float x,float y,float z,float tx,float ty,bool block) {
    using namespace pc_car;
    if (modelFor(Cruiser).ide.id!=Vehicle || pc_scm::rules().traffic.blocked(Vehicle)) return false;
    int slot=-1;
    for (int i=1;i<pc_car::Capacity;i++) {
        const auto& other=cars[i];
        if (!other.exists) slot=i;
        else if (hypotf(other.x-x,other.y-y)<5 && fabsf(other.z-z)<3) return false;
    }
    if (slot<0) return false;
    Car c{};
    c.exists=true; c.type=Cruiser;
    c.x=x; c.y=y; c.z=z+modelFor(Cruiser).rideHeight;
    c.heading=atan2f(x-tx,ty-y);
    c.mission=chooseMission(player::g.wantedLevel,randomIndex(4));
    c.cruise=cruiseSpeed(player::g.wantedLevel,modelFor(Cruiser).handling.max_flat);
    Driver route{};
    if (!roadLeg(route,c,tx-x,ty-y,true)) return false;
    auto* officerPtr=officer(create(x,y,z));
    if (!officerPtr) return false;
    if (block) route.barrierTicks=8*60;
    const auto saved=pendingPatrol;
    pendingPatrol=route;
    resetDamage(slot);
    cars[slot]=c;
    assign(*officerPtr,slot+1);
    pendingPatrol=saved;
    officerPtr->chasing=true;
    return true;
}

bool plan(pc_car::Car& spawn) {
    using namespace pc_car;
    int type=chooseUnit(player::g.wantedLevel,randomIndex(6));
    if (type==Cruiser && (modelFor(Cruiser).ide.id!=Vehicle || pc_scm::rules().traffic.blocked(Vehicle))) return false;
    bool free=false;
    for (const auto& c:cars) if (!c.exists) free=true;
    if (!free) return false;
    const auto& p=player::g;
    const auto& target=current();
    // Aim for an intercept on the road network, including side streets
    // ahead of a fast player. Bound prediction on sharp turns.
    float lead=target.occupied ? pursuit::roadLead(magnitude(target)) : 0;
    float goalX=p.x+lead*vx(target),goalY=p.y+lead*vy(target);
    // CWanted::UpdateWantedLevel roadblock weights. Roll once per
    // reinforcement, not once per lane or frame. Keep one mobile pursuit.
    bool mobile=false,barrier=false;
    for (const auto& officer:patrols) if (officer.unit && !officer.passenger) {
        if (drivers[officer.unit-1].barrierTicks) barrier=true;
        else mobile=true;
    }
    bool tryBlock=mobile && !barrier && target.occupied && magnitude(target)>5 &&
        p.wantedLevel>=3 && randomIndex(100)<unsigned(6*(p.wantedLevel-1));
    float best=1e6f;
    for (auto& area:areas) {
        if (area.left>p.x+145 || area.right<p.x-145 || area.bottom>p.y+145 || area.top<p.y-145) continue;
        for (unsigned i=0;i<area.count;i++) {
            auto& a=area.nodes[i];
            if (distance2(a.p.x*.125f,a.p.y*.125f)>145*145 || closed(a,true)) continue;
            for (int j=0;j<a.p.numLinks;j++) {
                Node* b=link(a,j,true);
                Driver d{};
                if (!b || !d.route.segment(a.p,b->p)) continue;
                d.from=&a; d.to=b;
                Car c{};
                c.type=type;
                c.x=(a.p.x+b->p.x)*.0625f+d.route.laneX;
                c.y=(a.p.y+b->p.y)*.0625f+d.route.laneY;
                float r=distance2(c.x,c.y);
                if (r<60*60 || r>120*120) continue;
                c.z=elevation(d,c);
                if (fabsf(c.z-p.z)>6 || !offCamera(c.x,c.y,c.z,5)) continue;
                c.heading=atan2f(a.p.x-b->p.x,b->p.y-a.p.y);
                float fx=-sinf(c.heading),fy=cosf(c.heading);
                float toward=(goalX-c.x)*fx+(goalY-c.y)*fy;
                if (toward<0 || !offCamera(c.x+fx*8,c.y+fy*8,c.z,5)) continue;
                float score=hypotf(goalX-c.x,goalY-c.y)-toward*.82f+fabsf(c.z-p.z);
                // CRoadBlocks. A single cruiser can span the player's lane
                // if the road ahead is aligned and still out of view.
                if (tryBlock && fabsf(c.z-p.z)<3) {
                    float ux=vx(target)/magnitude(target),uy=vy(target)/magnitude(target);
                    float x=c.x-p.x,y=c.y-p.y;
                    if (x*ux+y*uy>45 && fabsf(x*uy-y*ux)<5 && fx*ux+fy*uy<-.9f) {
                        d.barrierTicks=8*60;
                        c.heading+=1.57079633f;
                        score-=100;
                    }
                }
                if (score>=best || pc_pop::noCops(c.x,c.y)) continue;
                // Prefer another approach over a convoy in the first lane.
                for (auto& other:patrols) if (other.unit && !other.passenger) {
                    float dot=(other.cop.x-p.x)*(c.x-p.x)+(other.cop.y-p.y)*(c.y-p.y);
                    if (dot>.7f*sqrtf(r)*other.distance()) score+=24;
                }
                if (score>=best) continue;
                bool clear=true;
                for (auto& other:cars) if (other.exists && hypotf(c.x-other.x,c.y-other.y)<(groundUnit(other.type) ? 38 : 10)) clear=false;
                if (!clear) continue;
                d.next=onward(a,*b,true);
                if (!d.next) continue;
                best=score;
                pendingPatrol=d;
                spawn=c;
            }
        }
    }
    if (best>=1e6f) return false;
    spawn.mission=chooseMission(p.wantedLevel,randomIndex(4));
    return true;
}
void assign(Patrol& patrol,int h) {
    using namespace pc_car;
    patrol.unit=h;
    auto& c=cars[h-1];
    drivers[h-1]=pendingPatrol;
    drivers[h-1].stars=player::g.wantedLevel;
    c.paint=5;
    c.speed=pendingPatrol.barrierTicks ? 0 : 7;
    c.traffic=true;
    patrol.cop.motion=pc_ped::Seated;
    // CCopPed::CCopPed and CCarAI::AddPoliceCarOccupants.
    auto equip=[&](Patrol& member) {
        auto& s=member.cop;
        s.model=uniform(c.type);
        if (s.model>=285) {
            s.armour=s.model==285 ? 50 : 100;
            s.weapons.give(s.model==285 ? 28 : s.model==286 ? 29 : 31,1000);
        }
    };
    equip(patrol);
    int stars=player::g.wantedLevel;
    if (stars<2 || c.type==Bike || c.type==Rhino || partner(h)) return;
    int active=0;
    for (auto& other:patrols) if (other.pursuing()) ++active;
    int seats=c.type==Enforcer || c.type==Rancher ? 3 : 1;
    for (int seat=1;seat<=seats && active<limits[stars>6 ? 6 : stars].officers;++seat) {
        auto* mate=officer(create(c.x,c.y,c.z));
        if (!mate) break;
        ++active;
        mate->unit=h;
        mate->passenger=seat;
        mate->cop.motion=pc_ped::Seated;
        equip(*mate);
        if (stars>2 && c.type==Cruiser) {
            if (!randomIndex(4)) patrol.cop.weapons.give(25,1000);
            else if (!randomIndex(4)) mate->cop.weapons.give(25,1000);
        }
    }
}
}
