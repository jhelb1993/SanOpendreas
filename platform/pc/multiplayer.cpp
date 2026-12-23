#include "platform/pc/checkpoints.h"
#include "platform/pc/population.h"
#include "platform/pc/pad_state.h"
#include "src/multiplayer/nickname.h"
#include "src/multiplayer/scoreboard.h"
#include "audio_stream.h"
#include "platform/pc/entity_view.h"
#include "platform/pc/fight.h"
#include "platform/pc/hud.h"
#include "game/text/gxt.h"
#include "platform/pc/parachute.h"
#include "platform/pc/jetpack.h"
#include "platform/pc/pickup_render.h"
#include "platform/pc/vehicle_pose.h"
#include "platform/pc/climb.h"
#include "platform/pc/custom_models.h"
#include "game/world.h"
#include "game/waterlevel.h"
#include "game/skeleton.h"
#include "game/animstore.h"
#include "platform/pc/surf_pose.h"
#include "game/scm_vm.h"
#include "game/scm_rules.h"
#include <strings.h>
#include "platform/pc/multiplayer.h"
#include "platform/pc/server_browser.h"
#include "src/multiplayer/codepage.h"
#include "src/multiplayer/vehicle_follow.h"
#include "platform/pc/directory.h"
#include <algorithm>
#include "platform/pc/mp_projection.h"
#include "src/multiplayer/client.h"
#include "src/multiplayer/session.h"
#include "src/multiplayer/world_text.h"
#include "src/multiplayer/rcon.h"
#include "platform/pc/preview.h"
#include "platform/pc/gameplay.h"
#include "platform/pc/scm.h"
#include "platform/pc/textdraw.h"
#include "platform/pc/mp_ui.h"
#include "platform/pc/car.h"
#include "platform/pc/bike_steering.h"
#include "platform/pc/audio.h"
#include "platform/pc/vehicle_velocity.h"
#include "engine/input_bits.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/gait.h"
#include "platform/pc/police.h"
#include "game/player.h"
#include "mem/mem.h"
#ifdef __3DS__
#include <3ds.h>
#endif
#include "game/weather.h"
#include "game/collision.h"
#include "platform/pc/weapons.h"
#include "platform/pc/drive_aim.h"
#include "platform/pc/weapon_pose.h"
#include "platform/pc/heavy.h"
#include "audio/aeweaponaudio.h"
#include "audio/audioengine.h"
#include <cmath>
#include <cstdlib>
#include <GL/gl.h>
#include "platform/pc/checkpoint_render.h"
#include <cstdio>
#include <cstring>

// The existing HUD owns the font texture and the orthographic transform.
float pc_text_width(const char*,float,unsigned limit=~0u);
void pc_menu_text(const char *s, float x, float y, float size, unsigned rgb);

namespace {
mp::BrowserClient &client() {
    static mp::BrowserClient session(mp::udp());
    return session;
}
using mp::Phase;
mp::Session &game() {
    static mp::Session session(mp::udp());
    return session;
}
pc_world_view *activeView;
int offlineArea=-1;
player::State offline;
decltype(activeView->draw_vehicle) vehicles;
decltype(activeView->draw_peds) pedestrians;
// Keep animation cursors separate from offline actors. Draw callbacks
// never allocate models or advance the simulation.
static_assert(pc_car::Capacity==mp::Session::MaxCars);
pc_car::Car savedCars[pc_car::Capacity];
int savedIndex;
unsigned carIDs[pc_car::Capacity];
float looseTime;
uint8_t stopCopies[pc_car::Capacity]{};
struct Stunt {
    unsigned vehicle{},frames{};
    float x{},y{},z{},height{},turn{};
    bool grounded{};
    scm::StuntStats::Kind balance=scm::StuntStats::None;
} stunt;
float blastShake;
uint32_t blastTime;

// CPhysical::m_nPhysicalFlags, sampled only for a ClientCheck type 2.
// Transient solver flags without a native counterpart stay clear.
bool physicalFlags(uint32_t& flags) {
    const auto& g=game();
    if (!activeView || g.respawned) return false;
    using R=scm::EntityRules;
    uint16_t rules;
    flags=0;
    if (g.riding) {
        const int slot=pc_car::selected;
        if (unsigned(slot)>=pc_car::Capacity || carIDs[slot]!=g.riding) return false;
        const auto& c=pc_car::cars[slot];
        if (!c.exists || !c.occupied) return false;
        rules=c.rules;
        if (c.heavy) flags|=1u;
        if (g.world.gravity!=0) flags|=1u<<1;
        if (!c.noCollision) flags|=1u<<28;
        const auto water=pc_car::waterState(c);
        if (water!=pc_car::WaterState::Dry) flags|=1u<<27;
        if (water==pc_car::WaterState::Drowning) flags|=1u<<8;
        if (c.contacts || (c.supported && water==pc_car::WaterState::Dry)) flags|=1u<<9;
        if (c.wreckTicks && !c.health) flags|=1u<<29;
    } else {
        if (pc_car::current().occupied) return false;
        rules=pc_scm::rules().player.flags;
        const bool attached=pc_scm::mountedCar()!=0;
        const bool wet=player::isSwimming();
        flags|=1u<<4; // CPed disables turn force.
        if (!pc_scm::rules().playerCombat.noCollision) flags|=1u<<28;
        if (attached) flags|=1u<<25;
        if (wet) flags|=1u<<27;
        if (wet && player::isDiving()) flags|=1u<<8;
        if (!attached && !wet && !player::isClimbing() && !pc_jetpack::active()) {
            if (g.world.gravity!=0) flags|=1u<<1;
            if (!player::inAir()) flags|=1u<<9;
        }
    }
    if (rules&R::Bullet) flags|=1u<<18;
    if (rules&R::Fire) flags|=1u<<19;
    if (rules&R::Collision) flags|=1u<<20;
    if (rules&R::Melee) flags|=1u<<21;
    if (rules&R::Invulnerable) flags|=1u<<22;
    if (rules&R::Explosion) flags|=1u<<23;
    return true;
}
mp::Spawn carSpawn(const pc_car::Car& c) {
    return {c.x,c.y,c.z,c.heading*57.29578f,0,c.pitch,c.roll};
}
// Use the same seat dummy and basis as seats(). Side-facing van seats
// rotate the skeleton in vehicle space before the vehicle rotation.
bool targetFrame(unsigned id,bool vehicle,mp::Spawn& out) {
    auto& g=game();
    auto* r=vehicle || id==g.id ? nullptr : g.findRemote(id);
    if (!vehicle && !r && id!=g.id) return false;
    auto* v=g.vehicle(vehicle ? id : r ? r->car : g.riding);
    if (!v || !g.visibleCar(*v) || v->spawned) return false;
    int slot=int(v-g.cars);
    const auto& c=pc_car::cars[slot];
    if (!c.exists || carIDs[slot]!=v->id) return false;
    auto p=carSpawn(c);
    if (!vehicle) {
        const auto& model=pc_car::modelFor(c.type);
        unsigned seat=r ? r->seat : g.seat;
        if (!model.visibleSeat(seat)) return false;
        float at[3];
        pc_car::seatPoint(model,seat,at);
        mp::HitFrame(p).world(at);
        p.x+=at[0]; p.y+=at[1]; p.z+=at[2];
        if (r) p.skin=r->to.skin;
    }
    out=p;
    return true;
}
void sendMotion(int slot,bool trailer,bool final=false) {
    auto& c=pc_car::cars[slot];
    float speed[]={vx(c),vy(c),c.vertical};
    float turn[]={c.pitchRate,c.rollRate,c.yawRate};
    mp::HitFrame::worldRates(carSpawn(c),turn,pc_car::modelFor(c.type).specialized());
    game().motion(carIDs[slot],carSpawn(c),speed,turn,c.health,trailer,final);
}
uint32_t previousTick,lastUse,lastDrift,swayClock;
mp::HitHistory localHitHistory;
mp::VehicleHistory vehicleHistory[pc_car::Capacity];
mp::VehicleFollow followers[pc_car::Capacity];
mp::BikePassenger bikePassenger;
bool usedProp;
// SA:MP 164/106 pack seven panels in nibbles and four doors in bytes.
// Preserve server severity when a different component changes locally.
static bool twoWheels(unsigned model) {
    switch (model) {
    case 448: case 461: case 462: case 463: case 468: case 481:
    case 509: case 510: case 521: case 522: case 523: case 581: case 586: return true;
    default: return false;
    }
}
static uint8_t tyreOrder(uint8_t bits) {
    return ((bits&1)<<3)|((bits&2)<<1)|((bits&4)>>1)|((bits&8)>>3);
}
static void applyDamage(pc_car::Car& c,const mp::Vehicle& v,bool live) {
    using namespace pc_car;
    const auto& d=v.damage;
    auto part=[&](unsigned mask,bool broken,bool gone) {
        if (gone) {
            removePart(c,mask,live && (mask&(Hood|Trunk|LeftFront|RightFront|Front|Rear)));
            return;
        }
        if (broken) c.damaged|=mask;
        else { c.damaged&=~mask; c.dent(mask)=0; }
        c.missing&=~mask;
    };
    for (int i=0;i<7;i++) {
        unsigned state=(d.panels>>(4*i))&15;
        part(Panels[i],state!=0,state>=3);
    }
    for (int i=0;i<4;i++) {
        unsigned state=(d.doors>>(8*i))&255;
        part(Doors[i],state>=2,state>=4);
        if (state==1 || state==3) c.freeDoors|=1<<i;
        else c.freeDoors&=~(1<<i);
        if (state>=4) c.doors[i]=0;
        else if (c.stage==Stage::Free) c.doors[i]=v.hinges[i]>0 ? 1.f : (state==1 || state==3 ? .35f : 0.f);
    }
    c.brokenLights=d.lights;
    c.burst=twoWheels(v.model) ? ((d.tyres&1 ? 10 : 0)|(d.tyres&2 ? 5 : 0)) : tyreOrder(d.tyres);
}
static mp::VehicleDamage damageState(const pc_car::Car& c,const mp::Vehicle& v) {
    using namespace pc_car;
    auto d=v.damage;
    for (int i=0;i<7;i++) {
        unsigned shift=i*4,old=(d.panels>>shift)&15,mask=Panels[i];
        unsigned value=c.missing&mask ? 3 : c.damaged&mask ? (old==2 ? 2 : 1) : 0;
        d.panels=(d.panels&~(15u<<shift))|(value<<shift);
    }
    for (int i=0;i<4;i++) {
        unsigned shift=i*8,mask=Doors[i];
        unsigned value=c.missing&mask ? 4 : (c.damaged&mask ? 2 : 0)+(c.freeDoors&(1<<i) ? 1 : 0);
        d.doors=(d.doors&~(255u<<shift))|(value<<shift);
    }
    d.lights=c.brokenLights;
    d.tyres=twoWheels(v.model) ? ((c.burst&10 ? 1 : 0)|(c.burst&5 ? 2 : 0)) : tyreOrder(c.burst);
    return d;
}
void applyVehicleShot(mp::Vehicle& v) {
    if (v.hitBy<0) return;
    const int i=int(&v-game().cars);
    auto& c=pc_car::cars[i];
    const bool local=unsigned(v.hitBy)==game().id;
    if (pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Bullet,local)) {
        c.health=v.hp;
        c.playerDamage=local;
        auto& log=pc_scm::runtime().damage;
        log.record(scm::Parent::Car,i+1,scm::Parent::Char,local ? 1 : 1001+v.hitBy);
        log.setCause(scm::Parent::Car,i+1,v.hitWeapon);
    } else v.hp=c.health;
    v.hitBy=-1;
}
unsigned driverAudioInput;
pc_car::RailPose railPoses[pc_car::Capacity];

void placeConsist(int slot) {
    using namespace pc_car;
    auto& g=game();
    const auto& v=g.cars[slot];
    const auto& rail=railPoses[slot];
    auto& engine=cars[slot];
    rail.place(engine,0);
    if (!v.locomotive()) return;
    float tail=modelFor(engine.type).body.lower[1],offset=0;
    for (unsigned n=1;n<=3;n++) {
        auto* coach=g.vehicle(v.id+n);
        if (!coach || coach->trainHead!=v.id || !g.visibleCar(*coach)) {
            offset+=19;
            continue;
        }
        auto& c=cars[coach-g.cars];
        const auto& body=modelFor(c.type).body;
        offset+=fmaxf(1,body.upper[1]-tail+.35f);
        tail=body.lower[1];
        rail.place(c,offset);
        coach->pos=carSpawn(c);
    }
}

void syncCars(float dt,const mp::Spawn& eye,unsigned support) {
    using namespace pc_car;
    auto& g=game();
    // Online play bypasses trafficStep. Advance cosmetics without running
    // offline fire, rollover damage or crime reporting on network vehicles.
    static float visualTicks=0;
    visualTicks+=60*fminf(.25f,fmaxf(0,dt));
    while (visualTicks>=1) {
        stepDamageVisuals();
        visualTicks-=1;
    }
    bool detonated[Capacity]{};
    bool wasInside=current().occupied;
    if (g.serverPlacement) {
        // A new RPC 70 supersedes a leave task even for the same seat.
        pc_car::cancelBoard();
        clearSurf(0);
    }
    if (!g.riding || !g.seat || !wasInside || g.dead() || g.spectating)
        bikePassenger={};
    auto& target=current();
    if (target.stage!=Stage::Free) {
        const auto& v=g.cars[selected];
        const bool departing=target.stage==Stage::Leave || target.stage==Stage::JumpOut;
        const bool entering=!departing && target.stage!=Stage::Close;
        const bool stale=entering ? (g.boarding!=v.id || !g.canBoard(v.id,g.boardSeat,g.boardingDriver)) :
            (departing ? g.riding!=v.id || g.seat!=target.doorSeat : g.riding!=0);
        if (!v.id || v.id!=carIDs[selected] || !v.hp || g.health<=0 || stale ||
            (target.stage!=Stage::JumpOut && (hypotf(target.x-v.pos.x,target.y-v.pos.y)>.65f || fabsf(target.z-v.pos.z)>.6f))) {
            target.entryDoor()=0;
            target.stage=Stage::Free;
            g.boarding=g.boardSeat=0;
            if (!g.riding && !wasInside) pc_actor_tick(PC_IDLE,0);
        }
    }
    // Only reorder model requests. Gameplay handles and trailer links stay stable.
    int models[Capacity]{},parents[Capacity]{},count=0;
    float distance[Capacity]{};
    const auto* watched=g.watch.rpc==126 ? g.findRemote(g.watch.target) : nullptr;
    const unsigned cameraCar=watched ? watched->car : g.watch.rpc==127 ? g.watch.target : 0;
    auto* towing=g.vehicle(g.riding);
    for (int i=0;i<Capacity;i++) if (g.visibleCar(g.cars[i])) {
        const auto& v=g.cars[i];
        if (auto* trailer=g.vehicle(v.trailer); trailer && g.visibleCar(*trailer)) parents[trailer-g.cars]=i+1;
        if (!vehicles) continue;
        bool focus=cameraCar==v.id;
        float dx=v.pos.x-eye.x,dy=v.pos.y-eye.y,dz=v.pos.z-eye.z;
        bool pinned=v.id==support || (towing && v.id==towing->trailer);
        float d=v.id==g.riding || v.id==g.boarding ? -3.f : focus ? -2.f : pinned ? -1.f : dx*dx+dy*dy+dz*dz;
        int j=count++;
        while (j && distance[j-1]>d) {
            distance[j]=distance[j-1]; models[j]=models[j-1]; --j;
        }
        distance[j]=d;
        models[j]=v.model;
    }
    // InitGame model counts are preload hints. Keep every live request
    // ahead of them and leave room for streamed models on handhelds.
    if (vehicles) {
        int spare=2;
        for (int i=0;i<212 && count<Capacity && spare;i++) if (g.settings.models[i]) {
            bool present=false;
            for (int j=0;j<count;j++) if (models[j]==400+i) present=true;
            if (!present) { models[count++]=400+i; --spare; }
        }
        streamOnline(activeView->world,models,-1);
    }
    for (int i=0;i<Capacity;i++) {
        auto& c=cars[i];
        auto& v=g.cars[i];
        if (!g.visibleCar(v)) {
            if (carIDs[i]) { clearSurf(i+1); c={}; carIDs[i]=0; }
            continue;
        }
        bool fresh=v.spawned || v.id!=carIDs[i];
        auto& rail=railPoses[i];
        const bool headingChanged=v.headingDirty;
        if (fresh) rail={};
        if (fresh || v.correction) {
            if (v.id==g.riding) g.contact={};
            vehicleHistory[i].clear();
            if (v.id==g.riding || (carIDs[i] && carIDs[i]==localHitHistory.vehicle)) localHitHistory.clear();
        }
        v.spawned=false;
        if (fresh) {
            pc_scm::runtime().damage.remove(scm::Parent::Car,i+1);
            clearSurf(i+1); c={}; carIDs[i]=v.id;
        }
        c.exists=true;
        c.type=onlineType(v.model);
        if (v.tuningDirty || fresh) {
            for (int slot=0;slot<17;slot++) c.applyUpgrade(slot,v.upgrades[slot]);
            c.paintjob=v.paintjob;
            v.tuningDirty=false;
        }
        // SA:MP colour tags do not occupy any of the eight plate cells.
        unsigned cell=0;
        c.plate={};
        for (unsigned j=0;j<16 && v.plate[j] && cell<8;++j) {
            if (v.plate[j]=='{' && j+7<16 && strspn(v.plate+j+1,"0123456789abcdefABCDEF")==6 && v.plate[j+7]=='}') {
                j+=7;
                continue;
            }
            c.plate.text[cell++]=v.plate[j];
        }
        c.primaryColor=v.primary;
        c.secondaryColor=v.secondary;
        c.occupied=g.riding==v.id;
        if (fresh || v.correction || !c.occupied || g.seat) c.knockOffSpeed=c.riderDelay=0;
        if (c.occupied && g.seat) {
            float delta[3];
            if (fresh || !twoWheels(v.model) || modelFor(c.type).ide.id!=int(v.model))
                bikePassenger={};
            else if (bikePassenger.impact(v,previousTick,delta)) passengerImpact(c,delta);
        }
        const bool pushed=c.remoteDriver && c.coast==70;
        const bool driven=g.driven(v.id);
        c.remoteDriver=!c.occupied && driven;
        if (fresh || v.correction || v.headingDirty || !driven) followers[i]={};
        if (v.headingDirty) {
            setWorldHeading(c,v.pos.angle);
            c.yawRate=0;
            v.headingDirty=false;
        }
        if (!c.occupied || g.seat) {
            const bool recent=(c.remoteDriver || (c.occupied && g.seat)) && previousTick-v.updated<350;
            c.boosting=v.remoteBoost && recent;
            c.brakeLights=v.remoteBrake && recent;
        }
        if (fresh || v.damageDirty) {
            // RepairVehicle pairs full health with an empty damage mask.
            if (!fresh && (v.healthDirty || v.repairPending) && v.hp==1000 && v.damage==mp::VehicleDamage{}) {
                auto ignition=c.ignition;
                repair(c);
                c.ignition=ignition;
                if (!v.paramsDirty) for (auto& h:v.hinges) h=-1;
            }
            const unsigned previousBurst=c.burst;
            applyDamage(c,v,!fresh && unsigned(modelFor(c.type).ide.id)==v.model);
            if (!fresh && (c.burst&~previousBurst)) pc_audio::event(c,aeveh::EV_TYRE_BURST);
            v.damageDirty=v.repairPending=false;
        }
        const bool wasAlive=!fresh && c.health>0;
        applyVehicleShot(v);
        if (v.healthDirty && v.hp>0) {
            c.wreckTicks=0;
            if (v.hp>=250) c.burnTicks=0;
        }
        // A local script can blow up an empty vehicle between network ticks.
        if (!fresh && !v.correction && !c.health && c.wreckTicks && !driven) v.hp=0;
        v.healthDirty=false;
        if (fresh || v.paramsDirty) {
            c.ignition=v.engine==1 ? Car::Ignition::On :
                v.engine==0 || g.manualEngineLights ? Car::Ignition::Off : Car::Ignition::Auto;
            if (!c.engineOn()) c.engineRatio=c.power=0;
            c.lightControl.manual=v.lights==1 ? scm::CarLights::On :
                v.lights==0 || g.manualEngineLights ? scm::CarLights::Off : scm::CarLights::Auto;
            c.access.lock=v.locked==1 ? scm::CarAccess::Locked : scm::CarAccess::Unlocked;
            c.objective=v.objective;
            c.openWindows=v.openWindows;
            c.alarm=v.alarm==1;
            for (int j=0;j<6;j++) if (v.hinges[j]>=0) setDoor(c,j,v.hinges[j]);
            v.paramsDirty=false;
        }
        // CAEVehicleAudioEntity::ProcessVehicleSirenAlarmHorn
        c.alarmTime=c.alarm ? fmodf(c.alarmTime+dt,.75f) : 0;
        if (!c.occupied || g.seat) c.hornHeld=false;
        if (fresh || v.sirenDirty) c.siren=v.siren;
        v.sirenDirty=false;
        if (c.occupied) {
            selected=i;
            c.doorSeat=g.seat;
        }
        const bool foreignSeat=g.seat && !c.occupied;
        // A repeated stop must not erase a new local impact. A moving
        // remote body or explicit server correction still takes priority.
        const bool remoteMotion=v.loose && previousTick-v.updated<150 &&
            (v.velocity[0] || v.velocity[1] || v.velocity[2] ||
             v.angular[0] || v.angular[1] || v.angular[2]);
        if (v.correction || driven || parents[i] || foreignSeat || remoteMotion) c.coast=0;
        // 209 is unreliable. Repeat the resting transform at most twice
        // and cancel as soon as ownership, identity or motion changes.
        if (fresh || v.correction || driven || parents[i] || foreignSeat || v.loose ||
            c.coast || g.spectating || !c.health) stopCopies[i]=0;
        if (stopCopies[i] && previousTick-v.sentMotion>=g.sendInterval(g.riding!=0)) {
            sendMotion(i,false,true);
            --stopCopies[i];
        }
        if (v.railEngine()) {
            // CRemotePlayer::UpdateTrain only teleports on a large horizontal error.
            const bool local=c.occupied && !g.seat;
            const bool remote=driven && !local;
            if (fresh || v.correction || headingChanged || (remote &&
                (fabsf(c.x-v.pos.x)>10 || fabsf(c.y-v.pos.y)>10))) {
                c.x=v.pos.x; c.y=v.pos.y; c.z=v.pos.z;
                c.heading=v.pos.angle*.01745329252f;
                // CVehicle maps the spawn rotation to the 06D8 direction flag.
                // A subsequent 07C7 teleport keeps that direction on bends.
                const float sign=rail.sign;
                if (rail.locate(c)) {
                    if (fresh && !remote) rail.sign=v.pos.angle>180 ? 1.f : -1.f;
                    else if (!fresh && !headingChanged) rail.sign=sign;
                }
            }
            if (rail.track>=0) {
                c.coast=0;
                if (!local) {
                    rail.speed=0;
                    if (remote && previousTick-v.updated<350 && !v.correction)
                        memcpy(&rail.speed,&v.thrustOrTrainSpeed,sizeof rail.speed);
                    rail.advance(dt);
                }
                if (!v.hp) rail.speed=0;
            }
        }
        if (!fresh && !v.correction && ((c.occupied && !g.seat) || c.coast ||
            (parents[i] && g.cars[parents[i]-1].id==g.riding && !g.seat))) continue;
        const bool moving=v.loose || driven;
        if (parents[i] && v.loose && previousTick-v.updated>350) v.loose=false;
        float motion[3]{};
        const auto p=moving && (!parents[i] || v.loose) ? v.predicted(previousTick,motion) : v.pos;
        if (c.remoteDriver && !parents[i])
            followers[i].contact(v,previousTick,dt,pushed,vx(c),vy(c),motion);
        const auto& model=modelFor(c.type);
        const bool airOrBoat=model.rotor() || model.plane() || model.boat();
        const float t=followers[i].advance(v,previousTick,p,motion,dt,moving,fresh,c.x,c.y,c.z,airOrBoat);
        c.heading+=remainderf(p.angle*.01745329252f-c.heading,6.2831853f)*t;
        c.pitch+=remainderf(p.pitch-c.pitch,6.2831853f)*t;
        c.roll+=remainderf(p.roll-c.roll,6.2831853f)*t;
        // A fresh stream of an existing wreck is not a live explosion.
        if (wasAlive && !v.hp && !c.wreckTicks) {
            explode(c);
            detonated[i]=true;
        }

        if (v.hp>=250) c.wreckTicks=0;
        c.health=v.hp;
        c.speed=c.lateral=c.vertical=0;
        c.pitchRate=c.rollRate=c.yawRate=0;
        if (c.remoteDriver || (c.occupied && g.seat)) {
            const float axis=previousTick-v.updated<350 ? fmaxf(-1,fminf(1,-v.steering/128.f)) : 0;
            c.rawSteer+=(axis-c.rawSteer)*(1-expf(-10*dt));
            const auto& handling=modelFor(c.type).handling;
            const float forward=motion[1]*cosf(c.heading)-motion[0]*sinf(c.heading);
            c.steer=model.bike() ? bikeWheelAngle(model,c.rawSteer,forward,c.roll,true,c.surface[0]) :
                handling.steering_lock*.01745329252f*c.rawSteer*fabsf(c.rawSteer);
            c.steerRear(handling.handling_flags,previousTick-v.updated<350 && v.remoteHandbrake,c.steer,50*dt);
        }
        if (moving && previousTick-v.updated<=150 && !v.correction) {
            c.speed=motion[1]*cosf(c.heading)-motion[0]*sinf(c.heading);
            c.lateral=motion[0]*cosf(c.heading)+motion[1]*sinf(c.heading);
            c.vertical=motion[2];
            mp::HitFrame::localRates(carSpawn(c),v.angular,c.pitchRate,c.rollRate,c.yawRate,modelFor(c.type).specialized());
        }
        if (model.rotor() || model.plane()) {
            // Stock sync has health and ignition but no rotor speed.
            const float target=!c.engineOn() ? 0 : model.rotor() ? c.rotorLimit() :
                fminf(1,.3f+fabsf(c.speed)*.02f);
            c.rotorRPM+=fmaxf(-dt,fminf(dt,target-c.rotorRPM));
            c.spin=remainderf(c.spin+(model.rotor() ? 35.f : 32.f)*c.rotorRPM*dt,6.2831853f);
        } else if (moving && !v.correction) {
            const float front=fmaxf(.2f,.5f*model.ide.wheel_front);
            const float rear=fmaxf(.2f,.5f*model.ide.wheel_rear);
            c.spin=remainderf(c.spin+dt*c.speed/front,6.2831853f);
            for (int w=0;w<4;w++) {
                c.wheelRate[w]=c.speed/(w<2 ? front : rear);
                c.wheelSpin[w]=remainderf(c.wheelSpin[w]+dt*c.wheelRate[w],6.2831853f);
            }
        }
        v.correction=false;
    }
    // Place after model and state updates, independent of pool slot order.
    for (int i=0;i<Capacity;i++) if (g.visibleCar(g.cars[i]) && g.cars[i].railEngine() && railPoses[i].track>=0)
        placeConsist(i);
    // Simulate only loose cars pushed here. The server arbitrates nearest-player ownership.
    if (g.spectating) looseTime=0;
    else looseTime+=dt;
    while (looseTime>=1.f/60) {
        // Offline traffic normally ticks fires. Online the driver owns the
        // countdown, passengers and observers follow the synced health.
        for (int i=0;i<Capacity;i++) {
            auto& c=cars[i];
            auto& v=g.cars[i];
            if (!v.id || !c.exists) continue;
            if (c.wreckTicks) --c.wreckTicks;
            // A driver who shuffles to a passenger seat can still own
            // the unoccupied motion until another driver takes over.
            if (c.coast && !c.scriptMotion && !parents[i] && (c.occupied ? g.seat && !g.driven(v.id) : !g.seat && !c.remoteDriver)) {
                coastStep(c);
                if (!c.coast) {
                    c.speed=c.lateral=c.vertical=0;
                    c.pitchRate=c.rollRate=c.yawRate=0;
                    stopCopies[i]=2;
                }
                sendMotion(i,false,!c.coast);
            }
            if (c.remoteDriver || (c.occupied && g.seat)) {
                c.burnTicks=0;
                continue;
            }
            const auto& model=modelFor(c.type);
            const bool afloat=model.boat() && model.ide.id==int(v.model) &&
                (c.health<250 || c.upZ()<0 || c.flooding>0) && waterState(c)!=WaterState::Dry;
            if (afloat && !c.occupied && !parents[i] && !v.loose && !c.contacts && c.flooding<1)
                c.coast=70;
            if (!afloat && c.health>0 && !c.wreckTicks && burning(c)) {
                if (vehicle_action::advanceFire(c.burnTicks,1u,vehicle_action::FuseSeconds*60u)) {
                    explode(c);
                    detonated[i]=true;
                }
            } else c.burnTicks=0;
            if (!c.health) {
                if (!v.wrecked && !v.deathReported && !c.wreckTicks) {
                    explode(c);
                    detonated[i]=true;
                }
                // Publish the final health before the occupant's death
                // clears riding. Passengers never own this transition.
                if (detonated[i] && v.hp>0 && c.occupied) {
                    float vel[]={vx(c),vy(c),c.vertical};
                    g.drive(carSpawn(c),vel,0,0,0);
                }
                const bool publishLoose=detonated[i] && !c.occupied && v.hp>0 && !v.deathReported;
                v.hp=0;
                g.reportVehicleDeath(v.id);
                if (publishLoose && v.deathReported) sendMotion(i,false,true);
            } else if (!v.deathReported && model.ide.id==int(v.model)) {
                if (!model.boat() && waterState(c)==WaterState::Drowning) {
                    const float dx=c.x-player::g.x,dy=c.y-player::g.y,dz=c.z-player::g.z;
                    if (dx*dx+dy*dy+dz*dz<200.f*200.f) g.reportVehicleDeath(v.id,true);
                }
            }
        }
        looseTime-=1.f/60;
    }
    entity_limits::VehicleMask synced=0;
    for (int i=0;i<Capacity;i++) if (parents[i] && g.cars[i].loose) synced|=entity_limits::vehicleBit(i);
    pc_scm::towVehicles(parents,synced);
    for (int i=0;i<Capacity;i++) if (parents[i] && !g.cars[i].loose)
        g.cars[i].pos=carSpawn(cars[i]);
    // Resolve after all vehicle positions and ownership are current.
    for (int i=0;i<Capacity;i++) if (detonated[i]) {
        pc_heavy::vehicleBlast(i+1);
        if (g.dead()) current().occupied=false;
    }
    if (wasInside && !g.riding && !g.spectating && !g.respawned) {
        const auto& p=player::g;
        pc_walk_resume(p.x+1.6f*cosf(p.heading),p.y+1.6f*sinf(p.heading),p.z);
    }
}
// Grenades are reconstructed from the fire edge and aim direction.
// Each client resolves map collision and its own received damage.
struct Grenade {
    int owner;
    float p[3],v[3],life;
    uint32_t start;
    unsigned steps;
    unsigned serial=0;
    bool final=false;
};
Grenade grenades[16]{};
bool clearPath(const float* a,const float* b) {
    col::Hit wall;
    return !col::castSegment(a,b,wall);
}
bool duckMotion(unsigned id);
// CPedIntelligence::TestForStealthKill. Use the same nearest visible
// target on both clients. Packet 207 carries the pose, not a target ID.
int knifeBehind(int owner,float x,float y,float z,float angle) {
    auto& g=game();
    const float a[]={x,y,z};
    int best=-1;
    float limit=2.5f*2.5f;
    auto consider=[&](int id,float tx,float ty,float tz,float heading,float speed) {
        float dx=tx-x,dy=ty-y,dz=tz-z,d=dx*dx+dy*dy;
        if (speed>2.2f || d<.01f || d+dz*dz>limit || fabsf(dz)>.65f ||
            dy*cosf(heading)-dx*sinf(heading)<=0 ||
            dy*cosf(angle)-dx*sinf(angle)<.85f*sqrtf(d)) return;
        const float b[]={tx,ty,tz};
        if (!clearPath(a,b)) return;
        if (d+dz*dz==limit && best>=0 && id>best) return;
        limit=d+dz*dz;
        best=id;
    };
    for (const auto& r:g.peers) {
        if (r.id<0 || r.id==owner || r.car || r.health<=0 || !r.synced ||
            r.action.special==1 || r.animation==1208 || r.animation==1209 || r.animation==1155 || r.animation==1156 || duckMotion(r.animation) || previousTick-r.time>1000) continue;
        consider(r.id,r.to.x,r.to.y,r.to.z,r.to.angle*.01745329252f,r.speed);
    }
    if (owner!=int(g.id) && !g.riding && !g.dead() && !g.spectating && !player::isDown() && !player::isCrouching()) {
        const auto& p=player::g;
        consider(g.id,p.x,p.y,p.z+.9f,p.heading,p.speed);
    }
    return best;
}
void combatAction(int owner,int type,float x,float y,float z,float angle,float pitch,uint32_t stamp,unsigned animation=0) {
    auto& g=game();
    if (pc_heavy::handles(type)) {
        float origin[]={x,y,z};
        pc_heavy::fire(1001+owner,type,origin,-angle,pitch,previousTick-stamp);
        return;
    }
    if (type==16) {
        // A reliable correction may arrive before the peer's fire edge.
        for (auto& b:grenades) if (b.owner==owner && b.serial && b.life>0 &&
            int32_t(stamp-b.start)>-400 && int32_t(stamp-b.start)<400) return;
        for (auto& b:grenades) if (b.life<=0) {
            float speed=15*cosf(pitch);
            b={owner,{x,y,z+.35f},{-sinf(angle)*speed,cosf(angle)*speed,5-15*sinf(pitch)},2.5f,stamp,0};
            break;
        }
        return;
    }
    if (type!=4 && type!=0) return;
    float a[]={x,y,z};
    int best=-1;
    float range=type==4 ? 1.95f : 1.65f;
    auto consider=[&](int id,float tx,float ty,float tz) {
        if (owner==id) return;
        if (owner==int(g.id)) {
            if (g.teammate(id)) return;
        } else if (auto* attacker=g.findRemote(owner)) {
            if (id==int(g.id) && g.teammate(owner)) return;
            if (attacker->team!=255 && id>=0 && id<1000) {
                auto* peer=g.findRemote(id);
                if (peer && peer->team==attacker->team) return;
            }
        }
        float dx=tx-x,dy=ty-y,d=hypotf(dx,dy),b[]={tx,ty,tz};
        if ((d<range || (d==range && best>=0 && id<best)) && fabsf(tz-z)<1.15f && dy*cosf(angle)-dx*sinf(angle)>=.45f*d && clearPath(a,b)) {
            best=id;
            range=d;
        }
    };
    // Reconstruct the nearest contact on the victim too. A swing in a
    // crowd must not damage every client inside the attack cone.
    for (auto& r:g.peers) if (r.id>=0 && r.synced && previousTick-r.time<=1000 && r.health>0 && !r.car)
        consider(r.id,r.to.x,r.to.y,r.to.z);
    for (auto& r:g.actors) if (r.id>=0 && r.health>0)
        consider(mp::Session::ActorBase+r.id,r.pos.x,r.pos.y,r.pos.z);
    if (owner!=int(g.id) && !g.riding && !g.dead() && !g.spectating) {
        const auto& p=player::g;
        consider(g.id,p.x,p.y,p.z+.9f);
    }
    if (!type && pc_fight::strikeCar(owner==int(g.id) ? 1 : owner+1001,x,y,z,angle,range,8)) return;
    if (best>=0 && (owner==int(g.id) || best==int(g.id))) {
        float before=g.health+g.armour;
        g.impact(owner,best,type,type==4 ? 19.8f : 5.28f);
        if (best==int(g.id) && g.health>0 && g.health+g.armour<before) {
            pc_ped::playerHit();
            if (!type && pc_fight::knocksDown(animation)) {
                const auto& p=player::g;
                const bool behind=(y-p.y)*cosf(p.heading)-(x-p.x)*sinf(p.heading)<0;
                pc_fight::fall(behind,700);
            }
        }
    }
}
// Reconstruct the same 150 physics steps at any render rate. The fuse
// includes time spent waiting for a reordered aim packet.
void stepGrenades(uint32_t now) {
    constexpr float dt=1.f/60;
    auto& g=game();
    for (auto& s:g.shots) if (s.dirty) {
        s.dirty=false;
        Grenade* match=nullptr;
        Grenade* unused=nullptr;
        uint32_t release=s.received-s.tick*1000/60;
        for (auto& b:grenades) {
            if (b.life<=0 && !unused) unused=&b;
            if (b.owner!=int(s.owner)) continue;
            if (b.serial==s.serial) { match=&b; break; }
            if (!b.serial && b.start && int32_t(release-b.start)>-450 &&
                int32_t(release-b.start)<450) match=&b;
        }
        // A local timeout may already have resolved this blast.
        if (match && match->life<=0) continue;
        if (!match) match=unused;
        if (!match) continue;
        auto& b=*match;
        b.owner=s.owner;
        b.serial=s.serial;
        b.start=release;
        b.final=s.tick==150;
        b.steps=b.final ? 149 : s.tick;
        b.life=(150-b.steps)*dt;
        memcpy(b.p,s.p,sizeof b.p);
        memcpy(b.v,s.v,sizeof b.v);
    }
    for (auto& b:grenades) if (b.life>0) {
        uint32_t age=now-b.start;
        unsigned target=age>=2500 ? 150 : age*60/1000;
        // Give the reliable final snapshot time to arrive. Fall back to
        // prediction on timeout if the side script stops or loses interest.
        if (b.serial && !b.final && age<2850 && target==150) target=149;
        while (b.steps<target) {
            ++b.steps;
            b.life=(150-b.steps)*dt;
            if (!b.life) {
                auto blast=[&](int target,float x,float y,float z) {
                    float dst[]={x,y,z};
                    float d=hypotf(hypotf(x-b.p[0],y-b.p[1]),z-b.p[2]);
                    if (d<8 && clearPath(b.p,dst)) g.impact(b.owner,target,16,100.f*(1-d/8));
                };
                if (b.owner==int(g.id)) for (auto& r:g.peers)
                    if (r.id>=0 && r.health>0) blast(r.id,r.to.x,r.to.y,r.to.z);
                if (b.owner==int(g.id)) for (auto& r:g.actors)
                    if (r.id>=0 && r.health>0) blast(mp::Session::ActorBase+r.id,r.pos.x,r.pos.y,r.pos.z);
                for (int i=0;i<pc_car::Capacity;i++) {
                    const auto& c=pc_car::cars[i];
                    if (!c.exists || !c.health || !pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Explosion,b.owner==int(g.id))) continue;
                    float dst[]={c.x,c.y,c.z+.3f};
                    float d=hypotf(hypotf(dst[0]-b.p[0],dst[1]-b.p[1]),dst[2]-b.p[2]);
                    if (d<8 && clearPath(b.p,dst))
                        mp_game::heavyCar(i,int(900*(1-d/8)),b.owner==int(g.id) ? 1 : b.owner+1001);
                }
                const auto& p=player::g;
                blast(g.id,p.x,p.y,p.z+.9f);
                continue;
            }
            if (b.life<.15f || (!b.v[0] && !b.v[1] && !b.v[2])) continue;
            b.v[2]-=9.81f*dt*mp_game::gravityScale();
            float end[3];
            for (int i=0;i<3;i++) end[i]=b.p[i]+dt*b.v[i];
            col::Hit wall;
            if (col::castSegment(b.p,end,wall)) {
                float normal[]={wall.nx,wall.ny,wall.nz};
                float dot=0;
                for (int i=0;i<3;i++) dot+=normal[i]*b.v[i];
                for (int i=0;i<3;i++) {
                    b.p[i]+=(end[i]-b.p[i])*fmaxf(0,wall.t-.04f);
                    b.v[i]=.53f*b.v[i]-.88f*dot*normal[i];
                }
            } else memcpy(b.p,end,sizeof end);
            // Short sub-grid steps can quantize to the same collision coordinate.
            // Sweep the grenade radius and let slow bounces settle above the mesh.
            col::Hit floor;
            float top=b.p[2]+.15f+fmaxf(0,-b.v[2]*dt);
            if (col::groundAt(b.p[0],b.p[1],top,b.p[2]-.1f,floor) && floor.nz>.5f) {
                b.p[2]=floor.z+.085f;
                if (b.v[2]<0) {
                    b.v[2]*=-.35f;
                    b.v[0]*=.53f;
                    b.v[1]*=.53f;
                }
                if (b.v[2]<.6f && hypotf(b.v[0],b.v[1])<.8f)
                    b.v[0]=b.v[1]=b.v[2]=0;
            }
        }
    }
}
// Animation indices in the open.mp animation table, carried by packet 207.
constexpr unsigned weaponAnims[]={758,749,750,751,644,645,747,745,746};
constexpr unsigned fightIdle=1142, firstPunch=1136;
constexpr unsigned glide=1195, land=1196, launch=1197, launchRight=1198;
bool runStop(unsigned id) { return id==1234 || id==1235; }
// PED, then SWIM, in pc_motion order from PC_DUCK through PC_GLIDE.
constexpr unsigned extraMovement[]={1274,1216,1159,1158,1160,1161,1162,1163,1069,1070,1065,1066,1062,1064,1067,1130,1133,1129,1208,1155,1052,1053,1156,1543,1538,1539,1540,1544,1541};
static_assert(sizeof extraMovement/sizeof *extraMovement==PC_SEATED-PC_DUCK);
bool duckMotion(unsigned id) { return id==1274 || id==1216 || id==1159 || id==1158 || id==1069 || id==1070; }
bool locomotion(unsigned id) {
    for (unsigned clip:extraMovement) if (clip==id) return true;
    return (id>=glide && id<=launchRight) || id==1189 || id==1266 || id==1231 ||
           id==1246 || runStop(id) || pc_ped::gaitAnimation(id);
}
unsigned peerAnimation(const mp::Remote& r) {
    using Gait=mp::Remote::Gait;
    if (!r.animation && !r.car && !r.action.special && !*r.action.name) {
        if (r.gait==Gait::Launch) return launch;
        if (r.gait==Gait::Glide) return glide;
        if (r.gait==Gait::Land) return land;
        if (r.gait!=Gait::None && !r.aiming && !r.attacking) {
            const int motion=r.gait==Gait::Walk ? PC_WALK : r.gait==Gait::Sprint ? PC_SPRINT : PC_RUN;
            if (!game().usePlayerPedAnims) {
                auto gait=pc_ped::gaitClip(r.to.skin,motion);
                if (gait.id) return gait.id;
            }
            return motion==PC_WALK ? 1266 : motion==PC_SPRINT ? 1246 : 1231;
        }
    }
    const auto& s=pc_fight::styles[pc_fight::index(r.fightingStyle)];
    if (!r.weapon && r.animation==fightIdle) return s.idle;
    if (!r.weapon && r.animation-firstPunch<3) return s.first+(r.animation-firstPunch)%s.count;
    return r.animation;
}
unsigned networkAnimation() {
    int motion=pc_actor_motion();
    if (unsigned id=pc_chute::animation(motion)) return id;
    if (motion>=PC_DUCK && motion<PC_SEATED) return extraMovement[motion-PC_DUCK];
    switch (motion) {
    case PC_IDLE: case PC_WALK: case PC_RUN: case PC_SPRINT: return pc_ped::activeGaitId();
    case PC_PULL: return 1047;
    case PC_JACKED: return 1033;
    case PC_HURT: return 1175;
    case PC_FALL_BACK: return 1209;
    case PC_LAUNCH: return pc_ped::activeGaitId()==launchRight ? launchRight : launch;
    case PC_JUMP: return glide;
    case PC_LAND: return land;
    }
    const auto& style=pc_fight::styles[pc_fight::active()];
    if (motion>=PC_PUNCH1 && motion<=PC_PUNCH3) return style.first+unsigned(motion-PC_PUNCH1)%style.count;
    if (motion==PC_FIGHT && !player::g.weaponType) return style.idle;
    return motion>=PC_KNIFE_IDLE && motion<=PC_KNIFE_DOWN ? weaponAnims[motion-PC_KNIFE_IDLE] : 0;
}
const char* specialPose(unsigned action) {
    switch (action) {
    case 1: return "PED:WEAPON_CROUCH";
    case 2: return "PED:JETPACK_IDLE";
    case 3: return "PED:CAR_GETIN_LHS";
    case 4: return "PED:CAR_GETOUT_LHS";
    case 5: return "DANCING:DNCE_M_A";
    case 6: return "DANCING:DNCE_M_B";
    case 7: return "DANCING:DNCE_M_C";
    case 8: return "DANCING:DNCE_M_D";
    case 10: return "PED:HANDSUP";
    case 11: return "PED:PHONE_TALK";
    case 12: return "SUNBATHE:PARKSIT_M_IDLEA";
    case 13: return "PED:PHONE_OUT";
    case 25: return "CARRY:CRRY_PRTIAL";
    case 68: return "PAULNMAC:PISS_LOOP";
    default: return "";
    }
}
// Load at most one additional animation dictionary per tick. An acquired
// clip retains its data independently of the script directory slot.
bool openedBlock;
animstore::Clip* actionClip(const char* name) {
    auto* sep=strchr(name,':');
    if (!sep || sep==name || sep-name>27 || !sep[1]) return nullptr;
    char lib[28]{};
    memcpy(lib,name,sep-name);
    int block=animstore::scriptBlock(lib);
    if (block>=0) return animstore::acquire(block,sep+1);
    if (openedBlock) return nullptr;
    openedBlock=true;
    animstore::requestScriptBlock(lib);
    animstore::serviceScriptBlocks();
    block=animstore::scriptBlock(lib);
    auto* clip=block>=0 ? animstore::acquire(block,sep+1) : nullptr;
    animstore::removeScriptBlock(lib);
    return clip;
}
struct Avatar {
    bool seatedHits{},duckHits{};
    unsigned shotWindowMs{};
    mp::HitPose hits{};
    anim::Player pose{},legs{};
    float legFraction{};
    pc_ped::State state{};
    int slot=-1,id=-1;
    int doorSlot=-1,doorMotion=0,doorSide=0;
    float doorPhase=0,doorAngle=0;
    unsigned doorSeat=0;
    uint32_t doorStarted=0;
    void vehicleTask(mp::Remote& remote,uint32_t now) {
        using namespace pc_car;
        auto& task=remote.door;
        doorSlot=-1;
        if (task.exiting && (remote.animation==1033 || remote.animation==1052 ||
                             remote.animation==1053)) task={};
        if (!task.vehicle || slot<0) return;
        auto* v=game().vehicle(task.vehicle);
        if (!v || !v->hp || remote.health<=0 || now-task.start>6000 || task.seat>v->passengers()) {
            task={};
            return;
        }
        int index=int(v-game().cars);
        const auto& car=cars[index];
        const auto& model=modelFor(car.type);
        if (!car.exists || model.ide.id!=int(v->model)) return;
        if (doorStarted!=task.start) {
            const float dx=state.x-car.x,dy=state.y-car.y;
            if (!task.exiting && hypotf(dx,dy)>fmaxf(5.f,model.wheelbase+2.f)) return;
            doorSide=task.taking ? -1 : task.seat || task.exiting ? model.doorSide(task.seat) :
                dx*cosf(car.heading)+dy*sinf(car.heading)>0 ? 1 : -1;
            float at[3];
            entryPoint(model,task.seat,doorSide,at);
            if (!task.exiting && !model.boat() &&
                hypotf(dx-at[0]*cosf(car.heading)+at[1]*sinf(car.heading),
                       dy-at[0]*sinf(car.heading)-at[1]*cosf(car.heading))>1.15f) return;
            doorStarted=task.start;
            doorClock=now;
        }
        const bool right=doorSide>0, direct=model.specialized() && !model.rotor();
        const int sequence[]={direct ? -1 : (right ? PC_OPEN_R : PC_OPEN_L),
            task.taking ? PC_PULL : -1, right ? PC_ENTER_R : PC_ENTER_L,direct ? -1 : (right ? PC_SHUT_R : PC_SHUT_L),
            !direct && right && !task.seat ? PC_SHUFFLE : -1,
            right ? PC_EXIT_R : PC_EXIT_L,direct ? -1 : (right ? PC_CLOSE_R : PC_CLOSE_L)};
        int tick=int((now-doorClock)*60/1000);
        for (int i=task.exiting ? 5 : 0;i<(task.exiting ? 7 : 5);i++) {
            if (sequence[i]<0) continue;
            if (task.taking && i==2 && game().driven(task.vehicle)) {
                task={};
                return;
            }
            int duration=anim::objectDuration(vehicleClip(model,sequence[i],task.seat));
            if (tick>=duration) { tick-=duration; continue; }
            doorSlot=index;
            doorSeat=task.seat;
            doorMotion=sequence[i];
            doorPhase=float(tick)/duration;
            auto ease=[&](float start,float end) {
                float t=fminf(1,fmaxf(0,(doorPhase-start)/(end-start)));
                return t*t*(3-2*t);
            };
            doorAngle=direct ? (model.plane() ? ease(0,.22f)-ease(.76f,1) : 0) :
                i==0 ? ease(.2f,.65f) : i<=2 ? 1 : i==3 ? 1-ease(.15f,.6f) :
                i==5 ? ease(0,.3f) : i==6 ? 1-ease(.25f,.65f) : 0;
            return;
        }
        task={};
    }
    uint32_t doorClock=0;
    uint32_t last{},started{},retry{},aimTime{},streamRevision{};
    char playing[80]{};
    float rate=1, fraction{};
    bool paused{},entered{},moving{};
    unsigned sequence{},leaving{};
    anim::Local prior[anim::MAX_NODES]{};
    uint32_t blendStart{},blendMs{};
    float offsetX{},offsetY{},priorX{},priorY{};
    void beginBlend(uint32_t now,float delta) {
        // Save the outgoing pose before releasing the IFP block.
        pc_ped::snapshotTransition(slot,pose,state,prior);
        priorX=offsetX;
        priorY=offsetY;
        blendStart=now;
        blendMs=unsigned(fminf(2000,fmaxf(1,1000.f/(delta>0 ? delta : 8.f))));
    }
    void applyRoot(const mp::Action& action,unsigned ticks) {
        if (!*action.name || action.holding() || !pose.duration) return;
        s32 start[3],before[3],after[3],end[3],q[4];
        if (!anim::clipRootStart(pose.clip,start) ||
            !anim::clipRootPose(pose.clip,pose.time,before,q) ||
            !anim::clipRootPose(pose.clip,pose.duration,end,q)) return;
        unsigned t=pose.time+ticks;
        int loops=pose.loop ? t/pose.duration : 0;
        if (!anim::clipRootPose(pose.clip,pose.loop ? t%pose.duration : int(fminf(t,pose.duration)),after,q)) return;
        float c=cosf(state.heading),s=sinf(state.heading);
        float x=(after[0]-before[0]+loops*(end[0]-start[0]))/4096.f;
        float y=(after[1]-before[1]+loops*(end[1]-start[1]))/4096.f;
        float dx=c*x-s*y,dy=s*x+c*y;
        if (unsigned(id)==game().id) {
            if (action.lockX) player::g.x+=dx;
            if (action.lockY) player::g.y+=dy;
        }
        x=(after[0]-start[0])/4096.f;
        y=(after[1]-start[1])/4096.f;
        if (!action.lockX) {
            const float shift=(c*x-s*y)*(1.f-state.priorWeight/4096.f);
            offsetX+=shift;
            state.x+=shift;
        }
        else if (unsigned(id)==game().id) state.x+=dx;
        if (!action.lockY) {
            const float shift=(s*x+c*y)*(1.f-state.priorWeight/4096.f);
            offsetY+=shift;
            state.y+=shift;
        }
        else if (unsigned(id)==game().id) state.y+=dy;
    }
    animstore::Clip* clip{};
    float stride{};
    void clear() {
        if (clip) animstore::release(clip);
        clip=nullptr;
        playing[0]=0;
        hits.mask=0;
        slot=doorSlot=-1;
        doorStarted=0;
        pose=legs={}; moving=false; legFraction=0; blendMs=0; entered=false; sequence=leaving=0;
        retry=0;
    }
    void update(mp::Action& action,int who,const mp::Spawn& pos,float speed,int health,uint32_t now,bool seated=false,bool strike=false,unsigned animation=0,unsigned flags=0) {
        using namespace pc_ped;
        int skin=networkSkin(pos.skin,who);
        Motion motion=health<=0 ? Down : seated ? Seated : strike ? Counter : speed>2.2f ? Run : speed>.1f ? Walk : Idle;
        if (health<=0 && animation==746) motion=KnifeDown;
        if (!seated && health>0) for (unsigned i=0;i<sizeof weaponAnims/sizeof *weaponAnims;i++)
            if (animation==weaponAnims[i]) motion=Motion(int(BladeIdle)+i);
        auto finish=[&] {
            unsigned held=action.holding() ? action.special : 0;
            action={};
            action.special=held;
        };
        if (action.duration && now-action.start>=action.duration) finish();
        unsigned special=seated || health<=0 ? 0 : action.special;
        if (special==24 && !*action.name) animation=0;
        // Entry and exit clips are visual only. Never echo a cancelled action
        // back to the server while its final frames are still playing.
        const bool sameActor=who==id && slot==skin && state.model==int(pos.skin);
        if (!sameActor || seated || health<=0 || *action.name) sequence=leaving=0;
        if (sequence!=special) {
            leaving=!special && (sequence==11 || sequence==12 || sequence==68) ? sequence : 0;
            sequence=special;
            entered=false;
        }
        const char* intro=special==11 ? "PED:PHONE_IN" :
            special==12 ? "SUNBATHE:PARKSIT_M_IN" : special==68 ? "PAULNMAC:PISS_IN" : nullptr;
        const bool entering=intro && !entered && !*action.name;
        const char* name=*action.name ? action.name : entering ? intro :
            leaving==11 ? "PED:PHONE_OUT" : leaving==12 ? "SUNBATHE:PARKSIT_M_OUT" :
            leaving==68 ? "PAULNMAC:PISS_OUT" : specialPose(special);
        if (!*action.name && ((special==1 && duckMotion(animation)) || special==24)) name="";
        // A miss still has a full swing. Contact packets only determine damage.
        bool oneShot=false;
        const bool heldGait=action.holding() && !*action.name && movingCycle(animation);
        if (!*name && (!action.holding() || heldGait) && animation && motion<BladeIdle && !seated && health>0) {
            bool punch=false;
            const char* fight=pc_fight::pose(animation,punch);
            oneShot=punch || animation==1033 || animation==1047 || animation==1175 || runStop(animation) || animation==971 || animation==967 || animation==1069 || animation==1070 || (animation>=land && animation<=launchRight) || (animation>=1062 && animation<=1067) ||
                    animation==1052 || animation==1053 || animation==1133 || animation==1129 || animation==1208 || animation==1209 || animation==1155 || animation==1156 || animation==1540;
            if (fight) name=fight;
            else name=mp::animationName(animation);
        }
        if (seated || health<=0 || !strchr(name,':')) name="";
        // FootSync flags apply to the transmitted clip only. RPC 86 owns
        // its own blend and loop settings. The packet position owns root motion.
        bool flagged=animation && !*action.name && !special && !leaving && (flags&0xff00);
        bool changed=!sameActor;
        // Capture the stride before releasing the outgoing IFP. A phone
        // transition must not restart a moving character on the other foot.
        const float outgoing=sameActor && state.lowerBody ? stridePhase(legs,legFraction) :
            sameActor && moving && clip && pose.loop ? stridePhase(pose,fraction) : -1.f;
        float phase=-1;
        const bool cycle=!*action.name && (!special || special==1 || heldGait) && !leaving &&
            *name && !oneShot && (!flagged || (flags&256)) && movingCycle(animation);
        if (changed) { blendMs=0; hits.mask=0; }
        else if (slot>=0 && pose.clip && (started!=action.start || strcmp(playing,name) ||
                 (!clip && motion!=state.motion))) {
            beginBlend(now,flagged ? float(flags&255) : action.delta);
            // Match the local PED stance transition. Leave scripted blends alone.
            if (!*action.name && !seated && health>0 && special<=1 && state.special<=1 &&
                state.duck!=(special==1 || duckMotion(animation)) && locomotion(animation) &&
                animation!=1069 && animation!=1070) blendMs=140;
        }
        if (changed || started!=action.start || strcmp(playing,name)) {
            if (cycle) phase=outgoing;
            moving=false;
            if (clip) animstore::release(clip);
            clip=nullptr;
            retry=0;
            changed=true;
            started=action.start;
            snprintf(playing,sizeof playing,"%s",name);
        }
        bool restart=changed || motion!=state.motion;
        const bool hadLegs=state.lowerBody!=nullptr;
        id=who;
        slot=skin;
        if (slot<0) return;
        state={int(pos.skin),pos.x,pos.y,pos.z-.9f,pos.angle*.01745329252f,speed,motion};
        state.health=health;
        state.special=leaving==11 ? 13 : special;
        state.duck=special==1 || duckMotion(animation);
        if (now-blendStart<blendMs) {
            state.prior=prior;
            state.priorWeight=4096-int((now-blendStart)*4096/blendMs);
        } else blendMs=0;
        // Fade only the visual root displacement. Locked movement already
        // belongs to the simulation and must never be applied twice.
        if (seated || health<=0) priorX=priorY=0;
        offsetX=priorX*(state.priorWeight/4096.f);
        offsetY=priorY*(state.priorWeight/4096.f);
        state.x+=offsetX;
        state.y+=offsetY;
        unsigned dt=now-last;
        if (!seated && health>0 && speed>.1f && (leaving==11 || special==11 || special==13 || special==25 || (action.holding() && *action.name))) {
            if (restart || !hadLegs) {
                animate(slot,motion,legs,true);
                legFraction=outgoing>=0 ? resumeStride(legs,outgoing)+fminf(250.f,float(dt))*.06f : 0;
                anim::advance(legs,int(legFraction));
                legFraction-=int(legFraction);
            } else {
                legFraction+=fminf(250.f,float(dt))*.06f;
                unsigned ticks=unsigned(legFraction);
                legFraction-=ticks;
                if (ticks) anim::advance(legs,ticks);
            }
            state.lowerBody=&legs;
        }
        if (*name && !clip && (!retry || int32_t(now-retry)>=0)) {
            bool busy=openedBlock;
            clip=actionClip(name);
            if (clip && !bindAnimation(slot,pose,animstore::entry(clip))) {
                animstore::release(clip); clip=nullptr;
            }
            if (clip) {
                paused=false; rate=1; fraction=0;
                moving=cycle;
                stride=!*action.name && animation>=1158 && animation<=1163
                    ? strideRate(pose) : 0;
                pose.extractRoot=true;
                pose.loop=*action.name ? action.loop : !oneShot && !entering && !leaving && special!=13 && special!=10 && special!=25 && special!=3 && special!=4;
                if (flagged) pose.loop=(flags&256)!=0;
                // The dictionary may have waited behind another avatar.
                // Catch up to the RPC clock without replaying root motion.
                if (*action.name && pose.duration>0) {
                    uint64_t elapsed=uint64_t(now-action.start)*60/1000;
                    if (pose.loop) elapsed%=pose.duration;
                    else if (elapsed>=unsigned(pose.duration)) elapsed=pose.duration-1;
                    anim::setTime(pose,int(elapsed));
                }
                if (phase<0) { applyRoot(action,0); last=now; return; }
                fraction=resumeStride(pose,phase);
            }
            if (!clip && !busy) {
                // A missing IFP must never leave the local player immobilised.
                if (entering) entered=true;
                else if (leaving) leaving=0;
                else if (action.holding()) finish();
                else retry=now+2000;
            }
        }
        if (clip) {
            last=now;
            if (flagged) pose.loop=(flags&256)!=0;
            if (paused) { applyRoot(action,0); return; }
            fraction+=fminf(250.f,float(dt))*.06f*rate*(stride>0 ? fminf(duckMotion(animation) ? 1.f : 1.6f,speed*stride) : 1.f);
            unsigned ticks=unsigned(fraction);
            fraction-=ticks;
            applyRoot(action,ticks);
            if (!ticks) return;
            bool done=anim::advance(pose,ticks);
            if (!done || pose.loop || oneShot || action.freeze || (flagged && (flags&2048)) || special==10 || special==25) return;
            if (entering) { entered=true; return; }
            leaving=0;
            beginBlend(now,8);
            state.prior=prior;
            state.priorWeight=4096;
            animstore::release(clip);
            clip=nullptr;
            finish();
            state.special=action.special;
            playing[0]=0;
            restart=true;
        }
        // animate() consumes one tick. Preserve sub-tick time at 30, 50
        // and variable frame rates instead of truncating every frame.
        if (restart) fraction=0;
        else fraction+=fminf(250.f,float(dt))*.06f;
        unsigned steps=unsigned(fraction);
        fraction-=steps;
        if (restart || steps) {
            animate(slot,motion,pose,restart);
            if (steps>1) anim::advance(pose,steps-1);
        }
        last=now;
    }
    void draw(const unsigned char* light) {
        if (slot<0) return;
        pc_ped::render(slot,state,pose,light);
        // CPlayerPed::StartPissing attaches a particle stream to the ped.
        // Emit only during the loop, never during entry or cancellation.
        if (state.special!=68 || !entered || !clip || !pose.loop) return;
        glPushMatrix();
        glTranslatef(state.x,state.z,-state.y);
        glRotatef(state.heading*57.29578f,0,1,0);
        glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_CULL_FACE);
        glColor4ub(207,192,113,200);
        glBegin(GL_TRIANGLES);
        for (int i=0;i<24;i++) {
            float t=((previousTick+20*i)%480)*.001f;
            float h=.84f+.35f*t-4.905f*t*t;
            if (h<.04f) continue;
            float z=-.18f-1.65f*t;
            glVertex3f(-.009f,h,z);
            glVertex3f(.009f,h,z);
            glVertex3f(0,h+(.35f-9.81f*t)*.026f,z-.043f);
        }
        glEnd();
        glPopAttrib();
        glPopMatrix();
    }
} avatars[mp::Session::MaxRemote],localAvatar,actors[mp::Session::MaxActors];
unsigned actorRevisions[mp::Session::MaxActors];
Avatar* actorAvatar(int handle) {
    if (handle<mp::Session::ActorBase) return nullptr;
    for (auto& a:actors) if (a.slot>=0 && a.id==handle) return &a;
    return nullptr;
}
void drawMarkers() {
    auto& g=game();
    glDisable(GL_TEXTURE_2D);
    // SetVehicleParamsForPlayer and SetVehicleParamsEx share RPC 24.
    for (const auto& c:pc_car::cars) if (c.exists && c.objective) {
        const float phase=(previousTick%1200)*.005235988f;
        const float z=c.z+pc_car::modelFor(c.type).roofZ+.70f+.12f*sinf(phase);
        // The R5 objective is a luminous tapered cone, not an opaque mesh.
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        glDepthMask(GL_FALSE);
        glBegin(GL_TRIANGLES);
        for (int i=0;i<8;i++) {
            float a=phase+i*.78539816f,b=a+.78539816f;
            glColor4f(1,.88f,.05f,.68f);
            glVertex3f(c.x,z,-c.y);
            glColor4f(1,.92f,.18f,i&1 ? .38f : .54f);
            glVertex3f(c.x+.60f*cosf(a),z+1.65f,-c.y+.60f*sinf(a));
            glVertex3f(c.x+.60f*cosf(b),z+1.65f,-c.y+.60f*sinf(b));
        }
        glEnd();
        glDepthMask(GL_TRUE);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
    }
    for (const auto& icon:g.icons) if (icon.sprite>=0 && (icon.style&2)) {
        float dx=icon.x-player::g.x,dy=icon.y-player::g.y;
        if (dx*dx+dy*dy>150*150) continue;
        unsigned rgb=icon.rgba ? icon.rgba>>8 : 0xff4338;
        glColor3ub(rgb>>16,rgb>>8,rgb);
        float z=icon.z+1.1f+.15f*sinf(previousTick*.005f);
        glBegin(GL_TRIANGLES);
        for (int i=0;i<12;i++) {
            glVertex3f(icon.x,z,-icon.y);
            for (int j=i;j<=i+1;j++)
                glVertex3f(icon.x+.42f*cosf(j*.523599f),z+1,-icon.y+.42f*sinf(j*.523599f));
        }
        glEnd();
    }
    for (const auto& m:g.checkpoints)
        pc_checkpoint::draw(m,previousTick,{player::g.x,player::g.y,player::g.z},activeView->yaw);
    const mp::Session::Pickup* nearest[mp::Session::VisiblePickups];
    const int count=g.nearbyPickups(activeView->x,activeView->y,activeView->z,nearest);
    for (int i=0;i<count;i++) {
        const auto& p=*nearest[i];
        if (pc_pickup::weapon(p.model)) pc_pickup::drawWeapon(p.model,p.x,p.y,p.z,previousTick);
    }
    glEnable(GL_TEXTURE_2D);
}
void drawPeers(const unsigned char* light) {
    pc_visibility::crowd={};
    drawMarkers();
    if (vehicles) {
        // Resolve seats once per frame instead of scanning all peers for
        // each empty vehicle. Door transitions also need the detailed mesh.
        auto& occupied=pc_visibility::occupants;
        memset(occupied,0,sizeof occupied);
        auto& session=game();
        if (auto* v=session.vehicle(session.riding)) occupied[v-session.cars]=true;
        for (unsigned i=0;i<mp::Session::MaxRemote;++i) {
            auto& a=avatars[i];
            if (a.slot<0) continue;
            if (a.doorSlot>=0) occupied[a.doorSlot]=true;
            if (auto* v=session.vehicle(session.peers[i].car)) occupied[v-session.cars]=true;
        }
        // Remote hinge overrides live only during the vehicle draw.
        float saved[mp::Session::MaxRemote]{};
        auto hinge=[](const Avatar& a)->float& {
            auto& car=pc_car::cars[a.doorSlot];
            return car.doors[pc_car::modelFor(car.type).doorIndex(a.doorSeat,a.doorSide)];
        };
        for (auto& a:avatars) if (a.doorSlot>=0) {
            saved[&a-avatars]=hinge(a);
            hinge(a)=fmaxf(hinge(a),a.doorAngle);
        }
        vehicles(light);
        for (int i=mp::Session::MaxRemote-1;i>=0;i--)
            if (avatars[i].doorSlot>=0) hinge(avatars[i])=saved[i];
    }
    auto visible=[](const Avatar& a) {
        if (a.slot<0) return false;
#ifdef __3DS__
        return true; // The PICA skinning path already performs this check.
#else
        return pc_visibility::camera.distanceSquared(a.state.x,a.state.y,a.state.z+.85f,2.5f)>=0;
#endif
    };
    for (auto& a:actors) if (visible(a)) a.draw(light);
    for (unsigned i=0;i<mp::Session::MaxRemote;i++) {
        auto& a=avatars[i];
        if (a.doorSlot>=0 || a.state.motion==pc_ped::Seated || !visible(a)) continue;
        const auto& s=a.state;
        const auto& peer=game().peers[i];
        if (s.health>0 && !s.special && a.clip && !*peer.action.name)
            pc_chute::draw(s.x,s.y,s.z,s.heading,peer.animation,a.pose.duration ? float(a.pose.time)/a.pose.duration : 1.f);
        a.draw(light);
    }
    pc_heavy::draw();
    for (auto& b:grenades) if (b.life>0) {
        glPushMatrix();
        glTranslatef(b.p[0],b.p[2],-b.p[1]);
        if (b.life<.15f) {
            glDisable(GL_TEXTURE_2D);
            glColor3ub(255,145,28);
            glBegin(GL_TRIANGLES);
            float size=2.f-b.life*10;
            for (int i=0;i<8;i++) {
                float a=i*.785398f;
                glVertex3f(0,size,0);
                glVertex3f(size*cosf(a),0,size*sinf(a));
                glVertex3f(size*cosf(a+.785398f),0,size*sinf(a+.785398f));
            }
            glEnd();
            glEnable(GL_TEXTURE_2D);
        } else pc_weapons::drawGrenade();
        glPopMatrix();
    }
}
int objectCount,solidCount;
struct ObjectSupport {
    int slot=-1;
    uint32_t generation{};
    float anchor[3]{};
} platformSupport;
struct OnlineEnvironment {
    pc_world_view* view{};
    sa_clock clock{};
    float fraction{};
    int paused{};
    weather::State local{};
    void restore() {
        pc_scm::runtime().setGameTimerOffset(0);
        if (!view) return;
        view->clock=clock;
        view->clock_fraction=fraction;
        view->clock_paused=paused;
        weather::g=local;
        view=nullptr;
    }
    void apply(pc_world_view* current,mp::Session::WorldSettings& settings) {
        if (!view) {
            view=current;
            clock=view->clock;
            fraction=view->clock_fraction;
            paused=view->clock_paused;
            local=weather::g;
        }
        view->clock_paused=!settings.ticking;
        if (settings.timeChanged) {
            view->clock.hour=settings.hour;
            view->clock.minute=settings.minute;
            view->clock_fraction=0;
            settings.timeChanged=false;
        }
        // CGame::SetWorldWeather sets all three slots with a held clock,
        // but only the forced target when time is advancing (01B6 / 01B5).
        if (settings.immediateWeather>=0 && settings.immediateWeather<weather::NUM_WEATHERS)
            weather::forceWeatherNow(weather::Type(settings.immediateWeather));
        if (settings.weather>=0 && settings.weather<weather::NUM_WEATHERS)
            weather::forceWeather(weather::Type(settings.weather));
        settings.weather=settings.immediateWeather=-1;
    }
} onlineEnvironment;
void restore() {
    if (!game().live()) {
        stunt={};
        blastShake=0;
        pc_audio::stopScriptSounds();
        onlineEnvironment.restore();
        if (offlineArea>=0) world::setArea(offlineArea);
        offlineArea=-1;
    }
    platformSupport={};
    objectCount=solidCount=0;
    if (activeView) pc_audio::station();
    if (!activeView)
        return;
    for (auto& a:avatars) a.clear();
    for (auto& a:actors) a.clear();
    localAvatar.clear();
    pc_ped::clearSkins();
    col::invalidateObjects();
    game().spaceChanged=nullptr;
    game().playerQuit=nullptr;
    game().recordHit=nullptr;
    pc_scm::onlineLinks(false);
    pc_car::clearOnlineModels();
    memcpy(pc_car::cars,savedCars,sizeof savedCars);
    pc_car::selected=savedIndex;
    activeView->draw_vehicle = vehicles;
    activeView->draw_peds = pedestrians;
    player::g = offline;
    pc_weapons::network(false);
    pc_walk_restart(activeView, offline.x, offline.y, offline.z, offline.heading);
    activeView = nullptr;
}
mp::Endpoint config, original;
mp::Config joined;
bool visible, editing, saveError, replace, boot, pendingJoin;
unsigned row, cursor;
bool typing;
struct Scoreboard : mp::ScoreList {
    static constexpr int Rows=10, Step=40;
    bool open{};
    int first() const { return selected/Rows*Rows; }
    void refresh() {
        ScoreList::refresh(game(),order);
        game().requestScores();
    }
    void key(mp_key key) {
        pressed=-1;
        if (key==MP_BACK) { open=false; return; }
        if (key==MP_DELETE) return ScoreList::refresh(game(),Order((order+1)%3));
        if (!count) return;
        if (key==MP_ACCEPT) {
            if (!confirmed) return;
            game().clickPlayer(ids[selected]);
            open=false;
            return;
        }
        int delta=key==MP_DOWN ? 1 : key==MP_UP ? -1 : key==MP_LEFT ? -Rows : key==MP_RIGHT ? Rows : 0;
        if (delta) select(game(),std::clamp(selected+delta,0,count-1));
    }
    void draw(float width,float height) const;
} board;
void box(float,float,float,float,unsigned);
// Local UI. A waypoint reports a click, only the server can request a teleport.
struct OnlineMap {
    bool open{};
    float x{},y{};
    static constexpr float Size=600;
    void key(mp_key k) {
        if (k==MP_BACK) open=false;
        if (k==MP_LEFT || k==MP_RIGHT) x=std::clamp(x+(k==MP_LEFT ? -40 : 40),-3000.f,3000.f);
        if (k==MP_UP || k==MP_DOWN) y=std::clamp(y+(k==MP_DOWN ? -40 : 40),-3000.f,3000.f);
        if (k!=MP_ACCEPT) return;
        float z=0;
        if (!world::area() && col::available() && col::inWindow(x,y) && !col::nearPending())
            pc_scm::groundZ(x,y,1000,z);
        game().clickMap(x,y,z);
        open=false;
    }
    void draw(float w,float h) const {
        glDisable(GL_TEXTURE_2D);
        box(w/2-310,h/2-310,620,648,0x101922);
        pc_hud_map(w/2-300,h/2-300,Size);
        if (!world::area()) {
            float px=w/2+player::g.x*.1f,py=h/2-player::g.y*.1f;
            box(px-6,py-6,12,12,0x101922);
            box(px-4,py-4,8,8,0x63dfba);
        }
        float cx=w/2+x*.1f,cy=h/2-y*.1f;
        box(cx-12,cy-3,24,6,0x101922);
        box(cx-3,cy-12,6,24,0x101922);
        box(cx-11,cy-1,22,2,0xffcc68);
        box(cx-1,cy-11,2,22,0xffcc68);
        char label[80];
        snprintf(label,sizeof label,"MAP     X %.0f     Y %.0f       CONFIRM TO SEND",x,y);
        pc_menu_text(label,w/2-288,h/2+309,18,0xf0f4fa);
    }
} onlineMap;

struct OnlineShop {
    bool open{};
    int row{};
    static constexpr int Rows=10,Step=42;
    const scm::Shop* stock() const { return pc_scm::runtime().loadedShop(); }
    int first() const { return std::clamp(row-Rows/2,0,std::max(0,int(stock()->count)-Rows)); }
    void load(const char* name) {
        auto* shop=scm::Vm::shopByName(name);
        // Only the eight interior scripts supported by SetPlayerShopName.
        bool supported=shop && (!strcmp(shop->name,"fdburg") || !strcmp(shop->name,"fdpiza") ||
            !strcmp(shop->name,"fdchick") || !strncmp(shop->name,"ammun",5));
        pc_scm::runtime().selectShop(supported ? name : "");
        open=supported;
        row=0;
    }
    void key(mp_key k) {
        auto& g=game();
        if (k==MP_BACK || !stock()) { open=false; return; }
        if (k==MP_UP || k==MP_DOWN) row=(row+stock()->count+(k==MP_UP ? -1 : 1))%stock()->count;
        if (k!=MP_ACCEPT || g.dead() || g.spectating || g.riding) return;
        const auto* item=scm::Vm::stockAt(stock(),row);
        if (!item || int32_t(g.money)<item->price) return;
        switch (item->kind) {
        case scm::ShopItem::Inventory:
            if (g.gear.ammo(item->inventory)>=65535) return;
            g.gear.give(item->inventory,item->extra);
            pc_scm::applyGear(g.gear,false);
            break;
        case scm::ShopItem::Armour:
            if (g.armour>=100) return;
            g.armour=100;
            break;
        case scm::ShopItem::Calories: case scm::ShopItem::Meal:
            g.health=std::max(g.health,std::min(100.f,g.health+item->extra));
            break;
        default: return;
        }
        g.money-=item->price;
    }
    float top(float h) const { return h/2-std::min(Rows,int(stock()->count))*Step/2; }
    void draw(float w,float h) const {
        float x=w/2-295,y=top(h);
        int start=first(),end=std::min(start+Rows,int(stock()->count));
        glDisable(GL_TEXTURE_2D);
        box(x,y-60,590,110+(end-start)*Step,0x101922);
        char title[80];
        snprintf(title,sizeof title,"%s      $%d      %d / %d",pc_scm::runtime().loadedShopName(),int(int32_t(game().money)),row+1,stock()->count);
        pc_menu_text(title,x+20,y-44,23,0xffcc68);
        for (int i=start;i<end;i++,y+=Step) {
            auto& item=*scm::Vm::stockAt(stock(),i);
            char key[9]{},price[24];
            memcpy(key,item.label,8);
            const auto* label=TheText.get(key);
            snprintf(price,sizeof price,"$%u",unsigned(item.price));
            glDisable(GL_TEXTURE_2D);
            if (i==row) box(x+8,y,574,Step,0x254f59);
            pc_menu_text(label && *label ? reinterpret_cast<const char*>(label) : key,x+20,y+8,20,0xf0f4fa);
            pc_menu_text(price,x+465,y+8,20,int32_t(game().money)>=item.price ? 0x63dfba : 0xff8264);
        }
        pc_menu_text("CONFIRM TO BUY     BACK TO CLOSE",x+20,y+15,17,0xbdd3e4);
    }
} onlineShop;

char draft[129];
unsigned caret;
char path[4096];
// Only the interactive editor dispatches local commands. SCM 0AF9 and
// server dialogs must never change client settings or quit the application.
struct ChatControls {
    int rows=10,font=0,fps=0,stamp=0;
    bool hidden=false,quit=false,capture=false;
    unsigned end=0,used=0,cursor=0;
    char sent[16][129]{},unfinished[129]{};

    bool preferences(bool write) {
        char file[sizeof path+16];
        if (!*path) return false;
        snprintf(file,sizeof file,"%s.chat",path);
        FILE* fp=fopen(file,write ? "w" : "r");
        if (!fp) return false;
        bool ok=true;
        if (write) ok=fprintf(fp,"%d %d %d %d\n",rows,font,fps,stamp)>0;
        else {
            int r,f,l,t;
            if (fscanf(fp,"%3d %3d %3d %2d",&r,&f,&l,&t)==4 && r>=10 && r<=20 &&
                f>=-3 && f<=5 && (!l || (l>=20 && l<=90)) && (t==0 || t==1)) {
                rows=r; font=f; fps=l; stamp=t;
            }
        }
        return fclose(fp)==0 && ok;
    }
    bool local(const char* line) {
        using mp::Rcon;
        auto setting=[&](const char* arg,int& value,int low,int high,const char* usage) {
            char* tail=nullptr;
            long n=strtol(arg,&tail,10);
            while (*tail==' ') ++tail;
            if (!*arg || *tail || n<low || n>high) { game().notice(usage); return; }
            value=int(n);
            game().notice(preferences(true) ? "Setting saved" : "Setting changed for this session");
        };
        if (auto* a=Rcon::token(line,"/pagesize")) setting(a,rows,10,20,"/pagesize 10-20");
        else if (auto* a=Rcon::token(line,"/fontsize")) setting(a,font,-3,5,"/fontsize -3 to 5");
        else if (auto* a=Rcon::token(line,"/fpslimit")) setting(a,fps,20,90,"/fpslimit 20-90");
        else if (auto* a=Rcon::token(line,"/timestamp")) {
            if (*a) game().notice("Usage: /timestamp");
            else {
                stamp=!stamp;
                game().notice(stamp ? "Timestamps on" : "Timestamps off");
                if (!preferences(true)) game().notice("Could not save chat preferences");
            }
        } else if (!strcasecmp(line,"/q") || !strcasecmp(line,"/quit")) quit=true;
        else if (!strcasecmp(line,"/screenshot")) capture=true;
        else if (!strcasecmp(line,"/togglechat")) hidden=!hidden;
        else if (!strcasecmp(line,"/pageup")) mp_chat_scroll(-1);
        else if (!strcasecmp(line,"/pagedown")) mp_chat_scroll(1);
        else return false;
        return true;
    }
    void remember(const char* line) {
        // Arbitrary server commands can carry credentials. Only recall
        // ordinary messages and known local commands.
        if (!*line || (used && !strcmp(sent[0],line))) return;
        if (used<16) ++used;
        memmove(sent+1,sent,(used-1)*sizeof sent[0]);
        strcpy(sent[0],line);
    }
} chatUI;

mp::Browser browser;
enum { JoinGame=4, Password, Remember, Favorite, Browse, Players, DownloadMode, Codepage, OmpEncryption, MenuCount };
constexpr int EditorStep=25;
char *field() { return row==Password ? browser.password : row == 0 ? config.ip : row == 1 ? config.port : config.nick; }
unsigned limit() { return row==Password ? 32 : row == 0 ? 253 : row == 1 ? 5 : 20; }
const char *alphabet() {
    if (row==Password) return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
        " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
    return row == 0   ? "0123456789.abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-:"
           : row == 1 ? "0123456789"
                      : mp::NicknameChars;
}

void save() {
    if (config.valid()) saveError=!browser.save(path,config);
}

namespace dir=mp::directory;
struct DirectoryPanel {
    enum Tab { Internet, Lan, Saved, History, Direct };
    int tab=Internet, focus=0, sort=0, control=0, activeQuery=-1;
    bool open=true,searching=false,begin=true;
    char filter[25]{};
    unsigned cursor=0,visibleCount=0,size=0;
    uint16_t order[dir::Max]{};
    dir::Entry local[64]{};
    uint32_t changed=0,started=0;
    dir::Status state=dir::Idle;
    static constexpr int Rows=8;
    dir::Entry& entry(unsigned i) {
        return tab==Internet ? dir::servers[i] : local[i];
    }
    const char* address(unsigned i) {
        if (tab==Saved) return browser.favorites[i].ip;
        if (tab==History) return browser.history[i].ip;
        return entry(i).ip;
    }
    static bool matches(const char* text,const char* query) {
        for (;*text;++text) if (!strncasecmp(text,query,strlen(query))) return true;
        return false;
    }
    void rebuild() {
        visibleCount=0;
        for (unsigned i=0;i<size;i++) {
            const auto& e=entry(i);
            if (!*filter || matches(address(i),filter) || matches(e.info.name,filter) ||
                matches(e.info.mode,filter) || matches(e.info.language,filter))
                order[visibleCount++]=i;
        }
        if (sort || tab==Internet) std::sort(order,order+visibleCount,[&](int i,int j) {
            auto& a=entry(i);
            auto& b=entry(j);
            if (tab==Lan && (!i || !j)) return i<j;
            if (sort==1) {
                int cmp=strcasecmp(a.info.name,b.info.name);
                if (cmp) return cmp<0;
            } else if (sort==2) {
                if (a.ping!=b.ping) return unsigned(a.ping)<unsigned(b.ping);
            } else if (a.info.players!=b.info.players) return a.info.players>b.info.players;
            return i<j;
        });
        if (focus>=int(visibleCount)) focus=0;
    }
    void append(const char* ip,const char* port) {
        auto& e=local[size++];
        e={};
        if (strlen(ip)<sizeof e.ip) strcpy(e.ip,ip);
        strcpy(e.port,port);
    }
    void stop() {
        client().disconnect();
        dir::stopLan();
        activeQuery=-1;
    }
    void start(uint32_t now,bool reload=false) {
        stop();
        begin=false;
        started=changed=now;
        size=visibleCount=0;
        focus=0;
        if (tab==Internet) {
            state=dir::Loading;
            if (reload || dir::poll()==dir::Idle || dir::poll()==dir::Failed) dir::refresh(path);
        } else if (tab==Lan) {
            append(browser.local.ip,browser.local.port);
            dir::startLan(unsigned(atoi(config.port)));
        } else if (tab==Saved) {
            for (unsigned i=0;i<browser.count;i++) append(browser.favorites[i].ip,browser.favorites[i].port);
        } else if (tab==History) {
            for (unsigned i=0;i<browser.recent;i++) append(browser.history[i].ip,browser.history[i].port);
        }
        rebuild();
    }
    uint32_t lastTick{};
    void update(uint32_t now) {
        lastTick=now;
        if (begin) start(now);
        if (tab==Internet && state==dir::Loading) {
            state=dir::poll();
            if (state==dir::Ready || state==dir::Cached) {
                size=dir::count;
                rebuild();
            }
        }
        if (tab==Lan) {
            if (now-started>3000) dir::stopLan();
            else for (int j=0;j<4 && size<64;j++) {
                dir::Entry e;
                if (!dir::receiveLan(e)) break;
                unsigned i=0;
                while (i<size && (strcmp(local[i].ip,e.ip) || strcmp(local[i].port,e.port))) ++i;
                e.ping=int(now-started);
                local[i]=e;
                if (i==size) ++size;
                rebuild();
            }
        }
        int wanted=focus>=0 && unsigned(focus)<visibleCount ? order[focus] : -1;
        if (activeQuery!=wanted && now-changed>=250) {
            client().disconnect();
            activeQuery=wanted;
            if (wanted>=0) {
                auto& e=entry(wanted);
                mp::Endpoint c;
                strcpy(c.ip,address(wanted));
                strcpy(c.port,e.port);
                client().connect(c,now);
            }
        }
        client().update(now);
        if (activeQuery>=0 && client().status()==mp::State::Online) {
            auto& e=entry(activeQuery);
            e.info=client().info();
            e.ping=int(e.info.replyMs);
        }
    }
    void text(const char* s) {
        if (!searching) return;
        size_t n=strlen(filter);
        while (*s && n<sizeof filter-1) {
            if (*s>=32 && *s<127) filter[n++]=*s;
            ++s;
        }
        filter[n]=0;
        cursor=n;
        rebuild();
    }
    void switchTab(int next,uint32_t now) {
        searching=false;
        if (next==Direct) {
            stop();
            open=false;
            row=3;
            browser.autoCheck=true;
            return;
        }
        tab=next;
        sort=0;
        *filter=0;
        start(now);
    }
    void key(mp_key key,uint32_t now) {
        changed=now;
        if (searching) {
            unsigned n=strlen(filter);
            if (key==MP_ACCEPT || key==MP_BACK) {
                searching=false;
                focus=0;
                return;
            }
            if (key==MP_LEFT && cursor) --cursor;
            if (key==MP_RIGHT && cursor<n) ++cursor;
            if (key==MP_DELETE && n) {
                if (cursor) --cursor;
                memmove(filter+cursor,filter+cursor+1,n-cursor);
            }
            if ((key==MP_UP || key==MP_DOWN) && cursor<sizeof filter-1) {
                const char letters[]="abcdefghijklmnopqrstuvwxyz0123456789 .-_";
                const char* p=filter[cursor] ? strchr(letters,filter[cursor]) : nullptr;
                int m=int(sizeof letters)-1;
                filter[cursor]=letters[p ? (int(p-letters)+m+(key==MP_UP ? 1 : -1))%m : 0];
                if (cursor==n) filter[cursor+1]=0;
            }
            rebuild();
            return;
        }
        if (key==MP_BACK) {
            if (focus<0) focus=0;
            else mp_close();
            return;
        }
        if (key==MP_UP) { if (focus>=0) --focus; return; }
        if (key==MP_DOWN) { if (focus+1<int(visibleCount) || focus<0) ++focus; return; }
        if (focus<0) {
            if (key==MP_LEFT || key==MP_RIGHT) control=(control+(key==MP_LEFT ? 2 : 1))%3;
            if (key==MP_ACCEPT) {
                if (!control) { searching=true; cursor=strlen(filter); }
                if (control==1) { sort=(sort+1)%3; rebuild(); }
                if (control==2) start(now,true);
            }
            return;
        }
        if (key==MP_LEFT || key==MP_RIGHT) {
            int next=(tab+(key==MP_RIGHT ? 1 : 4))%5;
            switchTab(next,now);
            return;
        }
        if (key==MP_DELETE && *filter) { *filter=0; rebuild(); return; }
        if (!visibleCount) return;
        auto& e=entry(order[focus]);
        if (key==MP_DELETE && (tab==History || tab==Saved)) {
            unsigned index=order[focus];
            if (tab==Saved) {
                if (browser.find(config)==int(index)) browser.password[0]=0;
                browser.remove(index);
            } else {
                --browser.recent;
                for (unsigned i=index;i<browser.recent;i++) browser.history[i]=browser.history[i+1];
            }
            save();
            start(now);
        } else if (key==MP_ACCEPT) {
            stop();
            config.dl=config.publicDL=false;
            strcpy(config.ip,address(order[focus]));
            strcpy(config.port,e.port);
            browser.loadPassword(config);
            browser.autoCheck=false;
            row=e.info.password && !*browser.password ? Password : 4;
            open=false;
            client().connect(config,now);
        }
    }
    void draw(float width,float height);
} directoryPanel;
void finishLookup(uint32_t now) {
    auto& c=client();
    if (!c.joining || c.resolving) return;
    c.joining=false;
    if (c.failed) {
        game().phase=Phase::Failed;
        game().error="ADDRESS LOOKUP FAILED";
        return;
    }
    joined=c.resolved;
    save();
    if (boot) pendingJoin=true;
    else game().join(joined,now,browser.password);
}
void updateBrowser(uint32_t now) {
    if (client().joining) {
        client().update(now);
        return finishLookup(now);
    }
    directoryPanel.lastTick=now;
    if (directoryPanel.open) return directoryPanel.update(now);
    auto& b=browser;
    if (b.autoCheck) {
        b.autoCheck=false;
        b.checkingLocal=strcmp(config.ip,b.local.ip)!=0;
        b.localStart=now;
        client().connect(b.local,now);
    }
    client().update(now);
    if (!b.checkingLocal && b.page==mp::Browser::Editor) client().requestVersion(now);
    if (b.checkingLocal || (!strcmp(config.ip,b.local.ip) && !strcmp(config.port,b.local.port))) {
        if (client().status()==mp::State::Online) b.localOnline=true;
        if (client().status()==mp::State::Timeout || client().status()==mp::State::Error) b.localOnline=false;
    }
    if (b.checkingLocal && (client().status()!=mp::State::Waiting || now-b.localStart>=350)) {
        b.checkingLocal=false;
        client().connect(config,now);
    }
}

void browserKey(mp_key key,uint32_t now) {
    auto& b=browser;
    bool list=b.page==mp::Browser::Favorites;
    unsigned count=list ? b.rows() : client().count;
    if (key==MP_BACK) { b.page=mp::Browser::Editor; return; }
    if (!list && key==MP_ACCEPT) {
        if (!client().active()) client().connect(config,now);
        client().requestPlayers(now);
        b.selected=0;
        return;
    }
    if (!count) return;
    if (key==MP_UP && b.selected) --b.selected;
    if (key==MP_DOWN && b.selected+1<count) ++b.selected;
    if (key==MP_LEFT) b.selected=b.selected>=b.Rows ? b.selected-b.Rows : 0;
    if (key==MP_RIGHT) b.selected=b.selected+b.Rows<count ? b.selected+b.Rows : count-1;
    if (list && key==MP_DELETE) {
        int i=b.favoriteAt(b.selected);
        if (i<0 || !config.valid()) return;
        if (b.find(config)==i) b.password[0]=0;
        b.remove(i);
        if (b.selected>=b.rows()) b.selected=b.rows()-1;
        save();
    } else if (list && key==MP_ACCEPT) {
        int i=b.favoriteAt(b.selected);
        config.dl=config.publicDL=false;
        strcpy(config.ip,i<0 ? b.local.ip : b.favorites[i].ip);
        strcpy(config.port,i<0 ? b.local.port : b.favorites[i].port);
        b.loadPassword(config);
        b.page=mp::Browser::Editor;
        row=4;
        save();
        client().connect(config,now);
    }
}

void change(int direction) {
    auto *value = field();
    auto *letters = alphabet();
    unsigned n = strlen(letters);
    if (!value[cursor]) {
        value[cursor] = letters[direction > 0 ? 0 : n - 1];
        value[cursor + 1] = 0;
    } else {
        const char *p = strchr(letters, value[cursor]);
        if (p)
            value[cursor] = letters[(p - letters + n + direction) % n];
    }
}

const char *status() {
    switch (game().phase) {
    case Phase::Failed:
        if (!strcmp(game().error,"UNSUPPORTED SERVER AUTH")) return "OPEN.MP SERVERS ONLY";
        return game().error;
    case Phase::Retry:
        return "RECONNECTING";
    case Phase::Opening:
        return "OPENING";
    case Phase::Connecting:
        return "CONNECTING";
    case Phase::Authenticating:
        return "NEGOTIATING";
    case Phase::Joining:
        return "JOINING";
    case Phase::LoadingClass:
        return "LOADING CLASS";
    case Phase::ClassDenied:
        return "CLASS UNAVAILABLE";
    case Phase::Selecting:
        return "SELECT CLASS";
    case Phase::Spawning:
        return "SPAWNING";
    default:
        break;
    }
    if (client().resolving) return "RESOLVING HOST";
    if (client().failed) return "CHECK SERVER ADDRESS";
    switch (client().status()) {
    case mp::State::Offline:
        return "OFFLINE";
    case mp::State::Invalid:
        return "CHECK IP PORT AND NAME";
    case mp::State::Waiting:
        return "WAITING FOR REPLY";
    case mp::State::Online:
        return "SERVER ONLINE";
    case mp::State::Timeout:
        return "NO REPLY";
    case mp::State::Error:
        return "NETWORK ERROR";
    }
    return "";
}

void box(float x, float y, float w, float h, unsigned color) {
    glColor4ub(color >> 16, (color >> 8) & 255, color & 255, 255);
    glRectf(x, y, x + w, y + h);
}
} // namespace

namespace {
constexpr int PickupSlots=mp::Session::VisiblePickups;
constexpr int CashSlots=sizeof(mp::Session::cashDrops)/sizeof(mp::Session::CashDrop);
mp_placement online[mp::Scene::Capacity+PickupSlots+CashSlots];
world::Instance solids[mp::Scene::Capacity];
bool noCamera[mp::Scene::Capacity];
uint16_t solidSlots[mp::Scene::Capacity];
bool followsEntity;
scm::ObjectPose poses[mp::Scene::Capacity];
uint8_t visited[mp::Scene::Capacity];
bool carried[mp::Scene::Capacity];
// Resolve once per frame in parent order, even when children stream in first.
bool resolvePose(int i) {
    using Object=mp::Scene::Object;
    auto& g=game();
    auto& o=g.scene.objects[i];
    auto& pose=poses[i];
    if (visited[i]) return visited[i]==2;
    visited[i]=1;
    carried[i]=false;
    if (!o.target) {
        memcpy(pose.pos,o.pos,sizeof o.pos);
        pose.rotate(o.rot[0],o.rot[1],o.rot[2]);
    } else {
        scm::ObjectPose parent{},local{};
        if (o.target==Object::Parent) {
            int j=g.scene.findSlot(o.parent);
            if (j<0 || !resolvePose(j)) return false;
            parent=poses[j];
            carried[i]=carried[j];
        } else {
            carried[i]=followsEntity=true;
            if (o.target==Object::Vehicle) {
                int j=0;
                while (j<pc_car::Capacity && carIDs[j]!=unsigned(o.parent)) ++j;
                if (!o.parent || j==pc_car::Capacity) return false;
                const auto& c=pc_car::cars[j];
                parent.pos[0]=c.x; parent.pos[1]=c.y; parent.pos[2]=c.z;
                parent.rotate(c.pitch*57.29578f,c.roll*57.29578f,c.heading*57.29578f);
            } else {
                auto playerPose=[&](const auto& s) {
                    parent.pos[0]=s.x; parent.pos[1]=s.y; parent.pos[2]=s.z+.9f;
                    parent.rotate(0,0,s.heading*57.29578f);
                };
                if (unsigned(o.parent)==g.id) playerPose(player::g);
                else {
                    bool found=false;
                    for (auto& a:avatars) if (a.slot>=0 && a.id==o.parent) {
                        playerPose(a.state); found=true; break;
                    }
                    if (!found) return false;
                }
            }
        }
        if (o.bone) {
            if (!o.sampled) return false;
            scm::ObjectPose bone{},root=parent;
            memcpy(bone.basis,o.matrix,sizeof bone.basis);
            memcpy(bone.pos,o.matrix+9,sizeof bone.pos);
            parent.compose(root,bone);
        }
        memcpy(local.pos,o.offset,sizeof o.offset);
        local.rotate(o.rotation[0],o.rotation[1],o.rotation[2]);
        for (int k=0;k<3;k++) for (float& f:local.basis[k]) f*=o.scale[k];
        pose.compose(parent,local);
        if (!o.sync) memcpy(pose.basis,local.basis,sizeof pose.basis);
    }
    visited[i]=2;
    return true;
}
int sceneCollision(const mp::Scene::Object& o) {
    int index=o.custom ? mp_game::customCollision(o.custom) : -1;
    if (index==mp_game::HiddenModel) return -1;
    if (index>=0) return index;
    return mp_game::collisionModel(o.custom ? game().downloads.base(o.custom) : o.model);
}
// A moving prop may have crossed the ray after the shot. Require a full
// history window at the same transform, including after object ID reuse.
struct CoverPose {
    uint32_t generation{},since{};
    float pos[3]{},rot[3]{};
    bool matches(const mp::Scene::Object& o) const {
        return o.id>=0 && o.target==mp::Scene::Object::None && !o.duration &&
            generation==o.generation && !memcmp(pos,o.pos,sizeof pos) && !memcmp(rot,o.rot,sizeof rot);
    }
    void observe(const mp::Scene::Object& o,uint32_t now) {
        if (matches(o)) return;
        generation=o.generation;
        since=now;
        memcpy(pos,o.pos,sizeof pos);
        memcpy(rot,o.rot,sizeof rot);
    }
} coverPoses[mp::Scene::Capacity];

// Only moving solid props need a transform ring. Keep the cost bounded
// even on maps with thousands of buildings. Never evict an active track.
struct PropTrack {
    struct Sample { scm::ObjectPose pose; uint32_t stamp; };
    Sample frames[mp::HitHistory::Capacity]{};
    unsigned slot{},generation{},next{},count{};
    void record(unsigned i,unsigned gen,uint32_t now) {
        if (slot!=i || generation!=gen) {
            slot=i;
            generation=gen;
            next=count=0;
        }
        if (count && now-frames[(next+mp::HitHistory::Capacity-1)%mp::HitHistory::Capacity].stamp<25) return;
        frames[next]={poses[i],now};
        next=(next+1)%mp::HitHistory::Capacity;
        if (count<mp::HitHistory::Capacity) ++count;
    }
} propTracks[64];

void trackProp(unsigned i,const mp::Scene::Object& o,uint32_t now) {
    PropTrack* freeTrack=nullptr;
    for (auto& track:propTracks) {
        if (track.count && track.slot==i) { track.record(i,o.generation,now); return; }
        if (!track.count || now-track.frames[(track.next+mp::HitHistory::Capacity-1)%mp::HitHistory::Capacity].stamp>mp::HitHistory::Window)
            freeTrack=&track;
    }
    if (freeTrack) freeTrack->record(i,o.generation,now);
}

float objectDepth(const col::Model* model,const scm::ObjectPose& pose,const float* eye,const float* dir,float range) {
    float from[3]{},to[3]{};
    for (int k=0;k<3;k++) for (int j=0;j<3;j++) {
        float offset=eye[j]-pose.pos[j];
        from[k]+=pose.basis[k][j]*offset;
        to[k]+=pose.basis[k][j]*(offset+range*dir[j]);
    }
    return range*col::modelDepth(model,from,to);
}

bool dynamicCover(const float* from,const float* to,unsigned source,unsigned target,uint32_t now,mp::ImpactTime time) {
    float ray[]={to[0]-from[0],to[1]-from[1],to[2]-from[2]};
    const float distance=sqrtf(ray[0]*ray[0]+ray[1]*ray[1]+ray[2]*ray[2]);
    if (distance<=.1f) return false;
    for (float& component:ray) component/=distance;
    // Test eligible instances independently. A moving object in front of
    // a solid wall must not mask the wall, even outside the near list.
    for (int slot=0;slot<solidCount;++slot) {
        const unsigned i=solidSlots[slot]-1;
        const auto& o=game().scene.objects[i];
        if (o.id<0 || coverPoses[i].generation!=o.generation) continue;
        scm::ObjectPose pastPose{};
        const auto* pose=&poses[i];
        const bool settled=coverPoses[i].matches(o) && time.valid && now-time.stamp<=now-coverPoses[i].since;
        if (!settled && (!coverPoses[i].matches(o) || now-coverPoses[i].since<mp::HitHistory::Window)) {
            pose=nullptr;
            if (time.valid) for (const auto& track:propTracks) {
                if (!track.count || track.slot!=i || track.generation!=o.generation) continue;
                if (mp::coverAt(track.frames,track.next,track.count,now,time,pastPose,
                                mp::blendProp<scm::ObjectPose>)) pose=&pastPose;
                break;
            }
            if (!pose) continue;
        }
        const auto* model=col::residentModel(solids[slot].model);
        if (!model) continue;
        const float depth=objectDepth(model,*pose,from,ray,distance);
        if (depth>.05f && depth<distance-.05f) return true;
    }
    for (int i=0;i<pc_car::Capacity;++i) {
        const auto& v=game().cars[i];
        const auto& c=pc_car::cars[i];
        if (!game().visibleCar(v) || v.id==source || v.id==target || v.id!=carIDs[i] || v.spawned || v.correction ||
            !c.exists) continue;
        float range=distance-.05f;
        const auto& h=vehicleHistory[i];
        mp::Spawn p{};
        if (h.stationary(now)) {
            if (pc_car::traceBody(c,from,ray,range) && range>.05f) return true;
        } else if (h.cover(now,time,p)) {
            auto past=c;
            past.x=p.x; past.y=p.y; past.z=p.z;
            past.heading=p.angle*.01745329252f; past.pitch=p.pitch; past.roll=p.roll;
            if (pc_car::traceBody(past,from,ray,range) && range>.05f) return true;
        }
    }
    return false;
}
void rebuildScene() {
    auto& scene=game().scene;
    objectCount=solidCount=0;
    followsEntity=false;
    memset(visited,0,sizeof visited);
    for (int indexObject=0;indexObject<mp::Scene::Capacity;indexObject++) {
        const auto& o=scene.objects[indexObject];
        if (o.id<0) continue;
        // Validate uncached chains from the leaf before recursion. A cached
        // parent cannot bypass the depth limit and an overlong leaf cannot
        // poison the pose cache for its independently valid ancestors.
        if (!visited[indexObject] && o.target==mp::Scene::Object::Parent &&
            !scene.activeRoot(scene.objects[indexObject])) continue;
        if (!resolvePose(indexObject)) continue;
        const auto& pose=poses[indexObject];
        auto& camera=game().preview;
        if (camera.object==o.id) {
            camera.eye={pose.pos[0],pose.pos[1],pose.pos[2]};
            camera.camera=true;
        }
        auto& p=online[objectCount++];
        for (int k=0;k<16;++k) {
            auto h=o.material[k];
            p.materials[k]=h ? &scene.materials[h-1].value : nullptr;
        }
        const int base=o.custom ? game().downloads.base(o.custom) : o.model;
        if (base<0) { --objectCount; continue; }
        p.model=base;
        p.custom=o.custom;
        p.distance=o.distance>0 ? o.distance : 300.f;
        float* m=p.matrix;
        // Match the original IPL basis used by the map and the COL grid.
        for (int k=0;k<3;k++) {
            const auto& row=pose.basis[k];
            int i=k==0 ? 0 : k==1 ? 8 : 4;
            float sign=k==1 ? -1.f : 1.f;
            m[i]=sign*row[0]; m[i+1]=sign*row[2]; m[i+2]=-sign*row[1];
        }
        m[12]=pose.pos[0]; m[13]=pose.pos[2]; m[14]=-pose.pos[1]; m[15]=1;
        if (carried[indexObject]) continue;
        int index=sceneCollision(o);
        if (index<0) continue;
        if (o.duration || o.target || (coverPoses[indexObject].generation==o.generation &&
            !coverPoses[indexObject].matches(o))) trackProp(indexObject,o,previousTick);
        coverPoses[indexObject].observe(o,previousTick);
        solidSlots[solidCount]=indexObject+1;
        noCamera[solidCount]=o.noCamera;
        auto& v=solids[solidCount++];
        v.model=index;
        v.ipl=65535;
        for (int k=0;k<3;k++) {
            v.pos[k]=lroundf(pose.pos[k]*4096);
            for (int j=0;j<3;j++)
                v.m[3*k+j]=lroundf(m[(k==0 ? 0 : k==1 ? 8 : 4)+j]*(k==1 ? -4096 : 4096));
        }
    }
    // Old placement pointers have now been discarded. Drop the high-water
    // allocation after leaving a heavily customised area.
    if (!scene.materialCount && scene.highWater) {
        scene.materials.release();
        scene.highWater=scene.freeMaterial=0;
    }
    if (scene.dirty) col::invalidateObjects();
    scene.dirty=false;
}
}
const mp::Session& mp_game::modelSession() { return game(); }
unsigned pc_weapons::onlineSkill(int type) { return game().weaponSkill(type); }
bool pc_weapons::twin(int type,const pc_ped::State* actor) {
    if (type!=22 && type!=26 && type!=28 && type!=32) return false;
    if (!mp_playing()) return (actor ? actor->gunSkill : pc_scm::rules().playerCombat.skill)==3; // 081A, PRO
    if (!actor || actor==&localAvatar.state) return game().twinWeapon(game().id,type);
    for (const auto& a:avatars)
        if (&a.state==actor && a.slot>=0) return game().twinWeapon(a.id,type);
    return false;
}
bool mp_game::localClimber(const pc_ped::State& actor) {
    return &actor==&localAvatar.state && !*game().action.name && !game().action.special;
}
// The local reaction follows accepted damage. On observers only animate
// the reported limb. The server still owns the remote player's health.
unsigned mp_game::hitReaction(const pc_ped::State* actor,float& weight) {
    auto& g=game();
    unsigned part=0,age=0;
    if (!actor || actor==&localAvatar.state) {
        if (g.dead() || g.spectating || g.riding || g.lastWeapon<22 ||
            (g.lastWeapon>34 && g.lastWeapon!=38)) return 0;
        part=g.lastPart;
        age=g.hitAge();
    } else {
        if (actor->health<=0 || actor->car) return 0;
        for (auto& a:avatars) if (&a.state==actor && a.slot>=0) {
            if (auto* r=g.findRemote(a.id)) {
                part=r->hitPart;
                age=previousTick-r->hitTime;
            }
            break;
        }
    }
    if (part<3 || part>9 || age>=230) return 0;
    weight=age<45 ? (age+8)/53.f : (230-age)/185.f;
    return part;
}
// SA-MP bone numbers refer to HAnim IDs, independent of skin node order.
void mp_game::captureBones(const pc_ped::State* actor,const anim::Skeleton& rig,const int32_t* matrices,float lift) {
    static const int ids[]={0,3,5,32,22,34,24,41,51,42,52,43,53,33,23,31,21,4,8};
    Avatar* owner=&localAvatar;
    if (actor && actor!=&localAvatar.state) {
        owner=nullptr;
        for (auto& a:avatars) if (&a.state==actor && a.slot>=0) { owner=&a; break; }
        if (!owner) for (auto& a:actors) if (&a.state==actor && a.slot>=0) { owner=&a; break; }
        if (!owner) return;
    }
    int player=owner==&localAvatar ? int(game().id) : owner->id;
    auto& hits=owner->hits;
    hits.mask=0;
    hits.stamp=previousTick;
    const bool seated=actor ? actor->motion==pc_ped::Seated : game().riding!=0;
    owner->seatedHits=seated;
    owner->duckHits=actor ? actor->duck : player::isCrouching();
    float yaw=0;
    if (seated) {
        const auto* peer=owner==&localAvatar ? nullptr : game().findRemote(player);
        if (auto* v=game().vehicle(peer ? peer->car : game().riding))
            yaw=pc_car::modelFor(pc_car::cars[v-game().cars].type).seatYaw(peer ? peer->seat : game().seat)*.01745329252f;
    }
    const float c=cosf(yaw)/4096.f,s=sinf(yaw)/4096.f;
    for (int i=0;i<rig.numBones;i++) {
        const auto* p=matrices+12*i+9;
        hits.set(rig.nodes[i].boneId,c*p[0]-s*p[1],s*p[0]+c*p[1],p[2]/4096.f+(seated ? 0 : lift-.9f));
    }
    if (owner==&localAvatar && mp_playing() && seated==(game().riding!=0) && !game().dead() && !game().spectating) {
        const auto& p=player::g;
        localHitHistory.context(game().riding,game().seat);
        mp::Spawn centre{p.x,p.y,p.z+.9f,p.heading*57.29578f};
        if (!seated || targetFrame(game().id,false,centre)) localHitHistory.record(centre,hits);
    }
    if (player>=mp::Session::ActorBase) return;
    for (auto& o:game().scene.objects) if (o.id>=0 && o.bone && o.parent==player) {
        o.sampled=false;
        for (int i=0;i<rig.numBones;i++) if (rig.nodes[i].boneId==ids[o.bone]) {
            for (int j=0;j<12;j++) o.matrix[j]=matrices[12*i+j]/4096.f;
            o.matrix[11]+=lift-.9f;
            o.sampled=true;
            break;
        }
    }
}
const mp_placement* mp_placements(int* count) {
    if (!visible) {
        *count=pc_pickup::offline(online+mp::Scene::Capacity,PickupSlots);
        return online+mp::Scene::Capacity;
    }
    *count=objectCount;
    for (const auto& d:game().cashDrops) if (d.amount && d.virtualWorld==game().downloads.world && d.interior==unsigned(game().world.interior))
        pc_pickup::place(online[(*count)++],1212,d.x,d.y,d.z,previousTick);
    if (!activeView) return online;
    const mp::Session::Pickup* nearest[PickupSlots];
    const int n=game().nearbyPickups(activeView->x,activeView->y,activeView->z,nearest);
    for (int i=0;i<n;i++) {
        const auto& p=*nearest[i];
        if (pc_pickup::weapon(p.model)) continue;
        int base=p.model<0 ? game().downloads.base(p.model) : p.model;
        if (base<0) continue;
        auto& place=online[(*count)++];
        pc_pickup::place(place,base,p.x,p.y,p.z,previousTick);
        if (p.model<0) place.custom=p.model;
    }
    return online;
}
// Keep render order and gameplay slots stable. The linked order is only
// for mesh reads, with FIFO order inside each eight-metre distance band.
mp_render_item* mp_render_plan(float x,float y,float z,float range,int* count,int* first) {
    static mp_render_item plan[sizeof online/sizeof online[0]];
    int n;
    auto* source=mp_placements(&n);
    int heads[32],tails[32];
    for (int& h:heads) h=-1;
    *count=0;
    for (int i=0;i<n;i++) {
        const auto& p=source[i];
        float dx=p.matrix[12]-x,dy=p.matrix[13]-y,dz=p.matrix[14]-z;
        float d2=dx*dx+dy*dy+dz*dz,limit=fminf(range,p.distance);
        if (!(d2<=limit*limit)) continue;
        unsigned band=unsigned(fminf(31,sqrtf(d2)*.125f));
        int slot=(*count)++;
        plan[slot]={&p,-1,-1};
        if (heads[band]<0) heads[band]=slot;
        else plan[tails[band]].next=slot;
        tails[band]=slot;
    }
    *first=-1;
    for (int i=31;i>=0;i--) if (heads[i]>=0) {
        plan[tails[i]].next=*first;
        *first=heads[i];
    }
    return plan;
}
int mp_removed(int id,float x,float y,float z) {
    // OnPlayerConnect can change the map before the first class preview.
    return visible && game().live() && game().scene.removed(id,x,y,z);
}
int mp_game::objectSector(world::SectorView* out,int capacity) {
    if (!capacity || !solidCount) return 0;
    auto& p=player::g;
    *out={solids,solidCount,{int(p.x*16),int(p.y*16),int(p.z*16)},32768,0,solidSlots,noCamera};
    return 1;
}

namespace mp_game {
// Track feet locally. The wire anchor includes the ped centre height.
void standOnObject(unsigned slot,float x,float y,float z) {
    auto& s=platformSupport;
    s={};
    if (!slot || slot>mp::Scene::Capacity || !mp_playing()) return;
    int i=int(slot)-1;
    auto& o=game().scene.objects[i];
    if (o.id<=0 || o.id>=2000 || visited[i]!=2 || carried[i]) return;
    s.slot=i;
    s.generation=o.generation;
    supportOffset(poses[i],x,y,z,s.anchor);
}
int surfObject() {
    const auto& s=platformSupport;
    if (s.slot<0 || !mp_playing() || visited[s.slot]!=2 || carried[s.slot]) return 0;
    const auto& o=game().scene.objects[s.slot];
    return o.generation==s.generation && o.id>0 && o.id<2000 ? o.id : 0;
}
void followObject() {
    auto& s=platformSupport;
    if (s.slot<0) return;
    auto& p=player::g;
    if (!surfObject() || p.health<=0 || game().riding || game().spectating ||
        pc_vehicle_busy() || player::inAir() || player::isSwimming() || player::isClimbing()) {
        s={};
        return;
    }
    const auto& pose=poses[s.slot];
    float point[3];
    supportPoint(pose,s.anchor,point[0],point[1],point[2]);
    if (hypotf(point[0]-p.x,point[1]-p.y)>6 || fabsf(point[2]-p.z)>4) { s={}; return; }
    p.x=point[0]; p.y=point[1]; p.z=point[2];
}
float gravityScale() { return mp_playing() ? game().world.gravity/.008f : 1.f; }
bool ghostCars() { return mp_playing() && game().world.ghost; }
// CLocalPlayer::ProcessWorldBoundaries / ProcessVehicleWorldBoundaries.
// Keep the local clamp for warps outside the server area and narrow corners.
bool enforceBounds(float& x,float& y,float& z,float& vx,float& vy,float& vz) {
    if (!mp_playing()) return false;
    auto& g=game();
    if (g.world.interior || g.spectating || g.dead() || (g.riding && g.seat)) return false;
    const auto& bounds=g.world.bounds;
    const unsigned hit=bounds.constrain(x,y);
    if (!hit) return false;
    auto& line=g.banners[5];
    line.start=previousTick;
    line.duration=1000;
    strcpy(line.text,"Stay within the ~r~world boundries");
    if (!g.riding) {
        // Reuse SET_CURRENT_CHAR_WEAPON (01B9) without clearing ammo or slots.
        g.gear=*pc_weapons::inventory(1);
        g.gear.selected=0;
        pc_scm::applyGear(g.gear,false);
    }
    // CEntity::EnforceWorldBoundries uses velocity per 50 Hz tick.
    z+=.04f;
    bool bounce=false;
    if ((hit&1) && vx!=0) { vx=x==bounds.xmin ? 10.f : -10.f; bounce=true; }
    if ((hit&2) && vy!=0) { vy=y==bounds.ymin ? 10.f : -10.f; bounce=true; }
    if (bounce) vz=5.f;
    return bounce;
}
// One fixed-step sample per local driver frame. Require a grounded takeoff
// so server warps into the air cannot themselves award a jump.
void stuntStep() {
    auto& g=game();
    const auto& c=pc_car::current();
    const auto& model=pc_car::modelFor(c.type);
    pc_scm::sampleStunt(g.riding && !g.seat);
    if (!g.world.stunts || !g.riding || g.seat || model.plane() || model.rotor() ||
        model.boat() || !c.health || c.noCollision || g.dead() || g.spectating) { stunt={}; return; }
    if (stunt.vehicle!=g.riding) stunt={g.riding};
    const auto& stats=pc_scm::runtime().stunts;
    const float step=hypotf(c.x-stunt.x,c.y-stunt.y);
    if (stunt.grounded && !stunt.frames && step>.5f+pc_car::magnitude(c)*.05f)
        stunt={g.riding};
    if (!c.contacts && !c.supported) {
        stunt.balance=scm::StuntStats::None;
        if (!stunt.grounded) return;
        ++stunt.frames;
        stunt.height=fmaxf(stunt.height,c.z-stunt.z);
        stunt.turn+=fabsf(c.yawRate)/60;
        return;
    }
    // Award once on a controlled return to both axles (all four tyres for cars).
    if (stunt.balance!=scm::StuntStats::None && stats.active==scm::StuntStats::None &&
        c.contacts==(model.bike() ? 5 : 15) && c.upZ()>.65f) {
        const auto& run=stats.last[stunt.balance];
        // SA 1.0 CPlayerInfo::Process records qualified runs. The WHEEL
        // thread in main.scm (04FC at 159922) pays in whole metres/seconds.
        const int minimum=stunt.balance==scm::StuntStats::Wheelie ? 5000 : 2000;
        if (run.ms>=minimum && run.distance>0) {
            static const char* const names[]={"Two wheels","Wheelie","Stoppie"};
            const unsigned metres=unsigned(run.distance);
            const unsigned cash=stunt.balance==scm::StuntStats::TwoWheels ? (metres+run.ms/1000)/2 :
                                stunt.balance==scm::StuntStats::Wheelie ? metres/5 : metres/2;
            g.money+=cash;
            auto& line=g.banners[1];
            line={previousTick,2500};
            snprintf(line.text,sizeof line.text,"%s  %d.%ds  %um  $%u",names[stunt.balance],
                     int(run.ms/1000),int(run.ms/100%10),unsigned(run.distance),cash);
        }
    }
    if (stunt.frames>=36 && stunt.frames<600 && c.upZ()>.65f) {
        float distance=hypotf(c.x-stunt.x,c.y-stunt.y);
        if (distance<300 && (distance>=15 || stunt.height>=4 || stunt.turn>=3.14f)) {
            unsigned cash=unsigned(distance+stunt.height*5+stunt.turn*8);
            g.money+=cash;
            auto& line=g.banners[1];
            line={previousTick,2500};
            snprintf(line.text,sizeof line.text,"Stunt bonus  $%u",cash);
        }
    }
    // An attempt begun while the server disabled bonuses is ineligible.
    auto balance=stats.active;
    if (balance!=scm::StuntStats::None && balance!=stunt.balance && stats.last[balance].ms>17)
        balance=scm::StuntStats::None;
    stunt={g.riding,0,c.x,c.y,c.z,0,0,true,balance};
}
const mp::Session& radarSession() { return game(); }
// Clip the radar disc against each world-space rectangle before rotation.
// This also handles a zone larger than the whole radar.
void drawZones(float c,float s,float radius,float range) {
    struct Point { float x,y; };
    Point buffers[2][40];
    const auto& p=player::g;
    auto draw=[&](const auto& z,unsigned rgba) {
        if (!(rgba>>24) || z.x1>p.x+range || z.x2<p.x-range || z.y1>p.y+range || z.y2<p.y-range) return;
        auto* in=buffers[0];
        auto* out=buffers[1];
        int n=32;
        for (int i=0;i<n;i++) in[i]={range*cosf(i*.19634954f),range*sinf(i*.19634954f)};
        const float edges[]={z.x1-p.x,z.x2-p.x,z.y1-p.y,z.y2-p.y};
        for (int k=0;k<4 && n;k++) {
            auto distance=[&](Point a) { return ((k<2 ? a.x : a.y)-edges[k])*(k%2 ? -1 : 1); };
            int count=0;
            Point a=in[n-1];
            for (int i=0;i<n;i++) {
                Point b=in[i];
                float da=distance(a),db=distance(b);
                if ((da<0)!=(db<0)) {
                    float t=da/(da-db);
                    out[count++]={a.x+t*(b.x-a.x),a.y+t*(b.y-a.y)};
                }
                if (db>=0) out[count++]=b;
                a=b;
            }
            n=count;
            auto* tmp=in; in=out; out=tmp;
        }
        if (n<3) return;
        glColor4ub(rgba&255,(rgba>>8)&255,(rgba>>16)&255,rgba>>24);
        glBegin(GL_TRIANGLE_FAN);
        for (int i=0;i<n;i++)
            glVertex2f((in[i].x*c-in[i].y*s)*radius/range,-(in[i].x*s+in[i].y*c)*radius/range);
        glEnd();
    };
    if (!mp_playing()) {
        const auto& rules=pc_scm::rules();
        if (!rules.gangWars || rules.stadium || rules.war.training || world::area()) return;
        int count=0;
        const auto* turf=pc_pop::zonesTable(count);
        for (int i=0;i<count;++i) {
            const auto& z=turf[i];
            if (z.grove()) draw(z,0x624cc837);
            else if (z.gang[0]>z.gang[2]) draw(z,0x66d74096);
            else if (z.gang[2]>z.gang[0]) draw(z,0x6634d8fc);
        }
        return;
    }
    const auto& zones=game().scene.zones;
    for (int slot=0;slot<zones.size();slot++) {
        const auto& z=zones[slot];
        if (z.id>=0) draw(z,z.flashing && (game().serverTime(previousTick)/500)%2 ? z.flash : z.colour);
    }
}

bool checkpoint(bool race,float& x,float& y) {
    const auto& m=game().checkpoints[race];
    if (m.id<0) return false;
    x=m.x; y=m.y;
    return true;
}
static int manualDriver(int slot) {
    const auto& c=pc_car::cars[slot];
    if (!c.remoteDriver) return -1;
    const auto& m=pc_car::modelFor(c.type);
    if (m.specialized() || m.bus()) return -1;
    return occupant(slot+1,-1)-1001;
}
int freeSeat(int slot,bool passenger) {
    auto& g=game();
    if (!passenger) return g.canBoard(carIDs[slot],0,manualDriver(slot)) ? 0 : -1;
    for (unsigned i=1;i<=g.cars[slot].passengers();i++)
        if (g.canBoard(carIDs[slot],i)) return int(i);
    return -1;
}
bool startBoard(int slot,unsigned place) {
    auto& g=game();
    if (!g.startBoard(carIDs[slot],place,place ? -1 : manualDriver(slot))) return false;
    // CLocalPlayer::ProcessPassengerEntry puts away the parachute.
    if (place && pc_weapons::inventory(1)->selected==46) {
        g.gear=*pc_weapons::inventory(1);
        g.gear.selected=0;
        pc_scm::applyGear(g.gear,false);
    }
    return true;
}
bool finishBoard() { return game().finishBoard(); }
void cancelBoard() {
    auto& g=game();
    g.boarding=g.boardSeat=0;
}
bool warpSeat(int slot,unsigned place) {
    auto& g=game();
    unsigned id=carIDs[slot];
    if (!id || !g.vehicle(id) || place>g.cars[slot].passengers()) return false;
    if (g.riding && g.riding!=id) g.exitCar();
    if (g.riding==id) {
        if (g.seat!=place && g.seatBusy(id,place)) return false;
        g.seat=place;
        g.manualSeat=false;
        return true;
    }
    cancelBoard();
    return g.startBoard(id,place) && finishBoard();
}
unsigned seat() { return game().seat; }
void leaveCar() { game().exitCar(); }
bool passenger() { return game().seat!=0; }
int passengerCount(int car) {
    return car>0 && car<=pc_car::Capacity ? game().cars[car-1].passengers() : 0;
}
bool switchSeat() {
    auto& c=pc_car::current();
    if (!game().switchSeat()) return false;
    if (passenger() && hypotf(c.speed,c.lateral)>.15f) c.coast=70;
    else if (!passenger()) c.coast=0;
    return true;
}
float towLength() {
    auto& g=game();
    auto* cab=g.vehicle(g.riding);
    auto* trailer=cab ? g.vehicle(cab->trailer) : nullptr;
    if (!trailer) return 0;
    const auto& c=pc_car::current();
    const auto& t=pc_car::cars[trailer-g.cars];
    return fminf(14.f,fmaxf(4.f,hypotf(t.x-c.x,t.y-c.y)));
}
bool coupled(int first,int second) {
    if (unsigned(first)>=pc_car::Capacity || unsigned(second)>=pc_car::Capacity) return false;
    auto& g=game();
    return (carIDs[first] && g.cars[second].trailer==carIDs[first]) ||
           (carIDs[second] && g.cars[first].trailer==carIDs[second]);
}
bool driveTrain(int throttle,bool brake) {
    using namespace pc_car;
    auto& rail=railPoses[selected];
    if (rail.track<0) return false;
    auto& c=current();
    const float accel=fminf(.003f,fmaxf(.0005f,modelFor(c.type).handling.engine_accel*2.5f));
    scm::TrainControl control{false,true,brake ? 0.f : float(throttle)};
    if (!c.health) rail.speed=0;
    else if (brake || (throttle && c.engineOn())) rail.speed=control.step(rail.speed,brake ? .004f : accel);
    else rail.speed*=.997f;
    rail.advance(1.f/60);
    placeConsist(selected);
    return true;
}

void drive(float vx,float vy,int steer,int keys) {
    auto& c=pc_car::current();
    float velocity[]={vx,vy,c.vertical};
    auto& g=game();
    driverAudioInput=(keys&8 ? SA_INPUT_UP : 0) | (keys&32 ? SA_INPUT_DOWN : 0) |
                     (keys&2 ? SA_INPUT_HORN : 0);
    if (auto* vehicle=g.vehicle(g.riding); vehicle && !g.seat) {
        if ((vehicle->sirenCapable || pc_car::emergencyVehicle(vehicle->model)) && (keys&2) && !c.hornHeld) c.siren=!c.siren;
        c.hornHeld=(keys&2)!=0;
        g.reportDamage(damageState(c,*vehicle));
        vehicle->siren=c.siren;
    }
    const bool active=pc_weapons::driving() && !mp_modal() && !mp_typing();
    const bool aiming=active && pc_weapons::aiming();
    float eye[3]={c.x,c.y,c.z};
    float yaw=pc_weapons::shotYaw(),pitch=pc_weapons::shotPitch();
    if (aiming || pc_weapons::reloading() || (active && player::g.fired))
        pc_weapons::aimEye(yaw,pitch,eye);
    else if (activeView) {
        // Driver camera heartbeat uses the current view, even without a weapon.
        eye[0]=activeView->x; eye[1]=activeView->y; eye[2]=activeView->z;
        yaw=activeView->yaw;
        pitch=activeView->pitch;
    }
    g.gear=*pc_weapons::inventory(1);
    g.aim(aiming,active && player::g.fired,eye,yaw,pitch,player::g.weapon.clip,pc_weapons::reloading());
    if (aiming && !g.seat) keys|=pc_weapons::localDriveAim().yaw>0 ? 256 : 64;
    g.drive(carSpawn(c),velocity,c.health,steer,keys);
    auto* cab=g.vehicle(g.riding);
    if (cab && cab->trailer && !g.seat) for (int i=0;i<pc_car::Capacity;i++) if (carIDs[i]==cab->trailer) {
        auto& trailer=pc_car::cars[i];
        trailer.speed=c.speed;
        trailer.vertical=c.vertical;
        trailer.yawRate=c.yawRate;
        sendMotion(i,true);
    }
}
void seats(int slot,const float*,const unsigned char* light) {
    auto& g=game();
    const auto& car=pc_car::cars[slot];
    const auto& model=pc_car::modelFor(car.type);
    if (g.riding==carIDs[slot] && car.stage==pc_car::Stage::Free && model.visibleSeat(g.seat)) {
        float at[3];
        pc_car::seatPoint(model,g.seat,at);
        glPushMatrix();
        glTranslatef(at[0],at[1],at[2]);
        if (model.vanRear(g.seat)) glRotatef(model.seatYaw(g.seat),0,0,1);
        pc_actor_draw(light);
        glPopMatrix();
    }
    for (unsigned i=0;i<mp::Session::MaxRemote;i++) {
        auto& a=avatars[i];
        const bool moving=a.doorSlot==slot;
        if (a.slot<0 || (!moving && g.peers[i].car!=carIDs[slot])) continue;
        const int motion=moving ? a.doorMotion : PC_SEATED;
        unsigned seat=moving ? a.doorSeat : g.peers[i].seat;
        if (!moving && !model.visibleSeat(seat)) continue;
        float at[3];
        pc_car::poseOffset(model,seat,a.doorSide,motion,a.doorPhase,at);
        glPushMatrix();
        glTranslatef(at[0],at[1],at[2]);
        if (!moving && model.vanRear(seat)) glRotatef(model.seatYaw(seat),0,0,1);
        const float worldPitch=a.state.aimPitch;
        if (!moving && a.state.aimBlend>0) {
            const auto aim=pc_weapons::seatAim(mp::HitFrame(carSpawn(car)),model.seatYaw(seat),
                                                a.state.heading,worldPitch);
            a.state.seatYaw=aim.yaw;
            a.state.aimPitch=aim.pitch;
        }
        if (moving || model.specialized()) {
            anim::Player pose{};
            if (pc_ped::bindAnimation(a.slot,pose,pc_car::vehicleClip(model,motion,seat))) {
                anim::setTime(pose,moving ? int(a.doorPhase*pose.duration) : a.pose.time%pose.duration);
                auto saved=a.state;
                a.state.motion=pc_ped::Seated;
                a.state.priorWeight=a.state.special=0;
                if (moving) {
                    a.state.weapons.selected=0;
                    a.state.aiming=false;
                    a.state.aimBlend=0;
                }
                pc_ped::render(a.slot,a.state,pose,light);
                a.state=saved;
            }
        } else a.draw(light);
        a.state.aimPitch=worldPitch;
        glPopMatrix();
    }
}
bool frozen() { return !game().controllable; }
bool controllable() { return game().controllable && !game().passengerShop.car && !game().spectating && !game().dead(); }
void fall(int points) {
    auto& g=game();
    g.impact(g.id,g.id,scm::Fall,points,3);
}
void drown() {
    auto& g=game();
    g.impact(g.id,g.id,scm::Drowning,1,3);
}
void windup(float heading,float pitch) {
    const auto& p=player::g;
    float eye[]={p.x,p.y,p.z+1.25f};
    game().aim(true,false,eye,-heading,pitch,1,false);
}
int knifeTarget(float heading) {
    const auto& p=player::g;
    return knifeBehind(game().id,p.x,p.y,p.z+.9f,heading);
}
bool knifeVictim() {
    const auto& g=game();
    for (const auto& r:g.peers) {
        if (r.id<0 || !r.synced || r.weapon!=4 || r.animation!=747 || r.health<=0 ||
            r.car || previousTick-r.time>300) continue;
        if (knifeBehind(r.id,r.to.x,r.to.y,r.to.z,r.to.angle*.01745329252f)==int(g.id)) return true;
    }
    return false;
}
void finishKnife(int target,float heading) {
    auto& g=game();
    if (!typing && !g.riding && target>=0 && knifeTarget(heading)==target) {
        g.attack();
        g.impact(g.id,target,4,100.f,3,true);
    }
}
void strike(float heading,int weapon,float pitch) {
    auto& g=game();
    auto& p=player::g;
    if (!mp_playing() || typing || g.riding || p.health<=0) return;
    g.attack();
    combatAction(g.id,weapon,p.x,p.y,p.z+.9f,heading,pitch,previousTick);
    if (weapon==16) {
        float eye[]={p.x,p.y,p.z+1.25f};
        g.releaseGrenade();
        g.aim(true,true,eye,-heading,pitch,1,false);
    }
}

// SCM 046C uses driver seat -1. 0431/0432 number passengers from zero.
int occupant(int car,int seat) {
    if (car<1 || car>pc_car::Capacity || !carIDs[car-1] || seat< -1 || seat>=passengerCount(car)) return 0;
    unsigned number=carIDs[car-1],place=unsigned(seat+1);
    auto& g=game();
    if (g.riding==number && g.seat==place) return 1;
    for (auto& r:g.peers) if (r.car==number && r.seat==place && r.health>0) return 1001+r.id;
    return 0;
}
int model(int h) { return h>=1 && h<=pc_car::Capacity ? game().cars[h-1].model : 0; }
unsigned specialAction() { return game().action.special; }
unsigned drunkLevel() { return game().drunk; }
float steeringInput(float axis,bool blocked) {
    auto& delay=mp_playing() ? game().steering : pc_scm::runtime().presentation().steering;
    if (blocked) {
        delay.clear();
        return 0;
    }
    const int result=delay.sample(int(lroundf(128*axis)));
    return delay.delay ? result/128.f : axis;
}
bool drinking() {
    const auto& a=game().action;
    return a.holding() && a.special!=21 && *a.name;
}
bool handleProp(bool fire,bool drop) {
    auto& g=game();
    auto& a=g.action;
    if (a.special==2 && (drop || g.riding || g.health<=0)) {
        a={};
        return true;
    }
    // CLocalPlayer::Process cancels these tasks on the enter/exit key.
    if ((drop || g.riding || g.health<=0) &&
        ((a.special>=5 && a.special<=8) || a.special==10 || a.special==68)) {
        a={};
        return true;
    }
    if (!a.holding()) return false;
    if (drop || g.riding || g.health<=0) {
        a={};
        return true;
    }
    if (!fire || mp_modal() || mp_typing() || *a.name ||
        (usedProp && previousTick-lastUse<=3500)) return true;
    const bool smoke=a.special==21;
    const char* name=smoke ? "GANGS:SMKCIG_PRTL" :
        pc_ped::femaleSkin(g.spawn.skin) ? "BAR:DNK_STNDF_LOOP" : "BAR:DNK_STNDM_LOOP";
    strcpy(a.name,name);
    a.start=lastUse=previousTick;
    usedProp=true;
    a.delta=smoke ? 700.f : 4.f;
    a.duration=smoke ? 2750 : 0;
    for (unsigned i=1;*mp::animationName(i);++i)
        if (!strcmp(name,mp::animationName(i))) { a.index=i; break; }
    if (a.special==20 || a.special==22)
        g.drunk=g.drunk>48750 ? 50000 : g.drunk+1250;
    return true;
}
int localSkin() { return int(game().spawn.skin); }
unsigned gaitSkin() {
    return mp_playing() && !game().usePlayerPedAnims ? localSkin() : 0;
}
// Reuse the same IFP playback and transition rules for SCM task 0605.
constexpr int ScriptSlots=pc_police::Officer+pc_police::Capacity;
static struct ScriptPose {
    Avatar avatar;
    mp::Action action;
    int task;
} scripts[ScriptSlots];
static uint32_t scriptClock;
void stopScriptPose(int handle,bool smooth) {
    for (int i=1;i<ScriptSlots;i++) if (!handle || i==handle) {
        auto& s=scripts[i];
        s.action={};
        s.task=0;
        // Drop ownership now. Avatar::update snapshots the outgoing pose
        // before releasing its IFP on the next locomotion frame.
        if (!smooth || !s.avatar.clip) s.avatar.clear();
    }
}
bool drawScriptPose(int handle,const unsigned char* light) {
    if (unsigned(handle)>=ScriptSlots || (!scripts[handle].avatar.clip && !scripts[handle].avatar.blendMs)) return false;
    scripts[handle].avatar.draw(light);
    return true;
}
bool scriptBone(int handle,int node,scm::ObjectPose& out) {
    if (handle<1 || handle>=ScriptSlots || mp_playing()) return false;
    auto& a=scripts[handle].avatar;
    if (a.clip || a.blendMs) return pc_ped::sampleBone(a.slot,a.pose,&a.state,node,out);
    return handle==1 ? pc_ped::playerBone(node,out) : pc_ped::actorBone(handle,node,out);
}
void stepScripts(float dt) {
    scriptClock+=unsigned(lroundf(fminf(.25f,fmaxf(0,dt))*1000));
    openedBlock=false;
    for (int h=1;h<ScriptSlots;h++) {
        auto& s=scripts[h];
        if (!*s.action.name && !s.avatar.clip && !s.avatar.blendMs) continue;
        const auto* npc=pc_ped::lookup(h);
        const auto& p=player::g;
        if (h==1 ? p.health<=0 || pc_car::current().occupied : !npc || !npc->health || npc->car) {
            stopScriptPose(h);
            continue;
        }
        mp::Spawn pos=h==1 ? mp::Spawn{p.x,p.y,p.z+.9f,p.heading*57.29578f,0} :
            mp::Spawn{npc->x,npc->y,npc->z+.9f,npc->heading*57.29578f,unsigned(npc->model)};
        s.avatar.update(s.action,5000+h,pos,*s.action.name ? 0 : npc ? npc->speed : p.speed,100,scriptClock);
        // A held final frame is still visible, but its non-looping task
        // has completed and must let the next sequence clip take over.
        if (s.action.freeze && !s.action.loop && s.avatar.clip &&
            s.avatar.pose.duration>0 && s.avatar.pose.time>=s.avatar.pose.duration)
            s.action={};
        // A failed dictionary lookup must not lock an offline actor in 0812.
        // A clip waiting for another actor's I/O budget has no retry deadline.
        if (!s.avatar.clip && s.avatar.retry) s.action={};
        if (!*s.action.name && !s.avatar.clip && !s.avatar.blendMs) stopScriptPose(h);
    }
}
void playAnimation(int actor,const scm::Animation& anim) {
    mp::Action* a=actor==1 ? &game().action : nullptr;
    for (auto& r:game().peers) if (r.id>=0 && actor==1001+r.id) a=&r.action;
    if (auto* npc=game().findActor(actor-mp::Session::ActorBase)) a=&npc->action;
    if (!mp_playing() && actor>0 && actor<ScriptSlots) {
        scripts[actor].task=anim.task;
        a=&scripts[actor].action;
    }
    if (!a) return;
    *a={};
    snprintf(a->name,sizeof a->name,"%s:%s",anim.block,anim.name);
    a->start=mp_playing() ? previousTick : scriptClock;
    a->duration=anim.ms>0 ? anim.ms : 0;
    a->loop=anim.loop; a->freeze=anim.hold;
    a->lockX=anim.lockX; a->lockY=anim.lockY; a->delta=anim.blend;
}
float animationCommand(int actor,int op,const char* name,float value) {
    Avatar* a=actor==1 ? &localAvatar : actorAvatar(actor);
    for (auto& v:avatars) if (v.slot>=0 && actor==1001+v.id) a=&v;
    // CActor::PerformAnimation uses TASK_PLAY_ANIM_NON_INTERRUPTABLE.
    int task=actor>=mp::Session::ActorBase ? 0x0812 : 0x0605;
    if (!mp_playing() && actor>0 && actor<ScriptSlots) {
        auto& s=scripts[actor];
        a=&s.avatar;
        task=s.task;
        if (op==0x062e) return task && *s.action.name && value==task ? 1 : 7;
        if (actor>1 && !a->clip && (op==0x0611 || op==0x0613 || op==0x061a))
            return pc_ped::actorAnimation(actor,op,name);
    }
    if (op==0x062e) return a && a->clip && value==task ? 1 : 7;
    if (actor==1 && (!a->clip || mp_playing()) && !*game().action.name && (!game().action.special || game().action.special==1)
        && pc_actor_query(0x0611,name))
        return pc_ped::nativeAnimation(op,name,value);
    if (a && a->slot>=0 && !a->clip && name && a->state.motion>=pc_ped::BladeIdle &&
        a->state.motion<=pc_ped::KnifeDown && (op==0x0611 || op==0x0613 || op==0x061a)) {
        const auto index=unsigned(a->state.motion-pc_ped::BladeIdle);
        const char* clipName=strchr(mp::animationName(weaponAnims[index]),':');
        if (!clipName || strcasecmp(name,clipName+1)) return 0;
        if (op==0x0611) return 1;
        if (op==0x061a) return a->pose.duration*1000.f/60;
        return a->pose.duration ? float(a->pose.time)/a->pose.duration : 0;
    }
    if (!a || !a->clip || !name) return 0;
    auto* sep=strchr(a->playing,':');
    if (!sep || strcasecmp(name,sep+1)) return 0;
    auto& p=a->pose;
    switch (op) {
    case 0x0611: return 1;
    case 0x0613: return p.duration ? float(p.time)/p.duration : 0;
    case 0x061a: return p.duration*1000.f/60;
    case 0x0612: a->paused=value==0; break;
    case 0x0393: a->rate=fminf(16,fmaxf(0,value)); break;
    case 0x0614:
        p.time=int(fminf(1,fmaxf(0,value))*p.duration);
        a->fraction=0;
        memset(p.cursor,0,sizeof p.cursor);
        break;
    }
    return 0;
}
int carOf(int actor) {
    if (actor==1) return game().riding ? pc_car::selected+1 : 0;
    for (auto& r:game().peers) if (r.id>=0 && actor==1001+r.id && r.car)
        for (int i=0;i<pc_car::Capacity;i++) if (carIDs[i]==r.car) return i+1;
    return 0;
}
const pc_ped::State* remote(int actor) {
    if (auto* a=actorAvatar(actor)) return &a->state;
    for (auto& a:avatars) if (a.slot>=0 && actor==1001+a.id) return &a.state;
    return nullptr;
}
int capacity() { return mp::Session::MaxRemote+mp::Session::MaxActors; }
const pc_ped::State* actor(int i) {
    if (i<0 || i>=capacity()) return nullptr;
    auto& a=unsigned(i)<mp::Session::MaxRemote ? avatars[i] : actors[i-mp::Session::MaxRemote];
    return a.slot<0 ? nullptr : &a.state;
}
bool traceBody(int i,const float* origin,const float* direction,float& range) {
    const auto* s=actor(i);
    if (!s) return false;
    const auto& a=unsigned(i)<mp::Session::MaxRemote ? avatars[i] : actors[i-mp::Session::MaxRemote];
    const auto& body=a.hits;
    const bool seated=s->motion==pc_ped::Seated;
    mp::Spawn pose{s->x,s->y,s->z+.9f,s->heading*57.29578f};
    if (seated && !targetFrame(a.id,false,pose)) return true;
    if (body.mask!=0x1ffff || a.seatedHits!=seated || a.duckHits!=s->duck ||
        previousTick-body.stamp>150) return false;
    float point[]={origin[0]-pose.x,origin[1]-pose.y,origin[2]-pose.z};
    float ray[]={direction[0],direction[1],direction[2]};
    mp::HitFrame frame(pose);
    frame.local(point);
    frame.local(ray);
    body.trace(point,ray,range);
    return true;
}
int actorHandle(int i) {
    return unsigned(i)<mp::Session::MaxRemote ? 1001+avatars[i].id : actors[i-mp::Session::MaxRemote].id;
}
void heavyImpact(int owner,int target,int weapon,int damage) {
    auto& g=game();
    g.impact(owner<=1 ? int(g.id) : owner-1001,target==1 ? int(g.id) : target>=mp::Session::ActorBase ? target : target-1001,weapon,damage);
}
bool teammate(int index) {
    return unsigned(index)<mp::Session::MaxRemote && game().teammate(avatars[index].id);
}
void heavyCar(int slot,int damage,int owner) {
    const bool local=owner==1;
    auto& g=game();
    auto& c=pc_car::cars[slot];
    if (!carIDs[slot] || (owner>0 && g.protectedVehicle(carIDs[slot],local ? g.id : unsigned(owner-1001)))) return;
    bool driving=c.occupied && !g.seat;
    if (!driving && (!local || g.driven(carIDs[slot]))) return;
    c.health=c.health>damage ? c.health-damage : 0;
    if (!driving) {
        g.cars[slot].hp=c.health;
        sendMotion(slot,false,true);
    }
}
void fire(int index,int weapon,const float* origin,const float* hit,int car) {
    auto& g=game();
    g.gear=*pc_weapons::inventory(1);
    unsigned number=car>0 && car<=pc_car::Capacity ? carIDs[car-1] : 0;
    if (number && !pc_scm::rules().allowsCar({pc_car::cars[car-1].rules},scm::EntityRules::Bullet,true)) number=0;
    const int target=index<0 || index>=capacity() ? -1 :
        unsigned(index)<mp::Session::MaxRemote ? avatars[index].id : actorHandle(index);
    if (!g.settings.lagComp) {
        const float x=hit[0]-origin[0],y=hit[1]-origin[1];
        g.aim(true,true,origin,atan2f(x,y),atan2f(origin[2]-hit[2],hypotf(x,y)),
              player::g.weapon.clip,false);
    }
    g.shoot(target,weapon,origin,hit,number);
}
}
void mp_boot_open(const char* settings) {
    mp_open(settings);
    boot=true;
}
int mp_boot_frame(uint32_t now) {
    if (boot) updateBrowser(now);
    return pendingJoin;
}
void mp_open(const char *settings) {
    if (visible)
        return;
    visible = true;
    directoryPanel={};
    directoryPanel.state=dir::Loading;
    row = 3;
    editing = saveError = false;
    config = {};
    browser={};
    if (!settings || snprintf(path, sizeof path, "%s", settings) >= int(sizeof path))
        path[0] = 0;
    chatUI={};
    chatUI.preferences(false);
    if (auto *file = fopen(path, "r")) {
        browser.load(file,config);
        fclose(file);
    }
    mp::text::page=browser.codepage;
    if (!strcmp(config.ip,browser.local.ip)) strcpy(browser.local.port,config.port);
}
static bool showingClass;
static void endClass(bool release) {
    if (!showingClass) return;
    // The preview may have gathered collision before the first spawn.
    // Rebuild for play or restore static scenery on a cancelled join.
    game().scene.dirty=true;
    col::invalidateObjects();
    localAvatar.clear();
    if (release) pc_ped::clearSkins();
    showingClass=false;
}
const char* mp_game::serverInfo(bool name,int& port) {
    port=mp_playing() ? atoi(config.port) : 0;
    if (!mp_playing()) return "";
    return name ? game().serverName : joined.ip;
}
void mp_game::clickTextDraw(unsigned id) { game().clickTextDraw(id); }
// SAMPFUNCS operations use the same modal and reply path as user input.
// Never expose the login draft to script memory.
int mp_game::networkUI(unsigned op,int arg) {
    if (op==0x0B61) return mp_playing() && !game().dead() && !game().spectating;
    if (op==0x0BD0) {
        if (!visible || game().phase!=Phase::Selecting || game().spectating || mp_modal()) return -1;
        game().accept();
        return 0;
    }
    auto& d=game().dialog;
    if (!mp_modal() || d.id<0) return -1;
    switch (op) {
    case 0x0B47:
        if (arg!=0 && arg!=1) return -1;
        mp_keypress(arg ? MP_ACCEPT : MP_BACK,0);
        return 0;
    case 0x0B48: return d.list() && d.rows ? d.row : -1;
    case 0x0B49:
        if (!d.list() || arg<0 || arg>=d.rows) return -1;
        return d.row=arg;
    case 0x0B4C: return d.id==arg ? d.id : -1;
    case 0x0B4D: return d.style;
    case 0x0B4E: return d.id;
    case 0x0B54: return d.list() ? d.rows : -1;
    default: return -1;
    }
}
void mp_game::networkChat(const char* line) {
    if (mp_playing()) game().chat(line);
}
void mp_game::setNetworkAction(unsigned action) {
    if (!mp_playing() || action>255) return;
    uint8_t code=uint8_t(action);
    game().interfaceRpc(88,&code,1);
}
int mp_game::networkAction(unsigned id) {
    if (!mp_playing() || id>=1000) return -1;
    if (id==game().id) return game().action.special;
    if (auto* r=game().findRemote(id)) return r->action.special;
    return -1;
}
void mp_game::networkTuning(const scm::Param* args) {
    if (mp_playing()) game().tuning(args[0].u,args[1].u,args[2].u,args[3].u);
}
void mp_game::networkEdit(bool attached,const scm::Param* args) {
    float values[9]{};
    for (int i=0;i<(attached ? 9 : 6);i++) values[i]=args[(attached ? 4 : 3)+i].f;
    if (attached) game().sendAccessory(args[0].u,args[1].u,args[2].i,args[3].i,values,values+3,values+6);
    else game().sendEdit(args[0].i!=0,args[1].u,args[2].u,values,values+3);
}
int mp_game::playerStat(unsigned id,bool ping) {
    auto& g=game();
    if (!mp_playing() || !*g.nickname(id)) return 0;
    g.requestScores();
    const auto& s=g.scores[id];
    return ping ? int(s.pingMs) : s.points;
}
int mp_pending_ground() { return mp_playing() && game().findZ; }
int mp_map_open() { return onlineMap.open; }
void mp_map_toggle() {
    if (onlineMap.open) { onlineMap.open=false; return; }
    if (!mp_playing() || mp_typing() || mp_modal()) return;
    onlineMap={true,std::clamp(player::g.x,-3000.f,3000.f),std::clamp(player::g.y,-3000.f,3000.f)};
}
int mp_scores_open() { return board.open; }
void mp_scores(int open) {
    if (!open) { board.open=false; return; }
    if (!mp_playing() || mp_modal() || mp_typing()) return;
    board=Scoreboard{};
    board.open=true;
    board.refresh();
}
void mp_close() {
    mp_game::clearObjects();
    onlineMap={}; onlineShop={};
    board.open=false;
    preview::clear();
    if (!visible)
        return;
    directoryPanel.stop();
    endClass(true);
    game().leave();
    restore();
    client().disconnect();
    if (editing)
        config = original;
    save();
    browser={};
    chatUI={};
    mp_chat_cancel();
    visible = editing = boot = pendingJoin = false;
    pc_scm::runtime().returnedFromMenu();
}
// Apply scripted effects after sampling the shot. Never feed these angles
// back into the player camera, weapon aim or network camera reports.
static void cameraSway(float* yaw,float* pitch,float& roll,bool fixed) {
    const bool online=mp_playing();
    if (!online) {
        const auto& fx=pc_scm::rules().presentation;
        if (fx.bumpMs) {
            *yaw+=fx.bumpX*(fx.bumpMs/280.f);
            *pitch+=fx.bumpY*(fx.bumpMs/280.f);
        }
        if (fx.shakeMs)
            scm::cameraShake(fx.pattern,fx.duration-fx.shakeMs,fx.duration,fx.amplitude,*yaw,*pitch,roll);
    }
    if (fixed) return;
    float shake=online ? blastShake*fmaxf(0,1.f-(previousTick-blastTime)/350.f) : 0;
    const int age=pc_weapons::shotAge(),weapon=player::g.weaponType;
    // CWeapon::FireSniper, CamShakeNoPos(0.2). Preserve stronger shakes.
    if (weapon==34 && age>=0 && age<12 && player::g.health>0)
        shake=fmaxf(shake,.2f-age/60.f);
    if (shake>0) {
        *yaw+=.008f*shake*sinf(swayClock*.074f);
        *pitch+=.012f*shake*cosf(swayClock*.061f);
    }
    if (player::g.health>0 && pc_weapons::aiming())
        *pitch-=pc_weapons::recoil(weapon,age,player::isCrouching());
    const unsigned strength=mp_playing() ? game().drunkStrength()
        : pc_scm::rules().presentation.drunk;
    if (!strength) return;
    float t=(mp_playing() ? previousTick : swayClock)*.001f;
    *yaw+=strength*.00029f*sinf(1.65f*t);
    *pitch+=strength*.00016f*sinf(2.4f*t);
}
void mp_camera_sway(float* yaw,float* pitch) {
    float roll=0;
    cameraSway(yaw,pitch,roll,false);
}

bool mp_game::widescreen() {
    return game().live() ? game().world.widescreen : pc_scm::rules().scriptWidescreen; // 02A3
}
bool mp_game::showZones() { return !mp_playing() || game().settings.zones; }
bool mp_game::weaponsAllowed() {
    return !mp_playing() || (game().action.special!=24 && (!game().world.interior || game().settings.interiorWeapons));
}
bool mp_game::showClock() { return !game().live() || game().world.ticking; }
int mp_playing() { return visible && game().phase == Phase::Playing; }
int mp_dead() { return mp_playing() && game().dead(); }
void mp_choose_class() { game().changeClassOnDeath(); }
int mp_spectating() { return mp_playing() && game().spectating; }
int mp_draw_local(const unsigned char* light) {
    if (!mp_playing() || localAvatar.slot<0) return 0;
    // Input and weapon simulation run after mp_tick. Use this frame's
    // direction on the first shot, including a shot fired without aiming.
    auto& s=localAvatar.state;
    if (!*game().action.name && (game().action.special<=1 || (game().action.special==2 && pc_jetpack::canShoot(player::g.weaponType)))) {
        s.weapons.selected=player::g.weaponType;
        s.gunTravel=pc_weapons::travelOffset();
        s.aimPitch=pc_weapons::shotPitch();
        s.shotAge=pc_weapons::shotAge();
        s.barrel=pc_weapons::localBarrel();
        s.aiming=pc_weapons::aiming();
        s.aimBlend=pc_weapons::aimBlend();
        if (s.aiming) s.heading=player::g.heading;
    }
    localAvatar.draw(light);
    return 1;
}
void mp_game::streamError() {
    if (mp_playing()) game().notice("Cannot play stream. Check the connection and audio format.");
}
static bool streamPrompt() {
    const auto& g=game();
    return mp_playing() && g.stream.ask && g.dialog.id<0 && !g.menu() && !g.selecting && !g.editor.mode;
}
int mp_object_editor() {
    const auto& g=game();
    return mp_playing() && g.dialog.id<0 && !g.menu() && !g.selecting ? int(g.editor.mode) : 0;
}
int mp_modal() { return onlineMap.open || onlineShop.open || board.open || streamPrompt() || mp_object_editor() || (visible && game().live() && (game().dialog.id>=0 || game().menu() || game().selecting)); }
int mp_server_menu() { return onlineShop.open || (mp_modal() && game().dialog.id<0 && game().menu()); }
int mp_selecting_labels() {
    return mp_modal() && game().selecting && game().dialog.id<0 && !game().menu() &&
           !board.open && !onlineMap.open && !onlineShop.open;
}
int mp_dialog_input() { return mp_modal() && game().dialog.id>=0 && game().dialog.input(); }
int mp_password() { return mp_dialog_input() && game().dialog.style==3; }
unsigned mp_dialog_revision() { return game().dialogRevision; }
int mp_visible() { return visible && !mp_playing(); }
int mp_connecting() {
    return mp_visible() && (pendingJoin || game().live());
}
static mp::Spawn classActor() {
    const auto& g=game();
    const auto& setup=g.preview;
    auto pos=setup.position ? setup.actor : g.spawn;
    pos.angle=setup.heading ? setup.actor.angle : g.spawn.angle;
    pos.skin=g.spawn.skin;
    return pos;
}
void mp_draw_class(const unsigned char* light) {
    if (showingClass) localAvatar.draw(light);
}
static void lookAt(mp_camera& c,float x,float y,float z) {
    float dx=x-c.x,dy=y-c.y,dz=z-c.z;
    if (dx || dy) c.yaw=atan2f(dx,dy);
    if (dx || dy || dz) c.pitch=-atan2f(dz,hypotf(dx,dy));
}

// CRemotePlayer::ApplySurfingMatrix moves the ped centre without inheriting
// support rotation. Resolve the same pose for the avatar and spectator.
static mp::Spawn footPosition(mp::Session& g,const mp::Remote& r,uint32_t now) {
    auto pos=r.sample(now);
    if (r.car || !r.health || now-r.time>=500) return pos;
    if (r.surf.vehicle) {
        if (auto* v=g.vehicle(r.surf.vehicle)) {
            const int slot=int(v-g.cars);
            const auto& car=pc_car::cars[slot];
            if (carIDs[slot]==v->id && !v->spawned && g.visibleCar(*v) && car.exists && car.health)
                pc_car::deckPoint(car,r.surf.offset,pos.x,pos.y,pos.z);
        }
    } else if (r.surf.object) {
        const int slot=g.scene.findSlot(r.surf.object);
        if (slot>=0 && visited[slot]==2 && !carried[slot])
            mp_game::supportPoint(poses[slot],r.surf.offset,pos.x,pos.y,pos.z);
    }
    return pos;
}

// Sample after car and player interpolation, once per simulation tick.
// Retain the last shot while the target is outside the streaming radius.
static struct SpectatorCamera {
    mp_camera shot{};
    unsigned revision{},rpc{},target{},mode{};
    bool valid{},missing{};
    // A pooled GTA vehicle slot can already belong to another network ID.
    // Never follow its old transform while the new model streams in.
    static bool subject(mp::Session& g,uint32_t now,mp::Spawn& pos,unsigned& car,bool rendered) {
        const auto& w=g.watch;
        car=0;
        if (w.rpc==126) {
            auto* r=g.findRemote(w.target);
            if (!r) return false;
            pos=rendered ? footPosition(g,*r,now) : r->sample(now);
            car=r->car;
        } else if (w.rpc==127) car=w.target;
        else return false;
        if (!car) return true;
        auto* vehicle=g.vehicle(car);
        if (!vehicle || !g.visibleCar(*vehicle)) return false;
        const int slot=vehicle-g.cars;
        pos=vehicle->pos;
        if (rendered && carIDs[slot]==car && pc_car::cars[slot].exists)
            pos=carSpawn(pc_car::cars[slot]);
        pos.z+=.8f;
        return true;
    }
    mp::Spawn focus(mp::Session& g,const pc_world_view& v,uint32_t now) const {
        mp::Spawn pos{};
        unsigned car;
        if (subject(g,now,pos,car,false)) return pos;
        if (valid && g.watch.rpc) return {shot.x,shot.y,shot.z};
        if (g.preview.camera) return g.preview.eye;
        return {v.x,v.y,v.z};
    }
    void update(mp::Session& g,pc_world_view& v,uint32_t now,float dt) {
        const auto& w=g.watch;
        if (!w.rpc) { valid=false; return; }
        mp::Spawn pos{};
        unsigned car;
        if (!subject(g,now,pos,car,true)) { missing=true; return; }
        const float heading=pos.angle*.01745329252f+(w.mode==3 ? 1.5707963f : 0);
        float distance=car ? 7.f : 4.f;
        const bool cut=!valid || revision!=w.revision || rpc!=w.rpc || target!=w.target ||
                       mode!=w.mode || (missing && w.mode!=2);
        rpc=w.rpc; target=w.target; mode=w.mode; missing=false;
        if (cut) shot={v.x,v.y,v.z,v.yaw,v.pitch};
        if (cut || w.mode!=2) {
            float t=cut ? 1.f : 1.f-expf(-14.f*dt);
            shot.x+=(pos.x+distance*sinf(heading)-shot.x)*t;
            shot.y+=(pos.y-distance*cosf(heading)-shot.y)*t;
            shot.z+=(pos.z+(car ? 2.3f : 1.1f)-shot.z)*t;
        }
        lookAt(shot,pos.x,pos.y,pos.z);
        revision=w.revision;
        valid=true;
    }
} spectator;

// Offline SCM and online RPCs both override just the render pass.
static int fixedView(pc_world_view* v,mp_camera* saved,mp_lens* lens) {
    mp_camera shot{v->x,v->y,v->z,v->yaw,v->pitch};
    *saved=shot;
    if (!mp_playing()) {
        scm::CameraView view;
        if (!pc_scm::cameraView(view)) return 0;
        if (lens) {
            lens->roll=view.roll;
            // SCM specifies horizontal degrees on a 4:3 reference screen.
            lens->halfHeight=.75f*tanf(view.fov*.00872664626f);
        }
        shot.x=view.eye[0]; shot.y=view.eye[1]; shot.z=view.eye[2];
        lookAt(shot,view.target[0],view.target[1],view.target[2]);
    } else if (game().spectating && spectator.valid) shot=spectator.shot;
    else if (game().dead() && !game().spectating && !game().preview.camera && !game().preview.look) {
        const auto& p=player::g;
        float t=fminf(1.f,game().deathAge()/3000.f);
        float angle=p.heading+.55f*t;
        shot.x=p.x+3.2f*sinf(angle);
        shot.y=p.y-3.2f*cosf(angle);
        shot.z=p.z+1.6f+4.f*t;
        lookAt(shot,p.x,p.y,p.z+.45f);
    }
    else {
        const auto& setup=game().preview;
        if (!setup.camera && !setup.look) return 0;
        if (setup.camera) {
            shot.x=setup.eye.x; shot.y=setup.eye.y; shot.z=setup.eye.z;
        }
        if (setup.look) lookAt(shot,setup.target.x,setup.target.y,setup.target.z);
    }
    mp_restore_view(v,&shot);
    return 1;
}
int mp_fixed_view(pc_world_view* v,mp_camera* saved) {
    return fixedView(v,saved,nullptr);
}
int mp_render_view(pc_world_view* v,mp_camera* saved,mp_lens* lens) {
    *lens={};
    const int fixed=fixedView(v,saved,lens);
    if (fixed && !lens->halfHeight) lens->halfHeight=MP_FIXED_HALF_HEIGHT;
    lens->yaw=v->yaw;
    lens->pitch=v->pitch;
    cameraSway(&lens->yaw,&lens->pitch,lens->roll,fixed);
    return fixed;
}
static void reportCameraTarget(pc_world_view* view) {
    auto& g=game();
    if (!g.visibility.targeting) return;
    mp_camera saved;
    bool fixed=mp_fixed_view(view,&saved);
    const float eye[]={view->x,view->y,view->z};
    float yaw=view->yaw,pitch=view->pitch;
    if (fixed) mp_restore_view(view,&saved);
    constexpr float range=100.f;
    float depth=range;
    int hit=pc_weapons::cameraTrace(eye,yaw,pitch,depth,g.riding ? pc_car::selected+1 : 0);
    unsigned kind=4,number=65535;
    if (hit<0) { kind=1; number=carIDs[-hit-1]; }
    else if (hit>0 && hit<=int(mp::Session::MaxRemote)) { kind=2; number=avatars[hit-1].id; }
    else if (hit>0) { kind=3; number=g.actors[hit-1-mp::Session::MaxRemote].id; }

    // The world ray returns a model index. Resolve the actual network instance
    // against its current pose, including objects carried by moving parents.
    const float dir[]={sinf(yaw)*cosf(pitch),cosf(yaw)*cosf(pitch),-sinf(pitch)};
    for (int i=0;i<mp::Scene::Capacity;i++) {
        const auto& o=g.scene.objects[i];
        if (visited[i]!=2 || unsigned(o.id)>=65535 || o.id==g.preview.object) continue;
        int index=sceneCollision(o);
        if (index<0) continue;
        auto* model=col::residentModel(index);
        if (!model) continue;
        float d=objectDepth(model,poses[i],eye,dir,range);
        if (d<range && d<=depth+(kind==4 ? .02f : 0.f)) {
            depth=d; kind=0; number=o.id;
        }
    }
    g.cameraTarget(kind,number);
}
int mp_connect_view(pc_world_view* v,mp_camera* saved) {
    if (!mp_connecting()) return 0;
    *saved={v->x,v->y,v->z,v->yaw,v->pitch};
    const auto& setup=game().preview;
    if (!showingClass && setup.camera) {
        v->x=setup.eye.x; v->y=setup.eye.y; v->z=setup.eye.z;
        if (setup.look) {
            const float dx=setup.target.x-v->x,dy=setup.target.y-v->y;
            v->yaw=atan2f(dx,dy);
            v->pitch=-atan2f(setup.target.z-v->z,hypotf(dx,dy));
        }
        return 1;
    }
    if (showingClass) {
        const auto& actor=localAvatar.state;
        mp::Spawn p{actor.x,actor.y,actor.z+.9f};
        float a=actor.heading;
        mp::Spawn eye=setup.camera ? setup.eye :
            mp::Spawn{p.x-2.5f*sinf(a),p.y+2.5f*cosf(a),p.z+.3f};
        mp::Spawn target=setup.look ? setup.target : mp::Spawn{p.x,p.y,p.z-.18f};
        float dx=target.x-eye.x,dy=target.y-eye.y,dz=target.z-eye.z;
        v->x=eye.x; v->y=eye.y; v->z=eye.z;
        v->yaw=atan2f(dx,dy);
        v->pitch=-atan2f(dz,hypotf(dx,dy));
        return 1;
    }
    // Look west along Grove Street. Only the renderer sees this camera.
    v->x=2522; v->y=-1664; v->z=40;
    v->yaw=-1.57f; v->pitch=.4f;
    return 1;
}
void mp_restore_view(pc_world_view* v,const mp_camera* saved) {
    v->x=saved->x; v->y=saved->y; v->z=saved->z;
    v->yaw=saved->yaw; v->pitch=saved->pitch;
}
// RPC 13 uses the same vertical trace as 02CE. Allow the destination
// sector and its collision records to arrive before accepting a floor.
static bool prepareCollision(const mp::Spawn& focus,int hour,bool destination,float vx=0,float vy=0) {
    if (!game().downloads.total) return false;
    const auto update=mp_game::streamCollision(online,objectCount,focus.x,focus.y,focus.z,hour,vx,vy,destination);
    if (update.changed) {
        game().scene.dirty=true;
        rebuildScene();
    }
    return update.pending;
}

static bool resolveGround(mp::Spawn& p,uint32_t elapsed) {
    // Gather the entire column, including floating maps above the requested Z.
    constexpr float ceiling=mp::WorldTop-1.f;
    col::update(p.x,p.y,ceiling);
    if (col::pendingAt(p.x,p.y) && elapsed<2000) return false;
    float z;
    if ((pc_scm::groundZ(p.x,p.y,p.z,z) || pc_scm::groundZ(p.x,p.y,ceiling,z)) &&
        mp::inWorld(p.x,p.y,z+1.5f)) p.z=z+1.5f;
    return true;
}
// Compare local SCM changes against the last applied snapshot before servicing
// incoming RPCs. Server updates are applied in syncCars and never echoed.
static void reportTuning() {
    auto& g=game();
    const int i=pc_car::selected;
    if (!g.riding || g.seat || i<0 || i>=pc_car::Capacity || carIDs[i]!=g.riding) return;
    const auto& c=pc_car::current();
    auto& v=g.cars[i];
    if (!c.occupied || v.id!=g.riding || v.spawned || v.tuningDirty) return;
    if (c.paintjob!=v.paintjob) g.tuning(v.id,1,c.paintjob<0 ? 3 : c.paintjob);
    if (c.primaryColor!=v.primary || c.secondaryColor!=v.secondary)
        g.tuning(v.id,3,c.primaryColor,c.secondaryColor);
    for (int slot=0;slot<17;slot++) {
        unsigned part=c.mods.fitted[slot];
        if (part && part!=v.upgrades[slot]) g.tuning(v.id,2,999+part);
    }
}
static int padValues[20];
int pc_script_panel(void) {
    return !mp_playing() && !mp_connecting() && (checkpoints::active() || pc_scm::runtime().activePanel());
}

int pc_pad_value(int pad,int button) {
    return pad==0 && unsigned(button)<20 ? padValues[button] : 0;
}

void pc_sample_pad(unsigned held,unsigned extra,float x,float y,float rx,float ry) {
    auto axis=[](float v) { return int16_t(lroundf(128*fminf(1,fmaxf(-1,v)))); };
    padValues[0]=axis(x); padValues[1]=axis(y);
    padValues[2]=axis(rx); padValues[3]=axis(ry);
    const unsigned map[]={SA_INPUT_WALK,0,SA_INPUT_AIM,0,SA_INPUT_UP,SA_INPUT_DOWN,
        SA_INPUT_LEFT,SA_INPUT_RIGHT,SA_INPUT_PAUSE,SA_INPUT_SCREEN,SA_INPUT_JUMP,
        SA_INPUT_INTERACT,SA_INPUT_PRIMARY,SA_INPUT_SECONDARY,SA_INPUT_DUCK,SA_INPUT_HORN};
    for (unsigned i=0;i<16;i++) padValues[i+4]=(held&map[i]) ? 255 : 0;
    if (extra&PAD_LOOK_LEFT) padValues[5]=255;
    if (extra&PAD_LOOK_RIGHT) padValues[7]=255;
    if (!mp_playing() || mp_modal() || mp_typing() || (!mp_game::controllable() && !game().spectating)) return;
    auto& g=game();
    unsigned keys=extra&0x7fff;
    if (held&SA_INPUT_INTERACT) keys|=PAD_ENTER;
    if (held&SA_INPUT_NOSE_DOWN) keys|=PAD_UP;
    if (held&SA_INPUT_NOSE_UP) keys|=PAD_DOWN;
    if (g.riding) {
        if (held&SA_INPUT_HORN) keys|=PAD_CROUCH;
        if (held&SA_INPUT_UP) keys|=PAD_SPRINT;
        if (held&SA_INPUT_DOWN) keys|=PAD_JUMP;
        if (held&SA_INPUT_JUMP) keys|=PAD_AIM;
        if ((held&SA_INPUT_PRIMARY) && (g.seat || (held&SA_INPUT_AIM))) keys|=PAD_FIRE;
    } else {
        if (held&SA_INPUT_PRIMARY) keys|=PAD_FIRE;
        if (held&SA_INPUT_SECONDARY) keys|=PAD_SPRINT;
        if (held&SA_INPUT_DUCK) keys|=PAD_CROUCH;
        if (held&SA_INPUT_JUMP) keys|=PAD_JUMP;
        if (held&SA_INPUT_AIM) keys|=PAD_AIM;
        if (held&SA_INPUT_WALK) keys|=PAD_WALK;
    }
    const unsigned selector=extra&PAD_YES ? 1 : extra&PAD_NO ? 2 : extra&PAD_BACK ? 3 : 0;
    g.sampleKeys({axis(x),axis(y),uint16_t(keys),uint8_t(selector)});
}

static void resetHitHistory() {
    localHitHistory.clear();
    for (auto& history:vehicleHistory) history.clear();
    for (auto& pose:coverPoses) pose={};
    for (auto& track:propTracks) track.count=0;
}

void mp_tick(uint32_t now, pc_world_view *view) {
    swayClock=now;
    if (!visible)
        return;
    // Start the handshake only after the loading jobs have completed.
    if (pendingJoin) {
        pendingJoin=boot=false;
        game().join(joined,now,browser.password);
    }
    if (!game().live()) updateBrowser(now);
    if (activeView && mp_playing()) {
        game().gear=*pc_weapons::inventory(1);
        reportTuning();
    }
    unsigned revision=game().dialogRevision;
    unsigned gameRevision=game().gameRevision;
    unsigned manifest=game().downloads.revision;
    const auto dlWorld=game().downloads.world;
    // Snapshot before dispatch so a pause followed by RPC 94 keeps the
    // minute reached on this frame, including a possible midnight rollover.
    if (view && game().world.ticking && !game().world.timeChanged) {
        game().world.hour=view->clock.hour;
        game().world.minute=view->clock.minute;
    }
    game().service(now,browser.password);
    if (manifest!=game().downloads.revision || dlWorld!=game().downloads.world) {
        game().scene.dirty=true;
        mp_game::clearObjects();
        pc_ped::clearSkins();
    }
    if (gameRevision!=game().gameRevision) {
        endClass(true);
        preview::clear();
        board.open=false;
        onlineMap={}; onlineShop={};
        pc_audio::stopScriptSounds();
        onlineEnvironment.restore();
        stunt={};
        blastShake=0;
        restore();
    }
    if (game().live()) for (unsigned i=0;i<game().soundCount;i++) {
        const auto& cue=game().sounds[i];
        pc_audio::networkSound(cue.event,cue.x,cue.y,cue.z);
    }
    game().soundCount=0;
    if (game().live()) for (unsigned i=0;i<game().reportCount;i++) {
        const auto& r=game().reports[i];
        pc_audio::crimeReport(r.crime,r.model,r.colour,r.x,r.y,r.z);
    }
    game().reportCount=0;
    auto& stream=game().stream;
    if (mp_playing() && !stream.changed && !stream.ask && *stream.url) {
        if (auto origin=pc_stream::pendingOrigin()) {
            strcpy(stream.origin,origin);
            stream.ask=true;
        }
    }
    if (mp_playing() && stream.changed) {
        stream.changed=false;
        if (stream.ask || !pc_stream::approve(stream.url,stream.origin))
            pc_audio::station(stream.ask ? nullptr : stream.url,stream.spatial,stream.x,stream.y,stream.z,stream.range);
    }
    if (game().live()) {
        if (offlineArea<0) offlineArea=world::area();
        world::setArea(game().world.interior);
    }
    if (!mp_playing() || game().dialog.id>=0 || game().menu() || game().selecting || game().editor.mode || streamPrompt()) {
        onlineMap.open=onlineShop.open=false;
    }
    if (board.open) {
        if (!mp_playing() || game().dialog.id>=0 || game().menu() || game().selecting || game().editor.mode || streamPrompt()) board.open=false;
        else board.refresh();
    }
    if (!browser.recorded && mp_playing()) {
        browser.record(config);
        browser.recorded=true;
        save();
    }
    if (view && game().live()) preview::update(view->world,game());
    if (revision!=game().dialogRevision || (!mp_playing() && !mp_modal()) || (typing && mp_modal()))
        mp_chat_cancel();
    auto &g = game();
    if (g.live() && g.timerSynced) {
        auto& vm=pc_scm::runtime();
        vm.setGameTimerOffset(g.serverTime(now)-vm.scriptTime());
    }
    if (view && g.live() && g.world.hour>=0) onlineEnvironment.apply(view,g.world);
    const bool selecting=!g.spectating && (g.phase==Phase::Selecting || g.phase==Phase::Spawning);
    if (!selecting && (g.spectating || g.phase!=Phase::LoadingClass)) endClass(!g.live());
    if (!mp_playing()) {
        restore();
        if (selecting) {
            if (g.preview.object>=0 || g.downloads.total || (g.preview.findZ && g.scene.dirty)) rebuildScene();
            if (g.downloads.total)
                mp_game::streamObjects(online,objectCount,view->x,view->y,view->z,view->clock.hour);
            const bool waiting=prepareCollision(g.preview.actor,view->clock.hour,g.preview.findZ);
            if (g.preview.findZ && (!waiting || now-g.findStarted>=2000) && resolveGround(g.preview.actor,now-g.findStarted))
                g.preview.findZ=false;
            auto pos=classActor();
            pc_ped::requestSkins(view->world,&pos.skin,1);
            mp::Action idle{};
            localAvatar.update(idle,g.id,pos,0,100,now);
            showingClass=true;
        }
        return;
    }
    if (!activeView) {
        spectator={};
        activeView = view;
        offline = player::g;
        pc_weapons::network(true);
        g.physicalFlags=physicalFlags;
        g.shotBlocked=[](const float* from,const float* to) {
            col::Hit hit;
            return col::castSegment(from,to,hit,true,false) && hit.t<1.f;
        };
        g.targetFrame=[](unsigned number,bool vehicle,mp::Spawn& out) {
            if (!vehicle && number!=game().id) {
                auto* r=game().findRemote(number);
                if (r && !r->car) {
                    // traceBody uses the displayed pose, including surf offsets.
                    const auto& avatar=avatars[r-game().peers];
                    if (avatar.slot<0 || avatar.id!=int(number)) return false;
                    const auto& s=avatar.state;
                    out={s.x,s.y,s.z+.9f,s.heading*57.29578f};
                    return true;
                }
            }
            return targetFrame(number,vehicle,out);
        };
        g.shotEffect=[](int weapon,const float* from,const float* to,unsigned kind) {
            pc_heavy::shot(weapon,from,to,kind);
        };
        g.vehicleImpact=[](mp::Vehicle& v,const float* origin,const float* hit) {
            int slot=int(&v-game().cars);
            auto& c=pc_car::cars[slot];
            if (!c.exists || carIDs[slot]!=v.id || v.spawned || unsigned(pc_car::modelFor(c.type).ide.id)!=v.model ||
                !pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Bullet,false)) return;
            float local[]={hit[0]-c.x,hit[1]-c.y,hit[2]-c.z},depth=0;
            mp::HitFrame({c.x,c.y,c.z,c.heading*57.29578f,0,c.pitch,c.roll}).local(local);
            if (!pc_car::traceTyre(c,local,nullptr,depth)) pc_car::bulletMark(c,origin,hit);
        };
        g.traceVehicle=[](const float* from,const float* direction,unsigned source,unsigned occupantCar,
                          float& range,float* local) -> mp::Vehicle* {
            mp::Vehicle* hit=nullptr;
            for (int i=0;i<pc_car::Capacity;++i) {
                auto& v=game().cars[i];
                const auto& c=pc_car::cars[i];
                if (!c.exists || c.noCollision || v.id==source || carIDs[i]!=v.id ||
                    v.spawned || v.correction || !game().visibleCar(v)) continue;
                unsigned piece=0;
                if (!pc_weapons::traceVehicle(c,from,direction,!hit && v.id==occupantCar,range,piece)) continue;
                hit=&v;
                local[0]=from[0]+direction[0]*range-c.x;
                local[1]=from[1]+direction[1]*range-c.y;
                local[2]=from[2]+direction[2]*range-c.z;
                mp::HitFrame(carSpawn(c)).local(local);
            }
            return hit;
        };
        g.tyreHit=[](mp::Vehicle& v,const float* local,bool shooter) {
            int slot=int(&v-game().cars);
            auto& c=pc_car::cars[slot];
            if (!c.exists || carIDs[slot]!=v.id || v.spawned) return false;
            float depth=0;
            unsigned mask=pc_car::traceTyre(c,local,nullptr,depth);
            if (!mask) return false;
            if (!(c.rules&scm::EntityRules::ProtectTyres) &&
                pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Bullet,shooter)) {
                if (vehicle_action::puncture(c.burst,mask)) pc_audio::event(c,aeveh::EV_TYRE_BURST);
                // Only the driver can send RPC 106. Preserve local flat
                // tyres on an empty car until the server replaces damage.
                if (v.damageDirty) v.damage.tyres|=damageState(c,v).tyres;
            }
            return true;
        };
        resetHitHistory();
        g.spaceChanged=[] {
            platformSupport={};
            resetHitHistory();
            for (auto& b:grenades) b={};
            for (auto& f:followers) f={};
            pc_heavy::clear();
            pc_car::clearSurf(0);
            solidCount=0;
            col::invalidateObjects();
        };
        g.dynamicCover=dynamicCover;
        g.pastVehicle=[](unsigned id,const float* point,float* offset,unsigned mode,uint32_t now,mp::ImpactTime& time) {
            const auto* v=game().vehicle(id);
            if (!v || !game().visibleCar(*v) || v->spawned || v->correction || carIDs[v-game().cars]!=id) return false;
            return vehicleHistory[v-game().cars].local(point,offset,now,mode,&time);
        };
        g.pastPart=[](const float* point,const float* offset,unsigned mode,uint32_t now,mp::ImpactTime& time) {
            localHitHistory.context(game().riding,game().seat);
            if (game().riding) {
                const auto* v=game().vehicle(game().riding);
                if (!v || v->spawned || v->correction) return 0u;
            }
            return localHitHistory.part(point,offset,mode,now,&time);
        };
        g.posePart=[](int id,const float* local)->unsigned {
            if (id==int(game().id)) return localAvatar.hits.part(local,previousTick);
            if (auto* a=actorAvatar(id)) return a->hits.part(local,previousTick);
            for (auto& a:avatars) if (a.slot>=0 && a.id==id) return a.hits.part(local,previousTick);
            return 0;
        };
        g.applyHit=pc_scm::applyHit;
        g.recordHit=[](int attacker,int weapon) {
            if (weapon>0 && weapon!=4) pc_fight::interruptKnife();
            auto& log=pc_scm::runtime().damage;
            log.record(scm::Parent::Char,1,scm::Parent::Char, unsigned(attacker)<1000 ? 1001+attacker : 0);
            log.setCause(scm::Parent::Char,1,weapon);
        };
        g.playerQuit=[](unsigned id) {
            pc_scm::runtime().damage.remove(scm::Parent::Char,1001+id);
        };
        vehicles = view->draw_vehicle;
        pc_scm::onlineLinks(true);
        looseTime=0;
        savedIndex=pc_car::selected;
        memcpy(savedCars,pc_car::cars,sizeof savedCars);
        for (auto& c:pc_car::cars) c={};
        pc_car::selected=0;
        memset(carIDs,0,sizeof carIDs);
        for (auto& b:grenades) b={};
        driverAudioInput=0;
        usedProp=false;
        lastDrift=previousTick=now;
        pedestrians = view->draw_peds;
        view->draw_vehicle = nullptr;
        view->draw_peds = drawPeers;
        player::g = {};
        player::g.maxHealth = player::g.maxArmour = 100;
        player::g.maxBreath=player::g.breath=100;
        g.moved = true;
    }

    if (g.shopChanged && (!*g.shopName || onlineShop.open || !mp_modal())) {
        onlineShop.load(g.shopName);
        g.shopChanged=false;
    }
    localHitHistory.context(g.riding,g.seat);
    if (g.dead() || g.spectating || g.moved || g.respawned) {
        localHitHistory.clear();
        g.contact={};
    }
    if (g.dead() || g.spectating || g.riding) onlineShop.open=false;
    if ((g.riding || g.dead() || g.spectating) &&
        (g.action.special==2 || g.action.special==11 || g.action.special==68 ||
         (g.action.special>=5 && g.action.special<=8))) g.action={};
    if (!g.spectating) spectator={};
    if (g.respawned) {
        if (g.lastAttacker<0) pc_scm::runtime().damage.remove(scm::Parent::Char,1);
        pc_heavy::clear(1);
        localAvatar.clear();
        driverAudioInput=0;
        auto& car=pc_car::current();
        if (car.stage!=pc_car::Stage::Free) car.entryDoor()=0;
        car.occupied=false;
        car.stage=pc_car::Stage::Free;
        player::g={};
        player::g.maxHealth=player::g.maxArmour=100;
        player::g.breath=player::g.maxBreath=100;
        view->yaw=-g.spawn.angle*.01745329252f;
        view->pitch=.18f;
    }
    if (g.gearChanged) {
        pc_scm::applyGear(g.gear,g.respawned || g.resetGear);
        g.gearChanged=g.resetGear=false;
    }
    const bool destination=!g.moved && (g.respawned || g.serverPlacement);
    if (g.moved || g.turned) {
        const auto &p = g.spawn;
        if (g.moved) {
            platformSupport={};
            auto& car=pc_car::current();
            if (car.stage!=pc_car::Stage::Free) {
                car.entryDoor()=0;
                car.stage=pc_car::Stage::Free;
            }
            if (!g.riding) car.occupied=false;
            g.boarding=g.boardSeat=0;
            // Bring the destination floor into the solid grid before probing Z.
            if (g.findZ || g.downloads.total) {
                g.prioritize(g.spawn);
                if (g.scene.dirty) rebuildScene();
            }
            const bool waiting=prepareCollision(g.spawn,view->clock.hour,true);
            if (g.findZ && ((waiting && now-g.findStarted<2000) || !resolveGround(g.spawn,now-g.findStarted))) {
                pc_scm::placePlayer(p.x,p.y,p.z,p.angle,g.health);
                previousTick=now;
                return;
            }
            g.findZ=false;
            pc_scm::placePlayer(p.x, p.y, p.z, p.angle, g.health);
        }
        else {
            player::g.heading = p.angle * .01745329252f;
            view->yaw = -player::g.heading;
        }
        g.moved = g.turned = false;
    }
    float dt=fminf(.1f,(now-previousTick)*.001f);
    previousTick=now;
    g.checkpoints[1].animate(now,{player::g.x,player::g.y,player::g.z});
    mp::Surf pinned{};
    int base=pc_scm::mountedCar();
    if (!base) base=pc_car::surfCar();
    if (base>0 && base<=pc_car::Capacity) pinned.vehicle=carIDs[base-1];
    pinned.object=mp_game::surfObject();
    const auto streamFocus=g.spectating ? spectator.focus(g,*view,now) :
        mp::Spawn{player::g.x,player::g.y,player::g.z};
    g.prioritize(streamFocus,pinned);
    if (g.serverPlacement) platformSupport={};
    syncCars(dt,streamFocus,pinned.vehicle);
    g.serverPlacement=false;
    if (g.exitRequested && pc_car::current().occupied && carIDs[pc_car::selected]==g.riding) {
        g.exitRequested=false;
        pc_car::scriptLeave(true);
    }
    for (int i=0;i<pc_car::Capacity;++i) {
        const auto& c=pc_car::cars[i];
        if (carIDs[i] && c.exists) vehicleHistory[i].record(carSpawn(c),now);
    }
    // RPC 26 alone is only an approach. Require fresh on-foot pullout
    // sync at the driver's door before the owner relinquishes the seat.
    if (g.riding && !g.seat && !g.dead() && !g.spectating) {
        for (auto& r:g.peers) {
            if (!r.door.taking || r.door.vehicle!=g.riding || now-r.door.start>6000 ||
                r.car || !r.synced || r.health<=0 || now-r.time>400 || r.animation!=1047) continue;
            if (pc_car::dragDriver(r.to.x,r.to.y,r.to.z)) {
                // CRemotePlayer::ChangeState, after the local seat is released.
                g.banners[5]={now,1000,"~r~Car Jacked~w~!"};
                break;
            }
            r.door={}; // Resistance or an obstructed exit ends this attempt.
        }
    }
    if (!g.riding || g.seat || !g.world.stunts || g.respawned || g.dead() || g.spectating) stunt={};
    if (!g.dead() && !g.spectating) {
        if (!g.riding && g.launch.pending) {
            pc_walk_launch(g.launch.x,g.launch.y,g.launch.z);
            g.launch={};
        } else if (g.riding) g.launch={};
        // The server can put CJ into a vehicle and set its velocity in
        // one batch. Wait for the matching local chassis to be available.
        auto expire=[&](mp::Session::Velocity& velocity) {
            if (velocity.pending && (velocity.vehicle!=g.riding || g.seat || now-velocity.received>2000))
                velocity={};
        };
        expire(g.linear);
        expire(g.angular);
        if (g.riding && !g.seat && pc_car::selected>=0 && carIDs[pc_car::selected]==g.riding && pc_car::current().occupied) {
            auto& c=pc_car::current();
            float co=cosf(c.heading),si=sinf(c.heading);
            const auto& v=g.linear;
            if (v.pending) {
                c.speed=v.y*co-v.x*si; c.lateral=v.x*co+v.y*si; c.vertical=v.z;
                auto& rail=railPoses[pc_car::selected];
                if (rail.track>=0) rail.speed=(c.speed*cosf(c.pitch)+c.vertical*sinf(c.pitch))/50;
                g.linear={};
            }
            const auto& w=g.angular;
            if (w.pending) {
                pc_car::setWorldTurn(c,w.x,w.y,w.z,false);
                g.angular={};
            }
        }
    } else g.launch=g.linear=g.angular={};
    g.respawned=false;
    if (g.scene.dirty || followsEntity) rebuildScene();
    if (g.downloads.total) {
        const auto& vehicleAtFocus=pc_car::current();
        const bool driving=g.riding && !g.spectating && vehicleAtFocus.occupied;
        const auto focus=driving ? mp::Spawn{vehicleAtFocus.x,vehicleAtFocus.y,vehicleAtFocus.z} : streamFocus;
        prepareCollision(focus,view->clock.hour,destination,
                         driving ? pc_car::vx(vehicleAtFocus) : 0,driving ? pc_car::vy(vehicleAtFocus) : 0);
        int count;
        auto* places=mp_placements(&count);
        if (mp_game::streamObjects(places,count,streamFocus.x,streamFocus.y,streamFocus.z,view->clock.hour)) {
            g.scene.dirty=true;
            rebuildScene();
        }
    }
    if (!g.dead()) {
        pc_car::followDeck();
        mp_game::followObject();
    } else platformSupport={};
    player::g.money=int32_t(g.money);
    // Share the 01C0/010F readout without touching offline CWanted or dispatch.
    player::g.wantedLevel=g.world.wanted;
    if (g.action.holding() && (g.riding || g.health<=0)) g.action={};
    if (g.riding && !g.seat && g.drunk>2000 && now-lastDrift>=200 && pc_car::selected>=0) {
        lastDrift=now;
        auto& car=pc_car::cars[pc_car::selected];
        unsigned roll=(now*2654435761u)>>26;
        if (car.occupied && fabsf(car.speed)>2.5f && roll>=20)
            car.yawRate+=(roll<=30 ? -1.f : 1.f)*(g.drunk>=5000 ? .75f : .6f);
    }
    if (!g.settings.lagComp && !g.dead() && !g.spectating) {
        const auto& p=player::g;
        mp::Spawn centre{p.x,p.y,p.z+.9f,p.heading*57.29578f};
        const bool visible=!g.riding || targetFrame(g.id,false,centre);
        const auto& body=localAvatar.hits;
        const bool posed=body.mask==0x1ffff && now-body.stamp<=150 &&
            localAvatar.seatedHits==bool(g.riding) && localAvatar.duckHits==player::isCrouching();
        mp::HitPose fallback{};
        if (visible && !posed) {
            const float lift=g.riding ? -.2f : player::isCrouching() ? -.45f : 0.f;
            fallback.set(1,0,0,lift);
            fallback.set(2,0,0,lift+.18f);
            fallback.set(3,0,0,lift+.48f);
            fallback.set(5,0,0,lift+.76f);
        }
        for (auto& r:g.peers) if (r.id>=0 && r.attacking) {
            unsigned interval=0;
            const int range=pc_weapons::remoteRange(r.weapon,interval);
            if (range) g.replayShot(r,centre,visible && posed ? body : fallback,range,interval);
        }
        // Replay runs after syncCars. Consume damage before drive publishes local HP.
        if (g.riding && !g.seat) {
            if (auto* v=g.vehicle(g.riding)) applyVehicleShot(*v);
        }
    }
    for (auto& r:g.peers) if (r.id>=0 && r.contact) {
        if (r.contactWeapon==16 || pc_heavy::handles(r.contactWeapon)) {
            // Aim and foot sync travel independently. Prefer the release
            // sample over the moving player's next interpolated position.
            uint32_t wait=now-r.strikeTime;
            if (wait<100 && (!r.hasAim || now-r.aimTime>100)) continue;
            if (wait<50 && now-r.aimTime>wait) continue;
            const float* a=r.aimOrigin;
            const bool grenade=r.contactWeapon==16;
            const float height=grenade ? .35f : r.releaseCrouched ? -.13f : .25f;
            if (r.hasAim && now-r.aimTime<=150 && hypotf(a[0]-r.release.x,a[1]-r.release.y)<.75f &&
                fabsf(a[2]-r.release.z-height)<.45f)
                r.release={a[0],a[1],a[2]-(grenade ? .35f : 0.f)};
            else if (!grenade) r.release.z+=height;
        }
        r.contact=false;
        if (r.knifeContact) {
            if (r.health>0 && !r.car && knifeBehind(r.id,r.release.x,r.release.y,r.release.z,
                r.releaseAngle)==int(g.id)) g.impact(r.id,g.id,4,100.f,3,true);
            continue;
        }
        if (r.health>0) combatAction(r.id,r.contactWeapon,r.release.x,r.release.y,r.release.z,
                                    r.releaseAngle,r.releasePitch,r.strikeTime,r.contactAnimation);
    }
    for (unsigned i=0;i<g.blastCount;i++) {
        const auto& e=g.blasts[i];
        auto& p=player::g;
        float x=e.x-p.x,y=e.y-p.y,z=e.z-p.z;
        auto strength=1.5f*(1-(x*x+y*y+z*z)/1600.f);
        if (strength>0) { blastTime=now; blastShake=strength; }
        pc_heavy::blast(e.x,e.y,e.z,true,e.type,e.radius,true);
    }
    g.blastCount=0;
    stepGrenades(now);
    if (!mp_playing()) { restore(); return; }
    player::g.health = g.health;
    if (g.dead() && !g.spectating) {
        auto& p=player::g;
        // Vehicle and first-person cameras may have hidden the local actor.
        view->draw_actor=pc_actor_draw;
        const int deathMotion=g.knifeDeath ? PC_KNIFE_DOWN : PC_DOWN;
        if (pc_actor_motion()!=deathMotion) pc_walk_resume(p.x,p.y,p.z);
        p.speed=0;
        p.fired=false;
        col::Hit ground;
        const bool floorFound=col::groundAt(p.x,p.y,p.z+.65f,p.z-3.f,ground) && ground.nz>.5f;
        if (floorFound) {
            const float age=g.deathAge()*.001f;
            p.z=fmaxf(ground.z,p.z-9.81f*age*dt);
        }
        pc_actor_tick(deathMotion,dt);
        if (pc_actor_motion()==deathMotion && pc_actor_phase()>=1.f &&
            floorFound && p.z-ground.z<.1f)
            g.deathSettled();
    }
    if (player::g.armour!=g.armour) pc_scm::setPlayerArmour(g.armour);
    const auto &local = player::g;
    openedBlock=false;
    unsigned requested[mp::Session::MaxRemote+mp::Session::MaxActors+1]={g.spawn.skin},count=1;
    float distances[mp::Session::MaxRemote+mp::Session::MaxActors+1]{};
    auto request=[&](const mp::Spawn& pos,bool watched) {
        float dx=pos.x-streamFocus.x,dy=pos.y-streamFocus.y,d=watched ? -1.f : dx*dx+dy*dy;
        unsigned j=count++;
        while (j>1 && distances[j-1]>d) {
            distances[j]=distances[j-1]; requested[j]=requested[j-1]; --j;
        }
        distances[j]=d; requested[j]=pos.skin;
    };
    for (auto& r:g.peers) if (r.id>=0)
        request(r.to,g.watch.rpc==126 && g.watch.target==unsigned(r.id));
    for (auto& a:g.actors) if (a.id>=0) request(a.pos,false);
    pc_ped::requestSkins(view->world,requested,count,count>1 && distances[1]<0 ? 2 : 1);
    for (int i=0;i<mp::Session::MaxActors;i++) {
        auto& a=g.actors[i];
        auto& v=actors[i];
        if (a.id<0 || a.revision!=actorRevisions[i]) {
            if (v.slot>=0) { pc_heavy::clear(v.id); v.clear(); }
            actorRevisions[i]=a.revision;
            if (a.id<0) continue;
        }
        v.update(a.action,mp::Session::ActorBase+a.id,a.pos,0,int(ceilf(fminf(a.health,2147483520.f))),now);
        v.state.area=world::area();
        // CActor::CActor disables critical kills (0446) independently of 02AB.
        v.state.rules=scm::EntityRules::NoCritical;
        if (a.invulnerable) v.state.rules|=scm::EntityRules::Proofs|scm::EntityRules::Invulnerable;
    }
    for (unsigned i=0;i<mp::Session::MaxRemote;i++) {
        auto& r=g.peers[i];
        // WorldPlayerAdd can replace an NPC with the same ID and skin
        // between ticks. Discard the old animation, aim and hit samples.
        if (avatars[i].id>=0 && (avatars[i].id!=r.id || avatars[i].streamRevision!=r.streamRevision)) {
            pc_heavy::clear(1001+avatars[i].id);
            avatars[i].clear();
            avatars[i].id=-1;
        }
        if (r.id<0) { avatars[i].clear(); continue; }
        if (auto* seat=g.vehicle(r.car); seat && !g.visibleCar(*seat)) {
            avatars[i].clear();
            continue;
        }
        auto& avatar=avatars[i];
        avatar.streamRevision=r.streamRevision;
        const auto& old=avatar.state;
        const bool same=avatar.slot>=0 && avatar.id==r.id && old.weapons.selected==r.weapon;
        const float previous=same ? old.aimBlend : 0;
        const auto spin=same ? old.barrel : pc_ped::State::Barrel{};
        const float elapsed=same ? (now-avatar.aimTime)*.001f : 0.f;
        avatar.aimTime=now;
        auto position=footPosition(g,r,now);
        if (r.car) targetFrame(r.id,false,position);
        avatars[i].update(r.action,r.id,position,now-r.time>300 ? 0.f : r.speed,r.health,now,r.car!=0,
            !pc_heavy::handles(r.weapon) && r.strikeTime && now-r.strikeTime<370,
            now-r.time<1000 ? peerAnimation(r) : 0,r.animationFlags);
        avatars[i].vehicleTask(r,now);
        auto& s=avatars[i].state;
        if (!*r.action.name && !r.car && r.animation>=1160 && r.animation<=1163) s.gunTravel=r.gunTravel;
        if (!r.car && r.health) {
            s.footPitch=position.pitch;
            s.footRoll=position.roll;
        }
        s.armour=r.armour;
        s.weapons.selected=r.weapon;
        const unsigned tier=pc_weapons::skillTier(r.weapon,g.weaponSkill(r.id,r.weapon));
        s.gunSkill=tier+1;
        // Like local fireDuration, latch the firing loop once per shot.
        // A stance change must not restart a completed shot or cut it short.
        if (r.fired || !same) {
            const unsigned ticks=r.car ? 27 : pc_weapons::shotTicks(r.weapon,tier,s.duck);
            avatar.shotWindowMs=(ticks*1000+59)/60;
        }
        const bool recentShot=r.visibleShot(now,avatar.shotWindowMs);
        s.fired=r.fired && recentShot;
        if (r.car) { s.car=mp_game::carOf(1001+r.id); s.seat=r.seat; s.driveRight=(r.seat&1)!=0; }
        if (recentShot) s.shotAge=int((now-r.shotTime)*60/1000);
        const bool recentAim=(r.hasAim || r.shotSeen) && now-r.aimTime<500;
        if (recentAim) s.aimPitch=r.pitch;
        if (recentAim && r.weaponState==3 && now-r.reloadStart<3000 && r.health>0 && (!r.car || (r.aiming && !r.cuffed))) {
            s.reloadAge=int((now-r.reloadStart)*60/1000);
            s.aimBlend=1;
        }
        s.aiming=(r.action.special==2 || !avatars[i].clip || (locomotion(r.animation) && !*r.action.name && (!r.action.special || r.action.special==1))) && (r.aiming || s.shotAge>=0);
        if (r.cuffed || r.animation==1069 || r.animation==1070) s.aiming=false;
        if (r.weapon==38) {
            s.barrel=spin;
            pc_weapons::spinBarrel(s.barrel,s.aiming,elapsed);
        }
        if (s.reloadAge<0 && r.health>0 && pc_weapons::magazine(r.weapon) &&
            (s.aiming || (!avatar.clip && !s.special)))
            s.aimBlend=pc_weapons::advanceAim(previous,elapsed,s.aiming,s.aiming && s.shotAge>=0);
        if (s.aiming && (recentAim || (r.car && !r.seat))) s.heading=r.aimHeading;
        if (r.fired && audio::enabled()) aeweapon::fire(r.shotWeapon,s.x,s.y,s.z+1);
        r.fired=false;
    }
    if (g.spectating) localAvatar.clear();
    else if (g.spawn.skin || *g.action.name || g.action.special || localAvatar.clip || localAvatar.leaving || localAvatar.blendMs) {
        mp::Spawn pos{local.x,local.y,local.z+.9f,local.heading*57.29578f,g.spawn.skin};
        const unsigned motion=networkAnimation();
        localAvatar.update(g.action,g.id,pos,local.speed,local.health,now,g.riding!=0,false,motion);
        if ((pc_fight::attack(motion) || locomotion(motion) || (motion>=745 && motion<=751) || motion==1175 || motion==1209 || motion==1033) && localAvatar.pose.clip &&
            (!g.action.special || g.action.holding()) && !*g.action.name && !localAvatar.leaving)
            anim::setTime(localAvatar.pose,lroundf(pc_actor_phase()*localAvatar.pose.duration));
        localAvatar.state.weapons.selected=local.weaponType;
    } else if (localAvatar.slot>=0) localAvatar.clear();
    // Network play skips the offline simulation. Service the listener, banks
    // and voices once per network frame, even while a dialog owns input.
    if (mp_modal() || mp_typing() || (!g.spectating && !mp_game::controllable())) {
        memset(padValues,0,sizeof padValues);
        g.resetKeys();
        g.sampleKeys({});
        // A modal skips pc_play_move. Release vehicle controls there too.
        if (g.riding && !g.spectating && !g.dead() && (mp_modal() || mp_typing())) {
            if (auto* v=g.vehicle(g.riding)) {
                float speed[]={v->velocity[0],v->velocity[1],v->velocity[2]};
                g.drive(v->pos,speed,v->hp,0,0);
            }
        }
    }
    if (g.spectating) spectator.update(g,*view,now,dt);
    reportCameraTarget(view);
    const int hit=g.spectating || g.dead() ? 0 : pc_weapons::networkTarget();
    if (hit>int(mp::Session::MaxRemote))
        g.weaponTarget(65535,g.actors[hit-1-mp::Session::MaxRemote].id);
    else if (hit>0) g.weaponTarget(avatars[hit-1].id);
    else g.weaponTarget();
    if (g.spectating) {
        mp_camera saved;
        bool fixed=mp_fixed_view(view,&saved);
        g.spectatorSync({view->x,view->y,view->z});
        pc_audio::update(*view,0);
        if (fixed) mp_restore_view(view,&saved);
        driverAudioInput=0;
        return;
    }
    if (g.dead()) {
        mp_camera saved;
        bool fixed=mp_fixed_view(view,&saved);
        pc_audio::update(*view,0);
        if (fixed) mp_restore_view(view,&saved);
        driverAudioInput=0;
        return;
    }
    pc_audio::update(*view,g.riding && !g.seat && !mp_modal() && !mp_typing() ? driverAudioInput : 0);
    driverAudioInput=0;
    g.collect(local.x,local.y,local.z+(g.riding ? 0 : .9f),g.riding!=0);
    if (g.riding) return;
    float eye[]={view->x,view->y,view->z};
    const bool heavy=local.fired && pc_heavy::handles(local.weaponType);
    if (heavy) {
        eye[0]=local.x; eye[1]=local.y;
        eye[2]=local.z+(player::isCrouching() ? .77f : 1.15f);
    }
    g.aim(!mp_modal() && !typing && pc_weapons::aiming(),!mp_modal() && !typing && local.fired,eye,heavy ? pc_weapons::shotYaw() : view->yaw,heavy ? pc_weapons::shotPitch() : view->pitch,local.weapon.clip,pc_weapons::reloading());
    mp::Surf surf{};
    int support=pc_scm::mountedCar();
    if (!support) support=pc_car::surfCar();
    if (support>0 && support<=pc_car::Capacity && local.health>0 && !pc_vehicle_busy()) {
        const auto& car=pc_car::cars[support-1];
        if (car.exists) {
            surf.vehicle=carIDs[support-1];
            pc_car::deckOffset(support,surf.offset,local.x,local.y,local.z+.9f);
        }
    }
    if (!support && local.health>0 && !pc_vehicle_busy()) {
        if (int id=mp_game::surfObject()) {
            surf.object=unsigned(id);
            mp_game::supportOffset(poses[platformSupport.slot],local.x,local.y,local.z+.9f,surf.offset);
        }
    }
    const bool scripted=g.action.holding() || g.action.index;
    const bool blocked=typing || mp_modal();
    const int motion=scripted || blocked ? PC_IDLE : pc_actor_motion();
    const auto key=motion==PC_WALK ? mp::GaitKey::Walk :
                   motion==PC_SPRINT ? mp::GaitKey::Sprint : mp::GaitKey::None;
    g.onFoot(local.x,local.y,local.z,local.heading,blocked ? 0.f : local.speed,
             scripted ? g.action.index : networkAnimation(),pc_weapons::travelOffset(),surf,
             pc_chute::verticalSpeed(),key);
}

static bool editorCandidate(int i) {
    const auto& o=game().scene.objects[i];
    return unsigned(o.id)<65535 && visited[i]==2;
}
static void editorKey(mp_key key) {
    auto& g=game();
    auto& e=g.editor;
    if (key==MP_BACK) return g.finishObject(false);
    if (e.mode==27) {
        if (key==MP_DELETE) return;
        if (key==MP_ACCEPT) {
            if (e.slot>=0 && editorCandidate(e.slot)) g.chooseObject(e.slot,poses[e.slot].pos);
            return;
        }
        int step=(key==MP_LEFT || key==MP_UP) ? -1 : 1;
        int i=e.slot;
        for (int n=0;n<mp::Scene::Capacity;n++) {
            i=(i+step+mp::Scene::Capacity)%mp::Scene::Capacity;
            if (editorCandidate(i)) { e.slot=i; break; }
        }
        return;
    }
    int size=e.mode==116 ? 9 : 6;
    if (key==MP_UP || key==MP_DOWN) e.axis=(e.axis+size+(key==MP_UP ? -1 : 1))%size;
    if (key==MP_LEFT || key==MP_RIGHT) g.changeObject(key==MP_LEFT ? -1 : 1);
    if (key==MP_DELETE) e.fine=!e.fine;
    if (key==MP_ACCEPT) g.finishObject(true);
}
void mp_keypress(mp_key key, uint32_t now) {
    if (!visible)
        return;
    if (onlineMap.open) return onlineMap.key(key);
    if (onlineShop.open) return onlineShop.key(key);
    if (board.open) return board.key(key);
    if (streamPrompt()) {
        if (key==MP_ACCEPT || key==MP_BACK) game().answerAudio(key==MP_ACCEPT);
        return;
    }
    if (mp_object_editor()) return editorKey(key);
    if (mp_modal()) {
        if (game().dialog.id>=0 && (key==MP_LEFT || key==MP_RIGHT)) {
            auto& d=game().dialog;
            if (d.input()) return mp_chat_move(key==MP_LEFT ? -1 : 1);
            d.row+=key==MP_LEFT ? -8 : 8;
            if (d.list() && d.row>=d.rows) d.row=d.rows-1;
            if (d.row<0) d.row=0;
            if (d.row>4096) d.row=4096;
            return;
        }
        if (key==MP_UP || key==MP_LEFT) game().navigate(-1);
        if (key==MP_DOWN || key==MP_RIGHT) game().navigate(1);
        if (key==MP_DELETE) mp_chat_delete();
        if (key==MP_ACCEPT || key==MP_BACK) {
            game().respond(key==MP_ACCEPT,draft);
            mp_chat_cancel();
        }
        return;
    }
    if (directoryPanel.open && !game().live()) return directoryPanel.key(key,now);
    if (client().joining) {
        if (key==MP_BACK) client().disconnect();
        return;
    }
    if (browser.autoCheck && key==MP_ACCEPT) browser.autoCheck=false;
    if (browser.checkingLocal && key==MP_ACCEPT) {
        browser.checkingLocal=false;
        client().disconnect();
    }
    if (browser.page!=mp::Browser::Editor) return browserKey(key,now);
    if (editing) {
        browser.reveal=false;
        replace = false;
        char *value = field();
        if (key==MP_BACK) {
            config=original;
            strcpy(browser.password,browser.backup);
        }
        if (key == MP_BACK || key == MP_ACCEPT) {
            if (key==MP_ACCEPT && row==0) config.splitPort();
            if (strcmp(config.ip,original.ip) || strcmp(config.port,original.port)) {
                config.dl=config.publicDL=false;
                browser.loadPassword(config);
            }
            int i=browser.find(config);
            if (row==Password && key==MP_ACCEPT && i>=0 && *browser.favorites[i].password) {
                strcpy(browser.favorites[i].password,browser.password);
                save();
            }
            browser.backup[0]=0;
            editing = false;
            return;
        }
        if (key == MP_LEFT && cursor)
            --cursor;
        if (key == MP_RIGHT && cursor < strlen(value) && cursor + 1 < limit())
            ++cursor;
        if (key == MP_UP || key == MP_DOWN)
            change(key == MP_UP ? 1 : -1);
        browser.reveal=row==Password && (key==MP_UP || key==MP_DOWN);
        if (key == MP_DELETE && (cursor || value[0])) {
            if (cursor)
                --cursor;
            memmove(value + cursor, value + cursor + 1, strlen(value + cursor));
        }
        return;
    }
    if (key == MP_BACK) {
        if (game().live() || game().phase==Phase::Failed) mp_close();
        else {
            directoryPanel.open=true;
            directoryPanel.begin=true;
            directoryPanel.stop();
        }
        return;
    }
    if (game().live()) {
        if (key == MP_ACCEPT)
            game().accept();
        if (key == MP_LEFT || key == MP_RIGHT)
            game().select(key == MP_LEFT ? -1 : 1);
        return;
    }
    game().leave();
    if (key == MP_UP)
        row = (row + MenuCount-1) % MenuCount;
    if (key == MP_DOWN)
        row = (row + 1) % MenuCount;
    if (key != MP_ACCEPT)
        return;
    if (row==OmpEncryption) {
        config.ompEncryption=!config.ompEncryption;
        save();
        return;
    }
    if (row==Codepage) {
        mp::text::page=browser.codepage=browser.codepage==1252 ? 1250 : browser.codepage+1;
        save();
        return;
    }
    if (row==DownloadMode) {
        if (!config.dl) config.dl=true;
        else if (!config.publicDL) config.publicDL=true;
        else config.dl=config.publicDL=false;
        return;
    }
    if (row==Browse || row==Players) {
        browser.selected=0;
        browser.page=row==Browse ? mp::Browser::Favorites : mp::Browser::Players;
        if (row==Players) browserKey(MP_ACCEPT,now);
        return;
    }
    if (row==Favorite || row==Remember) {
        if (!config.valid()) return;
        int i=browser.find(config);
        if (row==Favorite) {
            if (i<0) browser.add(config);
            else { browser.remove(i); browser.password[0]=0; }
        } else if (*browser.password) {
            i=browser.add(config);
            if (i>=0) {
                auto& saved=browser.favorites[i].password;
                if (*saved) saved[0]=0;
                else strcpy(saved,browser.password);
            }
        }
        save();
        return;
    }
    if (row == JoinGame) {
        client().disconnect();
        if (!config.valid()) {
            game().phase=Phase::Failed;
            game().error="INVALID SETTINGS";
            return;
        }
        if (!boot && (pc_vehicle_busy() || pc_vehicle_state().occupied_handle || player::g.health<=0)) {
            game().phase=Phase::Failed;
            game().error="JOIN ON FOOT";
            return;
        }
        client().connect(config,now,true);
        finishLookup(now);
    } else if (row == 3) {
        if (client().active())
            client().disconnect();
        else {
            save();
            client().connect(config, now);
        }
    } else {
        if (row<2) client().disconnect();
        original = config;
        strcpy(browser.backup,browser.password);
        browser.reveal=false;
        editing = replace = true;
        cursor = 0;
    }
}
#ifdef __ANDROID__
extern "C" int touch_editing() {
    return mp_visible() && !game().live() && (directoryPanel.open ? directoryPanel.searching : editing);
}
#endif
#ifdef __SWITCH__
extern "C" int nx_editor_limit() {
    if (!visible || game().live()) return 0;
    if (directoryPanel.open) return directoryPanel.searching ? sizeof directoryPanel.filter-1 : 0;
    if (!editing) return 0;
    return (row==Password ? -1 : 1)*int(limit());
}
extern "C" void nx_editor_submit(const char* text) {
    if (directoryPanel.open) {
        directoryPanel.filter[0]=0;
        directoryPanel.cursor=0;
    } else {
        field()[0]=0;
        cursor=0;
    }
    mp_text(text);
    mp_keypress(MP_ACCEPT,0);
}
#endif
int mp_typing() { return mp_dialog_input() || (typing && mp_playing()); }
const char* mp_draft() {
    const char* secret=mp_password() ? draft : typing ? mp::Rcon(draft).password : nullptr;
    if (!secret) return draft;
    static char hidden[sizeof draft];
    size_t n=strlen(draft),prefix=secret-draft;
    memcpy(hidden,draft,prefix);
    memset(hidden+prefix,'*',n-prefix);
    hidden[n]=0;
    return hidden;
}
void mp_chat_recall(int direction) {
    auto& c=chatUI;
    if (!typing || mp_modal() || !c.used) return;
    if (!c.cursor) strcpy(c.unfinished,draft);
    if (direction<0 && c.cursor<c.used) ++c.cursor;
    if (direction>0 && c.cursor) --c.cursor;
    strcpy(draft,c.cursor ? c.sent[c.cursor-1] : c.unfinished);
    caret=strlen(draft);
}
void mp_chat_scroll(int direction) {
    if (!mp_playing() || mp_modal()) return;
    auto& c=chatUI;
    c.hidden=false;
    unsigned total=game().lines,first=total>mp::Session::History ? total-mp::Session::History : 0;
    unsigned end=c.end && c.end<=total ? c.end : total;
    unsigned step=unsigned(c.rows)/2;
    unsigned oldest=std::min(total,first+step);
    if (direction<0) end=end>oldest+step ? end-step : oldest;
    else end=std::min(total,end+step);
    c.end=end<total ? end : 0;
}
void mp_chat_toggle() { chatUI.hidden=!chatUI.hidden; }
int mp_quit_requested() { return chatUI.quit; }
unsigned mp_fps_limit() { return mp_playing() ? unsigned(chatUI.fps) : 0; }
void mp_request_capture() { if (mp_playing() && !mp_password()) chatUI.capture=true; }
// Capture the game surface, never a system keyboard or password prompt.
// BMP stores BGR rows bottom first. The 3DS framebuffer is rotated.
void mp_capture_frame(int width,int height) {
    if (!chatUI.capture) return;
    chatUI.capture=false;
    if (!mp_playing() || mp_typing() || !*path || width<=0 || height<=0 || width>8192 || height>8192) return;
    char file[sizeof path+32];
    unsigned slot=0;
    for (;slot<1000;slot++) {
        snprintf(file,sizeof file,"%s.%03u.bmp",path,slot);
        FILE* old=fopen(file,"rb");
        if (!old) break;
        fclose(old);
    }
    if (slot==1000) return game().notice("Screenshot slots full");
    unsigned stride=(width*3u+3)&~3u;
    unsigned bytes=stride*height;
    auto* pixels=static_cast<unsigned char*>(mem::zalloc(size_t(width)*height*4,mem::TAG_HUD));
    if (!pixels) return game().notice("Screenshot out of memory");
#ifdef __3DS__
    u16 h=0,w=0;
    const auto* fb=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&h,&w);
    if (!fb || w!=width || h!=height || gfxGetScreenFormat(GFX_TOP)!=GSP_BGR8_OES) {
        mem::free(pixels);
        return game().notice("Screenshot unavailable");
    }
    for (int y=0;y<height;y++) for (int x=0;x<width;x++)
        memcpy(pixels+y*stride+x*3,fb+3*(x*height+y),3);
#else
    glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    if (glGetError()!=GL_NO_ERROR) {
        mem::free(pixels);
        return game().notice("Screenshot readback failed");
    }
    for (int y=0;y<height;y++) {
        auto* row=pixels+y*stride;
        for (int x=0;x<width;x++) {
            const auto* p=pixels+4*(y*width+x);
            const unsigned char bgr[]={p[2],p[1],p[0]};
            memcpy(row+3*x,bgr,3);
        }
        memset(row+3*width,0,stride-3*width);
    }
#endif
    unsigned char header[54]={'B','M'};
    auto put=[&](int at,unsigned value) {
        for (int i=0;i<4;i++) header[at+i]=uint8_t(value>>(8*i));
    };
    put(2,54+bytes); put(10,54); put(14,40); put(18,width); put(22,height);
    header[26]=1; header[28]=24; put(34,bytes);
    bool ok=false;
    if (auto* fp=fopen(file,"wb")) {
        ok=fwrite(header,1,54,fp)==54 && fwrite(pixels,1,bytes,fp)==bytes;
        if (fclose(fp)) ok=false;
        if (!ok) remove(file);
    }
    mem::free(pixels);
    game().notice(ok ? "Screenshot saved" : "Screenshot failed");
}
void mp_chat_open() {
    if (!mp_playing() || mp_modal()) return;
    typing=true;
    caret=0;
    draft[0]=0;
}
void mp_chat_cancel() {
    typing=false;
    chatUI.cursor=0;
    memset(chatUI.unfinished,0,sizeof chatUI.unfinished);
    caret=0;
    memset(draft,0,sizeof draft);
}
void mp_chat_send() {
    if (mp_dialog_input()) return mp_keypress(MP_ACCEPT,0);
    if (!mp_typing()) return;
    const char* line=draft;
    while (*line==' ' || *line=='\t') ++line;
    bool local=chatUI.local(line);
    if (*line && !local && !game().chat(line)) return;
    if (*line!='/' || local) chatUI.remember(line);
    if (!local) chatUI.end=0;
    mp_chat_cancel();
}
unsigned mp_chat_cursor() { return caret; }
void mp_chat_move(int delta) {
    if (!mp_typing()) return;
    const unsigned length=strlen(draft);
    if (delta < -int(caret)) caret=0;
    else if (delta > int(length-caret)) caret=length;
    else caret=unsigned(int(caret)+delta);
}
void mp_chat_forward_delete() {
    if (mp_typing() && draft[caret])
        memmove(draft+caret,draft+caret+1,strlen(draft+caret));
}
void mp_chat_delete() {
    if (!mp_typing() || !caret) return;
    --caret;
    mp_chat_forward_delete();
}
void mp_chat_notice(const char* message) { game().notice(message); }
void mp_text_codepoint(unsigned cp) {
    if (!mp_typing() || cp<32 || cp==127) return;
    size_t n=strlen(draft);
    if (n>=sizeof draft-1) return;
    memmove(draft+caret+1,draft+caret,n-caret+1);
    draft[caret++]=char(mp::text::encode(cp));
}
void mp_text(const char *input) {
    if (visible && directoryPanel.open && !game().live()) return directoryPanel.text(input);
    if (mp_typing()) {
        // SDL provides UTF-8. The legacy wire and editor use one byte per character.
        while (*input) {
            unsigned c=uint8_t(*input++);
            if (c<128) { mp_text_codepoint(c); continue; }
            unsigned extra=c>=0xf0 ? 3 : c>=0xe0 ? 2 : c>=0xc2 ? 1 : 0;
            unsigned cp=c & (0x3f>>extra);
            unsigned i=0;
            while (i<extra && (uint8_t(*input)&0xc0)==0x80) {
                cp=cp*64+(uint8_t(*input++)&63);
                ++i;
            }
            constexpr unsigned minimum[]={0x110000,128,2048,65536};
            mp_text_codepoint(i==extra && cp>=minimum[extra] ? cp : '?');
        }
        return;
    }
    if (!visible || !editing)
        return;
    browser.reveal=false;
    auto *value = field();
    for (; *input; input++) {
        if (!strchr(alphabet(), *input))
            continue;
        if (replace) {
            value[0] = 0;
            replace = false;
        }
        if (!value[cursor])
            value[cursor + 1] = 0;
        value[cursor] = *input;
        if (cursor + 1 >= limit())
            break;
        ++cursor;
    }
}

// Each legacy code-page byte is one editable glyph. Measure the masked
// display string so that caret placement never discloses password widths.
static void drawDraft(float x,float y,float size,float width) {
    const char* text=mp_draft();
    unsigned first=caret,last=caret;
    float before=0,span=0;
    while (first) {
        float w=pc_text_width(text+first-1,size,1);
        if (before+w>width-2) break;
        before+=w;
        --first;
    }
    span=before;
    while (text[last]) {
        span+=pc_text_width(text+last,size,1);
        if (span>width-2) break;
        ++last;
    }
    char part[sizeof draft];
    memcpy(part,text+first,last-first);
    part[last-first]=0;
    pc_menu_text(part,x,y,size,0xffffff);
    glDisable(GL_TEXTURE_2D);
    box(x+before,y,2,size,0x77efc4);
}
static void drawChat(float width,float height) {
    auto& g=game();
    auto& c=chatUI;
    if (c.hidden && !typing) return;
#ifdef __3DS__
    constexpr int base=19;
#else
    constexpr int base=15;
#endif
    const int size=base+2*c.font;
    const int rows=c.rows;
    const float spacing=fminf(size*pc_mp_ui::GlyphHeight+2,(height-80)/(rows+1));
    const float font=pc_mp_ui::chatSize(size,spacing);
    const float available=width*.57f-24;
    if (available<8*font || font<=0) return;
    float y=61+rows*spacing;
    if (c.end>g.lines) c.end=0;
    if (c.end && g.lines-c.end>=mp::Session::History)
        c.end=g.lines-mp::Session::History+unsigned(rows)/2;
    if (c.end) pc_menu_text("SCROLLED",width*.57f-100,33,12,0xffca72);
    if (typing) {
        box(16,y,width*.57f,size*2,0x101923);
        pc_menu_text(">",20,y,size,0x6defbe);
        drawDraft(20+size,y,size,available-size);
    }
    int left=rows;
    for (unsigned j=c.end ? g.lines-c.end : 0;j<g.lines && j<mp::Session::History && left;j++) {
        const auto& line=g.history[(g.lines-1-j)%mp::Session::History];
        const float prefix=c.stamp ? pc_text_width(line.timestamp,font) : 0;
        // Keep whole words together and retain the newest rows on overflow.
        unsigned ends[sizeof line.text+1]={},count=0,pos=0;
        while (line.text[pos]) {
            float length=0;
            unsigned space=0;
            for (;line.text[pos];++pos) {
                float w=pc_text_width(line.text+pos,font,1);
                if (length+w>available-(count ? 0 : prefix) && pos>ends[count]) { if (space) pos=space; break; }
                length+=w;
                if (line.text[pos]==' ') space=pos+1;
            }
            ends[++count]=pos;
        }
        for (;count && left;--count,--left) {
            char part[sizeof line.text];
            unsigned start=ends[count-1],n=ends[count]-start;
            memcpy(part,line.text+start,n);
            part[n]=0;
            y-=spacing;
            if (!start && prefix) {
                pc_menu_text(line.timestamp,22,y+2,font,0);
                pc_menu_text(line.timestamp,20,y,font,0xc1cdd6);
            }
            float x=20+(start ? 0 : prefix);
            pc_menu_text(part,x+2,y+2,font,0);
            unsigned rgb=line.color,at=0;
            for (unsigned k=0;k<=line.count;k++) {
                unsigned end=k==line.count ? start+n : line.changes[k].offset;
                if (end>start+at) {
                    unsigned stop=end<start+n ? end-start : n;
                    char saved=part[stop];
                    part[stop]=0;
                    pc_menu_text(part+at,x,y,font,rgb);
                    x+=pc_text_width(part+at,font);
                    part[stop]=saved;
                    at=stop;
                }
                if (at==n) break;
                rgb=line.changes[k].rgb;
            }
        }
    }
}
static unsigned uiLine(const char*,float,float,float,float,unsigned);
// Both RPCs carry literal strings, not the GXT keys used by PRINT_BIG.
static void displayLines(const char* text,float width,float center,float y,float size,unsigned rgb,bool right=false) {
    char line[sizeof game().banners[0].text],plain[sizeof line];
    while (*text) {
        unsigned n=0,k=0;
        while (*text && *text!='\n' && strncmp(text,"~n~",3) && strncmp(text,"~N~",3) && n<sizeof line-1) {
            unsigned token=(*text=='~' && text[1] && text[2]=='~') ? 3 :
                (*text=='{' && strspn(text+1,"0123456789abcdefABCDEF")==6 && text[7]=='}') ? 8 : 0;
            if (!token) plain[k++]=*text;
            unsigned len=token ? token : 1;
            if (n+len>=sizeof line) return;
            memcpy(line+n,text,len); n+=len; text+=len;
        }
        line[n]=plain[k]=0;
        float w=pc_text_width(plain,size);
        float scale=w>width-24 ? (width-24)/w : 1.f;
        float x=fmaxf(8,fminf(width-w*scale-8,center-w*scale*(right ? 1.f : .5f)));
        rgb=uiLine(line,x,y,size*scale,width-x,rgb);
        y+=size*1.25f;
        if (!*text) break;
        text+=*text=='\n' ? 1 : 3;
    }
}
static void drawGameText(float width,float height) {
    static constexpr struct { float y,size; unsigned colour; } layout[]={
        {214,23,0xffffff},{310,32,0xffc45b},{156,36,0x90b9ff},{154.5f,29,0xffffff},
        {115.5f,28,0xffffff},{217,21,0xffffff},{60,26,0xffffff}
    };
    for (unsigned i=0;i<7;i++) {
        const auto& line=game().banners[i];
        if (*line.text) displayLines(line.text,width,width*(i==1 ? .96f : .5f),
            layout[i].y*height/448,layout[i].size,layout[i].colour,i==1);
    }
}
static void drawTags(float width,float height,float focal) {
    if (!activeView) return;
    const auto& v=*activeView;
    float sy=sinf(v.yaw),cy=cosf(v.yaw),sp=sinf(v.pitch),cp=cosf(v.pitch);
    const float eye[]={v.x,v.y,v.z};
    const auto& vis=game().visibility;
    struct Candidate { unsigned slot; float u,b,d2; };
    static Candidate list[mp::Session::MaxRemote];
    static pc_visibility::TagRect accepted[mp::Session::MaxRemote];
    unsigned count=0,used=0;
    auto& stats=pc_visibility::crowd;
    stats.tags=stats.suppressed=0;
    for (unsigned i=0;i<mp::Session::MaxRemote;i++) {
        const auto& avatar=avatars[i];
        const auto& a=avatar.state;
        const auto& peer=game().peers[i];
        if (avatar.slot<0 || a.health<=0 || unsigned(avatar.id)>=1000 || peer.id!=avatar.id) continue;
        float x=a.x-v.x,y=a.y-v.y,z=a.z+2.05f-v.z;
        float d2=x*x+y*y+z*z;
        bool tag=vis.tags && !game().scores[avatar.id].hiddenTag && d2<=vis.distance*vis.distance;
        if (!tag) continue;
        float forward=x*sy+y*cy,depth=forward*cp-z*sp;
        if (depth<1) continue;
        float scale=focal/depth;
        float u=width*.5f+scale*(x*cy-y*sy),b=height*.5f-scale*(forward*sp+z*cp);
        if (u<0 || u>width || b<30 || b>height) continue;
        list[count++]={i,u,b,d2};
    }
    // Keep each name attached to its player. Nearer visible players win
    // overlapping space and a stable server ID breaks equal-distance ties.
    std::sort(list,list+count,[](const Candidate& a,const Candidate& b) {
        return a.d2==b.d2 ? avatars[a.slot].id<avatars[b.slot].id : a.d2<b.d2;
    });
    glDisable(GL_TEXTURE_2D);
    for (unsigned i=0;i<count;i++) {
        const auto& c=list[i];
        const auto& avatar=avatars[c.slot];
        const auto& a=avatar.state;
        const auto& score=game().scores[avatar.id];
        float u=c.u,b=c.b;
        char label[40];
        float half=0;
        bool tag=true;
        pc_visibility::TagRect rect{};
        {
            const char* name=game().nickname(avatar.id);
            snprintf(label,sizeof label,"%s (%d)%s",*name ? name : "Player",avatar.id,
                     game().playerPaused(game().peers[c.slot]) ? " [AFK]" : "");
            half=.5f*pc_text_width(label,14);
            float extent=fmaxf(37,half)+2;
            rect={u-extent,b-26,u+extent,b+(a.armour ? 16.f : 10.f)};
            for (unsigned j=0;j<used;j++) if (rect.overlaps(accepted[j])) {
                tag=false;
                ++stats.suppressed;
                break;
            }
        }
        if (!tag) continue;
        float target[]={a.x,a.y,a.z+1.45f};
        col::Hit hit;
        if (!vis.throughWalls && col::castSegment(eye,target,hit)) continue;
        accepted[used++]=rect;
        ++stats.tags;
        pc_menu_text(label,u-half+1,b-23,14,0);
        pc_menu_text(label,u-half,b-24,14,score.rgb);
        box(u-37,b,74,a.armour ? 14 : 8,0x160e10);
        box(u-35,b+2,70,4,0x551818);
        box(u-35,b+2,.7f*std::clamp(int(a.health),0,100),4,0xd63838);
        if (a.armour) box(u-35,b+8,.7f*std::clamp(int(a.armour),0,100),4,0xd6e0ee);
    }
}
// Server strings use tabs, colour tags and GTA formatting controls.
static unsigned uiLine(const char* s,float x,float y,float size,float width,unsigned rgb) {
    char part[256];
    float left=x,extent=width;
    unsigned tab=0;
    while (*s && *s!='\n' && width>0) {
        unsigned n=0;
        if (*s=='\t') {
            x=left+extent*.32f*(++tab);
            width=left+extent-x; ++s;
            continue;
        }
        if (*s=='{' && strspn(s+1,"0123456789abcdefABCDEF")==6 && s[7]=='}') {
            rgb=strtoul(s+1,nullptr,16);
            s+=8;
            continue;
        }
        if (*s=='~' && s[1] && s[2]=='~') {
            switch (s[1] | 32) {
            case 'n': width+=x-left; x=left; y+=size*1.6f; break;
            case 'r': rgb=0xff534b; break;
            case 'g': rgb=0x68ec88; break;
            case 'b': rgb=0x70aaff; break;
            case 'y': rgb=0xffcf58; break;
            case 's': case 'w': rgb=0xffffff; break;
            case 'p': rgb=0xc390e9; break;
            case 'l': rgb=0; break;
            case 'h': {
                auto bright=[](unsigned c) { return std::min(255u,(c&255)*3/2); };
                rgb=(bright(rgb>>16)<<16)|(bright(rgb>>8)<<8)|bright(rgb);
                break;
            }
            }
            s+=3;
            continue;
        }
        do { part[n++]=*s++; }
        while (*s && *s!='\n' && *s!='\t' && *s!='{' && *s!='~' && n<255);
        part[n]=0;
        while (n && pc_text_width(part,size)>width) part[--n]=0;
        if (!n) break;
        pc_menu_text(part,x,y,size,rgb);
        float w=pc_text_width(part,size);
        x+=w; width-=w;
    }
    return rgb;
}
static void drawWorldText(float width,float height,float focal) {
    if (!activeView) return;
    const auto& v=*activeView;
    const auto& g=game();
    const float eye[]={v.x,v.y,v.z};
    float sy=sinf(v.yaw),cy=cosf(v.yaw),sp=sinf(v.pitch),cp=cosf(v.pitch);
    const mp::Spawn camera{v.x,v.y,v.z};
    mp::Spawn local{player::g.x,player::g.y,player::g.z+.9f,player::g.heading*57.29578f};
    if (g.riding) targetFrame(g.id,false,local);
    const auto& observer=g.spectating ? camera : local;
    auto anchor=[&](const Avatar& avatar,bool self,float range,mp::Spawn& head,float& distance) {
        const auto& a=avatar.state;
        const bool seated=self ? g.riding!=0 : a.motion==pc_ped::Seated;
        const bool duck=self ? player::isCrouching() : a.duck;
        mp::Spawn pose=self ? local : mp::Spawn{a.x,a.y,a.z+.9f,a.heading*57.29578f};
        if (!self && seated && !targetFrame(avatar.id,false,pose)) return false;
        if (!mp::world_text::visible(observer,pose,range)) return false;
        const bool sampled=avatar.seatedHits==seated && avatar.duckHits==duck &&
                           previousTick-avatar.hits.stamp<=150;
        head=mp::world_text::head(pose,avatar.hits,sampled,seated,duck);
        distance=sqrtf(mp::world_text::distance2(camera,pose));
        return true;
    };
    auto draw=[&](const mp::Spawn& at,const char* s,unsigned rgba,bool los,float size) {
        float dx=at.x-v.x,dy=at.y-v.y,dz=at.z-v.z;
        float forward=dx*sy+dy*cy,depth=forward*cp-dz*sp;
        if (depth<.2f) return;
        float scale=focal/depth;
        float u=width*.5f+scale*(dx*cy-dy*sy),b=height*.5f-scale*(forward*sp+dz*cp);
        if (u<0 || u>width || b<0 || b>height) return;
        float target[]={at.x,at.y,at.z};
        col::Hit hit;
        if (los && col::castSegment(eye,target,hit)) return;
        for (const char* t=s;*t;t++) if (*t==10) b-=size*.8f;
        while (*s && b<height) {
            char plain[1025];
            unsigned n=0;
            const char* start=s;
            while (*s && *s!=10) {
                if (*s=='{' && strspn(s+1,"0123456789abcdefABCDEF")==6 && s[7]=='}') s+=8;
                else plain[n++]=*s++;
            }
            plain[n]=0;
            float left=u-pc_text_width(plain,size)*.5f;
            if ((rgba&255)==255) pc_menu_text(plain,left+1,b+1,size,0);
            uiLine(start,left,b,size,width-left,rgba>>8);
            b+=size*1.6f;
            if (*s) ++s;
        }
    };
    // CLabelPool::Draw. Player offsets are in world axes, vehicle
    // offsets are in the local frame, including pitch and roll.
    for (unsigned slot=0;slot<g.text3d.size();++slot) {
        const auto& label=g.text3d[slot];
        if (!(label.rgba&255) || !*label.text) continue;
        mp::Spawn at{label.x,label.y,label.z};
        if (label.player!=65535) {
            const bool self=label.player==g.id;
            if (!self && (label.player>=1000 || !g.peerSlot[label.player])) continue;
            const auto& owner=self ? localAvatar : avatars[g.peerSlot[label.player]-1];
            if (!self && (owner.slot<0 || unsigned(owner.id)!=label.player)) continue;
            float distance;
            if (!anchor(owner,self,label.range,at,distance)) continue;
            at.x+=label.x; at.y+=label.y; at.z+=label.z+.05f*distance;
        } else if (label.vehicle!=65535) {
            if (!label.vehicle || label.vehicle>=2000 || !g.carSlot[label.vehicle]) continue;
            const int i=g.carSlot[label.vehicle]-1;
            if (carIDs[i]!=label.vehicle || !pc_car::cars[i].exists) continue;
            const auto pose=carSpawn(pc_car::cars[i]);
            if (!mp::world_text::visible(observer,pose,label.range)) continue;
            at=mp::world_text::transform(pose,label.x,label.y,label.z);
        } else if (!mp::world_text::visible(local,at,label.range)) continue;
        draw(at,label.text,label.rgba,label.los,15);
    }
    // CChatBubble::Draw uses a separate range and disables the LOS test.
    for (unsigned i=0;i<mp::Session::MaxRemote;++i) {
        const auto& peer=g.peers[i];
        const auto& bubble=peer.bubble;
        const auto& owner=avatars[i];
        if (!*bubble.text || owner.slot<0 || owner.id!=peer.id) continue;
        mp::Spawn at{};
        float distance;
        if (!anchor(owner,false,bubble.range,at,distance)) continue;
        unsigned rows=1;
        for (auto s=bubble.text;*s;++s) if (*s=='\n') ++rows;
        at.z+=mp::world_text::bubbleLift(distance,rows);
        draw(at,bubble.text,bubble.rgba,false,14);
    }
}
static unsigned textRGB(unsigned abgr) {
    return ((abgr&255)<<16)|(abgr&0xff00)|((abgr>>16)&255);
}
// Shared draw and hit bounds in the same logical viewport as TextDraws.
struct ServerMenuLayout {
    float x,y,w,h,top,step=38,split;
    bool headers;
    ServerMenuLayout(const mp::Session::Menu& m,float width,float height) {
        headers=*m.header[0] || *m.header[1];
        float a=fmaxf(80,m.width[0]),b=m.columns==2 ? fmaxf(80,m.width[1]) : 0;
        w=fminf(width-16,(a+b)*width/640);
        split=m.columns==1 ? w : fmaxf(88,fminf(w-88,w*a/(a+b)));
        step=fminf(step,(height-24)/(m.rows+headers+1));
        h=step*(m.rows+headers+1)+8;
        x=fmaxf(8,fminf(width-w-8,m.x*width/640));
        y=fmaxf(8,fminf(height-h-8,m.y*height/448));
        top=y+step*(1+headers)+4;
    }
};
static void drawServerMenu(const mp::Session::Menu& m,int selected,float width,float height) {
    ServerMenuLayout a(m,width,height);
    glDisable(GL_TEXTURE_2D);
    box(a.x,a.y,a.w,a.h,0x0d1721);
    box(a.x,a.y,a.w,3,0x63e8b4);
    uiLine(m.title,a.x+12,a.y+9,21,a.w-24,0x77efc4);
    for (int i=-int(a.headers);i<m.rows;i++) {
        float y=a.top+i*a.step;
        bool active=i>=0 && i==selected;
        glDisable(GL_TEXTURE_2D);
        box(a.x+4,y,a.w-8,a.step-2,active ? 0x24515a : i%2 ? 0x162431 : 0x101922);
        if (active) box(a.x+4,y,4,a.step-2,0x6defbe);
        for (int c=0;c<m.columns;c++) {
            float x=c ? a.split : 0;
            float space=(c ? a.w-a.split : a.split)-24;
            const char* text=i<0 ? m.header[c] : m.cell[c][i];
            float size=fminf(19,space*19/fmaxf(1,pc_text_width(text,19)));
            uiLine(text,a.x+x+12,y+(a.step-size)*.5f,size,space,
                   i<0 ? 0xf2cc81 : m.enabled(i) ? 0xffffff : 0x8191a0);
        }
    }
}
// Dialog cells contain SA:MP colours, not GTA formatting commands.
static bool dialogColour(const char* p) {
    return *p=='{' && strspn(p+1,"0123456789abcdefABCDEF")==6 && p[7]=='}';
}
static float dialogWidth(const char* p,const char* end,float size) {
    float result=0;
    while (p<end) {
        if (dialogColour(p)) p+=8;
        else result+=pc_text_width(p++,size,1);
    }
    return result;
}
static void dialogText(const char* p,const char* end,float x,float y,float size,float width,unsigned& colour) {
    char part[128];
    while (p<end) {
        if (dialogColour(p)) {
            colour=strtoul(p+1,nullptr,16);
            p+=8;
            continue;
        }
        unsigned n=0;
        float advance=0;
        while (p<end && n<sizeof part-1 && !dialogColour(p)) {
            const float glyph=pc_text_width(p,size,1);
            if (advance+glyph>width) break;
            advance+=glyph;
            part[n++]=*p++;
        }
        if (!n) return;
        part[n]=0;
        pc_menu_text(part,x,y,size,colour);
        x+=advance;
        width-=advance;
    }
}
struct DialogLayout {
    float size,step,w,x,h,y,top;
    int start,rows,header,total=0,columns=1;
    float cell[4]{};
    struct Line { const char *begin,*end; unsigned colour; } visible[8]{};

    DialogLayout(mp::Session::Dialog& d,float width,float height) {
        size=fminf(21+chatUI.font*1.5f,height/26); step=size*1.85f;
        w=fminf(width*.82f,740); x=(width-w)*.5f;
        header=d.style==5;
        const float space=fmaxf(1,w-40);
        if (d.list()) {
            total=d.rows;
            start=d.row>7 ? d.row-7 : 0;
            // Include offscreen rows so columns stay put while scrolling.
            for (const char* p=d.body;*p;) {
                for (int i=0;;i++) {
                    const char* end=p+strcspn(p,"\r\n\t");
                    cell[i]=fmaxf(cell[i],dialogWidth(p,end,size)+12);
                    columns=columns>i ? columns : i+1;
                    p=end;
                    if (*p!='\t' || i==3) break;
                    ++p;
                }
                p+=strcspn(p,"\n");
                if (*p) ++p;
            }
            float sum=0;
            for (int i=0;i<columns;i++) sum+=cell[i];
            for (int i=0;i<columns;i++)
                cell[i]=space*(.4f/columns+.6f*cell[i]/fmaxf(1,sum));
        } else {
            // Retain just the last eight lines up to the requested page.
            unsigned colour=0xffffff;
            for (const char* p=d.body;*p;) {
                const char* begin=p;
                const char* split=nullptr;
                float used=0;
                while (*p && *p!='\n' && *p!='\r') {
                    if (dialogColour(p)) { p+=8; continue; }
                    float advance=pc_text_width(p,size,1);
                    if (used+advance>space && p!=begin) {
                        if (split) p=split;
                        break;
                    }
                    used+=advance;
                    if (*p++==' ') split=p;
                }
                if (total<d.row+8) visible[total%8]={begin,p,colour};
                for (auto q=begin;q<p;q++) if (dialogColour(q)) colour=strtoul(q+1,nullptr,16);
                ++total;
                if (*p=='\r') ++p;
                if (*p=='\n') ++p;
            }
            if (d.row+8>total) d.row=total>8 ? total-8 : 0;
            start=d.row;
        }
        rows=total-start;
        if (rows>8) rows=8;
        h=(rows+header+d.input()+3)*step; y=(height-h)*.5f;
        top=y+step*1.35f;
    }
    void tableRow(const char* p,float b,unsigned colour) const {
        float left=x+18;
        for (int i=0;i<columns;i++) {
            const char* end=p+strcspn(p,"\r\n\t");
            const float width=cell[i]-6;
            const float scale=fmaxf(.75f,fminf(1,width/fmaxf(1,dialogWidth(p,end,size))));
            dialogText(p,end,left,b,size*scale,width,colour);
            if (*end!='\t') break;
            left+=cell[i];
            p=end+1;
        }
    }
};
extern "C" int mp_directory_page(int jump) {
    auto& d=directoryPanel;
    if (!mp_visible() || !d.open || d.searching || !d.visibleCount) return 0;
    d.focus=std::max(0,std::min(int(d.visibleCount)-1,d.focus+jump*d.Rows));
    d.changed=d.lastTick;
    return 1;
}
// Same logical HUD coordinates for the pointer and the drawn handles.
static bool objectPoint(int i,const pc_world_view& v,float width,float height,float focal,float& x,float& y) {
    const auto* p=poses[i].pos;
    float dx=p[0]-v.x,dy=p[1]-v.y,dz=p[2]-v.z;
    float sy=sinf(v.yaw),cy=cosf(v.yaw),sp=sinf(v.pitch),cp=cosf(v.pitch);
    float f=dx*sy+dy*cy,depth=f*cp-dz*sp;
    if (depth<.1f) return false;
    x=width*.5f+(dx*cy-dy*sy)*focal/depth;
    y=height*.5f-(f*sp+dz*cp)*focal/depth;
    return x>=0 && x<width && y>=0 && y<height-108;
}
static constexpr mp_key editKeys[]={MP_UP,MP_DOWN,MP_LEFT,MP_RIGHT,MP_DELETE,MP_ACCEPT,MP_BACK};
static float editorFocal(float height,bool fixed) {
    float normal=pc_game_half_height(pc_weapon_zoom());
    return .5f*height/(fixed ? MP_FIXED_HALF_HEIGHT : normal);
}
static void editorPointer(float x,float y,float width,float height,int clicks) {
    auto& e=game().editor;
    float col=x-width*.5f+420;
    if (y>=height-67 && y<height-12 && col>=0 && col<840) {
        int button=int(col/120);
        if (clicks && (e.mode!=27 || (button>=2 && button!=4))) editorKey(editKeys[button]);
        return;
    }
    if (!activeView || e.mode!=27) return;
    mp_camera saved;
    bool fixed=mp_fixed_view(activeView,&saved);
    float focal=editorFocal(height,fixed);
    int slot=-1;
    float nearest=34*34;
    for (int i=0;i<mp::Scene::Capacity;i++) {
        float u,v;
        if (!editorCandidate(i) || !objectPoint(i,*activeView,width,height,focal,u,v)) continue;
        float d=(x-u)*(x-u)+(y-v)*(y-v);
        if (d<nearest) { nearest=d; slot=i; }
    }
    if (fixed) mp_restore_view(activeView,&saved);
    if (slot>=0) {
        e.slot=slot;
        if (clicks) editorKey(MP_ACCEPT);
    }
}
static void drawEditor(float width,float height,float focal) {
    auto& g=game();
    auto& e=g.editor;
    bool select=e.mode==27;
    if (select && (e.slot<0 || !editorCandidate(e.slot))) {
        e.slot=-1;
        editorKey(MP_RIGHT);
    }
    glDisable(GL_TEXTURE_2D);
    for (int i=0;i<mp::Scene::Capacity;i++) {
        float x,y;
        if (!activeView || visited[i]!=2 || (i!=e.slot && (!select || !editorCandidate(i))) ||
            !objectPoint(i,*activeView,width,height,focal,x,y)) continue;
        float r=i==e.slot ? 14 : 7;
        unsigned color=i==e.slot ? 0xffbe50 : 0x72efd0;
        for (int side=-1;side<=1;side+=2) {
            box(x+side*r-3,y-7,6,14,0x101d27);
            box(x+side*r-1,y-5,2,10,color);
        }
    }
    char title[128];
    if (e.slot<0) snprintf(title,sizeof title,"Waiting for objects");
    else {
        const auto& o=g.scene.objects[e.slot];
        if (select) snprintf(title,sizeof title,"Select object %d     Model %d",o.id,o.custom ? o.custom : o.model);
        else {
            const char* group=e.axis<3 ? "Move" : e.axis<6 ? "Rotate" : "Scale";
            const float* v=e.axis<3 ? (o.target ? o.offset : o.pos) :
                           e.axis<6 ? (o.target ? o.rotation : o.rot) : o.scale;
            snprintf(title,sizeof title,"%s %d    %s %c    %.3f     %s",
                e.mode==116 ? "Accessory" : e.local ? "Player object" : "Object",
                e.mode==116 ? int(o.id-65536-10*g.id) : o.id,group,"XYZ"[e.axis%3],v[e.axis%3],
                e.fine ? "Fine" : "Normal");
        }
    }
    float left=width*.5f-420;
    box(left,height-108,840,41,0x101d27);
    pc_menu_text(title,left+12,height-103,21,0xffffff);
    const char* labels[]={"Axis -","Axis +","-","+","Step",select ? "Select" : "Save","Cancel"};
    for (int i=0;i<7;i++) {
        if (select && (i<2 || i==4)) continue;
        const char* text=select && i==2 ? "Prev" : select && i==3 ? "Next" : labels[i];
        float x=left+120*i;
        glDisable(GL_TEXTURE_2D);
        box(x,height-67,118,55,i==5 ? 0x14624f : i==6 ? 0x722f39 : 0x243b4d);
        pc_menu_text(text,x+59-.5f*pc_text_width(text,20),height-54,20,0xffffff);
    }
}
int mp_pointer(float x,float y,float width,float height,int clicks) {
#ifdef __ANDROID__
    if (clicks && mp_connecting() && !mp_modal() && width>0 && height>0 &&
        (game().phase==Phase::Selecting || game().phase==Phase::ClassDenied)) {
        const float scale=boot ? height/540.f : fminf(height/720.f,width/960.f);
        const float offset=(x-width*.5f)/scale;
        if (fabsf(offset)<=330 && y>=height-113*scale && y<=height-23*scale)
            mp_keypress(offset<-155 ? MP_LEFT : offset>155 ? MP_RIGHT : MP_ACCEPT,directoryPanel.lastTick);
        return 1;
    }
#endif
    if (mp_visible() && !mp_connecting() && width>0 && height>0 && clicks) {
        float scale=boot ? height/540.f : fminf(height/720.f,width/960.f);
        x=(x-width*.5f)/scale;
        y=(y-height*.5f)/scale;
        auto& d=directoryPanel;
        if (d.open) {
            float zoom=fminf(1,width/scale/890);
            x=x/zoom+440;
            y=y/zoom+256;
            if (x<12 || x>=862) return 1;
            if (y>=48 && y<83) d.switchTab(int((x-12)/170),d.lastTick);
            if (y>=88 && y<121) {
                d.focus=-1;
                d.control=x<450 ? 0 : x<702 ? 1 : 2;
                d.searching=false;
                d.key(MP_ACCEPT,d.lastTick);
            }
            if (y>=154 && y<154+d.Rows*34) {
                int line=std::max(0,d.focus)/d.Rows*d.Rows+int((y-154)/34);
                if (line<int(d.visibleCount)) {
                    d.focus=line;
                    d.searching=false;
                    d.changed=d.lastTick;
                    if (clicks>1) d.key(MP_ACCEPT,d.lastTick);
                }
            }
        } else if (!editing && browser.page==mp::Browser::Editor && fabsf(x)<344 &&
                   y>=-206 && y<-206+MenuCount*EditorStep) {
            row=unsigned((y+206)/EditorStep);
            mp_keypress(MP_ACCEPT,d.lastTick);
        } else if (browser.page!=mp::Browser::Editor && fabsf(x)<342 && y>=-199 && y<-199+browser.Rows*42) {
            unsigned line=browser.selected/browser.Rows*browser.Rows+unsigned((y+199)/42);
            if (line<(browser.page==mp::Browser::Favorites ? browser.rows() : client().count)) {
                browser.selected=line;
                if (clicks>1) mp_keypress(MP_ACCEPT,d.lastTick);
            }
        }
        return 1;
    }
    if (!mp_modal() || width<=0 || height<=0) return 0;
    float scale=boot ? height/540.f : fminf(height/720.f,width/960.f);
    x/=scale; y/=scale; width/=scale; height/=scale;
    if (streamPrompt()) {
        x-=width*.5f; y-=height*.5f;
        if (clicks && fabsf(x)>=10 && fabsf(x)<340 && y>=35 && y<92) game().answerAudio(x<0);
        return 1;
    }
    if (mp_object_editor()) { editorPointer(x,y,width,height,clicks); return 1; }
    if (onlineMap.open) {
        x-=width/2; y-=height/2;
        if (fabsf(x)>300 || fabsf(y)>300) return 0;
        onlineMap.x=x*10; onlineMap.y=-y*10;
        if (clicks) onlineMap.key(MP_ACCEPT);
        return 1;
    }
    if (onlineShop.open) {
        float offset=y-onlineShop.top(height);
        if (fabsf(x-width/2)>295 || offset<0 || offset>=OnlineShop::Step*OnlineShop::Rows) return 0;
        int row=onlineShop.first()+int(offset/OnlineShop::Step);
        if (row>=onlineShop.stock()->count) return 0;
        if (clicks) { onlineShop.row=row; onlineShop.key(MP_ACCEPT); }
        return 1;
    }
    if (board.open) {
        float offset=y-(height*.5f-152),col=x-width*.5f+420;
        if (clicks && clicks!=2) board.pressed=-1;
        if (col<6 || col>=834) return 0;
        if (offset>=-43 && offset<-3 && col<664) {
            if (clicks==1) board.ScoreList::refresh(game(),col<80 ? board.Default : col<500 ? board.Name : board.Points);
            return 1;
        }
        if (offset>=406 && offset<450 && col>=330 && col<510) {
            if (clicks) board.key(col<420 ? MP_LEFT : MP_RIGHT);
            return 1;
        }
        if (offset<0 || offset>=board.Rows*board.Step) return 0;
        int row=board.first()+int(offset/board.Step);
        if (row>=board.count) return 0;
        if (board.click(game(),row,clicks)) board.key(MP_ACCEPT);
        return 1;
    }
    auto& g=game();
    auto& d=g.dialog;
    if (d.id>=0) {
        DialogLayout a(d,width,height);
        if (x<a.x || x>=a.x+a.w || y<a.y || y>=a.y+a.h) return 0;
        if (y>=a.y+a.h-a.step) {
            bool accept=d.yes[0] && (!d.no[0] || x<a.x+a.w*.5f);
            if (!(accept ? d.yes[0] : d.no[0])) return 0;
            if (clicks) mp_keypress(accept ? MP_ACCEPT : MP_BACK,0);
            return 1;
        }
        int row=int(floorf((y-a.top+2)/a.step))-a.header;
        if (!d.list() || row<0 || row>=a.rows) return 0;
        if (clicks) d.row=a.start+row;
        if (clicks>1) mp_keypress(MP_ACCEPT,0);
        return 1;
    }
    if (const auto* m=g.menu()) {
        ServerMenuLayout a(*m,width,height);
        if (x<a.x+4 || x>=a.x+a.w-4 || y<a.top || y>=a.top+m->rows*a.step) return 0;
        int row=int((y-a.top)/a.step);
        if (!m->enabled(row) || y-a.top-row*a.step>=a.step-2) return 0;
        g.menuRow=row;
        if (clicks) mp_keypress(MP_ACCEPT,0);
        return 1;
    }
    // CTextDrawSelection::UpdateHovered visits IDs in ascending order.
    g.focus=-1;
    for (int i=g.labels.size()-1;i>=0;--i) {
        const auto& l=g.labels[i];
        if (l.id<0 || !l.selectable) continue;
        auto a=pc_textdraw::layout(l,width,height);
        if (x<a.x || x>=a.x+a.w || y<a.y || y>=a.y+a.h) continue;
        if (g.focus<0 || l.id>g.labels[g.focus].id) g.focus=i;
    }
    if (g.focus<0) return 0;
    if (clicks) mp_keypress(MP_ACCEPT,0);
    return 1;
}
static void drawInterface(float width,float height) {
    auto& g=game();
    // Pool slots are recycled independently of global and per-player IDs.
    static uint16_t byId[mp::Session::MaxLabels];
    int high=-1;
    for (int i=0;i<g.labels.size();i++) {
        const int id=g.labels[i].id;
        if (id<0) continue;
        byId[id]=i+1;
        if (id>high) high=id;
    }
    for (int id=0;id<=high;id++) {
        if (!byId[id]) continue;
        int i=byId[id]-1;
        byId[id]=0;
        auto& l=g.labels[i];
        bool selected=g.selecting && g.focus==i;
        glDisable(GL_TEXTURE_2D);
        auto bounds=pc_textdraw::layout(l,width,height,true,selected,g.highlight);
        if (l.image() && bounds.h>0 && bounds.w>0)
            preview::draw(l,bounds.x,bounds.y,bounds.w,bounds.h,selected ? g.highlight : textRGB(l.colour));
    }
    if (streamPrompt()) {
        float x=width*.5f-350,y=height*.5f;
        glDisable(GL_TEXTURE_2D);
        box(x,y-102,700,204,0x0d1721);
        box(x+10,y+35,330,57,0x14624f);
        box(x+360,y+35,330,57,0x722f39);
        pc_menu_text("Allow this audio source?",x+20,y-88,25,0x72efd0);
        const char* origin=g.stream.origin;
        float size=fminf(22,660*22/fmaxf(1,pc_text_width(origin,22)));
        pc_menu_text(origin,x+20,y-46,size,0xffffff);
        pc_menu_text("This shares your IP with the source. Choice lasts until disconnect.",x+20,y-5,16,0xc8d3e0);
        pc_menu_text("Accept   Allow source",x+30,y+50,20,0xffffff);
        pc_menu_text("Back   Block streams",x+380,y+50,20,0xffffff);
        return;
    }
    auto& d=g.dialog;
    if (d.id<0) {
        if (const auto* m=g.menu()) drawServerMenu(*m,g.menuRow,width,height);
        return;
    }
    const DialogLayout layout(d,width,height);
    const auto& [size,step,w,x,h,y,top,start,rows,header,total,columns,cells,lines]=layout;
    glDisable(GL_TEXTURE_2D);
    box(x,y,w,h,0x0d1721);
    box(x,y,w,3,0x63e8b4);
    auto caption=[&](const char* text,float left,float baseline,float available,unsigned colour,bool center=false) {
        const char* end=text+strlen(text);
        float span=dialogWidth(text,end,layout.size);
        float scale=fmaxf(.75f,fminf(1,available/fmaxf(1,span)));
        if (center) left+=(available-fminf(available,span*scale))*.5f;
        dialogText(text,end,left,baseline,layout.size*scale,available,colour);
    };
    caption(d.title,x+18,y+7,w-36,0x77efc4);
    if (header) layout.tableRow(d.body,top,0xf2cc81);
    if (total>rows) {
        glDisable(GL_TEXTURE_2D);
        const float track=step*rows;
        box(x+w-7,top+header*step,3,track,0x284e68);
        box(x+w-7,top+header*step+track*start/total,3,track*rows/total,0x77efc4);
    }
    for (int i=0;i<rows;i++) {
        float b=top+(i+header)*step;
        if (d.list() && i+start==d.row) {
            glDisable(GL_TEXTURE_2D);
            box(x+8,b-2,w-16,step,0x284e68);
        }
        if (d.list()) layout.tableRow(d.line(i+start+header),b,0xffffff);
        else {
            auto line=lines[(i+start)%8];
            dialogText(line.begin,line.end,x+18,b,size,w-40,line.colour);
        }
    }
    if (d.input()) {
        float b=y+h-step*2.5f;
        glDisable(GL_TEXTURE_2D);
        box(x+12,b,w-24,step,0x243847);
#ifdef __vita__
        if (!*mp_draft()) pc_menu_text("SELECT   Open keyboard",x+18,b+2,size,0xffffff);
        else
#endif
        drawDraft(x+18,b+2,size,w-40);
    }
    if (!d.no[0] || !d.yes[0]) {
        const char* label=d.yes[0] ? d.yes : d.no;
        caption(label,x+18,y+h-step,w-36,d.yes[0] ? 0x77efc4 : 0xd8dfe8,true);
    } else {
        caption(d.yes,x+18,y+h-step,w*.5f-36,0x77efc4,true);
        caption(d.no,x+w*.5f+18,y+h-step,w*.5f-36,0xd8dfe8,true);
    }
}
static void connectionScreen(float width,float height) {
    auto& g=game();
    const float size=height<600 ? 14 : 18;
    float y=24;
    auto line=[&](const char* text,unsigned color=0xffffff) {
        pc_menu_text(text,24,y+2,size,0);
        pc_menu_text(text,22,y,size,color);
        y+=size*1.9f;
    };
    line("Multiplayer started. Only open.mp servers are supported.",0xbddcff);
    if (pendingJoin) {
        line("Loading San Andreas...");
        return;
    }
    char text[112];
    if (g.phase==Phase::Retry) {
        snprintf(text,sizeof text,"Connection lost. Retrying %.56s:%s (%u/3)...",config.ip,config.port,g.retries);
        line(text,0xffcc88);
        return;
    }
    if (g.restarting) {
        line("The server is restarting the game mode...",0xffcc88);
        return;
    }
    snprintf(text,sizeof text,"Connecting to %.65s:%s...",config.ip,config.port);
    line(text);
    if (g.ompEncrypted()) line("open.mp packet encryption active (receive only).",0x9af29a);
    if (g.phase>=Phase::Joining) line("Connected. Joining the game...");
    if (g.phase>=Phase::LoadingClass) {
        snprintf(text,sizeof text,"Connected as %s (ID: %u).",g.nickname(g.id),g.id);
        line(text,0x9af29a);
    }
    if (g.downloads.stage!=mp::Downloads::Idle) {
        line("Checking server models...");
        return;
    }
    if (mp_modal()) return;
    if (g.spectating) { line("Spectating"); return; }
    if (g.phase==Phase::ClassDenied) {
        line(g.classes>1 ? "Class unavailable. Choose another class or retry." :
                           "Waiting for server. Confirm to retry.");
        return;
    }
    if (g.phase==Phase::LoadingClass) line("Requesting class...");
    if (g.phase==Phase::Spawning) line("Spawning...");
    if (g.phase!=Phase::Selecting) return;
    snprintf(text,sizeof text,"<   Class %u / %u     Skin %u   >",g.index+1,g.classes,g.spawn.skin);
#ifdef __ANDROID__
    const char* hint="Tap sides to change class     Tap center to spawn";
#elif defined(__3DS__)
    const char* hint="D-Pad  Change class     A  Spawn     B  Back";
#elif defined(__vita__)
    const char* hint="D-Pad  Change class     X  Spawn     O  Back";
#else
    const char* hint="Left / Right  Change class     Enter  Spawn     Esc  Back";
#endif
    const float x=width*.5f;
    glDisable(GL_TEXTURE_2D);
    box(x-330,height-113,660,90,0x101923);
    pc_menu_text(text,x-pc_text_width(text,20)*.5f,height-105,20,0xffca72);
    pc_menu_text(hint,x-pc_text_width(hint,16)*.5f,height-65,16,0xffffff);
}

void Scoreboard::draw(float width,float height) const {
    const float x=width*.5f-420,y=height*.5f-254;
    glDisable(GL_TEXTURE_2D);
    box(x,y,840,508,0x101922);
    box(x,y,840,5,0x63dfba);
    char text[96];
    snprintf(text,sizeof text,"open.mp    %.62s:%s",config.ip,config.port);
    pc_menu_text(text,x+22,y+18,22,0xf0f4fa);
    snprintf(text,sizeof text,"%d PLAYERS",count);
    pc_menu_text(text,x+640,y+20,18,0x6defbe);
    box(x+6,y+59,828,40,0x213444);
    pc_menu_text("ID",x+23,y+67,17,order==Default ? 0x6defbe : 0xbdd3e4);
    pc_menu_text("PLAYER",x+96,y+67,17,order==Name ? 0x6defbe : 0xbdd3e4);
    pc_menu_text("SCORE",x+516,y+67,17,order==Points ? 0x6defbe : 0xbdd3e4);
    pc_menu_text("PING (ms)",x+680,y+67,17,0xbdd3e4);
    for (int i=first();i<count && i<first()+Rows;i++) {
        unsigned id=ids[i];
        const auto& s=game().scores[id];
        float top=y+102+(i-first())*Step;
        glDisable(GL_TEXTURE_2D);
        box(x+6,top,828,Step-2,confirmed && i==selected ? 0x254f59 : i%2 ? 0x162431 : 0x101922);
        if (confirmed && i==selected) box(x+6,top,5,Step-2,0x6defbe);
        snprintf(text,sizeof text,"%u",id);
        pc_menu_text(text,x+23,top+6,18,0xbdd3e4);
        snprintf(text,sizeof text,"%s",game().nickname(id));
        float size=fminf(19,398.f*19/fmaxf(1,pc_text_width(text,19)));
        pc_menu_text(text,x+96,top+6,size,s.rgb ? s.rgb : 0xffffff);
        if (s.known) snprintf(text,sizeof text,"%d",int(s.points));
        else strcpy(text,"-");
        pc_menu_text(text,x+516,top+6,17,0xffffff);
        if (s.known) snprintf(text,sizeof text,"%u",unsigned(s.pingMs));
        pc_menu_text(text,x+680,top+6,17,0xffffff);
    }
    glDisable(GL_TEXTURE_2D);
    box(x,y+508,840,44,0x213444);
    snprintf(text,sizeof text,"<  %d / %d  >",first()/Rows+1,(count+Rows-1)/Rows);
    pc_menu_text(text,x+350,y+521,18,0xffffff);
    const auto& local=game().traffic;
    snprintf(text,sizeof text,"LOCAL   TX %u   RX %u",unsigned(local.sent),unsigned(local.received));
    pc_menu_text(text,x+10,y+523,fminf(15.f,325.f*15/fmaxf(1,pc_text_width(text,15))),0x6defbe);
    const auto& server=game().serverStats;
    if (server.valid && previousTick-server.time<15000) {
        snprintf(text,sizeof text,"SERVER   TX %u   RX %u",server.sent,server.received);
        pc_menu_text(text,x+480,y+523,fminf(15.f,350.f*15/fmaxf(1,pc_text_width(text,15))),0x6defbe);
    }
}
void DirectoryPanel::draw(float width,float height) {
    glPushMatrix();
    float zoom=fminf(1,width/890);
    glTranslatef(width*.5f-440*zoom,height*.5f-256*zoom,0);
    glScalef(zoom,zoom,1);
    glDisable(GL_TEXTURE_2D);
    box(0,0,880,512,0x0d1721);
    box(0,0,880,4,0x6defbe);
    auto label=[](const char* s,float x,float y,float max,float font,unsigned color) {
        char buf[96];
        snprintf(buf,sizeof buf,"%.95s",s);
        unsigned n=strlen(buf);
        while (n && pc_text_width(buf,font)>max) buf[--n]=0;
        pc_menu_text(buf,x,y,font,color);
    };
    char text[128];
    pc_menu_text("SERVER BROWSER   OPEN.MP ONLY",19,12,20,0xffca72);
    snprintf(text,sizeof text,"%u / %u SERVERS",visibleCount,size);
    pc_menu_text(text,622,15,15,0xbad1df);
    const char* tabs[]={"INTERNET","LAN","FAVORITES","HISTORY","DIRECT CONNECT"};
    for (int i=0;i<5;i++) {
        glDisable(GL_TEXTURE_2D);
        box(12+i*170,48,168,35,i==tab ? 0x23555b : 0x1b2c3b);
        pc_menu_text(tabs[i],21+i*170,55,14,i==tab ? 0x6defbe : 0xd2dee8);
    }
    snprintf(text,sizeof text,"SEARCH   %s%s",*filter ? filter : searching ? "" : "ALL",searching ? "_" : "");
    label(text,20,93,425,15,focus<0 && !control ? 0x6defbe : 0xffffff);
    const char* sortName=sort==1 ? "SORT   NAME" : sort==2 ? "SORT   PING" :
        tab==Internet ? "SORT   PLAYERS" : "SORT   DEFAULT";
    pc_menu_text(sortName,466,93,15,focus<0 && control==1 ? 0x6defbe : 0xbad1df);
    pc_menu_text("REFRESH",734,93,15,focus<0 && control==2 ? 0x6defbe : 0xbad1df);
    glDisable(GL_TEXTURE_2D);
    box(12,123,852,29,0x24384a);
    pc_menu_text("SERVER",22,127,14,0xaac7db);
    pc_menu_text("PLAYERS",373,127,14,0xaac7db);
    pc_menu_text("PING",490,127,14,0xaac7db);
    pc_menu_text("MODE",568,127,14,0xaac7db);
    pc_menu_text("LANGUAGE",726,127,14,0xaac7db);
    const unsigned first=focus<0 ? 0 : (focus/Rows)*Rows;
    for (unsigned i=first;i<first+Rows && i<visibleCount;i++) {
        auto& e=entry(order[i]);
        int y=154+(i-first)*34;
        bool selected=int(i)==focus;
        glDisable(GL_TEXTURE_2D);
        box(12,y,852,33,selected ? 0x24515a : i%2 ? 0x152331 : 0x111c27);
        if (selected) box(12,y,4,33,0x6defbe);
        snprintf(text,sizeof text,"%.95s:%s",address(order[i]),e.port);
        label(*e.info.name ? e.info.name : text,22,y+5,337,16,e.info.password ? 0xffca72 : 0xffffff);
        if (e.info.capacity) snprintf(text,sizeof text,"%u/%u",e.info.players,e.info.capacity);
        else strcpy(text,"-");
        label(text,373,y+5,109,16,0xffffff);
        if (e.ping>=0) snprintf(text,sizeof text,"%d",e.ping);
        else strcpy(text,"-");
        label(text,490,y+5,70,16,0x6defbe);
        label(e.info.mode,568,y+5,146,15,0xbad1df);
        label(e.info.language,726,y+5,134,15,0xbad1df);
    }
    if (!visibleCount) {
        const char* empty=tab==Internet && state==dir::Loading ? "LOADING OPEN.MP SERVERS..." :
            tab==Internet && state==dir::Failed ? "SERVER LIST UNAVAILABLE   /   TRY REFRESH OR DIRECT CONNECT" :
            *filter ? "NO MATCHING SERVERS" : tab==Saved ? "SELECT A SERVER AND CHOOSE ADD FAVORITE" : "NO RECENT SERVERS";
        pc_menu_text(empty,26,195,16,0xffca72);
    } else if (focus>=0) {
        const auto& e=entry(order[focus]);
        snprintf(text,sizeof text,"%.50s:%s    %s%s",address(order[focus]),e.port,e.info.password ? "LOCKED   " : "",
                 tab==Internet && state==dir::Cached ? "CACHED LIST" : "");
        label(text,20,437,600,15,0xffca72);
        snprintf(text,sizeof text,"PAGE %u / %u",first/Rows+1,(visibleCount+Rows-1)/Rows);
        pc_menu_text(text,649,437,15,0xaac7db);
    }
    const char* help=searching ? "TYPE OR CHANGE WITH ARROWS    DELETE    OK DONE" :
        focus<0 ? "LEFT RIGHT   CHOOSE TOOL     OK   APPLY     DOWN   LIST" :
        "LEFT RIGHT   TABS     UP DOWN   SELECT     OK   DETAILS     BACK   EXIT";
    pc_menu_text(help,20,477,14,0xbad1df);
    glPopMatrix();
}

static void drawDeaths(float width,float height) {
    // CDeathWindow::Draw uses five fixed rows, with the newest at the bottom.
    const pc_mp_ui::DeathLayout a(width,height,16+chatUI.font);
    float y=height*.30f;
    for (const auto& line:game().deaths) {
        if (*line.victim) {
            auto text=[&](const char* s,float x,float size,unsigned rgb) {
                pc_menu_text(s,x+1,y+2,size,0);
                pc_menu_text(s,x,y,size,rgb);
            };
            char left[28],right[28],fallback[16];
            const float span=a.fit(left,*line.killer ? line.killer : line.victim);
            text(left,a.center-a.causeWidth*.5f-6-span,a.size,*line.killer ? line.killerRGB : line.victimRGB);
            if (*line.killer) {
                a.fit(right,line.victim);
                text(right,a.center+a.causeWidth*.5f+6,a.size,line.victimRGB);
            }
            const char* cause=nullptr;
            switch (line.weapon) {
            case 49: cause="Vehicle"; break;
            case 51: cause="Explosion"; break;
            case 53: cause="Drowning"; break;
            case 54: cause="Fall"; break;
            case 255: cause="Death"; break;
            default:
                cause=pc_weapons::weaponLabel(line.weapon);
                if (!cause) {
                    snprintf(fallback,sizeof fallback,"Weapon %u",unsigned(line.weapon));
                    cause=fallback;
                }
            }
            const float w=pc_text_width(cause,a.size);
            text(cause,a.center-fminf(w,a.causeWidth)*.5f,a.size*fminf(1,a.causeWidth/fmaxf(1,w)),0xffca72);
        }
        y+=a.step;
    }
}
void mp_draw(float width, float height) {
    if (mp_connecting()) {
        connectionScreen(width,height);
        if (game().live()) drawInterface(width,height);
        return;
    }
    if (onlineMap.open) return onlineMap.draw(width,height);
    if (onlineShop.open) return onlineShop.draw(width,height);
    if (board.open) return board.draw(width,height);
    if (mp_playing()) {
        // World rendering has already restored the chase camera.
        mp_camera saved;
        const bool fixed=activeView && mp_fixed_view(activeView,&saved);
        const float focal=editorFocal(height,fixed);
        drawWorldText(width,height,focal);
        drawTags(width,height,focal);
        drawGameText(width,height);
        if (mp_object_editor()) drawEditor(width,height,focal);
        if (fixed) mp_restore_view(activeView,&saved);
        drawChat(width,height);
        if (!mp_modal()) drawDeaths(width,height);
        if (!mp_dead() && game().choosingClass() && !mp_spectating() && !mp_modal())
            pc_menu_text("Change class after death",30,54,14,0xffca72);
        if (mp_dead() && !mp_spectating() && !mp_modal())
            pc_menu_text(game().choosingClass() ? "Returning to class selection" : "Jump to change class",
                         width*.5f-90,height*.75f,16,0xffca72);
        drawInterface(width,height);
#ifdef __3DS__
        pc_menu_text("SELECT CHAT   UP+SELECT PLAYERS   START LEAVE",30,32,15,0x6defbe);
#elif defined(__vita__)
        pc_menu_text("SELECT CHAT   UP+SELECT PLAYERS   START LEAVE", 132, 32, 15, 0x6defbe);
#elif defined(__SWITCH__)
        pc_menu_text("MINUS CHAT   UP+MINUS PLAYERS   PLUS LEAVE", 30, 32, 12, 0x6defbe);
#else
        pc_menu_text("T CHAT   TAB PLAYERS   M MAP   F4 CLASS   SHIFT+F4 LEAVE", 30, 32, 12, 0x6defbe);
#endif
        return;
    }
    if (!mp_visible())
        return;
    if (directoryPanel.open) return directoryPanel.draw(width,height);
    glPushMatrix();
    glTranslatef(width/2-360,height/2-255,0);
    glDisable(GL_TEXTURE_2D);
    box(0,0,720,510,0x101923);
    box(0,0,720,5,0x6defbe);
    const auto& b=browser;
    const bool fav=b.page==mp::Browser::Favorites;
    char line[160];
    pc_menu_text(b.page==mp::Browser::Editor ? "SERVER BROWSER   OPEN.MP ONLY" :
                 fav ? "FAVORITES" : "SERVER PLAYERS",24,15,21,0xffca72);
    if (b.page!=mp::Browser::Editor) {
        unsigned count=fav ? b.rows() : client().count;
        snprintf(line,sizeof line,"%u %s",count,count==1 ? "ENTRY" : "ENTRIES");
        pc_menu_text(line,530,20,16,0x6defbe);
        if (!count) {
            const char* empty="PLAYER LIST UNAVAILABLE";
            if (fav) empty="ADD A FAVORITE IN THE SERVER BROWSER";
            else if (client().playerStatus()==mp::State::Online) empty="NO PLAYERS ONLINE";
            else if (client().playerStatus()==mp::State::Waiting) empty="REQUESTING PLAYERS...";
            pc_menu_text(empty,24,85,18,0xffffff);
        }
        unsigned start=b.selected/b.Rows*b.Rows;
        for (unsigned i=start;i<count && i<start+b.Rows;i++) {
            int y=62+42*(i-start);
            glDisable(GL_TEXTURE_2D);
            box(18,y-6,684,39,i==b.selected ? 0x254f59 : 0x162431);
            if (fav) {
                int index=b.favoriteAt(i);
                const char* ip=index<0 ? b.local.ip : b.favorites[index].ip;
                const char* port=index<0 ? b.local.port : b.favorites[index].port;
                snprintf(line,sizeof line,"%.29s:%s",ip,port);
                pc_menu_text(line,34,y,18,0xffffff);
                if (!i) pc_menu_text(b.localOnline ? "LOCAL ONLINE" : "LOCAL",310,y,13,0x6defbe);
                if (index>=0 && *b.favorites[index].password) pc_menu_text("PASSWORD SAVED",480,y,14,0xffca72);
            } else {
                const auto& p=client().players[i];
                pc_menu_text(p.name,34,y,17,0xffffff);
                snprintf(line,sizeof line,"%d",int(p.score));
                pc_menu_text(line,505,y,17,0x6defbe);
            }
        }
        if (!fav) pc_menu_text("SCORE",507,43,11,0x9fbed8);
        pc_menu_text(fav ? "OK  SELECT     DELETE  REMOVE     BACK  RETURN" :
                     "OK  REFRESH     BACK  RETURN",24,448,15,0x9fbed8);
        pc_menu_text("LEFT / RIGHT   CHANGE PAGE",24,477,13,0xbecfde);
        glPopMatrix();
        return;
    }
    int index=b.find(config);
    bool remembered=index>=0 && *b.favorites[index].password;
    const char* labels[]={"SERVER ADDRESS","PORT","NICKNAME",client().active() ? "STOP REFRESH" : "CHECK SERVER",
                          "JOIN GAME","PASSWORD","REMEMBER PASSWORD",index>=0 ? "REMOVE FAVORITE" : "ADD FAVORITE",
                          "FAVORITES","PLAYER LIST","0.3.DL DOWNLOADS","TEXT ENCODING","OMP ENCRYPTION"};
    char masked[33]{},total[20];
    snprintf(total,sizeof total,"%u / %d",b.count,b.Capacity);
    memset(masked,'x',strlen(b.password));
    if (editing && b.reveal && row==Password) masked[cursor]=b.password[cursor];
    const char* encodings[]={"CP1250 CENTRAL EUROPE","CP1251 CYRILLIC","CP1252 WESTERN"};
    unsigned skip=editing && !row && cursor>19 ? cursor-19 : 0;
    char address[23];
    snprintf(address,sizeof address,"%.22s",config.ip+skip);
    const char* values[]={address,config.port,config.nick,"","",masked,remembered ? "ON" : "OFF","",total,"",config.publicDL ? "PUBLIC HTTP(S)" : config.dl ? "ON / SAME HOST" : "OFF",encodings[b.codepage-1250],config.ompEncryption ? "REQUIRED" : "OFF"};
    for (unsigned i=0;i<MenuCount;i++) {
        int y=54+EditorStep*i;
        if (row==i) {
            glDisable(GL_TEXTURE_2D);
            box(16,y-5,688,EditorStep-1,0x263d50);
            box(16,y-5,5,EditorStep-1,0x6defbe);
        }
        pc_menu_text(labels[i],32,y,16,row==i ? 0x6defbe : 0xd1dfef);
        pc_menu_text(values[i],320,y,16,0xffffff);
        if (editing && row==i) {
            glDisable(GL_TEXTURE_2D);
            box(320+pc_text_width(values[i],16,cursor-skip),y+17,11,2,0xffca72);
        }
    }
    pc_menu_text(b.checkingLocal ? "CHECKING LOCALHOST" : status(),24,388,15,0xffca72);
    if (client().status()==mp::State::Online) {
        const auto& info=client().info();
        const auto allowed=client().allowedClients();
        const auto artwork=client().serverArtwork();
        snprintf(line,sizeof line,"%u/%u   %u ms   %s%s%s%s   %s   %s",info.players,info.capacity,info.replyMs,
                 info.password ? "LOCKED   " : "",
                 allowed==mp::AllowedClients::Both ? "0.3.7 + DL   " :
                 allowed==mp::AllowedClients::DL ? "0.3.DL   " :
                 allowed==mp::AllowedClients::Classic ? "0.3.7   " : "",
                 artwork==mp::Artwork::On ? "ART ON   " : artwork==mp::Artwork::Off ? "ART OFF   " : "",
                 client().serverVersion(),info.mode,info.language);
        for (size_t n=strlen(line);n && pc_text_width(line,13)>590;) line[--n]=0;
        pc_menu_text(info.name,320,388,14,0xffffff);
        pc_menu_text(line,24,416,13,0x9fbed8);
    }
#ifdef __3DS__
    const char* help=editing?"LEFT RIGHT MOVE   UP DOWN CHANGE   Y DELETE":"UP DOWN SELECT   A OK   B BACK";
#elif defined(__vita__)
    const char* help=editing?"LEFT RIGHT MOVE   UP DOWN CHANGE   SQUARE DELETE":"UP DOWN SELECT   CROSS OK   CIRCLE BACK";
#elif defined(__SWITCH__)
    const char* help="D-PAD SELECT   PLUS OK";
#else
    const char* help=editing?"TYPE   ARROWS MOVE   BACKSPACE DELETE   ENTER DONE":"UP DOWN SELECT   ENTER OK   ESC BACK";
#endif
    pc_menu_text(help,24,449,14,0xbecfde);
    const char* note="ONLY JOIN GAME SENDS YOUR NICKNAME";
    if (row==JoinGame && !b.checkingLocal && client().status()==mp::State::Online) {
        const auto allowed=client().allowedClients();
        if (!config.dl && allowed==mp::AllowedClients::DL)
            note=client().serverArtwork()==mp::Artwork::Off ? "SERVER LISTS 0.3.DL / ARTWORK OFF / 0.3.7 MAY WORK" :
                 "SERVER LISTS ONLY 0.3.DL / CHECK 0.3.DL DOWNLOADS";
        else if (config.dl && allowed==mp::AllowedClients::Classic)
            note="SERVER LISTS ONLY 0.3.7 / TURN OFF 0.3.DL DOWNLOADS";
        else if (!config.dl && allowed==mp::AllowedClients::Both && client().serverArtwork()==mp::Artwork::On)
            note="0.3.7 ACCEPTED / ENABLE 0.3.DL FOR CUSTOM MODELS";
    }
    if (row==DownloadMode) note="CUSTOM SKINS AND OBJECTS / HTTP(S) / UP TO 128 MIB";
    if (row==OmpEncryption) note="SERVER TO CLIENT ONLY / DOES NOT PROTECT PASSWORDS";
    if (row==Codepage) note="MATCH THE SERVER LANGUAGE FOR CHAT AND DIALOGS";
    if (!row) note="ENTER AN IPV4 ADDRESS OR HOSTNAME WITH OPTIONAL PORT";
    if (row==Remember) note=*b.password ? "SAVES IN PLAIN TEXT FOR THIS FAVORITE ONLY" : "ENTER A PASSWORD FIRST";
    if ((row==Favorite || row==Remember) && index<0 && b.count==b.Capacity) note="FAVORITES FULL";
    if (row==Password && remembered) note="CHANGES WILL UPDATE THE SAVED PASSWORD";
    pc_menu_text(saveError ? "SAVE FAILED" : note,24,479,12,saveError ? 0xff7466 : 0x9fbed8);
    glPopMatrix();
}
