#include "platform/pc/script_world.h"
#include "platform/pc/script_tasks.h"
#include "game/scm_follow.h"
#include "platform/pc/script_stream.h"
#include "platform/pc/group_commands.h"
#include "game/combat_rules.h"
#include "platform/pc/fight.h"
#include "src/multiplayer/hit.h"
#include "game/world.h"
#include "game/ped_reaction.h"
#include "platform/pc/multiplayer.h"
#include "multiplayer/coordinates.h"
#include "platform/pc/street.h"
#include "platform/pc/custom_models.h"
#include "game/animstore.h"
#include "platform/pc/weapons.h"
#include "platform/pc/police.h"
#include "platform/pc/radar.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/gait.h"
#include "audio/aepedaudio.h"
#include "platform/pc/vehicle_pose.h"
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
#include <GL/gl.h>
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace pc_ped {
namespace {
struct Node {
    float x,y,z;
    unsigned first,count,area;
    bool closed;
};
struct Area {
    Node* nodes;
    pedpath_link* links;
    unsigned base,count;
    float left,right,bottom,top;
} areas[64];
struct Ped {
    State state;
    int scriptType=-1;
    int decision=0,crimeTicks=0,detentionTicks=0;
    scm::Reaction profile=scm::Reaction::Normal;
    bool walking=false,recruited=false,groupRide=false;
    Node *from,*to;
    int type,partner,timer,cooldown,response,combatTicks,swingDelay;
    bool fightsBack,wave=false;
    int stolenCar=0, pursuit=0, atDoor=0;
    bool resumeTraffic=false, forcedExit=false;
    int gang=-1,scanDelay=0,enemy=0;
    bool passive=false,riding=false,firstBurst=false,reachedRange=false;
    int driveBurst=0;
    scm::Attitudes attitudes{};
    scm::Combat combat{};
    int combo=-1,contact=10,damage=0;
    scm::AimOrder aim{};
    struct Goal {
        scm::FootFollow follow{};
        float radius=.18f,angle{};
        Node *node{},*previous{};
        bool planned{};
    } goal{};
    unsigned blockedScans{};
    bool stay{},escapeAfterExit{},diveActive{};
    float exitGoal[3]{};
    int command=0,remaining=0;
    bool duck=false;
    struct Cover {
        int car,phase,time;
        float x,y,peekX,peekY;
    } cover{};
    int search=0;
    struct Entry { int car,seat,frame; } entry{};
    float escapeX,escapeY;
    anim::Player player;
} people[Capacity];
pedparse_ide_entry defs[Models];
// Only retain the IDE fields needed for a later network stream-in.
struct SkinDef { char model[32],txd[32],type[32]; unsigned char group; uint16_t weakness; } skins[312];

// CAnimManager walkcycle order is walk, run, sprint, idle, road crossing,
// walk start. The first four are the looping on-foot states.
struct WalkGroup { char name[32]; unsigned char slots[4]; };
WalkGroup groups[32];
struct Cycle { unsigned id; animstore::Clip* handle; bool moving; };
Cycle cycles[64];
unsigned groupCount,cycleCount;

unsigned groupIndex(const char* name) {
    for (unsigned i=1;i<=groupCount;i++) if (!strcasecmp(groups[i].name,name)) return i;
    return 0;
}
void readGroups(original_world& world) {
    uint8_t* data=nullptr;
    size_t bytes=0,count=0;
    if (!gamefiles_read_file(&world.files,"data/animgrp.dat",&data,&bytes)) return;
    pedparse_anim_event* events=nullptr;
    pedparse_animgrp((char*)data,bytes,&events,&count);
    free(data);
    WalkGroup* group=nullptr;
    int field=0;
    for (size_t i=0;i<count;i++) {
        const auto& event=events[i];
        if (!event.kind) {
            group=nullptr;
            if (groupCount+1>=sizeof groups/sizeof *groups || strlen(event.name)>=sizeof groups[0].name) continue;
            group=&groups[++groupCount];
            *group={};
            strcpy(group->name,event.name);
            field=0;
        } else if (event.kind==2) group=nullptr;
        else if (group && field<4) {
            static constexpr int motions[]={PC_WALK,PC_RUN,PC_SPRINT,PC_IDLE};
            auto& slot=group->slots[motions[field++]];
            const char* lib=!strcasecmp(group->name,"skate") ? "SKATE:" : "PED:";
            const size_t len=strlen(lib);
            for (unsigned id=1;*mp::animationName(id);id++) {
                const char* full=mp::animationName(id);
                if (strncmp(full,lib,len) || strcasecmp(full+len,event.name)) continue;
                unsigned j=1;
                while (j<=cycleCount && cycles[j].id!=id) ++j;
                if (j>=sizeof cycles/sizeof *cycles) break;
                if (j>cycleCount) cycles[++cycleCount]={id,nullptr,false};
                if (field<=3) cycles[j].moving=true;
                slot=j;
                break;
            }
        }
    }
    free(events);
}

void loadCycleClip(unsigned index) {
    auto& cycle=cycles[index];
    const char* full=mp::animationName(cycle.id);
    const bool skate=!strncmp(full,"SKATE:",6);
    int block=animstore::findBlock(skate ? "skate" : "ped");
    if (skate && block<0) block=animstore::openArchive("skate.ifp");
    if (block>=0) cycle.handle=animstore::acquire(block,strchr(full,':')+1);
}
#if !defined(__vita__) && !defined(__3DS__)
static_assert(ExtraSkins==1+mp::Session::MaxRemote+mp::Session::MaxActors);
#endif
unsigned onlineModels[ExtraSkins];
bool pedDefinitions[300];
char specialNames[10][9];
// A failed GPU allocation or an interrupted read must not blacklist a skin
// for the rest of the session. Back off while other IDs continue streaming.
// Dense skin IDs keep scratch storage independent of object manifest slots.
constexpr unsigned SkinKeys=312+mp::Downloads::SkinCount;
uint32_t skinFrame, retrySkin[SkinKeys];
int job,types[Models],loaded;
int temper[Models],fightRate[Models],gangLoaded[GangCount],gangTypes[GangCount][GangSkins];
unsigned lastUse[Models],serial,groupSeed;
uint32_t memberships[Models];
unsigned nextAssault;
unsigned ticks,seed=7,temperSeed=17,fightSeed=31;
bool fightsBack(int type) {
    // Keep combat traits independent of path choice and ambient spawn order.
    temperSeed=1664525*temperSeed+1013904223;
    return peds::fightsBack(temper[type],temperSeed>>8);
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
    readGroups(world);
    memset(skins,0,sizeof skins);
    memset(pedDefinitions,0,sizeof pedDefinitions);
    memset(retrySkin,0,sizeof retrySkin);
    skinFrame=0;
    for (size_t i=0;i<n;i++) if (unsigned(entries[i].id)<312) {
        if (entries[i].id<300) pedDefinitions[entries[i].id]=true;
        auto& s=skins[entries[i].id];
        memcpy(s.model,entries[i].model,31);
        memcpy(s.txd,entries[i].txd,31);
        memcpy(s.type,entries[i].type,31);
        s.group=groupIndex(entries[i].anim);
    }
    static constexpr struct { int id; const char* name; } aliases[]={
#include "src/multiplayer/skins.inc"
    };
    for (auto& alias:aliases) {
        auto& s=skins[alias.id];
        strcpy(s.model,alias.name);
        strcpy(s.txd,alias.name);
        if (alias.id>=300 && alias.id<=302) strcpy(s.txd,skins[alias.id-20].txd);
        if (alias.id==65 || (alias.id>=306 && alias.id<=309)) strcpy(s.type,"CIVFEMALE");
        // R5 uses Big Bear and Kendl outside the IDE list. Claude replaces
        // SPECIAL10, so he must not inherit its fatman cycle.
        if (alias.id==5) s.group=groupIndex("fatman");
        else if (alias.id==65) s.group=groupIndex("woman");
        else if (alias.id==299) s.group=groupIndex("man");
        // The hand-held packs keep SAMP.img but omit the extra SAMP.ide
        // entries. WFYCLEM (308) uses a different walkcycle from 306/307/309.
        else if (alias.id>=300) {
            const char* style=alias.id==308 ? "sexywoman" :
                !strcmp(s.type,"CIVFEMALE") ? "woman" : "swat";
            s.group=groupIndex(style);
        } else if (!s.group) s.group=groupIndex("man");
    }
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
    for (auto& skin:skins) skin.weakness=100;
    // Use the original fear and temper scores. Missing profiles are neutral.
    for (auto& chance:temper) chance=50;
    for (auto& rate:fightRate) rate=40;
    if (gamefiles_read_file(&world.files,"data/pedstats.dat",&data,&bytes)) {
        pedparse_stat_entry* stats=nullptr;
        size_t count=0;
        pedparse_stats((char*)data,bytes,&stats,&count);
        free(data);
        for (int i=0;i<Models;i++) for (size_t j=0;j<count;j++) {
            if (strcmp(defs[i].stat,stats[j].name)) continue;
            fightRate[i]=int(fmax(0,fmin(100,stats[j].values[8])));
            temper[i]=peds::temperament(stats[j].values[3],stats[j].values[2]);
            break;
        }
        // CPedStats::m_fDefendWeakness belongs to the IDE model, including
        // script-created skins that never enter the ambient model pool.
        for (size_t i=0;i<n;i++) if (unsigned(entries[i].id)<312) {
            for (size_t j=0;j<count;j++) if (!strcmp(entries[i].stat,stats[j].name)) {
                double value=stats[j].values[7];
                if (value>=0 && value<=655.35) skins[entries[i].id].weakness=uint16_t(value*100+.5);
                break;
            }
        }
        free(stats);
    }
    free(entries);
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
        p={n.x*.125f,n.y*.125f,n.z*.125f,offset,n.link_count,unsigned(index),bool(n.flags&32)};
        for (unsigned k=0;k<n.link_count;k++) a.links[offset++]=n.links[k];
        a.left=fminf(a.left,p.x); a.right=fmaxf(a.right,p.x);
        a.bottom=fminf(a.bottom,p.y); a.top=fmaxf(a.top,p.y);
    }
    free(nodes);
}

bool openPath(const Node& node) {
    peddata::PathNode n{};
    n.x=int(node.x*8); n.y=int(node.y*8); n.z=int(node.z*8);
    n.pad=node.closed ? peddata::PATHNODE_SWITCHED_OFF : 0;
    pc_scm::rules().traffic.paths.apply(n,false);
    return !(n.flags&peddata::PATHNODE_SWITCHED_OFF);
}

// CPathFind::MarkRoadNodeAsDontWander affects ambient pedestrians only.
int wanderNode(float x,float y,float z) {
    int key=-1;
    float best=40*40;
    for (auto& a:areas) {
        if (!a.count || x+40<a.left || x-40>a.right || y+40<a.bottom || y-40>a.top) continue;
        for (unsigned i=0;i<a.count;i++) {
            const auto& n=a.nodes[i];
            float dx=n.x-x,dy=n.y-y,dz=z<=-100 ? 0 : 3*(n.z-z);
            float d=dx*dx+dy*dy+dz*dz;
            if (d<best) { best=d; key=int((n.area<<16)|i); }
        }
    }
    return key;
}
bool mayWander(const Node& n) {
    int key=int((n.area<<16)|unsigned(&n-areas[n.area].nodes));
    return openPath(n) && !pc_scm::runtime().wanderMarks.blocked(key);
}

Node* nextNode(Node& node,Node* previous) {
    if (!node.count || !mayWander(node)) return nullptr;
    unsigned first=pick(node.count);
    for (unsigned k=0;k<node.count;k++) {
        auto link=areas[node.area].links[node.first+(first+k)%node.count];
        if (link.area>=64) continue;
        auto& a=areas[link.area];
        unsigned i=link.node-a.base;
        if (i>=a.count) continue;
        auto* target=a.nodes+i;
        if (target!=previous && mayWander(*target) && hypotf(target->x-node.x,target->y-node.y)>.55f) return target;
    }
    return previous && mayWander(*previous) ? previous : nullptr;
}

float squared(float dx,float dy) { return dx*dx+dy*dy; }
float playerDistance2(float x,float y) { return squared(x-player::g.x,y-player::g.y); }
float distance(float x,float y) { return hypotf(x-player::g.x,y-player::g.y); }

void ground(State& p,float z) {
    col::Hit hit;
    if (p.skipCollision) return;
    if (playerDistance2(p.x,p.y)<12*12 && col::groundAt(p.x,p.y,z+.65f,z-.9f,hit) && hit.nz>.65f)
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
    // Low-End can have only two skins per gang. Reuse one to allow
    // three rivals to be present together even at that detail level.
    auto skinLimit=[&](int g) {
        if (rules.gangWars && (g==0 || g==2) && gangLoaded[g]<3) return 3;
        return gangLoaded[g];
    };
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
        if (!gangLoaded[g] || (!only && live[g]>=skinLimit(g))) continue;
        int strength=total ? zone->gang[g] : 1;
        if (!strength) continue;
        int deficit=strength*quota-live[g]*(total ? total : GangCount);
        if (deficit>score) { best=g; score=deficit; }
    }
    if (best>=0 && (quota-active<2 || (!only && skinLimit(best)-live[best]<2))) mate=-1;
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

// CGangs::GetRandomWeapon. Keep the DS spawn odds and gang order.
void armGang(State& s,int gang) {
    if (pick(3)) return;
    static constexpr int defaults[GangCount][2]={
        {22,28},{22,0},{22,0},{0,0},{22,28},{24,0},{22,30},{22,28}
    };
    const auto& gear=pc_scm::rules().gangGear[gang];
    int t=gear.custom ? gear.types[pick(3)] : defaults[gang][pick(2)];
    if (t) s.weapons.give(t,int(fmaxf(6,pc_weapons::magazine(t))));
}

void spawn(int slot,int mate,int gang,bool wave=false) {
    auto& player=player::g;
    Node *from=nullptr,*to=nullptr;
    float best=1000;
    for (auto& a:areas) {
        if (!a.count || player.x+65<a.left || player.x-65>a.right ||
            player.y+65<a.bottom || player.y-65>a.top) continue;
        for (unsigned i=0;i<a.count;i++) {
            Node& n=a.nodes[i];
            // Only score viable nodes. Keep the random draw in its original
            // position so pruning distant nodes does not alter the spawn order.
            if (fabsf(n.z-player.z)>7 || fabsf(n.x-player.x)>64 || fabsf(n.y-player.y)>64) continue;
            float d=distance(n.x,n.y);
            if (wave) {
                if (d<12 || d>35 || fabsf(n.z-player.z)>4) continue;
            } else if (d<(ticks<120 ? 10 : 24) || d>64) continue;
            float score=d+pick(ticks ? 55 : 3);
            if (score>=best) continue;
            bool clear=true;
            for (auto& q:people) if (q.state.model && squared(q.state.x-n.x,q.state.y-n.y)<25) {
                clear=false;
                break;
            }
            if (!clear) continue;
            for (auto& c:pc_car::cars) if (c.exists && squared(c.x-n.x,c.y-n.y)<16) {
                clear=false;
                break;
            }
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
        if (gang>=0) armGang(p.state,gang);
        scriptWallet(int(&p-people)+2,5+int((temperSeed>>16)%46));
        ground(p.state,from->z);
        if (mate>=0) p.timer=300;
        animate(p.type,p.state.motion,p.player,true);
        anim::advance(p.player,pick(45));
    }
    // Allocate at most one ambient gunner out of the existing population.
    // Never move an already visible pedestrian or commandeer a cop car.
    auto& rider=people[slot];
    if (wave || gang<0 || ticks<180 || !rider.state.weapons.ammo(rider.state.weapons.selected) ||
        pc_scm::rules().war.gangsOnly() || pick(3)) return;
    for (auto& p:people) if (p.riding) return;
    for (auto& c:pc_car::cars) {
        if (!c.exists || !c.traffic || c.occupied || pc_police::groundUnit(c.type) ||
            c.stage!=pc_car::Stage::Free || c.health<400 || fabsf(c.speed)<2) continue;
        int car=int(&c-pc_car::cars)+1;
        float d=distance(c.x,c.y);
        if (d<25 || d>65 || occupant(car,0) || !pc_police::offCamera(c.x,c.y,c.z+1,3)) continue;
        board(slot+2,car,0);
        rider.riding=rider.state.car==car;
        break;
    }
}

bool clearPath(const State& s) {
    const auto& cj=player::g;
    if (fabsf(s.z-cj.z)>1) return false;
    float a[]={cj.x,cj.y,cj.z+1},b[]={s.x,s.y,s.z+1};
    col::Hit hit;
    return !col::castSegment(a,b,hit);
}

int attitude(const Ped& p,int type) {
    int local=p.attitudes.get(type);
    if (local!=scm::Attitudes::Inherit) return local;
    return pc_scm::runtime().relationships().get(actorType(int(&p-people)+2),type);
}

bool opponent(int h,float& x,float& y,float& z) {
    if (h==1) {
        const auto& cj=player::g;
        if (pc_scm::rules().ignoresPlayer(false) || cj.health<=0 ||
            pc_car::current().occupied || player::isSwimming()) return false;
        x=cj.x; y=cj.y; z=cj.z;
    } else {
        auto* other=lookup(h);
        if (!other || !other->health || other->motion==Seated ||
            other->motion==Pulled || other->motion==Rise) return false;
        x=other->x; y=other->y; z=other->z;
    }
    return true;
}
bool visible(const State& s,float x,float y,float z) {
    float a[]={s.x,s.y,s.z+1},b[]={x,y,z+1};
    col::Hit hit;
    return fabsf(s.z-z)<1.5f && !col::castSegment(a,b,hit);
}

// CEventAcquaintancePedHate. Stagger scans across the pool. Dislike
// alone never starts combat, even in territory owned by a rival gang.
bool canScan(const Ped& p) {
    const bool scripted=p.scriptType>=0 && (p.command || p.stay || p.entry.car ||
        p.state.recovering() || p.state.holdPosition || p.enemy || p.recruited);
    return peds::scannerEnabled(p.blockedScans,p.state.car!=0,scripted);
}
void scan(Ped& p) {
    if (!canScan(p)) return;
    int h=int(&p-people)+2;
    if (p.scanDelay) { --p.scanDelay; return; }
    if ((ticks+unsigned(h-2))%30) return;
    int best=0;
    float range=p.riding ? 20 : 14;
    const auto& s=p.state;
    for (int id=1;id<=Capacity+1;++id) {
        if (id==h) continue;
        int type=actorType(id);
        if (type<0 || attitude(p,type)!=scm::Attitudes::Hate) continue;
        float x,y,z;
        if (!opponent(id,x,y,z)) continue;
        float d=hypotf(x-s.x,y-s.y);
        if (d>=range || !visible(s,x,y,z)) continue;
        best=id; range=d;
    }
    if (!best) return;
    p.scanDelay=300+pick(300);
    if (best==1 && p.attitudes.get(0)==scm::Attitudes::Inherit && pick(7)>=2) return;
    attack(h,best,true);
}

// Only reserve cover on the far side of a stationary car. The centre
// must actually block a low shot and the exit must offer a clear shot.
void findCover(Ped& p,float x,float y,float z) {
    auto& s=p.state;
    int h=int(&p-people)+2;
    float best=6.f;
    for (int i=0;i<pc_car::Capacity;i++) {
        auto& c=pc_car::cars[i];
        if (!c.exists || c.noCollision || c.health<300 || fabsf(c.speed)>.3f ||
            !(c.rules&scm::EntityRules::ProvidesCover) || hypotf(c.x-s.x,c.y-s.y)>8) continue;
        float si=sinf(c.heading),co=cosf(c.heading);
        float side=(c.x-x)*co+(c.y-y)*si>0 ? 1.46f : -1.46f;
        if (((s.x-c.x)*co+(s.y-c.y)*si)*side<0) continue;
        for (int sign=-1;sign<=1;sign+=2) {
            float cx=c.x+side*co-sign*.85f*si,cy=c.y+side*si+sign*.85f*co;
            float cost=hypotf(cx-s.x,cy-s.y);
            if (cost>=best) continue;
            bool taken=false;
            for (auto& q:people) if (q.cover.car==i+1 && hypotf(q.cover.x-cx,q.cover.y-cy)<1.f) taken=true;
            col::Hit ground;
            if (taken || !col::groundAt(cx,cy,s.z+.8f,s.z-.8f,ground) ||
                !pc_weapons::shielded(cx,cy,ground.z+.65f,x,y,z+1,i+1,h)) continue;
            for (float step=2.55f;step<5;step+=.55f) {
                float px=cx-sign*(step+.28f)*si,py=cy+sign*(step+.28f)*co;
                if (!col::groundAt(px,py,s.z+.8f,s.z-.8f,ground) ||
                    pc_weapons::shielded(cx-sign*step*si,cy+sign*step*co,ground.z+1.15f,x,y,z+1,i+1,h)) continue;
                best=cost;
                p.cover={i+1,1,100,cx,cy,px,py};
                break;
            }
        }
    }
}
// Probe nearby wall ends only when the target is behind static geometry.
// A negative cover handle denotes a wall, never a vehicle slot.
bool blocked(float x,float y,float z,float tx,float ty,float tz,col::Hit& hit) {
    float from[]={x,y,z},to[]={tx,ty,tz};
    return col::castSegment(from,to,hit);
}
void wallCover(Ped& p,float x,float y,float z) {
    auto& s=p.state;
    col::Hit wall,hit;
    if (!blocked(s.x,s.y,s.z+.65f,x,y,z+1,wall) || fabsf(wall.nz)>.3f ||
        hypotf(wall.x-s.x,wall.y-s.y)>4) return;
    float sign=(s.x-wall.x)*wall.nx+(s.y-wall.y)*wall.ny<0 ? -1.f : 1.f;
    float cx=wall.x+.7f*sign*wall.nx,cy=wall.y+.7f*sign*wall.ny;
    if (!col::groundAt(cx,cy,s.z+.6f,s.z-.6f,hit) ||
        blocked(s.x,s.y,s.z+.75f,cx,cy,s.z+.75f,hit)) return;
    for (auto& q:people) if (q.cover.car && hypotf(q.cover.x-cx,q.cover.y-cy)<1) return;
    for (float d=1;d<=5;d+=.75f) for (int side=-1;side<=1;side+=2) {
        float px=cx+side*d*wall.ny,py=cy-side*d*wall.nx;
        if (col::groundAt(px,py,s.z+.6f,s.z-.6f,hit) && hit.nz>.6f &&
            !blocked(cx,cy,s.z+.75f,px,py,s.z+.75f,hit) &&
            !blocked(px,py,s.z+1.15f,x,y,z+1,hit)) {
            p.cover={-1,1,100,cx,cy,px,py};
            return;
        }
    }
}
bool moveTo(State& s,float x,float y,float speed=4.25f,float radius=.18f) {
    float dx=x-s.x,dy=y-s.y,d=hypotf(dx,dy);
    if (d<radius) return true;
    s.heading=atan2f(-dx,dy);
    s.motion=Run;
    s.speed=speed;
    x=s.x+dx*s.speed/(60*d); y=s.y+dy*s.speed/(60*d);
    pc_car::separate(x,y,s.z);
    col::pushSphere(x,y,s.z+.75f,col::PED_RADIUS);
    col::Hit hit;
    if (col::groundAt(x,y,s.z+.5f,s.z-.9f,hit) && hit.nz>.6f) {
        s.x=x; s.y=y; s.z=hit.z;
    }
    return false;
}
bool takeCover(Ped& p,float x,float y,float z,float distance) {
    auto& s=p.state;
    auto& c=p.cover;
    if (p.combat.noDuck || distance<5 || !s.weapons.ammo(s.weapons.selected) ||
        !pc_weapons::magazine(s.weapons.selected)) { c={}; return false; }
    if (p.search) --p.search;
    if (!c.car && !p.search) { p.search=90; findCover(p,x,y,z); if (!c.car) wallCover(p,x,y,z); }
    if (!c.car) return false;
    bool valid;
    if (c.car>0) {
        auto& car=pc_car::cars[c.car-1];
        valid=car.exists && car.health>=300 && fabsf(car.speed)<=.3f && !car.noCollision &&
            (car.rules&scm::EntityRules::ProvidesCover);
    } else {
        col::Hit hit;
        valid=c.time%12 || blocked(c.x,c.y,s.z+.65f,x,y,z+1,hit);
    }
    if (!valid || --c.time<=0) {
        c={}; return false;
    }
    if (c.phase==1 && moveTo(s,c.x,c.y)) {
        // Stagger the exposure of allies sharing a target.
        int delay=24;
        for (auto& q:people) if (&q!=&p && q.enemy==p.enemy && q.gang==p.gang && q.cover.phase==2)
            delay=q.cover.time+26;
        c.phase=2; c.time=delay;
    }
    if (c.phase==2) {
        s.duck=true; s.motion=Crouch; s.speed=0;
        if (s.delay>1) --s.delay;
        if (c.time==1) { c.phase=3; c.time=85; }
    } else if (c.phase==3 && moveTo(s,c.peekX,c.peekY)) {
        c.phase=4; c.time=150;
    }
    if (c.phase==4) {
        s.motion=Idle; s.speed=0;
        int ammo=s.weapons.ammo(s.weapons.selected);
        if (!pc_weapons::engage(s,int(&p-people)+2,distance,p.enemy)) { c={}; return false; }
        if (c.time==1 || (s.weapons.ammo(s.weapons.selected)<ammo && s.delay>30)) { c.phase=1; c.time=95; }
    }
    return true;
}

// TASK_KILL_CHAR_ON_FOOT stays active between swings. Losing sight or
// stepping outside punch range does not immediately restore the path task.
// CTaskSimpleFightingControl::ProcessPed. SCM 07DD encodes rate as value+1.
// Count from the start of the swing, including its contact and recovery.
int meleeDelay(const Ped& p) {
    const int configured=p.combat.rate ? p.combat.rate-1 : 40;
    // A default rate of 40 selects pedstats.dat J even after SET_CHAR_SHOOT_RATE.
    const int rate=configured==40 && p.scriptType<0 && !p.state.missionOwned ? fightRate[p.type] : configured;
    fightSeed=1664525*fightSeed+1013904223;
    const float random=.25f+float(fightSeed>>8)/16777216.f;
    const int ms=int(2000.f*random/(rate*.025f*.7f+.3f));
    return (ms*60+999)/1000;
}
bool fight(Ped& p) {
    auto& s=p.state;
    float x,y,z;
    if (!p.combatTicks || !opponent(p.enemy,x,y,z) ||
        (p.passive && attitude(p,actorType(p.enemy))!=scm::Attitudes::Hate) ||
        hypotf(x-s.x,y-s.y)>(p.wave ? 50 : 25) || fabsf(z-s.z)>(p.wave ? 6 : 3)) {
        p.response=0;
        p.cover={};
        p.timer=0;
        return false;
    }
    float dx=x-s.x,dy=y-s.y,d=hypotf(dx,dy);
    --p.combatTicks;
    s.heading=atan2f(-dx,dy);
    Motion before=s.motion;
    if (takeCover(p,x,y,z,d)) {
        animate(p.type,s.motion,p.player,before!=s.motion);
        return true;
    }
    if (pc_weapons::engage(s,int(&p-people)+2,d,p.enemy)) {
        s.motion=s.duck ? Crouch : Idle;
    } else if (d<1.65f && visible(s,x,y,z)) {
        s.speed=0;
        if (!p.swingDelay && (p.enemy!=1 || !pc_vehicle_busy())) {
            s.motion=Counter;
            const int group=pc_fight::index(p.combat.style);
            if (!group && !p.combat.moves) p.combo=-1;
            p.combo=pc_fight::next(group,p.combat.moves,p.combo);
            if (p.combo<0) p.combo=pc_fight::next(group,p.combat.moves,-1);
            const auto& hit=pc_fight::move(group,p.combo);
            p.timer=pc_fight::duration(group,p.combo);
            const int tick=melee::hitTicks(hit);
            if (p.timer<=tick) p.timer=tick+10;
            p.contact=p.timer-tick+1;
            p.damage=hit.damage;
            p.swingDelay=meleeDelay(p);
            p.combatTicks=12*60;
        } else s.motion=Idle;
    } else {
        // Step out of an ally's line instead of queuing behind them.
        if (d>4 && s.weapons.ammo(s.weapons.selected)) {
            for (auto& q:people) if (&q!=&p && q.state.aiming && q.enemy==p.enemy && q.gang==p.gang) {
                float side=&p<&q ? 3.f : -3.f;
                x+=side*dy/d; y-=side*dx/d;
                break;
            }
        }
        moveTo(s,x,y);
    }
    if (s.motion==Counter && p.combo>=0 && bindAnimation(p.type,p.player,pc_fight::clip(pc_fight::index(p.combat.style),p.combo))) {
        p.player.loop=false;
        p.player.extractRoot=true;
    } else animate(p.type,s.motion,p.player,before!=s.motion);
    return true;
}

void seatPosition(const pc_car::Car& car,int seat,float& x,float& y,float& z) {
    float at[3];
    pc_car::seatPoint(pc_car::modelFor(car.type),seat+1,at);
    x=at[0]; y=at[1]; z=at[2];
}
void followSeat(State& s) {
    const auto& car=pc_car::cars[s.car-1];
    float x,y,z;
    seatPosition(car,s.seat,x,y,z);
    float at[]={x,y,z};
    mp::HitFrame({car.x,car.y,car.z,car.heading*57.29578f,0,car.pitch,car.roll}).world(at);
    s.x=car.x+at[0]; s.y=car.y+at[1]; s.z=car.z+at[2];
    s.heading=car.heading;
}
static int targetCar(int enemy) {
    if (enemy==1) return pc_car::current().occupied && player::g.health>0 &&
        !pc_scm::rules().ignoresPlayer(false) ? pc_car::selected+1 : 0;
    auto* target=lookup(enemy);
    return target && target->health ? target->car : 0;
}

int entryDoor(int car,int seat) {
    const auto& m=pc_car::modelFor(pc_car::cars[car-1].type);
    return m.doorIndex(seat+1,m.doorSide(seat+1));
}
bool approachDoor(Ped& p) {
    auto& e=p.entry;
    auto& c=pc_car::cars[e.car-1];
    auto& s=p.state;
    const int actor=int(&p-people)+2;
    if (p.command==0x0676) {
        if (!s.car || reserved(e.car,e.seat,actor)) return false;
        s.motion=Shuffle;
        animate(p.type,Shuffle,p.player,++e.frame==1);
        if (e.frame>=36) board(actor,e.car,e.seat);
        return true;
    }
    const bool leaving=p.command==0x05CD;
    if (!c.exists || !c.health || (!leaving && (!c.access.canEnter(false) || reserved(e.car,e.seat,actor))) || p.remaining==0 ||
        (e.frame && pc_car::magnitude(c)>1)) return false;
    if (p.remaining>0) --p.remaining;
    float x,y,z;
    seatPosition(c,e.seat,x,y,z);
    const auto& model=pc_car::modelFor(c.type);
    float side=model.doorSide(e.seat+1);
    // Motorcycles and bicycles can be mounted from either side.
    if (model.bike() && !leaving)
        side=copysignf(1.f,(s.x-c.x)*cosf(c.heading)+(s.y-c.y)*sinf(c.heading));
    float door[3]={side*(model.bike() ? .9f : 1.65f),y,z};
    if (model.bus() || model.vanRear(e.seat+1))
        pc_car::entryPoint(model,e.seat+1,int(side),door);
    float dx=c.x+door[0]*cosf(c.heading)-door[1]*sinf(c.heading);
    float dy=c.y+door[0]*sinf(c.heading)+door[1]*cosf(c.heading);
    Motion before=s.motion;
    // Route around the collision rectangle before approaching the opposite door.
    if (!leaving && !e.frame && !model.bike()) {
        float sn=sinf(c.heading),cs=cosf(c.heading);
        float lateral=(s.x-c.x)*cs+(s.y-c.y)*sn;
        float front=(s.y-c.y)*cs-(s.x-c.x)*sn;
        if (lateral*side<1.36f) {
            float cross=fabsf(front)>3.15f ? side*1.65f : -side*1.65f;
            float end=copysignf(3.4f,front);
            dx=c.x+cross*cs-end*sn;
            dy=c.y+cross*sn+end*cs;
        }
    }
    if (!leaving && !e.frame && (!moveTo(s,dx,dy) || pc_car::magnitude(c)>1)) {
        animate(p.type,s.motion,p.player,before!=s.motion);
        return true;
    }
    ++e.frame;
    s.heading=c.heading;
    s.speed=0;
    float t=fminf(1.f,fmaxf(0.f,(e.frame-12)/36.f));
    if (leaving) s.motion=side<0 ? ExitLeft : ExitRight;
    else {
        s.x=dx+((x-door[0])*cosf(c.heading)-(y-door[1])*sinf(c.heading))*t;
        s.y=dy+((x-door[0])*sinf(c.heading)+(y-door[1])*cosf(c.heading))*t;
        s.motion=side<0 ? EnterLeft : EnterRight;
    }
    animate(p.type,s.motion,p.player,before!=s.motion);
    pc_car::setDoor(c,entryDoor(e.car,e.seat),fminf(1.f,fminf(e.frame,60-e.frame)/12.f));
    if (e.frame>=60) {
        if (leaving) {
            const bool flee=p.escapeAfterExit;
            const float x=p.exitGoal[0],y=p.exitGoal[1],z=p.exitGoal[2];
            dismount(actor);
            if (flee) moveOrder(actor,0x05CF,0,x,y,z,7,-1,.4f);
        }
        else if (p.resumeTraffic && e.seat<0) {
            // Hand the same skin back to the still-resident lane controller.
            c.driverSkin=p.type;
            c.traffic=true;
            forget(actor);
            p={};
        } else board(actor,e.car,e.seat<0 ? -2 : e.seat);
    }
    return true;
}
// CTaskSimpleGangDriveBy direction selection in vehicle coordinates.
bool firingArc(Ped& p,float x,float y,float z) {
    const auto& c=pc_car::cars[p.state.car-1];
    const auto& q=p.aim;
    float ray[]={x-p.state.x,y-p.state.y,z-p.state.z};
    mp::HitFrame({c.x,c.y,c.z,c.heading*57.29578f,0,c.pitch,c.roll}).local(ray);
    const float side=ray[0],forward=ray[1];
    bool lateral=fabsf(side)>=fabsf(forward);
    switch (q.driveStyle) {
        case 0: return lateral && side<0;
        case 1: return lateral && side>0;
        case 2: case 3: return lateral && (!p.firstBurst || (side>0)==(q.driveStyle==3));
        case 4: return lateral;
        case 5: return !lateral && forward>0;
        case 6: return !lateral && forward<0;
        case 7: return !lateral;
        default: return true;
    }
}
#include "ped_tasks.inc"

bool runOrder(Ped& p) {
    if (p.entry.car) return approachDoor(p);
    auto& s=p.state;
    auto& q=p.aim;
    int h=int(&p-people)+2;
    if (!p.remaining || (q.fire && !s.weapons.ammo(s.weapons.selected))) return false;
    if (p.remaining>0) --p.remaining;
    if (p.command==0x05BA) {
        s.speed=0;
        animate(p.type,Idle,p.player,s.motion!=Idle);
        s.motion=Idle;
        return true;
    }
    float x=q.point[0],y=q.point[1],z=q.point[2];
    if (p.walking) return stepFootGoal(p);
    int target=q.actor,car=q.car;
    int occupied=target ? targetCar(target) : 0;
    if (target && !car && !s.car) car=occupied;
    mp::Spawn frame{};
    if (car) {
        if (car==s.car || car<1 || car>pc_car::Capacity) return false;
        const auto& c=pc_car::cars[car-1];
        if (!c.exists || !c.health) return false;
        x=c.x; y=c.y; z=c.z; target=-car;
        frame={x,y,z,c.heading*57.29578f,0,c.pitch,c.roll};
    } else if (target && occupied) {
        if (occupied==s.car || occupied>pc_car::Capacity) return false;
        const auto& c=pc_car::cars[occupied-1];
        if (!c.exists || !c.health) return false;
        frame={c.x,c.y,c.z,c.heading*57.29578f,0,c.pitch,c.roll};
        float seat[3];
        pc_car::seatPoint(pc_car::modelFor(c.type),target==1 ? c.doorSeat : lookup(target)->seat+1,seat);
        seat[2]+=.48f;
        mp::HitFrame(frame).world(seat);
        x=c.x+seat[0]; y=c.y+seat[1]; z=c.z+seat[2];
    } else if (target) {
        if (!opponent(target,x,y,z)) return false;
        auto* other=lookup(target);
        z+=other && other->duck ? .65f : 1.f;
        frame.angle=(other ? other->heading : player::g.heading)*57.29578f;
    }
    if (s.car && target) {
        float offset[]={q.point[0],q.point[1],q.point[2]};
        mp::HitFrame(frame).world(offset);
        x+=offset[0]; y+=offset[1]; z+=offset[2];
    }
    float d=hypotf(x-s.x,y-s.y);
    Motion before=s.motion;
    if (!s.car && !pc_scm::mountedCar(h) && (p.command==0x0634 || p.command==0x07A5 || p.command==0x0672) && d>12.f) {
        moveTo(s,x,y);
    } else {
        s.duck=!s.car && !p.combat.noDuck && (p.duck || p.command==0x0634);
        s.motion=s.car ? Seated : s.duck ? Crouch : Idle;
        s.speed=0;
        if (s.car && q.radius>0 && !p.combat.ignoreRange) {
            float distance=hypotf(d,z-s.z);
            if (distance<q.radius) p.reachedRange=true;
            else if (p.reachedRange && distance>q.radius) return false;
        }
        if (!s.car || firingArc(p,x,y,z)) {
            pc_weapons::shootAt(s,h,target,x,y,z,q.fire && (!s.car || q.mode>0),q.mode);
            if (s.aiming) p.firstBurst=false;
            if (s.fired) {
                s.shotAge=0;
                if (s.car && s.rounds) {
                    // CTaskSimpleGangDriveBy::ProcessPed burst and attack timer.
                    if (!p.driveBurst) p.driveBurst=2+pick(s.rounds>1 ? s.rounds-1 : 1);
                    if (--p.driveBurst) s.delay=8;
                    else s.delay=12+pick(q.mode<98 ? (98-q.mode)*6 : 1);
                }
            }
        }
        if (s.car || p.command==0x0668) s.aimBlend=pc_weapons::advanceAim(s.aimBlend,1.f/60,s.aiming,s.fired);
    }
    animate(p.type,s.motion,p.player,before!=s.motion);
    return true;
}
// CEventDraggedOutCar / CTaskComplexEnterCarAsDriver. An owner chases
// the driver's door for a limited time. The normal exit and boarding
// tasks keep the seat exclusive and recheck locks and obstructions.
bool recoverCar(Ped& p) {
    auto& s=p.state;
    auto& c=pc_car::cars[p.stolenCar-1];
    if (!c.exists || !c.health || c.traffic || !c.access.canEnter(false) ||
        !p.pursuit || mp_playing() || pc_scm::rules().ignoresPlayer(false) ||
        hypotf(s.x-c.x,s.y-c.y)>14 || fabsf(s.z-c.z)>3 || pc_car::magnitude(c)>6) return false;
    --p.pursuit;
    const int actor=int(&p-people)+2;
    if (!c.occupied && c.stage==pc_car::Stage::Free) {
        const int car=p.stolenCar;
        p.stolenCar=0;
        if (!p.forcedExit && !pc_car::current().occupied && distance(s.x,s.y)<3 && visible(s,player::g.x,player::g.y,player::g.z)) {
            attack(actor,1);
            return true;
        }
        enterPassenger(actor,car,5000,-2);
        p.resumeTraffic=p.command==0x05CB;
        return p.resumeTraffic;
    }
    if (c.stage!=pc_car::Stage::Free) { p.atDoor=0; return true; }
    if (&c!=&pc_car::current() || c.doorSeat || !c.access.canPlayerExit() ||
        (pc_scm::rules().player.flags&(scm::EntityRules::NoDrag|scm::EntityRules::StayWhenJacked))) return false;
    float at[3];
    pc_car::entryPoint(pc_car::modelFor(c.type),0,-1,at);
    at[0]=fminf(-1.65f,at[0]);
    const float co=cosf(c.heading),sn=sinf(c.heading);
    const float x=c.x+at[0]*co-at[1]*sn,y=c.y+at[0]*sn+at[1]*co;
    const Motion before=s.motion;
    if (!moveTo(s,x,y) || pc_car::magnitude(c)>1) {
        p.atDoor=0;
    } else {
        s.heading=c.heading-1.57079633f;
        s.speed=0;
        s.motion=Counter;
        if (++p.atDoor>=30) {
            pc_car::scriptLeave();
            p.atDoor=0;
            if (c.stage==pc_car::Stage::Free) return false;
            p.forcedExit=true;
            s.motion=Idle;
        }
    }
    animate(p.type,s.motion,p.player,before!=s.motion);
    return true;
}
// CPedGroupMembership uses stable pool handles, even while actors are in cars.
scm::Groups::Group* membership(int actor) {
    for (auto& group:pc_scm::runtime().groups().entries)
        if (group.used && group.slot(actor)>=0) return &group;
    return nullptr;
}
// IsPedTypeGang covers all ten SCM types, including types with no
// locally spawned skin in the ambient model pool.
bool gangType(int type) { return type>=7 && type<=16; }
bool sameGroup(int a,int b) {
    if (a<=0 || b<=0) return false;
    for (const auto& g:pc_scm::runtime().groups().entries)
        if (g.used && (g.leader==a || g.slot(a)>=0) && (g.leader==b || g.slot(b)>=0)) return true;
    return false;
}
bool grouped(const Ped& p) {
    const int h=int(&p-people)+2;
    for (const auto& g:pc_scm::runtime().groups().entries)
        if (g.used && (g.leader==h || g.slot(h)>=0)) return true;
    return false;
}

struct Follow {
    const scm::Groups::Group* group=nullptr;
    float x=0,y=0,heading=0;
    int car=0;
    bool wait=false;
};
Follow followTarget(Ped& p) {
    auto& s=p.state;
    const int h=int(&p-people)+2;
    auto& roster=pc_scm::runtime().groups();
    auto* group=membership(h);
    if (!group || !s.health || mp_playing() || mp_connecting()) return {};
    Follow target;
    target.group=group;
    float z;
    if (group->leader==1) {
        const auto& cj=player::g;
        target.x=cj.x; target.y=cj.y; z=cj.z; target.heading=cj.heading;
        target.wait=roster.shouldWait(s.rules & scm::EntityRules::IgnoreOrders);
        if (pc_car::current().occupied && !pc_car::current().doorSeat) target.car=pc_car::selected+1;
    } else {
        const auto* leader=lookup(group->leader);
        if (!leader || !leader->health) return {};
        target.x=leader->x; target.y=leader->y; z=leader->z;
        target.heading=leader->heading; target.car=leader->car;
    }
    if (group->separation>0 && !(s.rules & scm::EntityRules::NeverLeave) &&
        squared(target.x-s.x,target.y-s.y)+(z-s.z)*(z-s.z)>group->separation*group->separation) {
        roster.detach(h);
        p.recruited=false;
        return {};
    }
    if (target.wait || group->noBoarding) target.car=0;
    return target;
}

void followLeader(Ped& p,const Follow& target) {
    auto& s=p.state;
    const int h=int(&p-people)+2;
    const Motion before=s.motion;
    stopPair(p);
    s.speed=0;
    s.motion=Idle;
    if (target.car && squared(s.x-target.x,s.y-target.y)<100 &&
        pc_car::cars[target.car-1].access.canEnter(false)) {
        enterPassenger(h,target.car,5000,-1);
        if (p.command==0x05CA) p.groupRide=true;
    }
    if (!p.command && !target.wait) {
        const int slot=target.group->slot(h);
        const bool line=target.group->allocator==1;
        const float back=line ? 1.6f*(slot+1) : 1.8f*(slot/2+1);
        const float side=line ? 0.f : (slot%2 ? 1.2f : -1.2f);
        const float si=sinf(target.heading),co=cosf(target.heading);
        const float x=target.x+back*si+side*co,y=target.y-back*co+side*si;
        const float d2=squared(x-s.x,y-s.y);
        if (d2>.36f) {
            moveTo(s,x,y,d2>9 ? 4.25f : 1.65f);
            if (d2<=9) s.motion=Walk;
        }
    }
    animate(p.type,s.motion,p.player,before!=s.motion);
}

void advance(Ped& p) {
    auto& s=p.state;
    s.aiming=s.fired=false;
    if (s.shotAge>=0) {
        const unsigned tier=s.gunSkill ? s.gunSkill-1 : 1;
        const unsigned ticks=s.car ? 27 : pc_weapons::shotTicks(s.gunType,tier,s.duck);
        if (s.gunType!=s.weapons.selected || unsigned(++s.shotAge)>=ticks) s.shotAge=-1;
    }
    if (p.command!=0x0713 && p.command!=0x0668) s.aimBlend=s.seatYaw=0;
    if (p.swingDelay && s.motion!=Hurt) --p.swingDelay;
    if (p.combat.jetpack) { stopPair(p); p.duck=false; }
    if (jetStep(s,p.combat,p.type,p.player)) return;
    s.duck=p.duck && !p.combat.noDuck && !s.car;
    if (s.car) {
        auto& car=pc_car::cars[s.car-1];
        if (!car.exists || !car.health || (p.riding && !car.traffic)) {
            dismount(int(&p-people)+2);
            return;
        }
        followSeat(s);
    }
    if (s.recovering()) {
        recoveryStep(s,p.type,p.player);
        if (!s.recovering() && p.response>0) {
            p.escapeX=sinf(s.heading); p.escapeY=-cosf(s.heading);
            s.motion=Run; p.timer=p.response;
            animate(p.type,Run,p.player,true);
        }
        return;
    }
    if (s.motion==Down) {
        anim::advance(p.player,1);
        ++p.timer;
        return;
    }
    if (p.stolenCar && s.motion!=Pulled && s.motion!=Rise) {
        if (recoverCar(p)) return;
        p.stolenCar=0;
        p.timer=95;
        s.motion=Run;
        animate(p.type,Run,p.player,true);
    }
    if (s.motion==Hurt || s.motion==Counter) {
        float x,y,z;
        anim::advance(p.player,1);
        if (s.motion==Counter && p.timer==p.contact && p.response<0 && opponent(p.enemy,x,y,z) &&
            (p.enemy!=1 || !pc_vehicle_busy()) && hypotf(x-s.x,y-s.y)<1.65f &&
            (!p.passive || attitude(p,actorType(p.enemy))==scm::Attitudes::Hate) &&
            (s.x-x)*sinf(s.heading)+(y-s.y)*cosf(s.heading)>0 && visible(s,x,y,z))
            scriptHit(p.enemy,p.damage,true,0,int(&p-people)+2);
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
            p.escapeX=-cosf(s.heading); p.escapeY=-sinf(s.heading);
            s.motion=p.stolenCar ? Idle : Run;
            p.timer=95;
        }
        animate(p.type,s.motion,p.player,true);
        return;
    }
    const auto target=followTarget(p);
    if (p.groupRide && (!target.car || target.car!=(s.car ? s.car : p.entry.car))) {
        const int h=int(&p-people)+2;
        if (p.command==0x05CA) cancel(h);
        if (s.car && !p.command) leaveSeat(h);
        p.groupRide=false;
    }
    if (p.riding && !p.command && s.weapons.ammo(s.weapons.selected)) scan(p);
    if (p.command) {
        if (runOrder(p)) return;
        if (p.walking) {
            s.speed=0;
            animate(p.type,Idle,p.player,s.motion!=Idle);
            s.motion=Idle;
            p.timer=30;
        }
        cancel(int(&p-people)+2);
    }
    if (pc_scm::mountedCar(int(&p-people)+2)) {
        s.speed=0;
        animate(p.type,Idle,p.player,s.motion!=Idle);
        s.motion=Idle;
        return;
    }
    if (s.car) { animate(p.type,Seated,p.player,false); return; }
    if (p.stay || s.holdPosition) {
        s.speed=0;
        animate(p.type,Idle,p.player,s.motion!=Idle);
        s.motion=Idle;
        return;
    }
    if (!p.response && !p.wave) scan(p);
    if (p.response<0 && fight(p)) return;
    if (target.group && !s.duck && !p.response) { followLeader(p,target); return; }
    Motion before=s.motion;
    if (s.duck) {
        s.speed=0; s.motion=Crouch;
        animate(p.type,Crouch,p.player,before!=Crouch);
        return;
    }
    if (p.cooldown) --p.cooldown;
    // CEventPotentialGetRunOver. Choose the earliest crossing even
    // when a nearer car sits later in the pool. Include sideways slides.
    float soonest=1.5f,escapeX=0,escapeY=0;
    bool danger=false;
    if (canScan(p) && !s.event.blocks(12)) for (const auto& c:pc_car::cars) {
        if (!c.exists || !c.health || c.noCollision || !c.inArea(s.area) || fabsf(c.z-s.z)>2) continue;
        const float dx=s.x-c.x,dy=s.y-c.y;
        const float speed2=squared(c.speed,c.lateral);
        if (speed2<4 || squared(dx,dy)>speed2*soonest*soonest+4 || pc_car::modelFor(c.type).boat()) continue;
        const float x=pc_car::vx(c),y=pc_car::vy(c);
        const float t=(dx*x+dy*y)/speed2,side=dx*y-dy*x;
        if (t<0 || t>soonest || side*side>4*speed2) continue;
        soonest=t;
        danger=true;
        escapeX=side>=0 ? y : -y;
        escapeY=side>=0 ? -x : x;
    }
    if (danger && !(s.event.ticks && s.event.id==12)) {
        s.event.begin(12);
        const int task=p.decision ? pc_scm::runtime().pedEventTask(p.decision,p.profile,12,3,false,pick(32768)) : -1;
        if (task<0 || task==603 || task==726 || task==927) {
            stopPair(p);
            p.escapeX=escapeX;
            p.escapeY=escapeY;
            s.motion=Run;
            p.timer=46;
        }
    }
    if (p.partner>=0 && (!p.timer || distance(s.x,s.y)<1.5f)) stopPair(p);
    if (p.timer) --p.timer;
    if (!p.timer) { s.motion=Walk; p.response=0; }
    else if (p.partner>=0) {
        // Alternate speaker and listener while both face their partner.
        bool first=&p<&people[p.partner];
        s.motion=first==(p.timer>150) ? Chat : Idle;
    }
    if (p.to && s.motion!=Run && !mayWander(*p.to)) {
        p.to=p.from ? nextNode(*p.from,p.to) : nullptr;
        s.motion=Idle; s.speed=0;
        animate(p.type,Idle,p.player,before!=Idle);
        return;
    }
    if (!p.to && s.motion!=Run) {
        s.motion=Idle; s.speed=0;
        animate(p.type,Idle,p.player,before!=Idle);
        return;
    }
    float dx=p.to ? p.to->x-s.x : 0,dy=p.to ? p.to->y-s.y : 0;
    if (s.motion==Walk && squared(dx,dy)<.32f*.32f) {
        auto* next=nextNode(*p.to,p.from);
        if (!next) { s.speed=0; return; }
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
        if (playerDistance2(x,y)<10*10) col::pushSphere(x,y,s.z+.75f,col::PED_RADIUS);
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
        if (!a.state.model || grouped(a) || a.cooldown || a.state.motion!=Walk) continue;
        for (int j=i+1;j<Capacity;j++) {
            auto& b=people[j];
            if (a.gang!=b.gang || !b.state.model || grouped(b) || b.cooldown || b.state.motion!=Walk) continue;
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
    pc_weapons::drawDrops();
    pc_police::draw(light);
    for (auto& p:people) if (p.state.model && !p.state.car && world::visibleInArea(p.state.area,world::area())) {
        if (!mp_game::drawScriptPose(int(&p-people)+2,light)) render(p.type,p.state,p.player,light);
    }
}
}

// CTaskSimpleJetPack::ProcessPed only reads controls on a player.
// Without input, nominal thrust offsets 80 percent of gravity. Keep
// the last known altitude if the local collision grid has no floor.
bool jetStep(State& s,scm::Combat& combat,int slot,anim::Player& pose) {
    // 083C overrides the AI stride until the ped lands and slides to rest.
    auto& v=s.launch;
    if (s.car || !s.health || combat.jetpack) { v={}; s.bikeFall=false; }
    if (v.active) {
        float x=s.x+v.x/60,y=s.y+v.y/60;
        if (!s.skipCollision) for (float h:col::PED_SPHERE_Z)
            col::pushSphere(x,y,s.z+h,col::PED_RADIUS);
        v.x=(x-s.x)*60; v.y=(y-s.y)*60;
        v.z=fmaxf(-55.f,v.z-20.f/60);
        float z=s.z+v.z/60;
        col::Hit floor;
        bool grounded=v.z<=0 && col::groundAt(x,y,s.z+.25f,z-.06f,floor) && floor.nz>.55f;
        if (grounded) { z=floor.z; v.z=0; }
        if (mp_playing() ? !mp::inWorld(x,y,z) : (z< -100 || z>1500 || fabsf(x)>3200 || fabsf(y)>3200)) { v={}; return false; }
        s.x=x; s.y=y; s.z=z; s.jetFall=0;
        float drag=grounded ? .84f : .998f;
        v.x*=drag; v.y*=drag;
        s.speed=hypotf(v.x,v.y);
        if (grounded && s.speed<.04f) { v={}; s.speed=0; }
        if (s.bikeFall) {
            const Motion motion=v.active ? Down : Rise;
            if (s.motion==motion) anim::advance(pose,1);
            else animate(slot,motion,pose,true);
            s.motion=motion;
            s.bikeFall=v.active;
        } else {
            animate(slot,Idle,pose,s.motion!=Idle);
            s.motion=Idle;
        }
        return true;
    }
    if (s.car || !s.health) combat.jetpack=false;
    if (!combat.jetpack && s.special!=2 && !s.jetFall) return false;
    s.special=combat.jetpack ? 2 : 0;
    col::Hit floor;
    if (!s.car && col::groundAt(s.x,s.y,s.z+.08f,s.z-1500.f,floor) && floor.nz>.55f && s.z>floor.z) {
        s.jetFall=fminf(35.f,s.jetFall+(combat.jetpack ? 4.f : 20.f)/60.f);
        s.z=fmaxf(floor.z,s.z-s.jetFall/60.f);
        if (s.z<=floor.z) s.jetFall=0;
    } else s.jetFall=0;
    if (!combat.jetpack && (!s.jetFall || !s.health)) {
        if (s.motion==Jetpack) {
            s.motion=Idle;
            animate(slot,Idle,pose,true);
        }
        return false;
    }
    s.speed=0;
    s.duck=s.aiming=s.fired=false;
    Motion next=combat.jetpack ? Jetpack : Idle;
    animate(slot,next,pose,s.motion!=next);
    s.motion=next;
    return true;
}

int loadedSkin(unsigned model) {
    for (int i=0;i<loaded;i++) if (unsigned(defs[types[i]].id)==model) return types[i];
    for (int g=0;g<GangCount;g++) for (int i=0;i<gangLoaded[g];i++) {
        int slot=gangTypes[g][i];
        if (unsigned(defs[slot].id)==model) return slot;
    }
    if (pc_police::ready && model==pc_police::Model) return pc_police::Skin;
    return -1;
}
bool definedPed(int id) { return unsigned(id)<300 && pedDefinitions[id]; }
bool specialLoaded(int slot) {
    return slot>=1 && slot<=10 && specialNames[slot-1][0] && cachedSkin(289+slot)>=Models;
}
// CStreaming::RequestSpecialModel. Detach the old cache key on replacement.
// Existing actors continue to hold their mesh until they leave the pool.
static constexpr unsigned retiredSpecial=30001;
void specialName(int slot,const char* name) {
    if (slot<1 || slot>10) return;
    char key[9]{};
    for (int i=0;i<8 && name[i];i++) {
        char c=name[i];
        if (c>='A' && c<='Z') c+='a'-'A';
        if (!(c>='a' && c<='z') && !(c>='0' && c<='9') && c!='_') { key[0]=0; break; }
        key[i]=c;
    }
    auto& current=specialNames[slot-1];
    if (!strcmp(current,key)) return;
    const unsigned id=289+slot;
    if (*current || !mp_playing()) for (int i=0;i<ExtraSkins;i++) if (onlineModels[i]==id) {
        bool live=false;
        for (auto& p:people) if (p.state.model && p.type==Models+i) live=true;
        if (!live) releaseModel(Models+i);
        onlineModels[i]=live ? retiredSpecial : 0;
    }
    memcpy(current,key,sizeof key);
    retrySkin[id]=0;
}
void resetSpecials() {
    for (int i=1;i<=10;i++) specialName(i,"");
}
void clearSkins() {
    memset(specialNames,0,sizeof specialNames);
    memset(retrySkin+312,0,sizeof retrySkin-sizeof(*retrySkin)*312);
    for (int i=0;i<ExtraSkins;i++) if (onlineModels[i]) {
        releaseModel(Models+i);
        onlineModels[i]=0;
    }
}
void requestSkins(original_world& world,const unsigned* models,unsigned count,unsigned pinned,unsigned budget) {
    if (budget>ExtraSkins) budget=ExtraSkins;
    // Local skin first, then the closest distinct nonresident skins.
    ++skinFrame;
    unsigned wanted[ExtraSkins]{},n=0;
    static bool requested[SkinKeys];
    static unsigned char uses[SkinKeys];
    memset(requested,0,sizeof requested);
    memset(uses,0,sizeof uses);
    const auto& dl=mp_game::modelSession().downloads;
    auto key=[&](unsigned model)->unsigned {
        if (model<312) return model;
        if (model<20001 || model>30000) return 0;
        int i=dl.index(int(model));
        if (i<0) return 0;
        unsigned k=312u+(model-20001);
        if (dl.models[i].ready!=3 || (retrySkin[k] && int32_t(skinFrame-retrySkin[k])<0))
            return unsigned(dl.models[i].base);
        return k;
    };
    // Prefer shared models under pressure. Input order breaks ties by
    // distance and keeps the local and spectated players ahead of crowds.
    if (count>budget) for (unsigned i=0;i<count;i++) {
        unsigned id=key(models[i]);
        if (uses[id]<254) uses[id]=i<pinned ? 255 : uses[id]+1;
    }
    for (unsigned i=0;i<count;i++) {
        unsigned id=key(models[i]);
        if (!id || requested[id] || (id<312 && !*skins[id].model)) continue;
        if (retrySkin[id] && int32_t(skinFrame-retrySkin[id])<0) continue;
        if (id>=300 && id<312 && !pc_weapons::multiplayerAssets().archives[0]) continue;
        // A resident ambient skin cannot satisfy a named script request.
        if (loadedSkin(id)>=0 && !(id>=290 && id<=299 && *specialNames[id-290] && !mp_playing())) continue;
        unsigned at=n;
        while (at && uses[wanted[at-1]]<uses[id]) --at;
        if (at==budget) continue;
        if (n<budget) ++n;
        else requested[wanted[n-1]]=false;
        for (unsigned j=n-1;j>at;--j) wanted[j]=wanted[j-1];
        wanted[at]=id;
        requested[id]=true;
    }
    int free=-1;
    for (unsigned i=0;i<budget;i++) {
        if (!onlineModels[i]) { free=i; continue; }
        if (onlineModels[i]==retiredSpecial) {
            bool live=false;
            for (auto& p:people) if (p.state.model && p.type==Models+int(i)) live=true;
            if (live) continue;
            releaseModel(Models+i);
            onlineModels[i]=0;
            free=i;
            continue;
        }
        auto k=key(onlineModels[i]);
        if (requested[k]) requested[k]=false;
        else if (free<0) free=i;
    }
    if (free<0) return;
    for (unsigned id:wanted) if (requested[id]) {
        int slot=Models+free;
        if (onlineModels[free]) releaseModel(slot);
        pedparse_ide_entry entry{};
        entry.id=id<312 ? int(id) : 20001+int(id-312);
        auto base=mp_game::baseSkin(entry.id);
        memcpy(entry.model,skins[base].model,32);
        memcpy(entry.txd,skins[base].txd,32);
        memcpy(entry.type,skins[base].type,32);
        if (id>=290 && id<=299 && !mp_playing() && *specialNames[id-290]) {
            strcpy(entry.model,specialNames[id-290]);
            strcpy(entry.txd,specialNames[id-290]);
        }
        if (loadModel(world,slot,entry)) {
            onlineModels[free]=entry.id;
            retrySkin[id]=0;
        } else {
            releaseModel(slot);
            onlineModels[free]=0;
            retrySkin[id]=skinFrame+300;
        }
        break;
    }
}
GaitClip gaitClip(unsigned skin,int motion) {
    skin=mp_game::baseSkin(skin);
    if (!skin || skin>=312 || unsigned(motion)>PC_SPRINT) return {};
    const auto& c=cycles[groups[skins[skin].group].slots[motion]];
    if (!c.handle) return {};
    return {c.id,strchr(mp::animationName(c.id),':')+1,animstore::entry(c.handle)};
}
bool movingCycle(unsigned id) {
    if (id==1266 || id==1231 || id==1246 || id==1216 || (id>=1158 && id<=1163)) return true;
    for (unsigned i=1;i<=cycleCount;i++) if (cycles[i].id==id) return cycles[i].moving;
    return false;
}
bool gaitAnimation(unsigned id) {
    if (!id) return false;
    for (unsigned i=1;i<=cycleCount;i++) if (cycles[i].id==id) return true;
    return false;
}
bool femaleSkin(unsigned model) {
    model=mp_game::baseSkin(model);
    return model<312 && !strcmp(skins[model].type,"CIVFEMALE");
}
int cachedSkin(unsigned model) {
    if (!model) return PlayerSkin;
    for (int i=0;i<ExtraSkins;i++) if (onlineModels[i]==model) return Models+i;
    return loadedSkin(model);
}
int networkSkin(unsigned model,unsigned id) {
    int slot=cachedSkin(model);
    if (slot>=0) return slot;
    if (model>=312) return networkSkin(mp_game::baseSkin(model),id);
    if (model>=300 && model<=311) {
        // Extra SA-MP skins are optional. Prefer an available local officer.
        if (pc_police::ready && (model<308 || model>=310)) return pc_police::Skin;
    }
    if (!loaded) return -1;
    if (model<312 && *skins[model].type) {
        for (int i=0;i<loaded;i++) {
            int slot=types[(id+i)%loaded];
            if (!strcmp(defs[slot].type,skins[model].type)) return slot;
        }
    }
    return types[id%loaded];
}

int chooseSkin() {
    if (!loaded) return -1;
    // Prefer unused faces, then the least recently assigned among ties.
    int uses[Models]{};
    for (auto& p:people) if (p.state.model && p.type<Models) ++uses[p.type];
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
    if (auto* cop=pc_police::officer(pc_police::driver(id+1))) { seated(cop->skin(),light); return true; }
    int skin=pc_car::cars[id].driverSkin;
    if (skin<0) return false;
    seated(skin,light);
    return true;
}

static Ped* resident(int h) {
    return h>=2 && h<=Capacity+1 && people[h-2].state.model ? &people[h-2] : nullptr;
}
float actorAnimation(int h,int op,const char* name) {
    auto* p=resident(h);
    auto* cop=pc_police::officer(h);
    const auto* pose=p ? &p->player : cop && cop->cop.model ? &cop->pose : nullptr;
    if (!pose || !animstore::matches(pose->clip,name)) return 0;
    if (op==0x0611) return 1;
    if (op==0x061a) return pose->duration*1000.f/60;
    return op==0x0613 && pose->duration ? float(pose->time)/pose->duration : 0;
}
bool actorBone(int h,int node,scm::ObjectPose& out) {
    if (auto* p=resident(h)) return sampleBone(p->type,p->player,&p->state,node,out);
    if (auto* c=pc_police::officer(h)) return sampleBone(c->skin(),c->pose,&c->cop,node,out);
    return false;
}
static mp::HitPose bodies[Capacity+pc_police::Capacity];
const mp::HitPose* shotPose(int h) {
    // Cache local-space joints across the camera, muzzle and pellet rays.
    if (h<2 || h>=2+Capacity+pc_police::Capacity) return nullptr;
    auto* cop=pc_police::officer(h);
    auto* p=resident(h);
    if (!cop && !p) return nullptr;
    auto& body=bodies[h-2];
    if (body.stamp!=ticks || !body.mask) {
        if (!sampleHitPose(cop ? cop->skin() : p->type,cop ? cop->cop : p->state,
                           cop ? cop->pose : p->player,body)) {
            body.mask=0;
            return nullptr;
        }
        body.stamp=ticks;
    }
    return &body;
}
scm::Combat* combatRules(int h) {
    if (auto* patrol=pc_police::officer(h)) return patrol->cop.model ? &patrol->combat : nullptr;
    auto* p=resident(h);
    return p ? &p->combat : nullptr;
}
void duck(int h,bool on) {
    if (auto* p=resident(h)) {
        p->duck=p->state.duck=on && !p->combat.noDuck && !p->state.car;
        if (!on) p->cover={};
    }
}
void cancel(int h) {
    if (auto* patrol=pc_police::officer(h)) {
        patrol->combat.jetpack=false;
        patrol->cop.special=0;
        patrol->hold={};
        return;
    }
    if (auto* p=resident(h)) {
        p->combat.jetpack=false;
        p->state.special=0;
        if (p->entry.car && p->state.car) {
            p->state.motion=Seated;
            animate(p->type,Seated,p->player,true);
        }
        if (p->entry.frame && p->command!=0x0676) pc_car::setDoor(pc_car::cars[p->entry.car-1],entryDoor(p->entry.car,p->entry.seat),0);
        p->entry={};
        p->stolenCar=p->atDoor=0;
        p->resumeTraffic=p->forcedExit=false;
        p->aim={};
        p->walking=false;
        p->goal={};
        p->escapeAfterExit=p->diveActive=false;
        p->command=p->remaining=p->enemy=p->response=p->combatTicks=0;
        p->state.aiming=false;
        p->state.aimBlend=p->state.aimPitch=0;
        p->state.duck=p->duck;
        p->cover={};
    }
}
void walkOrder(int h,int op,float x,float y,float z,int mode,int ms) {
    auto* p=resident(h);
    if (!p || !p->state.health || p->state.car || !isfinite(x+y+z)) return;
    stopPair(*p);
    cancel(h);
    p->command=op;
    p->walking=true;
    p->aim.point[0]=x; p->aim.point[1]=y; p->aim.point[2]=z;
    p->aim.mode=mode;
    p->remaining=ms<0 ? -1 : int((int64_t(ms)*60+999)/1000);
}

void moveOrder(int h,int op,int target,float x,float y,float z,int mode,int ms,float radius,float angle) {
    auto* p=resident(h);
    if (!p || !p->state.health || p->state.car || !isfinite(x+y+z+radius+angle)) return;
    if (op!=0x0772 && target && (target==h || (target!=1 && !lookup(target)))) return;
    walkOrder(h,op,x,y,z,mode,ms);
    if (op==0x0772) p->aim.car=target;
    else p->aim.actor=target;
    if (op==0x05DE) p->stay=false;
    p->goal.radius=op==0x06A8 ? radius : fmaxf(.08f,radius);
    p->goal.angle=angle;
}
void leaveFlee(int h,float x,float y,float z) {
    leaveSeat(h);
    auto* p=resident(h);
    if (!p || p->command!=0x05CD) return;
    p->escapeAfterExit=true;
    p->exitGoal[0]=x; p->exitGoal[1]=y; p->exitGoal[2]=z;
}
void scanner(int h,unsigned mask) {
    if (auto* p=resident(h)) p->blockedScans=mask;
}
void stay(int h,bool on) {
    if (auto* p=resident(h)) {
        if (on && p->walking) cancel(h);
        p->stay=on;
    }
}
void dive(int h,float x,float y,int ms) {
    if (auto* p=resident(h)) {
        if (x || y) p->state.heading=atan2f(-x,y);
        fall(h,true,ms);
        p->diveActive=true;
    }
}
bool walkingToGoal(int h) {
    auto* p=resident(h);
    return p && p->walking && p->command!=0x05BA;
}
bool diving(int h) {
    auto* p=resident(h);
    return p && p->diveActive && p->state.recovering();
}

void setDecision(int h,int decision,scm::Reaction profile) {
    if (auto* p=resident(h)) { p->decision=decision; p->profile=profile; }
}

int decisionTask(int h,int source,int event) {
    auto* p=resident(h);
    if (!p || !p->decision) return -1;
    const int value=attitude(*p,actorType(source));
    const int relation=value==scm::Attitudes::Respect ? 0 : value==scm::Attitudes::Hate ? 1 :
                       value==scm::Attitudes::Like ? 2 : 3;
    return pc_scm::runtime().pedEventTask(p->decision,p->profile,event,relation,p->state.car!=0,pick(32768));
}

void order(int h,int op,const scm::AimOrder& q) {
    auto* p=resident(h);
    if (!p || !p->state.health || q.actor==h || (op==0x0713)!=(p->state.car!=0)) return;
    if (op!=0x0713 && op!=0x074D && op!=0x0635 && op!=0x0668 &&
        op!=0x0634 && op!=0x07A5 && op!=0x0672 && op!=0x0667) return;
    stopPair(*p);
    cancel(h);
    if (op==0x0668 && (!q.ms || !pc_weapons::magazine(p->state.weapons.selected) ||
        !p->state.weapons.ammo(p->state.weapons.selected))) return;
    p->command=op;
    p->aim=q;
    if (op==0x0713) p->aim.mode=q.mode<0 ? 0 : q.mode>100 ? 100 : q.mode;
    p->driveBurst=0;
    p->firstBurst=true;
    p->reachedRange=false;
    p->state.driveRight=q.rightSeat;
    p->remaining=q.ms<0 ? -1 : int((int64_t(q.ms)*60+999)/1000);
}
int entryVehicle(int h) {
    auto* p=resident(h);
    return p && (p->command==0x05CA || p->command==0x05CB) ? p->entry.car : 0;
}
bool ordered(int h,int op) {
    auto* p=resident(h);
    return p && (p->command==op || (op==0x05CF && p->escapeAfterExit));
}
int occupant(int car,int seat) {
    if (car<=0) return 0;
    if (seat>=0) if (int h=pc_police::partner(car,seat)) return h;
    for (auto& p:people) if (p.state.car==car && p.state.seat==seat) return int(&p-people)+2;
    return 0;
}
// SCM seat -1 means "any passenger" on input. Internally -1 is the driver.
bool reserved(int car,int seat,int except) {
    if (car<1 || car>pc_car::Capacity || seat< -1) return true;
    auto& c=pc_car::cars[car-1];
    if (!c.exists || !c.health || seat>=pc_car::modelFor(c.type).passengers()) return true;
    if (seat>=0) if (int h=pc_police::partner(car,seat); h && h!=except) return true;
    if (seat<0 && (pc_police::driver(car) || c.traffic)) return true;
    if (except!=1 && (c.occupied || c.stage!=pc_car::Stage::Free) && int(c.doorSeat)==seat+1) return true;
    if (except!=1 && c.shuffleTicks && int(c.doorSeat)==seat) return true;
    for (auto& q:people) if (int(&q-people)+2!=except &&
        ((q.state.car==car && q.state.seat==seat) || (q.entry.car==car && q.entry.seat==seat))) return true;
    return false;
}
void leaveSeat(int h) {
    auto* p=resident(h);
    if (!p || !p->state.car) return;
    cancel(h);
    p->entry={p->state.car,p->state.seat,0};
    p->command=0x05CD;
    p->remaining=-1;
}
void shuffle(int h,int seat) {
    auto* p=resident(h);
    if (!p || !p->state.car || reserved(p->state.car,seat,h)) return;
    cancel(h);
    p->entry={p->state.car,seat,0};
    p->command=0x0676;
    p->remaining=-1;
}
void enterPassenger(int h,int car,int timeout,int seat) {
    auto* p=resident(h);
    if (!p || !p->state.health || p->state.car || car<1 || car>pc_car::Capacity) return;
    const auto& c=pc_car::cars[car-1];
    if (!c.exists || seat< -2) return;
    const int end=seat==-2 ? 0 : pc_car::modelFor(c.type).passengers();
    for (int i=seat==-2 ? -1 : 0;i<end;i++) {
        if ((seat>=0 && seat!=i) || reserved(car,i,h)) continue;
        stopPair(*p);
        cancel(h);
        p->entry={car,i,0};
        p->command=i<0 ? 0x05CB : 0x05CA;
        p->remaining=timeout<0 ? -1 : int((int64_t(timeout)*60+999)/1000);
        return;
    }
}
void board(int h,int car,int seat) {
    auto* p=resident(h);
    if (!p || !p->state.health || car<1 || car>pc_car::Capacity) return;
    auto& c=pc_car::cars[car-1];
    if (!c.exists || !c.health || seat< -2) return;
    if (seat==-1) {
        for (int i=0;i<pc_car::modelFor(c.type).passengers();i++) if (!reserved(car,i,h)) { seat=i; break; }
        if (seat<0) return;
    } else if (seat==-2) seat=-1;
    if (reserved(car,seat,h)) return;
    stopPair(*p);
    cancel(h);
    auto& s=p->state;
    p->riding=false;
    s.car=car; s.seat=seat; s.motion=Seated;
    s.duck=p->duck=false;
    followSeat(s);
    animate(p->type,Seated,p->player,true);
}
void dismount(int h) {
    auto* p=resident(h);
    if (!p || !p->state.car) return;
    auto& s=p->state;
    auto& c=pc_car::cars[s.car-1];
    if (c.exists) {
        const auto& model=pc_car::modelFor(c.type);
        int side=model.doorSide(s.seat+1);
        float door[3]={side*1.6f,0,0};
        if (model.bus() || model.vanRear(s.seat+1))
            pc_car::entryPoint(model,s.seat+1,side,door);
        s.x=c.x+door[0]*cosf(c.heading)-door[1]*sinf(c.heading);
        s.y=c.y+door[0]*sinf(c.heading)+door[1]*cosf(c.heading);
        ground(s,c.z);
    }
    p->riding=false;
    s.car=0; s.seat=-1;
    cancel(h);
    s.motion=Idle; p->timer=15;
    animate(p->type,Idle,p->player,true);
}
void clearPassengers(int car) {
    for (int i=-1;i<3;i++) if (int h=occupant(car,i)) dismount(h);
    for (auto& p:people) {
        if (p.stolenCar==car) p.stolenCar=0;
        if (p.cover.car==car) p.cover={};
        if (p.entry.car==car || (p.command && p.aim.car==car)) cancel(int(&p-people)+2);
    }
}
void drawPassengers(int car,const unsigned char light[3]) {
    for (int seat=0;seat<3;seat++) if (auto* cop=pc_police::officer(pc_police::partner(car,seat))) {
        float x,y,z;
        seatPosition(pc_car::cars[car-1],seat,x,y,z);
        glPushMatrix();
        glTranslatef(x,y,z);
        seated(cop->skin(),light);
        glPopMatrix();
    }
    for (auto& p:people) if (p.state.car==car) {
        auto& c=pc_car::cars[car-1];
        float x,y,z;
        const auto& model=pc_car::modelFor(c.type);
        if (!model.visibleSeat(p.state.seat+1) && p.command!=0x05CD) continue;
        seatPosition(c,p.state.seat,x,y,z);
        if (p.command==0x0676) x*=1-p.entry.frame/18.f;
        if (p.command==0x05CD) {
            const float side=x<0 ? -1.f : 1.f;
            x+=(side*1.6f-x)*fminf(1,fmaxf(0,(p.entry.frame-12)/36.f));
        }
        glPushMatrix();
        glTranslatef(x,y,z);
        if (model.vanRear(p.state.seat+1)) glRotatef(model.seatYaw(p.state.seat+1),0,0,1);
        render(p.type,p.state,p.player,light);
        glPopMatrix();
    }
}
bool canDismiss(int h) {
    auto* p=resident(h);
    return p && p->recruited && !(p->state.rules & scm::EntityRules::NeverLeave) &&
           pc_scm::runtime().groups().entries[0].slot(h)>=0;
}

static unsigned groupKeys;
extern "C" void pc_group_input(int call,int wait,float yaw) {
    const unsigned keys=unsigned(!!call) | (unsigned(!!wait)<<1);
    const unsigned pressed=keys & ~groupKeys;
    groupKeys=keys;
    const auto& cj=player::g;
    if (!pressed || keys==3 || !loaded || mp_playing() || mp_connecting() ||
        !pc_scm::controlEnabled() || pc_scm::runtime().activePanel() || cj.health<=0 || pc_car::current().occupied) return;
    auto& roster=pc_scm::runtime().groups();
    auto& group=roster.entries[0];
    const bool dismiss=wait && roster.order==scm::Groups::Manual && roster.waiting;
    if (roster.order==scm::Groups::Manual) roster.waiting=wait && group.size();
    if (!dismiss && (!call || !roster.recruitment || group.size()>=recruitLimit())) return;
    Ped* best=nullptr;
    float range=10;
    for (auto& p:people) {
        const auto& s=p.state;
        if (!s.model || !s.health || s.car || s.frozen || s.recovering() || s.area!=world::area() ||
            p.command || p.wave || p.response || p.combat.detained || p.stolenCar) continue;
        const int h=int(&p-people)+2;
        if (dismiss ? !canDismiss(h) : grouped(p) || actorType(h)!=8 || attitude(p,0)>scm::Attitudes::Like) continue;
        const float dx=s.x-cj.x,dy=s.y-cj.y,d=hypotf(dx,dy);
        if (d>=range || dx*sinf(yaw)+dy*cosf(yaw)<.85f*d || !visible(s,cj.x,cj.y,cj.z)) continue;
        best=&p;
        range=d;
    }
    if (!best) return;
    const int actor=int(best-people)+2;
    if (dismiss) {
        roster.detach(actor);
        best->recruited=false;
    } else if (roster.assign(0,actor,false)) {
        stopPair(*best);
        best->recruited=true;
    }
}

void forget(int h) {
    pc_scm::runtime().groups().detach(h);
    mp_game::stopScriptPose(h);
    pc_scm::releaseActor(h);
    cancel(h);
    for (auto& p:people) if (p.command && !p.entry.car && p.aim.actor==h) cancel(int(&p-people)+2);
    for (auto& p:people) if (p.enemy==h) {
        p.enemy=0;
        p.combatTicks=0;
        p.state.aiming=false;
    }
    pc_scm::runtime().damage.remove(scm::Parent::Char,h);
    pc_radar::forgetChar(h);
}

bool canTakeDriverSeat(int car) {
    if (car<1 || car>pc_car::Capacity) return false;
    if (pc_police::driver(car)) return false;
    if (int actor=occupant(car,-1)) {
        const auto* s=lookup(actor);
        return s && s->health && !s->frozen && s->motion==Seated &&
            !(s->rules&(scm::EntityRules::NoDrag|scm::EntityRules::StayWhenJacked));
    }
    return pc_car::cars[car-1].traffic || !reserved(car,-1);
}

bool pullDriver(int id,float x,float y,float z,float heading) {
    if (id<0 || id>=pc_car::Capacity) return false;
    if (!loaded || !canTakeDriverSeat(id+1)) return false;
    const int actor=occupant(id+1,-1);
    if (actor) {
        // Preserve the SCM handle, health, inventory and script flags.
        auto& p=people[actor-2];
        dismount(actor);
        auto& s=p.state;
        s.x=x; s.y=y; s.z=z; s.heading=heading; s.speed=0;
        s.motion=Pulled;
        animate(p.type,Pulled,p.player,true);
        return true;
    }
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
        if (p.scriptType>=0 || grouped(p) || p.state.frozen || p.state.car || p.command || p.stolenCar) continue;
        float d=distance(p.state.x,p.state.y);
        if (d>far && p.state.motion!=Pulled && p.state.motion!=Rise) { slot=&p; far=d; }
    }
    if (!slot) return false;
    if (slot->state.model) {
        forget(int(slot-people)+2);
        stopPair(*slot);
    }
    auto& p=*slot;
    p={};
    auto& skin=pc_car::cars[id].driverSkin;
    p.type=skin>=0 ? skin : chooseSkin();
    skin=-1;
    if (p.type>=Civilians && p.type<pc_police::Skin) p.gang=(p.type-Civilians)/GangSkins;
    p.fightsBack=p.gang>=0 || fightsBack(p.type);
    if (p.fightsBack) { p.stolenCar=id+1; p.pursuit=6*60; }
    p.partner=-1;
    p.from=from; p.to=to;
    p.state={defs[p.type].id,x,y,z,heading,0,Pulled};
    scriptWallet(int(slot-people)+2,5+int((temperSeed>>16)%46));
    animate(p.type,Pulled,p.player,true);
    return true;
}

static State* findState(int h) {
    if (auto* patrol=pc_police::officer(h)) return patrol->cop.model ? &patrol->cop : nullptr;
    if (h<2 || h>Capacity+1) return nullptr;
    auto& s=people[h-2].state;
    return s.model ? &s : nullptr;
}

const State* lookup(int h) { return findState(h); }
unsigned defencePercent(unsigned model) { return model<312 ? skins[model].weakness : 100; }
State* scriptActor(int h) { return findState(h); }

int createScript(int type,int model,float x,float y,float z) {
    if (unsigned(type)>31 || !isfinite(x+y+z) || !loaded) return 0;
    if (model==-1) model=defs[chooseSkin()].id;
    if (model<=0 || model>=312 || !*skins[model].model) return 0;
    Ped* slot=nullptr;
    for (auto& p:people) {
        if (!p.state.model) { slot=&p; break; }
        if (p.scriptType<0 && !grouped(p) && !p.state.frozen && !p.state.car && !p.command &&
            (!slot || distance(p.state.x,p.state.y)>distance(slot->state.x,slot->state.y))) slot=&p;
    }
    if (!slot) return 0;
    int h=int(slot-people)+2;
    if (slot->state.model) { stopPair(*slot); forget(h); }
    *slot={};
    slot->scriptType=type;
    slot->partner=-1;
    slot->type=networkSkin(model,h);
    slot->state={model,x,y,z,0,0,Idle};
    slot->state.area=world::area();
    animate(slot->type,Idle,slot->player,true);
    return h;
}
void streamScripts(original_world& world) {
    unsigned ids[Capacity+pc_police::Capacity+PC_SCRIPT_MODELS+10],n=0;
    for (unsigned i=0;i<10;i++) if (*specialNames[i]) ids[n++]=290+i;
    const unsigned pinned=n;
    int models[PC_SCRIPT_MODELS];
    unsigned count=pc_script_models(models);
    for (unsigned i=0;i<count;++i)
        if (models[i]>0 && models[i]<300) ids[n++]=models[i];
    for (auto& patrol:pc_police::patrols)
        if (patrol.cop.model && patrol.cop.model!=pc_police::Model) ids[n++]=patrol.cop.model;
    for (auto& p:people) if (p.scriptType>=0) {
        if (p.type>=Models && p.type<Models+ExtraSkins && onlineModels[p.type-Models]==retiredSpecial) continue;
        ids[n++]=p.state.model;
    }
    if (!n) return;
    requestSkins(world,ids,n,pinned ? pinned : 1);
    for (auto& p:people) if (p.scriptType>=0) {
        if (p.type>=Models && p.type<Models+ExtraSkins && onlineModels[p.type-Models]==retiredSpecial) continue;
        int slot=networkSkin(p.state.model,unsigned(&p-people)+2);
        if (slot!=p.type || !p.player.clip) {
            p.type=slot;
            animate(slot,p.state.motion,p.player,true);
        }
    }
}
void removeScript(int h,bool release) {
    if (!findState(h)) return;
    if (auto* cop=pc_police::officer(h)) {
        if (!release) cop->dismiss();
        return;
    }
    auto& p=people[h-2];
    if (release) {
        p.recruited=false;
        p.scriptType=-1;
        p.stay=false; p.blockedScans=0;
        p.state.frozen=p.state.skipCollision=p.state.holdPosition=false;
        if (p.type>=Models) {
            p.type=chooseSkin();
            p.state.model=defs[p.type].id;
            animate(p.type,p.state.motion,p.player,true);
        }
        return;
    }
    stopPair(p);
    forget(h);
    p={};
}

int actorType(int h) {
    if (h==1) return 0;
    if (!lookup(h)) return -1;
    if (pc_police::officer(h)) return 6;
    auto& p=people[h-2];
    if (p.scriptType>=0) return p.scriptType;
    return p.gang>=0 ? 7+p.gang : !strcmp(defs[p.type].type,"CIVFEMALE") ? 5 : 4;
}

void changeAttitude(int h,int value,int to,bool clear) {
    if (h<2 || h>Capacity+1 || !lookup(h)) return;
    auto& p=people[h-2];
    if (pc_scm::runtime().relationships().changeActor(p.attitudes,actorType(h),to,value,clear))
        p.scanDelay=0;
}

void attack(int h,int enemy,bool passive) {
    if (h==enemy || h<2 || h>Capacity+1 || !lookup(h) || !lookup(h)->health) return;
    float x,y,z;
    int car=targetCar(enemy);
    if (!car && !opponent(enemy,x,y,z)) return;
    auto& p=people[h-2];
    if (p.state.car || car) {
        if ((car && car==p.state.car) || !p.state.weapons.ammo(p.state.weapons.selected)) return;
        scm::AimOrder q{};
        q.actor=enemy;
        q.ms=p.state.car ? 3000 : 5000;
        q.fire=true;
        q.radius=20;
        q.mode=55;
        q.driveStyle=8;
        q.rightSeat=(p.state.seat+1)&1;
        order(h,p.state.car ? 0x0713 : 0x0672,q);
        return;
    }
    stopPair(p);
    cancel(h);
    p.cover={};
    p.search=0;
    p.enemy=enemy;
    p.passive=passive;
    p.response=-1;
    p.combatTicks=12*60;
    // Repeated alerts must not reset a pending attack. Start a new
    // reaction window after a hit even if the old swing was interrupted.
    if (!p.swingDelay || p.state.motion==Hurt) {
        const int delay=meleeDelay(p);
        if (delay>p.swingDelay) p.swingDelay=delay;
    }
}

void alertGang(int h,int enemy) {
    if (h<2 || h>Capacity+1) return;
    auto& victim=people[h-2];
    const int type=actorType(h);
    const bool gang=gangType(type);
    if (sameGroup(h,enemy) || (gang && actorType(enemy)==type)) return;
    float x,y,z;
    if (int car=targetCar(enemy)) {
        const auto& c=pc_car::cars[car-1];
        x=c.x; y=c.y; z=c.z;
    } else if (!opponent(enemy,x,y,z)) return;
    // CPedIntelligence defaults and CEventEditableResponse::InformRespectedFriends.
    // Keep the closest eligible allies first, independent of spawn order.
    const auto& policy=victim.combat;
    const int limit=policy.informCustom ? policy.informCount : 3;
    const float radius=policy.informCustom ? policy.informRadius : 15.f;
    if (!limit || radius<=0) return;
    struct Candidate { int handle; float distance2; } nearby[Capacity];
    int count=0;
    for (auto& ally:people) {
        const int id=int(&ally-people)+2;
        const auto& s=ally.state;
        if (id==h || id==enemy || !s.model || !s.health || ally.response || ally.command ||
            s.area!=victim.state.area || s.frozen || ally.combat.detained || sameGroup(id,enemy)) continue;
        const int other=actorType(id);
        if ((!gang || other!=type) && attitude(victim,other)!=scm::Attitudes::Respect) continue;
        const float dx=s.x-victim.state.x,dy=s.y-victim.state.y,dz=s.z-victim.state.z;
        const float d2=dx*dx+dy*dy+dz*dz;
        if (d2>=radius*radius || !visible(s,x,y,z)) continue;
        int i=count++;
        while (i && nearby[i-1].distance2>d2) { nearby[i]=nearby[i-1]; --i; }
        nearby[i]={id,d2};
    }
    for (int i=0;i<count && i<limit;++i) attack(nearby[i].handle,enemy);
}

// CTaskComplexFallAndGetUp. Keep the last fall pose until the floor timer
// expires. A fresh floor hit plays in place without restarting the fall.
void fall(int h,bool front,int ms) {
    auto* s=findState(h);
    if (!s || !s->health || s->car || s->frozen || s->bikeFall) return;
    auto* cop=pc_police::officer(h);
    auto* p=resident(h);
    if ((!cop && !p) || (cop && cop->unit)) return;
    if (p) stopPair(*p);
    cancel(h);
    if (cop) cop->wait=0;
    s->motion=front ? FallFace : FallBack;
    s->speed=0; s->aiming=s->duck=false;
    s->groundTicks=ms<0 ? -1 : int((int64_t(ms)*60+999)/1000);
    animate(cop ? cop->skin() : p->type,s->motion,cop ? cop->pose : p->player,true);
}
void endRecovery(int h) {
    if (auto* s=findState(h); s && s->recovering()) s->groundTicks=0;
}
bool recoveryStep(State& s,int slot,anim::Player& pose) {
    if (!s.recovering()) return false;
    anim::advance(pose,1);
    if (pose.time<pose.duration) return true;
    if (s.prone()) {
        if (!peds::groundElapsed(s.groundTicks,1)) return true;
        s.motion=(s.motion==FallFace || s.motion==FloorFace) ? GetUpFront : GetUp;
    } else s.motion=Idle;
    animate(slot,s.motion,pose,true);
    return true;
}
int floorTarget(float heading) {
    int best=0;
    float range=melee::REACH+.3f;
    const float fx=-sinf(heading),fy=cosf(heading);
    for (int i=0;i<Capacity+pc_police::Capacity;i++) {
        const auto& s=i>=Capacity ? pc_police::patrols[i-Capacity].cop : people[i].state;
        if (!s.model || !s.health || !s.prone() || (s.rules&scm::EntityRules::NoTarget) ||
            !world::visibleInArea(s.area,world::area())) continue;
        float x=s.x-player::g.x,y=s.y-player::g.y,along=x*fx+y*fy;
        if (!combat_rules::floorReach(along,x*fy-y*fx,range) || !clearPath(s)) continue;
        best=i+2;
        range=fabsf(along);
    }
    return best;
}
int target(float heading,float range) {
    int best=0;
    const float fx=-sinf(heading),fy=cosf(heading);
    for (int i=0;i<Capacity+pc_police::Capacity;i++) {
        const auto& s=i>=Capacity ? pc_police::patrols[i-Capacity].cop : people[i].state;
        if (!s.model || !s.health || (s.rules&scm::EntityRules::NoTarget) || s.recovering() || s.motion==Seated || s.motion==Pulled || s.motion==Rise) continue;
        float dx=s.x-player::g.x,dy=s.y-player::g.y,d=hypotf(dx,dy);
        if (d>=range || dx*fx+dy*fy<.6f*d || !clearPath(s)) continue;
        best=i+2;
        range=d;
    }
    return best;
}

void strike(float heading,int damage,bool knock,int stomp) {
    int h=stomp ? floorTarget(heading) : target(heading,1.65f);
    const auto& p=player::g;
    if (!stomp && !p.weaponType) {
        const auto* other=h ? lookup(h) : nullptr;
        float reach=other ? hypotf(other->x-p.x,other->y-p.y) : 1.65f;
        if (pc_fight::strikeCar(1,p.x,p.y,p.z+.9f,heading,reach,damage)) return;
    }
    if (h) {
        if (stomp && h!=stomp) return;
        if (const auto* s=lookup(h)) aeped::pedHit({s->x,s->y,s->z+1});
        // Keep the same temperament for repeated hits on this civilian.
        scriptHit(h,damage,pc_police::officer(h) || people[h-2].fightsBack,0,1,knock);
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
    if (hp<=0 && state->health && waveMember(h)) {
        pc_scm::runtime().waveDefeat();
        people[h-2].wave=false;
    }
    if (hp<state->health && state->prone()) {
        auto* cop=pc_police::officer(h);
        auto* p=resident(h);
        if (hp<=0) {
            pc_weapons::drop(*state);
            state->health=state->cash=0;
            state->motion=Down;
            cancel(h);
            if (cop) cop->wait=360;
            else p->timer=0;
        } else {
            state->health=hp;
            state->motion=(state->motion==FallFace || state->motion==FloorFace) ? FloorFace : FloorHit;
            if (state->groundTicks>=0) state->groundTicks=combat_rules::floorTicks;
            animate(cop ? cop->skin() : p->type,state->motion,cop ? cop->pose : p->player,true);
        }
        return;
    }
    if (hp<state->health) state->event.begin(9);
    // Nonfatal gunfire does not eject mission passengers or cancel their
    // driving orders. Collision knock-offs are handled by riderHit.
    if (hp>0 && hp<state->health && state->car && !pc_police::officer(h) && people[h-2].scriptType>=0) {
        state->health=hp;
        state->upperHit=12;
        return;
    }
    if (hp<state->health && state->car) dismount(h);
    if (hp<=0 && state->health>0) pc_weapons::drop(*state);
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
    if (hp>0 && p.combat.upperOnly && !s.recovering()) { s.health=hp; s.upperHit=12; return; }
    stopPair(p);
    s.health=hp>0 ? hp : 0;
    if (!s.health) s.cash=0;
    s.heading=atan2f(s.x-player::g.x,player::g.y-s.y);
    s.speed=0;
    p.cover={}; s.duck=s.aiming=false;
    if (s.health && p.scriptType>=0 && p.entry.car && p.command==0x05CB && p.remaining<0)
        p.entry.frame=0; // Resume an untimed scripted mount after the hit reaction.
    else if (!s.health || p.entry.car || p.stolenCar) cancel(h);
    s.motion=s.health ? Hurt : Down;
    p.response=0;
    animate(p.type,s.motion,p.player,true);
    p.timer=s.health ? (p.player.duration ? p.player.duration : 17) : 0;
}

void respond(int h,bool fight,int ms) {
    if (fight) return attack(h,1);
    if (pc_police::officer(h)) return;
    auto* state=lookup(h);
    if (!state || !state->health) return;
    auto& p=people[h-2];
    stopPair(p);
    cancel(h);
    p.response=int(fminf(600,ms*.06f));
    p.combatTicks=0;
    p.swingDelay=0;
}

void separate(float& x,float& y,float z) {
    for (auto& p:people) {
        auto& s=p.state;
        if (!world::visibleInArea(s.area,world::area()) || !s.model || !s.health || s.car || s.motion==Pulled || fabsf(s.z-z)>1.5f) continue;
        float dx=x-s.x,dy=y-s.y;
        if (fabsf(dx)>=.65f || fabsf(dy)>=.65f) continue;
        float d=hypotf(dx,dy);
        if (d>0 && d<.65f) { x=s.x+dx*.65f/d; y=s.y+dy*.65f/d; }
    }
}

// A beat officer uses the same path graph as pedestrians. Hand the same
// slot and current position to the pursuit controller when a crime is seen.
struct Beat {
    int actor;
    Node *from,*to;
    unsigned retry;
} beat{};
// Keep scripted warrants separate from the temporary ambient crime timer.
static bool chaseSuspect(pc_police::Patrol& unit) {
    auto& cop=unit.cop;
    Ped* suspect=nullptr;
    float best=25;
    for (auto& p:people) {
        auto& s=p.state;
        if (!s.model || !s.health || s.car || s.area!=cop.area || p.combat.detained ||
            !(p.combat.wanted || (p.crimeTicks && pc_scm::rules().ambientCrime))) continue;
        const float d=hypotf(s.x-cop.x,s.y-cop.y);
        if (d<best && fabsf(cop.z-s.z)<3 && visible(cop,s.x,s.y,s.z)) { best=d; suspect=&p; }
    }
    if (!suspect) return false;
    auto& s=suspect->state;
    if (best>1.4f) {
        moveTo(cop,s.x,s.y);
        unit.motion(Run);
    } else {
        stopPair(*suspect);
        cancel(int(suspect-people)+2);
        suspect->combat.detained=true;
        suspect->detentionTicks=600;
        suspect->combat.wanted=false;
        suspect->crimeTicks=0;
        cop.speed=s.speed=0;
        unit.motion(Idle);
    }
    return true;
}

static void ambientAssault() {
    if (!pc_scm::rules().ambientCrime || ticks<nextAssault || ticks%60 || !pc_scm::controlEnabled()) return;
    auto freeWalker=[](const Ped& p) {
        const auto& s=p.state;
        return s.model && s.health && !s.car && !s.frozen && !s.area && s.motion==Walk &&
               p.scriptType<0 && !grouped(p) && !p.wave && !p.command && !p.response && !p.combat.detained;
    };
    for (auto& a:people) {
        if (a.gang<0 || !freeWalker(a) || a.state.weapons.selected || a.crimeTicks) continue;
        for (auto& b:people) {
            if (b.gang>=0 || !freeWalker(b) || fabsf(a.state.z-b.state.z)>1 ||
                hypotf(a.state.x-b.state.x,a.state.y-b.state.y)>5 ||
                !visible(a.state,b.state.x,b.state.y,b.state.z)) continue;
            attack(int(&a-people)+2,int(&b-people)+2);
            a.crimeTicks=900;
            nextAssault=ticks+1200+pick(1200);
            return;
        }
    }
}

static void patrolStreet() {
    using namespace pc_police;
    auto& rules=pc_scm::rules();
    if (beat.actor) {
        auto& unit=*officer(beat.actor);
        auto& s=unit.cop;
        if (s.frozen && s.health) return;
        if (!s.model || unit.chasing || unit.unit || wanted()) {
            if (s.model && wanted()) unit.chasing=true;
            beat={};
            return;
        }
        if (!s.health || unit.wait || s.recovering()) {
            unit.advance();
            return;
        }
        if (!rules.randomCops || rules.war.gangsOnly() || pc_pop::noCops(s.x,s.y) || unit.distance()>65) {
            unit.dismiss();
            beat={};
            return;
        }
        if (chaseSuspect(unit)) return;
        auto* n=beat.to;
        if (!openPath(*n)) { s.speed=0; return; }
        float dx=n->x-s.x,dy=n->y-s.y,d=hypotf(dx,dy);
        if (d<.25f) {
            if (auto* next=nextNode(*n,beat.from)) beat.to=next;
            else { s.speed=0; return; }
            beat.from=n;
            return;
        }
        s.speed=1.35f;
        s.heading=atan2f(-dx,dy);
        float x=s.x+dx/d*s.speed/60,y=s.y+dy/d*s.speed/60;
        pc_car::separate(x,y,s.z);
        if (unit.distance()<12) col::pushSphere(x,y,s.z+.8f,col::PED_RADIUS);
        s.x=x; s.y=y;
        ground(s,s.z+(n->z-s.z)*fminf(1,s.speed/(60*d)));
        unit.motion(Walk);
        return;
    }
    if (detained || player::g.wantedLevel || player::g.health<=0) {
        beat.retry=ticks+600;
        return;
    }
    if (!rules.streaming || ticks<600 || ticks<beat.retry || !ready ||
        !rules.randomCops || rules.war.gangsOnly() || !rules.pedDensity ||
        pc_pop::noCops(player::g.x,player::g.y)) return;
    beat.retry=ticks+180;
    for (auto& patrol:patrols) if (patrol.cop.model) return;
    Node *from=nullptr,*to=nullptr;
    float best=44;
    const auto& cj=player::g;
    for (const auto& area:areas) {
        if (cj.x+best<area.left || cj.x-best>area.right || cj.y+best<area.bottom || cj.y-best>area.top) continue;
        for (unsigned i=0;i<area.count;i++) {
            auto& n=area.nodes[i];
            float d=distance(n.x,n.y);
            if (d<23 || d>=best || fabsf(n.z-cj.z)>4 || !offCamera(n.x,n.y,n.z+1,2) || pc_pop::noCops(n.x,n.y)) continue;
            auto* next=nextNode(n,nullptr);
            if (!next || pc_pop::noCops(next->x,next->y)) continue;
            bool empty=true;
            for (auto& q:people) if (q.state.model && hypotf(n.x-q.state.x,n.y-q.state.y)<2) empty=false;
            for (auto& c:pc_car::cars) if (c.exists && hypotf(n.x-c.x,n.y-c.y)<4) empty=false;
            if (empty) { best=d; from=&n; to=next; }
        }
    }
    if (from) beat={create(from->x,from->y,from->z),from,to,ticks+180};
}

bool waveMember(int h) {
    return h>=2 && h<Capacity+2 && people[h-2].wave;
}

// CGangWars::CreateAttackWave. Reuse local rivals before allocating one
// reinforcement per VM poll. A streamed-out member never counts as a kill.
bool gangOpposition(int gang) {
    const auto& rules=pc_scm::rules();
    const auto& e=rules.war.local;
    if (unsigned(gang)>=GangCount || rules.ignoresPlayer(false)) return false;
    int members=0,slot=-1,retire=-1,corpse=-1;
    float farthest=35*35,corpseDistance=10*10;
    for (int pass=0;pass<2;++pass) for (int i=0;i<Capacity;++i) {
        auto& p=people[i];
        auto& s=p.state;
        if (!s.model) { slot=i; continue; }
        if (p.wave!=(pass==0)) continue;
        const float d=playerDistance2(s.x,s.y);
        if (p.scriptType>=0 || grouped(p) || s.car || s.area || s.frozen || p.entry.car || p.stolenCar || p.riding) continue;
        // A full pool of fallen attackers must not starve the next wave.
        // Keep nearby bodies and all mission actors, even after death.
        if (!p.wave && !s.missionOwned && !s.health && d>corpseDistance && !pc_scm::mountedCar(i+2)) {
            corpse=i;
            corpseDistance=d;
        }
        if (!p.wave && !s.missionOwned && s.health && !p.command && !p.response &&
            d>farthest && pc_police::offCamera(s.x,s.y,s.z+1,2)) {
            farthest=d;
            retire=i;
        }
        if (p.gang!=gang || !s.health || d>50*50 || fabsf(s.z-player::g.z)>6) {
            p.wave=false;
            continue;
        }
        if (!p.wave && (p.command || d>35*35 || s.recovering())) continue;
        if (!p.command && !s.recovering() && (p.enemy!=1 || !p.combatTicks || p.response>=0 || p.passive)) {
            if (pc_car::current().occupied && !rules.gangGear[gang].custom && !s.weapons.ammo(s.weapons.selected))
                s.weapons.give(22,pc_weapons::magazine(22));
            attack(i+2,1);
        }
        if (!p.wave && p.enemy!=1 && !p.command) continue;
        p.wave=true;
        if (++members>=e.wave-e.defeated) return true;
    }
    if (!rules.streaming || !rules.pedDensity || !gangLoaded[gang]) return members>0;
    if (corpse>=0) retire=corpse;
    if (slot<0 && retire>=0) {
        slot=retire;
        forget(slot+2);
        stopPair(people[slot]);
        people[slot]={};
    }
    if (slot<0) return members>0;
    spawn(slot,-1,gang,true);
    auto& p=people[slot];
    if (!p.state.model) return members>0;
    p.wave=true;
    if (!rules.gangGear[gang].custom && !p.state.weapons.ammo(p.state.weapons.selected))
        p.state.weapons.give(22,pc_weapons::magazine(22));
    attack(slot+2,1);
    return true;
}

bool wanderBlocked(float x,float y,float z) {
    return pc_scm::runtime().wanderMarks.blocked(wanderNode(x,y,z));
}
void clearAmbient(const scm::FireRegion& region) {
    for (auto& p:people) {
        auto& s=p.state;
        if (!s.model || p.scriptType>=0 || grouped(p) || p.wave || s.car || p.command ||
            !world::visibleInArea(s.area,world::area()) || !region.contains(s.x,s.y,s.z)) continue;
        stopPair(p);
        forget(int(&p-people)+2);
        p={};
    }
}

void tick(bool lowEnd) {
    if (!world::area() && !mp_playing())
        pc_scm::runtime().wanderMarks.resolve(player::g.x,player::g.y,wanderNode);
    if (!world::area() && !mp_playing()) { ambientAssault(); patrolStreet(); }
    pc_street::vehicleContacts();
    if (ticks%8==0 && !pc_scm::rules().ignoresPlayer(false) && pc_weapons::aiming())
        pc_street::aimAt(pc_weapons::target());
    int count=0,first=-1,second=-1;
    const int limit=pc_pop::limit(lowEnd);
    for (int i=0;i<Capacity;i++) {
        auto& p=people[i];
        if (p.state.model) {
            if (p.wave && pc_scm::rules().war.local.phase!=scm::GangWar::Fighting) {
                p.wave=false;
                if (p.state.health && (p.enemy==1 || p.command)) cancel(i+2);
            }
            auto& roster=pc_scm::runtime().groups();
            if (!p.state.health) roster.detach(i+2);
            if (p.recruited && roster.entries[0].slot(i+2)<0) p.recruited=false;
            if (!world::visibleInArea(p.state.area,world::area())) continue;
            if (p.state.upperHit) --p.state.upperHit;
            if (p.crimeTicks) p.crimeTicks=pc_scm::rules().ambientCrime ? p.crimeTicks-1 : 0;
            if (p.detentionTicks && (p.combat.wanted || !--p.detentionTicks)) {
                p.combat.detained=false;
                p.detentionTicks=0;
            }
            if (p.combat.detained && p.state.health) {
                p.state.speed=0;
                animate(p.type,Idle,p.player,p.state.motion!=Idle);
                p.state.motion=Idle;
                ++count;
                continue;
            }
            p.state.event.advance(1);
            if (p.state.frozen && p.state.health) {
                p.state.speed=0;
                animate(p.type,Idle,p.player,p.state.motion!=Idle);
                p.state.motion=Idle;
                ++count;
                continue;
            }
            const float d2=playerDistance2(p.state.x,p.state.y);
            if (!p.wave && p.scriptType<0 && !grouped(p) && ((!p.state.health && p.timer>=600) || d2>90*90 || (count>=limit && d2>16*16))) {
                forget(i+2);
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
    if (world::area()) { ++ticks; return; }
    if (ticks%15==0) meet();
    if (pc_scm::rules().streaming && ticks%12==0 && first>=0 && count<limit) {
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
    else if (unsigned(job-Models-66)<=cycleCount) loadCycleClip(job-Models-66);
    else {
        for (auto& c:pc_car::cars)
            if (c.exists && c.traffic && c.driverSkin<0 && !pc_police::groundUnit(c.type))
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
    groupKeys=0;
    view->draw_peds=nullptr;
    for (auto& body:bodies) body.mask=0;
    for (auto& p:people) p={};
    for (auto& a:areas) { mem::free(a.nodes); a={}; }
    for (auto& d:defs) d={};
    pc_police::reset();
    beat={};
    releaseModels();
    for (unsigned i=1;i<=cycleCount;i++) if (cycles[i].handle) animstore::release(cycles[i].handle);
    groupCount=cycleCount=0;
    for (auto& c:pc_car::cars) c.driverSkin=-1;
    for (auto& age:lastUse) age=0;
    for (auto& n:gangLoaded) n=0;
    for (auto& mask:memberships) mask=0;
    pc_pop::close();
    serial=0;
    nextAssault=1200;
    job=loaded=ticks=0;
    seed=7; temperSeed=17; fightSeed=31;
}

// CEventGunShot::AffectsPed and CEventGunAimedAt. Loud shots are heard
// behind the listener. Quiet shots require a forward, unobstructed view.
static bool seesThreat(const pc_ped::State& s,float x,float y,float z) {
    if ((y-s.y)*cosf(s.heading)-(x-s.x)*sinf(s.heading)<=0) return false;
    float a[]={s.x,s.y,s.z+1.35f},b[]={x,y,z};
    col::Hit wall;
    return !col::castSegment(a,b,wall);
}
static void reactToThreat(int h,int shooter,float x,float y,bool direct) {
    using namespace pc_ped;
    auto& p=people[h-2];
    if (!canScan(p)) return;
    auto& s=p.state;
    if (s.frozen || p.combat.detained || p.command || p.entry.car || p.response<0 || p.duck || p.combat.jetpack ||
        s.recovering() || s.motion==Down || s.motion==Hurt || s.motion==Counter || s.motion==Pulled || s.motion==Rise ||
        pc_scm::mountedCar(h)) return;
    // CEventGunAimedAt / CEventGunShot. Event 11 is a dead pedestrian.
    const int event=direct ? 31 : 15;
    if (s.event.blocks(event)) return;
    s.event.begin(event);
    const int task=decisionTask(h,shooter,event);
    if (task==1200 || task==1502 || task==1700) {
        attack(h,shooter);
        if (task==1700) alertGang(h,shooter);
        return;
    }
    if (task>=0 && task!=726 && task!=927 && task!=427 && task!=603) return;
    const int type=actorType(h);
    if (task<0 && gangType(type)) {
        if (actorType(shooter)==type) return;
        if (direct || attitude(p,actorType(shooter))==scm::Attitudes::Hate) attack(h,shooter);
        return;
    }
    if (task<0 && direct && s.weapons.ammo(s.weapons.selected) && p.fightsBack) {
        attack(h,shooter);
        return;
    }
    stopPair(p);
    float dx=s.x-x,dy=s.y-y;
    if (fabsf(dx)+fabsf(dy)<.01f) { dx=sinf(s.heading); dy=-cosf(s.heading); }
    p.escapeX=dx; p.escapeY=dy;
    if (p.timer<240 || s.motion!=Run) p.timer=240+int(pick(121));
    p.response=p.timer;
    s.aiming=false;
    if (s.motion!=Run) { s.motion=Run; animate(p.type,Run,p.player,true); }
}
void pc_street::gunshot(int shooter,int weapon,float x,float y,float z) {
    using namespace pc_ped;
    if (mp_playing() || weapon<22 || weapon>38 || weapon==37 ||
        (shooter==1 && pc_scm::rules().ignoresPlayer(false))) return;
    if (shooter==1 && weapon!=23) report(Crime::FireWeapon,1);
    // Test hearing from the shooter's position, visibility from the muzzle.
    const auto* source=lookup(shooter);
    const auto& cj=player::g;
    const float sx=source ? source->x : shooter==1 ? cj.x : x;
    const float sy=source ? source->y : shooter==1 ? cj.y : y;
    const float sz=source ? source->z : shooter==1 ? cj.z : z;
    const int area=source ? source->area : world::area();
    for (int h=2;h<2+Capacity;h++) {
        auto* s=lookup(h);
        if (h==shooter || !s || !s->health || s->car || s->area!=area || sameGroup(h,shooter)) continue;
        const float range=peds::gunshotRange(s->missionOwned || people[h-2].scriptType>=0,
            peds::perceptionRange(gangType(actorType(h))),pc_scm::rules().riotHearing);
        const float dx=s->x-sx,dy=s->y-sy,dz=s->z-sz;
        if (dx*dx+dy*dy+dz*dz>range*range || (weapon==23 && !seesThreat(*s,x,y,z))) continue;
        reactToThreat(h,shooter,x,y,false);
    }
}
void pc_street::aimAt(int h) {
    using namespace pc_ped;
    const auto& p=player::g;
    const auto* s=lookup(h);
    if (mp_playing() || !s || !s->health || s->car || h<2 || p.weaponType<22 || p.weaponType>38 ||
        pc_scm::rules().ignoresPlayer(false) || s->area!=world::area() || sameGroup(h,1)) return;
    const float range=peds::perceptionRange(gangType(actorType(h)));
    const float dx=s->x-p.x,dy=s->y-p.y,dz=s->z-p.z;
    if (dx*dx+dy*dy+dz*dz>=range*range || !seesThreat(*s,p.x,p.y,p.z+1.3f)) return;
    if (pc_police::officer(h)) report(Crime::Aim,h);
    else reactToThreat(h,1,p.x,p.y,true);
}
