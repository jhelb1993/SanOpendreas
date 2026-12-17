#include "platform/pc/police.h"
#include "platform/pc/radar.h"
#include "platform/pc/pedestrians.h"
#include "audio/aepedaudio.h"
#include "platform/pc/car.h"
#include "game/collision.h"
#include "game/player.h"
#include "platform/pc/population.h"
#include "game/popcycle.h"
#include "platform/pc/scm.h"
#include "game/scm_vm.h"
#include "game/zones.h"
#include "mem/mem.h"
extern "C" {
#include "tools/portable/pedpath.h"
}
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace pc_ped {
namespace {
struct Node {
    float x,y,z;
    unsigned first,count,area;
};
struct Area {
    Node* nodes;
    pedpath_link* links;
    unsigned base,count;
    float left,right,bottom,top;
} areas[64];
struct Ped {
    State state;
    Node *from,*to;
    int type,partner,timer,cooldown,response,combatTicks,swingDelay;
    bool fightsBack;
    int gang=-1,scanDelay=0;
    float escapeX,escapeY;
    anim::Player player;
} people[Capacity];
pedparse_ide_entry defs[Models];
int job,types[Models],loaded;
int temper[Models],gangLoaded[GangCount],gangTypes[GangCount][GangSkins];
unsigned lastUse[Models],serial,groupSeed;
uint32_t memberships[Models];
unsigned ticks,seed=7,temperSeed=17;
bool fightsBack(int type) {
    // Keep combat traits independent of path choice and ambient spawn order.
    temperSeed=1664525*temperSeed+1013904223;
    return int((temperSeed>>8)%100)<temper[type];
}
unsigned pick(unsigned n) {
    seed=1664525*seed+1013904223;
    return (seed>>8)%n;
}

// CPopulation: build a small resident mix from everyday urban groups.
void definitions(original_world& world,bool lowEnd) {
    uint8_t* data=nullptr;
    size_t bytes=0,n=0;
    if (!gamefiles_read_file(&world.files,"data/peds.ide",&data,&bytes)) return;
    pedparse_ide_entry* entries=nullptr;
    pedparse_ide((char*)data,bytes,&entries,&n);
    free(data);
    mem::Scratch scratch;
    auto* names=(pedparse_named_model*)scratch.alloc(n*sizeof(pedparse_named_model));
    if (names && n && n<=65535 && gamefiles_read_file(&world.files,"data/pedgrp.dat",&data,&bytes)) {
        for (unsigned i=0;i<n;i++) {
            memcpy(names[i].name,entries[i].model,sizeof names[i].name);
            names[i].index=i;
        }
        // pedparse_groups resolves names with binary search.
        qsort(names,n,sizeof(*names),[](const void* a,const void* b) {
            return strcmp(((const pedparse_named_model*)a)->name,((const pedparse_named_model*)b)->name);
        });
        pedparse_group_member* members=nullptr;
        size_t count=0;
        uint16_t groups=0;
        pedparse_groups((char*)data,bytes,names,n,57,1,&members,&count,&groups);
        // Shuffle separately from path decisions. Repeated group entries
        // must not give a model multiple places in the resident pool.
        unsigned rng=unsigned(std::chrono::steady_clock::now().time_since_epoch().count());
        const int limit=lowEnd ? 20 : Civilians;
        // CPopulation groups 42..49. Groups 50 and 51 alias the Aztecas.
        for (int gang=0;gang<GangCount;gang++) {
            int base=Civilians+gang*GangSkins,slots=0;
            for (size_t i=0;i<count && slots<(lowEnd ? 2 : GangSkins);i++) {
                if (members[i].group!=peddata::pedGroupOf(18+gang,0)) continue;
                auto& e=entries[members[i].index];
                if (strncmp(e.type,"GANG",4)) continue;
                bool unique=true;
                for (int k=0;k<slots;k++) if (defs[base+k].id==e.id) unique=false;
                if (unique) defs[base+slots++]=e;
            }
        }
        int used=0;
        size_t total=count;
        while (count && used<limit) {
            rng=1664525*rng+1013904223;
            size_t i=(rng>>8)%count;
            auto member=members[i];
            members[i]=members[--count];
            members[count]=member;
            // Skip farmers, beachgoers and specialist groups.
            if (member.group==9 || member.group==10 || member.group>22) continue;
            auto& e=entries[member.index];
            if (strcmp(e.type,"CIVMALE") && strcmp(e.type,"CIVFEMALE")) continue;
            bool unique=true;
            for (int k=0;k<used;k++) if (defs[k].id==e.id) unique=false;
            if (unique) defs[used++]=e;
        }
        groupSeed=rng;
        // A model can belong to several city and occupation groups.
        for (size_t i=0;i<total;i++) if (members[i].group<23) {
            for (int k=0;k<used;k++) if (defs[k].id==entries[members[i].index].id)
                memberships[k]|=1u<<members[i].group;
        }
        free(members);
        free(data);
    }
    for (size_t i=0;i<n;i++) if (entries[i].id==pc_police::Model) defs[pc_police::Skin]=entries[i];
    free(entries);
    // Use the original fear and temper scores. Missing profiles are neutral.
    for (auto& chance:temper) chance=50;
    if (gamefiles_read_file(&world.files,"data/pedstats.dat",&data,&bytes)) {
        pedparse_stat_entry* stats=nullptr;
        size_t count=0;
        pedparse_stats((char*)data,bytes,&stats,&count);
        free(data);
        for (int i=0;i<Models;i++) for (size_t j=0;j<count;j++) {
            if (strcmp(defs[i].stat,stats[j].name)) continue;
            temper[i]=int(fmax(0,fmin(100,50+stats[j].values[3]-stats[j].values[2])));
            break;
        }
        free(stats);
    }
}

void paths(original_world& world,int index) {
    char path[64];
    snprintf(path,sizeof path,"data/Paths/NODES%d.DAT",index);
    uint8_t* data=nullptr;
    size_t bytes=0,count=0;
    if (!gamefiles_read_file(&world.files,path,&data,&bytes)) return;
    pedpath_node* nodes=nullptr;
    const double bounds[]={-4096,-4096,4096,4096};
    pedpath_parse(data,bytes,bounds,0,&nodes,&count);
    free(data);
    if (!count || count>65536) { free(nodes); return; }
    auto& a=areas[index];
    unsigned total=0;
    for (unsigned i=0;i<count;i++) total+=nodes[i].link_count;
    a.nodes=(Node*)mem::alloc(sizeof(Node)*count+sizeof(pedpath_link)*total,mem::TAG_WORLD);
    if (!a.nodes) { free(nodes); return; }
    a.links=(pedpath_link*)(a.nodes+count);
    a.count=count;
    a.base=nodes[0].index; // Vehicle nodes precede pedestrian nodes in each area.
    a.left=a.bottom=4096;
    a.top=a.right=-4096;
    unsigned offset=0;
    for (unsigned i=0;i<count;i++) {
        auto& n=nodes[i];
        auto& p=a.nodes[i];
        p={n.x*.125f,n.y*.125f,n.z*.125f,offset,n.link_count,unsigned(index)};
        for (unsigned k=0;k<n.link_count;k++) a.links[offset++]=n.links[k];
        a.left=fminf(a.left,p.x); a.right=fmaxf(a.right,p.x);
        a.bottom=fminf(a.bottom,p.y); a.top=fmaxf(a.top,p.y);
    }
    free(nodes);
}

Node* nextNode(Node& node,Node* previous) {
    if (!node.count) return nullptr;
    unsigned first=pick(node.count);
    for (unsigned k=0;k<node.count;k++) {
        auto link=areas[node.area].links[node.first+(first+k)%node.count];
        if (link.area>=64) continue;
        auto& a=areas[link.area];
        unsigned i=link.node-a.base;
        if (i>=a.count) continue;
        auto* target=a.nodes+i;
        if (target!=previous && hypotf(target->x-node.x,target->y-node.y)>.55f) return target;
    }
    return previous;
}

float distance(float x,float y) { return hypotf(x-player::g.x,y-player::g.y); }

void ground(State& p,float z) {
    col::Hit hit;
    if (distance(p.x,p.y)<12 && col::groundAt(p.x,p.y,z+.65f,z-.9f,hit) && hit.nz>.65f)
        z=hit.z;
    p.z=z;
}

void stopPair(Ped& p) {
    if (p.partner<0) return;
    auto& q=people[p.partner];
    q.partner=p.partner=-1;
    q.timer=p.timer=0;
    q.cooldown=p.cooldown=600;
}

// CPopCycle::FindNewPedType. Fill the largest deficit in the local
// strength distribution. Leave room for ordinary walkers and drivers.
int gangForSpawn(int limit,int count,int& mate) {
    const auto& rules=pc_scm::rules();
    bool only=rules.war.gangsOnly();
    if (!rules.war.random || (!only && !count && limit>2)) return -1;
    auto* zone=pc_pop::currentZone();
    auto* row=pc_pop::current();
    int total=0,active=0,live[GangCount]{};
    for (auto& p:people) if (p.state.model && p.gang>=0) {
        ++live[p.gang];
        ++active;
    }
    if (zone) for (int g=0;g<GangCount;g++) if (gangLoaded[g]) total+=zone->gang[g];
    if (!only && !total) return -1;
    int quota=only ? limit : (limit*(total>50 ? 50 : total)*(row ? row->percGang : 100)+5000)/10000;
    if (rules.gangWars && zone && (zone->gang[0] || zone->gang[1] || zone->gang[2]))
        quota=int(fmaxf(quota,zone->grove() ? 2 : 3));
    if (active>=quota) return -1;
    int best=-1,score=-100000;
    for (int g=0;g<GangCount;g++) {
        if (!gangLoaded[g] || (!only && live[g]>=gangLoaded[g])) continue;
        int strength=total ? zone->gang[g] : 1;
        if (!strength) continue;
        int deficit=strength*quota-live[g]*(total ? total : GangCount);
        if (deficit>score) { best=g; score=deficit; }
    }
    if (best>=0 && (quota-active<2 || (!only && gangLoaded[best]-live[best]<2))) mate=-1;
    return best;
}

int gangSkin(int gang) {
    int uses[Models]{};
    for (auto& p:people) if (p.state.model && p.gang==gang) ++uses[p.type];
    int best=gangTypes[gang][0];
    for (int i=1;i<gangLoaded[gang];i++) {
        int t=gangTypes[gang][i];
        if (uses[t]<uses[best] || (uses[t]==uses[best] && lastUse[t]<lastUse[best])) best=t;
    }
    lastUse[best]=++serial;
    return best;
}

void spawn(int slot,int mate,int gang) {
    auto& player=player::g;
    Node *from=nullptr,*to=nullptr;
    float best=1000;
    for (auto& a:areas) {
        if (!a.count || player.x+65<a.left || player.x-65>a.right ||
            player.y+65<a.bottom || player.y-65>a.top) continue;
        for (unsigned i=0;i<a.count;i++) {
            Node& n=a.nodes[i];
            float d=distance(n.x,n.y);
            if (d<(ticks<120 ? 10 : 24) || d>64 || fabsf(n.z-player.z)>7) continue;
            float score=d+pick(ticks ? 55 : 3);
            if (score>=best) continue;
            bool clear=true;
            for (auto& q:people) if (q.state.model && hypotf(q.state.x-n.x,q.state.y-n.y)<5) clear=false;
            for (auto& c:pc_car::cars) if (c.exists && hypotf(c.x-n.x,c.y-n.y)<4) clear=false;
            if (!clear) continue;
            Node* b=nextNode(n,nullptr);
            if (!b || (mate>=0 && hypotf(b->x-n.x,b->y-n.y)<2)) continue;
            best=score; from=&n; to=b;
        }
    }
    if (!from) return;
    float heading=atan2f(from->x-to->x,to->y-from->y);
    for (int j=0;j<(mate>=0 ? 2 : 1);j++) {
        auto& p=people[j ? mate : slot];
        p={};
        p.gang=gang;
        p.type=gang<0 ? chooseSkin() : gangSkin(gang);
        p.fightsBack=gang>=0 || fightsBack(p.type);
        p.partner=j ? slot : mate;
        p.from=j ? to : from; p.to=j ? from : to;
        p.state={defs[p.type].id,from->x-j*1.35f*sinf(heading),from->y+j*1.35f*cosf(heading),
                 from->z,heading+j*3.14159265f,0,mate>=0 ? Chat : Walk};
        scriptWallet(int(&p-people)+2,5+int((temperSeed>>16)%46));
        ground(p.state,from->z);
        if (mate>=0) p.timer=300;
        animate(p.type,p.state.motion,p.player,true);
        anim::advance(p.player,pick(45));
    }
}

bool clearPath(const State& s) {
    const auto& cj=player::g;
    if (fabsf(s.z-cj.z)>1) return false;
    float a[]={cj.x,cj.y,cj.z+1},b[]={s.x,s.y,s.z+1};
    col::Hit hit;
    return !col::castSegment(a,b,hit);
}

// TASK_KILL_CHAR_ON_FOOT stays active between swings. Losing sight or
// stepping outside punch range does not immediately restore the path task.
bool fight(Ped& p) {
    auto& s=p.state;
    const auto& cj=player::g;
    float dx=cj.x-s.x,dy=cj.y-s.y,d=hypotf(dx,dy);
    if (!p.combatTicks || pc_scm::rules().ignoresPlayer(false) || cj.health<=0 || pc_car::current().occupied ||
        player::isSwimming() || d>25 || fabsf(cj.z-s.z)>3) {
        p.response=0;
        p.timer=0;
        return false;
    }
    --p.combatTicks;
    if (p.swingDelay) --p.swingDelay;
    s.heading=atan2f(-dx,dy);
    Motion before=s.motion;
    if (d<1.65f && clearPath(s)) {
        s.speed=0;
        if (!p.swingDelay && !pc_vehicle_busy()) {
            s.motion=Counter;
            p.timer=19;
            p.swingDelay=52;
            p.combatTicks=12*60;
        } else s.motion=Idle;
    } else {
        s.motion=Run;
        s.speed=4.25f;
        float step=s.speed/60.f/fmaxf(.01f,d);
        float x=s.x+dx*step,y=s.y+dy*step;
        pc_car::separate(x,y,s.z);
        col::pushSphere(x,y,s.z+.75f,col::PED_RADIUS);
        col::Hit hit;
        if (col::groundAt(x,y,s.z+.5f,s.z-.9f,hit) && hit.nz>.6f) {
            s.x=x; s.y=y; s.z=hit.z;
        }
    }
    animate(p.type,s.motion,p.player,before!=s.motion);
    return true;
}

void advance(Ped& p) {
    auto& s=p.state;
    if (s.motion==Down) {
        anim::advance(p.player,1);
        ++p.timer;
        return;
    }
    if (s.motion==Hurt || s.motion==Counter) {
        const auto& cj=player::g;
        bool close=!pc_scm::rules().ignoresPlayer(false) && cj.health>0 && !pc_car::current().occupied && !pc_vehicle_busy() &&
                   !player::isSwimming() && distance(s.x,s.y)<1.65f && clearPath(s);
        anim::advance(p.player,1);
        if (s.motion==Counter && p.timer==10 && close &&
            (s.x-cj.x)*sinf(s.heading)+(cj.y-s.y)*cosf(s.heading)>0)
            scriptHit(1,8,false);
        if (--p.timer>0) return;
        if (p.response<0 && fight(p)) return;
        p.escapeX=sinf(s.heading);
        p.escapeY=-cosf(s.heading);
        s.motion=p.response>0 ? Run : Idle;
        p.timer=p.response>0 ? p.response : 40;
        animate(p.type,s.motion,p.player,true);
        return;
    }
    if (s.motion==Pulled || s.motion==Rise) {
        if (!anim::advance(p.player,1)) return;
        if (s.motion==Pulled) {
            // CAR_jackedLHS ends 2.25 m left and .81 m behind the door.
            s.x+=-2.25f*cosf(s.heading)+.81f*sinf(s.heading);
            s.y+=-2.25f*sinf(s.heading)-.81f*cosf(s.heading);
            ground(s,s.z);
            s.motion=Rise;
        } else {
            s.motion=Run;
            p.escapeX=-cosf(s.heading); p.escapeY=-sinf(s.heading);
            p.timer=95;
        }
        animate(p.type,s.motion,p.player,true);
        return;
    }
    if (p.gang>=0 && !p.response) {
        if (p.scanDelay) --p.scanDelay;
        else if ((ticks+unsigned(&p-people))%30==0 && !pc_scm::rules().ignoresPlayer(false) &&
                 pc_scm::runtime().relationships().get(7+p.gang,0)==scm::Attitudes::Hate &&
                 !pc_car::current().occupied && player::g.health>0 && distance(s.x,s.y)<12 && clearPath(s)) {
            p.scanDelay=300+pick(300);
            if (pick(7)<2) {
                int h=int(&p-people)+2;
                respond(h,true,0);
                alertGang(h);
            }
        }
    }
    if (p.response<0 && fight(p)) return;
    Motion before=s.motion;
    if (p.cooldown) --p.cooldown;
    // Step away from the projected lane of an approaching vehicle.
    for (auto& c:pc_car::cars) {
        if (!c.exists || c.noCollision || fabsf(c.speed)<2 || fabsf(c.z-s.z)>2) continue;
        float dx=s.x-c.x,dy=s.y-c.y,si=sinf(c.heading),co=cosf(c.heading);
        float t=(dy*co-dx*si)/c.speed,side=dx*co+dy*si;
        if (t<0 || t>1.5f || fabsf(side)>2) continue;
        stopPair(p);
        p.escapeX=copysignf(1,side)*co;
        p.escapeY=copysignf(1,side)*si;
        s.motion=Run;
        p.timer=46;
        break;
    }
    if (p.partner>=0 && (!p.timer || distance(s.x,s.y)<1.5f)) stopPair(p);
    if (p.timer) --p.timer;
    if (!p.timer) s.motion=Walk;
    else if (p.partner>=0) {
        // Alternate speaker and listener while both face their partner.
        bool first=&p<&people[p.partner];
        s.motion=first==(p.timer>150) ? Chat : Idle;
    }
    if (!p.to && s.motion!=Run) {
        s.motion=Idle; s.speed=0;
        animate(p.type,Idle,p.player,before!=Idle);
        return;
    }
    float dx=p.to ? p.to->x-s.x : 0,dy=p.to ? p.to->y-s.y : 0;
    if (s.motion==Walk && hypotf(dx,dy)<.32f) {
        auto* next=nextNode(*p.to,p.from);
        p.from=p.to; p.to=next;
        dx=p.to->x-s.x; dy=p.to->y-s.y;
        if (pick(10)==0) { s.motion=Idle; p.timer=45+pick(100); }
    }
    if (s.motion==Run) { dx=p.escapeX; dy=p.escapeY; }
    s.speed=s.motion==Run ? 3.9f : s.motion==Walk ? 1.3f : 0;
    if (s.speed>0) {
        float n=fmaxf(.001f,hypotf(dx,dy));
        dx/=n; dy/=n;
        auto avoid=[&](float x,float y,float z) {
            float u=x-s.x,v=y-s.y;
            if (fabsf(z-s.z)>1.5f || u*u+v*v>1.4f || u*dx+v*dy<=0) return;
            float side=(u*dy-v*dx)>0 ? -1.f : 1.f;
            float old=dx;
            dx+=dy*side; dy-=old*side;
        };
        avoid(player::g.x,player::g.y,player::g.z);
        for (auto& q:people) if (&p!=&q && q.state.model && q.state.health) avoid(q.state.x,q.state.y,q.state.z);
        s.heading=atan2f(-dx,dy);
        float x=s.x-sinf(s.heading)*s.speed/60,y=s.y+cosf(s.heading)*s.speed/60;
        pc_car::separate(x,y,s.z);
        if (distance(x,y)<10) col::pushSphere(x,y,s.z+.75f,col::PED_RADIUS);
        s.x=x; s.y=y;
    }
    if (!p.to || s.motion==Run) { ground(s,s.z); animate(p.type,s.motion,p.player,s.motion!=before); return; }
    float len=hypotf(p.to->x-p.from->x,p.to->y-p.from->y);
    float t=fminf(1,hypotf(s.x-p.from->x,s.y-p.from->y)/len);
    ground(s,p.from->z+(p.to->z-p.from->z)*t);
    animate(p.type,s.motion,p.player,s.motion!=before);
}

void meet() {
    for (int i=0;i<Capacity;i++) {
        auto& a=people[i];
        if (!a.state.model || a.cooldown || a.state.motion!=Walk) continue;
        for (int j=i+1;j<Capacity;j++) {
            auto& b=people[j];
            if (a.gang!=b.gang || !b.state.model || b.cooldown || b.state.motion!=Walk) continue;
            if (a.to!=b.from || a.from!=b.to || fabsf(a.state.z-b.state.z)>.4f) continue;
            float dx=b.state.x-a.state.x,dy=b.state.y-a.state.y;
            float d=hypotf(dx,dy);
            if (d<1 || d>1.8f || pick(4)) continue;
            a.partner=j; b.partner=i;
            a.timer=b.timer=300;
            a.state.heading=atan2f(-dx,dy);
            b.state.heading=atan2f(dx,-dy);
            break;
        }
    }
}

void draw(const unsigned char light[3]) {
    drawCash();
    pc_police::draw(light);
    for (auto& p:people) if (p.state.model) render(p.type,p.state,p.player,light);
}
}

int chooseSkin() {
    if (!loaded) return -1;
    // Prefer unused faces, then the least recently assigned among ties.
    int uses[Models]{};
    for (auto& p:people) if (p.state.model) ++uses[p.type];
    for (auto& c:pc_car::cars)
        if (c.exists && c.traffic && c.driverSkin>=0) ++uses[c.driverSkin];
    int best=types[0];
    for (int i=1;i<loaded;i++) {
        int t=types[i];
        if (uses[t]<uses[best] || (uses[t]==uses[best] && lastUse[t]<lastUse[best])) best=t;
    }
    // CPopCycle::PickARandomGroupOfOtherPeds. Only draw from groups
    // represented among the least-used skins. Keep the oldest as fallback.
    if (auto* row=pc_pop::current()) {
        auto& p=player::g;
        int city=zones::cityAt(p.x,p.y,p.z)-1;
        unsigned total=0;
        for (int g=0;g<9;g++) {
            if (!row->group[g]) continue;
            unsigned bit=1u<<peddata::pedGroupOf(g,city);
            int candidate=-1;
            for (int i=0;i<loaded;i++) {
                int t=types[i];
                if (uses[t]!=uses[best] || !(memberships[t]&bit)) continue;
                if (candidate<0 || lastUse[t]<lastUse[candidate]) candidate=t;
            }
            if (candidate<0) continue;
            total+=row->group[g];
            groupSeed=1664525*groupSeed+1013904223;
            if ((groupSeed>>8)%total<row->group[g]) best=candidate;
        }
    }
    lastUse[best]=++serial;
    return best;
}

bool drawDriver(int id,const unsigned char light[3]) {
    if (pc_police::driver(id+1)) { seated(pc_police::Skin,light); return true; }
    int skin=pc_car::cars[id].driverSkin;
    if (skin<0) return false;
    seated(skin,light);
    return true;
}

void pullDriver(int id,float x,float y,float z,float heading) {
    if (!loaded) return;
    // Return the driver to the nearest usable footpath after recovery.
    Node *from=nullptr,*to=nullptr;
    float best=100;
    for (auto& a:areas) {
        if (!a.count || x+best<a.left || x-best>a.right || y+best<a.bottom || y-best>a.top) continue;
        for (unsigned i=0;i<a.count;i++) {
            auto& n=a.nodes[i];
            float d=hypotf(x-n.x,y-n.y);
            if (d>=best || fabsf(n.z-z)>5) continue;
            if (Node* b=nextNode(n,nullptr)) { best=d; from=b; to=&n; }
        }
    }
    Ped* slot=nullptr;
    float far=-1;
    for (auto& p:people) {
        if (!p.state.model) { slot=&p; break; }
        float d=distance(p.state.x,p.state.y);
        if (d>far && p.state.motion!=Pulled && p.state.motion!=Rise) { slot=&p; far=d; }
    }
    if (!slot) return;
    if (slot->state.model) {
        pc_radar::forgetChar(int(slot-people)+2);
        stopPair(*slot);
    }
    auto& p=*slot;
    p={};
    auto& skin=pc_car::cars[id].driverSkin;
    p.type=skin>=0 ? skin : chooseSkin();
    skin=-1;
    p.fightsBack=fightsBack(p.type);
    p.partner=-1;
    p.from=from; p.to=to;
    p.state={defs[p.type].id,x,y,z,heading,0,Pulled};
    scriptWallet(int(slot-people)+2,5+int((temperSeed>>16)%46));
    animate(p.type,Pulled,p.player,true);
}

static State* findState(int h) {
    if (auto* patrol=pc_police::officer(h)) return patrol->cop.model ? &patrol->cop : nullptr;
    if (h<2 || h>Capacity+1) return nullptr;
    auto& s=people[h-2].state;
    return s.model ? &s : nullptr;
}

const State* lookup(int h) { return findState(h); }

int actorType(int h) {
    if (h==1) return 0;
    if (!lookup(h)) return -1;
    if (pc_police::officer(h)) return 6;
    auto& p=people[h-2];
    return p.gang>=0 ? 7+p.gang : !strcmp(defs[p.type].type,"CIVFEMALE") ? 5 : 4;
}

void alertGang(int h) {
    if (h<2 || h>Capacity+1 || pc_scm::rules().ignoresPlayer(false)) return;
    auto& victim=people[h-2];
    if (victim.gang<0) return;
    for (auto& ally:people) {
        if (&ally==&victim || ally.gang!=victim.gang || !ally.state.health || ally.response) continue;
        auto& s=ally.state;
        if (hypotf(s.x-victim.state.x,s.y-victim.state.y)>12 || !clearPath(s)) continue;
        respond(int(&ally-people)+2,true,0);
    }
}

int target(float heading,float range) {
    int best=0;
    const float fx=-sinf(heading),fy=cosf(heading);
    for (int i=0;i<Capacity+pc_police::Capacity;i++) {
        const auto& s=i>=Capacity ? pc_police::patrols[i-Capacity].cop : people[i].state;
        if (!s.model || !s.health || s.motion==Seated || s.motion==Pulled || s.motion==Rise) continue;
        float dx=s.x-player::g.x,dy=s.y-player::g.y,d=hypotf(dx,dy);
        if (d>=range || dx*fx+dy*fy<.6f*d || !clearPath(s)) continue;
        best=i+2;
        range=d;
    }
    return best;
}

void strike(float heading,int damage) {
    if (int h=target(heading,1.65f)) {
        if (const auto* s=lookup(h)) aeped::pedHit({s->x,s->y,s->z+1});
        // Keep the same temperament for repeated hits on this civilian.
        scriptHit(h,damage,pc_police::officer(h) || people[h-2].fightsBack);
    }
}

void addArmour(int h,int amount) {
    if (auto* s=findState(h))
        s->armour=int(fmaxf(0,fminf(100,float(s->armour)+amount)));
}

void setCash(int h,int amount) {
    if (!pc_police::officer(h) && lookup(h)) people[h-2].state.cash=amount;
}

void setRules(int h,uint16_t mask,uint16_t bits) {
    if (auto* state=findState(h)) state->rules=(state->rules&~mask)|(bits&mask);
}

void setMaxHealth(int h,int hp) {
    auto* s=findState(h);
    if (!s || hp<=0) return;
    s->maxHealth=hp;
    if (s->health>hp) s->health=hp;
}

void setHealth(int h,int hp) {
    auto* state=findState(h);
    if (!state) return;
    if (state->maxHealth && hp>state->maxHealth) hp=state->maxHealth;
    if (auto* patrol=pc_police::officer(h)) {
        if (hp>=state->health && state->health) state->health=hp;
        else patrol->hurt(hp);
        return;
    }
    auto& p=people[h-2];
    auto& s=p.state;
    if (hp>=s.health) {
        if (!s.health && hp>0) { s.motion=Idle; p.timer=1; animate(p.type,Idle,p.player,true); }
        s.health=hp;
        return;
    }
    stopPair(p);
    s.health=hp>0 ? hp : 0;
    if (!s.health) s.cash=0;
    s.heading=atan2f(s.x-player::g.x,player::g.y-s.y);
    s.speed=0;
    s.motion=s.health ? Hurt : Down;
    p.timer=s.health ? 17 : 0;
    p.response=0;
    animate(p.type,s.motion,p.player,true);
}

void respond(int h,bool fight,int ms) {
    if (pc_police::officer(h)) return;
    auto* state=lookup(h);
    if (!state || !state->health) return;
    auto& p=people[h-2];
    stopPair(p);
    p.response=fight ? -1 : int(fminf(600,ms*.06f));
    p.combatTicks=fight ? 12*60 : 0;
    p.swingDelay=0;
}

void separate(float& x,float& y,float z) {
    for (auto& p:people) {
        auto& s=p.state;
        if (!s.model || !s.health || s.motion==Pulled || fabsf(s.z-z)>1.5f) continue;
        float dx=x-s.x,dy=y-s.y,d=hypotf(dx,dy);
        if (d>0 && d<.65f) { x=s.x+dx*.65f/d; y=s.y+dy*.65f/d; }
    }
}

void tick(bool lowEnd) {
    int count=0,first=-1,second=-1;
    const int limit=pc_pop::limit(lowEnd);
    for (int i=0;i<Capacity;i++) {
        auto& p=people[i];
        if (p.state.model) {
            float d=distance(p.state.x,p.state.y);
            if ((!p.state.health && p.timer>=600) || d>90 || (count>=limit && d>16)) {
                pc_radar::forgetChar(i+2);
                stopPair(p);
                p={};
            }
            else { ++count; advance(p); }
        }
        if (!p.state.model) {
            if (first<0) first=i;
            else if (second<0) second=i;
        }
    }
    if (ticks%15==0) meet();
    if (ticks%12==0 && count<limit) {
        int mate=count+1<limit ? second : -1;
        int gang=gangForSpawn(limit,count,mate);
        if (gang>=0) spawn(first,mate,gang);
        else if (loaded && !pc_scm::rules().war.gangsOnly())
            spawn(first,count==0 || pick(5)==0 ? mate : -1,-1);
    }
    ++ticks;
}
}

extern "C" int pc_peds_step(pc_world_view* view) {
    using namespace pc_ped;
    if (!job) definitions(view->world,view->low_end);
    else if (job<=Models) {
        int i=job-1;
        if (defs[i].id) {
            if (i==pc_police::Skin) pc_police::ready=loadModel(view->world,i,defs[i]);
            else if (i>=Civilians) {
                int g=(i-Civilians)/GangSkins;
                if (loadModel(view->world,i,defs[i])) gangTypes[g][gangLoaded[g]++]=i;
            }
            else if (loadModel(view->world,i,defs[i])) types[loaded++]=i;
            else fprintf(stderr,"Civilian unavailable: %s\n",defs[i].model);
        }
    } else if (job<=Models+64) paths(view->world,job-Models-1);
    else if (job==Models+65) pc_pop::loadCycle(*view);
    else if (job==Models+66) pc_pop::loadZones(view->world);
    else {
        for (auto& c:pc_car::cars)
            if (c.exists && c.traffic && c.driverSkin<0 && c.type!=pc_police::Cruiser)
                c.driverSkin=chooseSkin();
        int gangModels=0;
        for (int n:gangLoaded) gangModels+=n;
        if (loaded || gangModels) view->draw_peds=draw;
        fprintf(stderr,"Pedestrians: %d civilian and %d gang models loaded\n",loaded,gangModels);
        return 1;
    }
    ++job;
    return 0;
}

extern "C" void pc_peds_close(pc_world_view* view) {
    using namespace pc_ped;
    view->draw_peds=nullptr;
    for (auto& p:people) p={};
    for (auto& a:areas) { mem::free(a.nodes); a={}; }
    for (auto& d:defs) d={};
    pc_police::reset();
    releaseModels();
    for (auto& c:pc_car::cars) c.driverSkin=-1;
    for (auto& age:lastUse) age=0;
    for (auto& n:gangLoaded) n=0;
    for (auto& mask:memberships) mask=0;
    pc_pop::close();
    serial=0;
    job=loaded=ticks=0;
    seed=7; temperSeed=17;
}
