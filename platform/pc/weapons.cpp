#include "game/combat_rules.h"
#include "platform/pc/audio.h"
#include "platform/pc/street.h"
#include "src/multiplayer/hit.h"
#include "game/world.h"
#include "platform/pc/parachute.h"
#include "platform/pc/heavy.h"
#include "platform/pc/jetpack.h"
#include "platform/pc/pickup_render.h"
#include "platform/pc/weapons.h"
#include "platform/pc/drive_aim.h"
#include <initializer_list>
#include "platform/pc/weapon_pose.h"
#include "platform/pc/vehicle_pose.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/police.h"
#include "platform/pc/scm.h"
#include "audio/aeweaponaudio.h"
#include "audio/aeaudio.h"
#include "audio/aebankloader.h"
#include "audio/aesoundmanager.h"
#include "audio/audioengine.h"
#include "game/animstore.h"
#include "game/collision.h"
#include "game/player.h"
#include "game/particles.h"
#include "game/scm_vm.h"
#include <GL/gl.h>
#include "mesh_draw.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>

namespace pc_weapons {
namespace {
// CWeaponInfo standard skill. Times are 60 Hz steps, totals include the magazine.
struct Gun : combat_rules::Stats {
    const char *label,*model,*block,*fire,*reload;
};
constexpr Gun guns[]={
    {combat_rules::stats(22),"PISTOL","colt45","colt45.ifp","colt45_fire","colt45_reload"},
    {combat_rules::stats(23),"SILENCED","silenced","silenced.ifp","Silence_fire","Silence_reload"},
    {combat_rules::stats(24),"DEAGLE","desert_eagle","python.ifp","python_fire","python_reload"},
    {combat_rules::stats(25),"SHOTGUN","chromegun","shotgun.ifp","shotgun_fire",nullptr},
    {combat_rules::stats(26),"SAWNOFF","sawnoff","colt45.ifp","colt45_fire","sawnoff_reload"},
    {combat_rules::stats(27),"SPAS-12","shotgspa","buddy.ifp","buddy_fire","buddy_reload"},
    {combat_rules::stats(28),"UZI","micro_uzi","colt45.ifp","colt45_fire","colt45_reload"},
    {combat_rules::stats(29),"MP5","mp5lng","uzi.ifp","UZI_fire","UZI_reload"},
    {combat_rules::stats(32),"TEC-9","tec9","colt45.ifp","colt45_fire","colt45_reload"},
    {combat_rules::stats(30),"AK-47","ak47","rifle.ifp","RIFLE_fire","RIFLE_load"},
    {combat_rules::stats(31),"M4","m4","rifle.ifp","RIFLE_fire","RIFLE_load"},
    {combat_rules::stats(33),"RIFLE","cuntgun","sniper.ifp","WEAPON_sniper",nullptr},
    {combat_rules::stats(34),"SNIPER","sniper","sniper.ifp","WEAPON_sniper",nullptr},
    {combat_rules::stats(38),"MINIGUN","minigun","flame.ifp","FLAME_fire",nullptr},
    {combat_rules::stats(35),"RPG","rocketla","rocket.ifp","RocketFire",nullptr},
    {combat_rules::stats(36),"HEATSEEKER","heatseek","rocket.ifp","RocketFire",nullptr},
    {combat_rules::stats(37),"FLAMETHROWER","flame","flame.ifp","FLAME_fire",nullptr},
    {combat_rules::stats(39),"SATCHEL","satchel","grenade.ifp","WEAPON_throw",nullptr},
    {combat_rules::stats(41),"SPRAY CAN","spraycan","spraycan.ifp","spraycan_fire",nullptr},
    {combat_rules::stats(40),"DETONATOR","bomb",nullptr,nullptr,nullptr}
};
constexpr int Count=sizeof guns/sizeof *guns;
// CTaskSimpleHoldEntity uses the hand bone, independent of the weapon slot.
struct Prop { unsigned action; const char *model,*txd; int bone; };
constexpr Prop props[]={
    {2,"jetpack","jetpack",3},
    {11,"cellphone","cellphone",24},
    {20,"cj_beer_b_2","cj_bar",24},
    {21,"cj_ciggy","player_props",24},
    {22,"dyn_beer_1","break_bar",24},
    {23,"cj_pint_glass","cj_bar",24},
    {24,"handcuffs01","police_things",24}
};
// The remaining default.ide weapon models are not part of the firing set.
struct PickupMesh { int id; const char* name; };
constexpr PickupMesh pickupMeshes[]={
#include "platform/pc/pickup_meshes.inc"
};
constexpr int PropStart=Count+2, PickupStart=PropStart+int(sizeof props/sizeof *props);
constexpr int AssetCount=PickupStart+int(sizeof pickupMeshes/sizeof *pickupMeshes);
original_world extra{};
struct Assets {
    dff_model mesh;
    dff_geometry* body;
    float muzzle[3];
    GLuint texture;
    animstore::Clip *fire,*reload,*duckFire,*duckReload,*poorFire,*proDuck,*copFire;
} assets[AssetCount];
animstore::Clip* driveClips[2][4]{};
static animstore::Clip* driveClip(float yaw,bool right) {
    // CTaskSimpleGangDriveBy::GetDriveByAnimId. Cross-cabin shots
    // use the opposite seat's over-roof animation.
    const int dir=fabsf(yaw)<.78539816f ? 0 : fabsf(yaw)>2.3561945f ? 2 : yaw>0 ? 1 : 3;
    return driveClips[right][dir];
}
int heldMesh(int t) {
    if (mp_playing() && t==4) return Count;
    if (mp_playing() && t==16) return Count+1;
    for (int i=0;i<Count;i++) if (guns[i].type==t) return i;
    return -1;
}
int job;
int indexOf(int t) {
    for (int i=0;i<Count;++i) if (guns[i].type==t) return i;
    return -1;
}
struct Loadout {
    scm::Inventory inv;
    int savedWeapon=-1,jetWeapon=0;
    int rounds[Count];
    // YOLO alternates outside the single SCM slot. Zero means absent,
    // one means owned with an empty reserve and magazine.
    int parked[Count];
} active,backup;
struct Drop { float x,y,z; int type,count,life; } drops[16];
int cooldown,loading,duration,hold,fireAge=-1,fireDuration;
constexpr int HoldTicks=27;
bool yolo,sight,freeAim,sprinting;
// CWeaponInfo::LoadWeaponData, columns C/O/P/R and Z (hex flags).
struct Mobility {
    float speed,targetRange;
    unsigned threshold,flags;
    FireLoop standing,duck;
};
Mobility mobility[Count][4];
void loadMobility(original_world& world) {
    memset(mobility,0,sizeof mobility);
    char path[PATH_MAX];
    if (!gamefiles_resolve(&world.files,"data/weapon.dat",path)) return;
    FILE* file=fopen(path,"rb");
    if (!file) return;
    char line[512];
    while (fgets(line,sizeof line,file)) {
        int model,level;
        Mobility m{};
        if (sscanf(line," $ %*s %*s %f %*s %d %*s %*s %*s %*s %*s %*s %*s %*s %d %u %*s %f %d %d %d %d %d %d %*s %x",
                   &m.targetRange,&model,&level,&m.threshold,&m.speed,
                   &m.standing.start,&m.standing.end,&m.standing.fire,
                   &m.duck.start,&m.duck.end,&m.duck.fire,&m.flags)!=12 ||
            unsigned(level)>=4 || !(m.speed>0 && m.speed<=4)) continue;
        int type=model==372 ? 32 : model>=357 && model<=365 ? model-324 :
                 model>=355 && model<=356 ? model-325 :
                 model>=346 && model<=353 ? model-324 : -1;
        for (int i=0;i<Count;i++) if (guns[i].type==type) mobility[i][level]=m;
    }
    fclose(file);
}
float aimYaw,aimPitch,raise;
int meleeTarget;
bool vehicleAim;
float cameraEye[3];
int selected() { return indexOf(vehicleAim ? active.inv.at(4) : active.inv.selected); }
int clipSize(int i) {
    return guns[i].capacity*((!vehicleAim && twin(guns[i].type)) ? 2 : 1);
}
float muzzleHeight() { return vehicleAim ? .58f : player::isCrouching() ? .77f : 1.15f; }
bool available() {
    if (mp_playing()) return mp_game::weaponsAllowed() && vehicleAim==pc_car::current().occupied && !player::isSwimming() &&
        player::g.health>0 && !mp_typing() && !mp_modal() && !pc_vehicle_busy() && mp_game::controllable();
    return !player::isSwimming() && !pc_police::detained && player::g.health>0 &&
           (vehicleAim==pc_car::current().occupied) && !pc_vehicle_busy() && pc_scm::controlEnabled();
}
void sync() {
    auto& p=player::g;
    int i=selected();
    p.weaponType=vehicleAim ? active.inv.at(4) : active.inv.selected;
    p.weapon={};
    if (i<0) {
        if (mp_playing() && p.weaponType==16) p.weapon.total=active.inv.ammo(16);
        return;
    }
    int total=active.inv.ammo(p.weaponType);
    if (active.rounds[i]>clipSize(i)) active.rounds[i]=clipSize(i);
    if (active.rounds[i]>total) active.rounds[i]=total;
    p.weapon={nullptr,nullptr,active.rounds[i],total};
}
// CAEWeaponAudioEntity::PlayMiniGunFireSounds uses continuous stereo
// samples. Keep their lifetime separate from one-shot gunfire.
constexpr int MiniEvent=3800;
float miniTime;
pc_ped::State::Barrel localSpin;
void stopMini() {
    if (miniTime>0) aesound::cancelEvent(MiniEvent,aesound::OWNER_WEAPON);
    miniTime=0;
}
void miniFire() {
    miniTime=.09f;
    if (aesound::playing(MiniEvent,aesound::OWNER_WEAPON)) return;
    for (int side=0;side<2;side++) {
        aesound::Params sound{};
        sound.owner=aesound::OWNER_WEAPON;
        sound.event=MiniEvent;
        sound.bank=ae::BANK_GENRL_WEAPONS;
        sound.id=11+side;
        sound.x=side ? 1.f : -1.f;
        sound.volume=-6.f;
        sound.flags=aesound::SOUND_FRONT_END|aesound::SOUND_FORCED_FRONT;
        aesound::play(sound);
    }
}
void equip() {
    stopMini();
    localSpin={};
    meleeTarget=0;
    raise=0;
    cooldown=loading=duration=hold=fireDuration=0;
    fireAge=-1;
    sight=freeAim=sprinting=false;
    sync();
    if (selected()>=0 && audio::enabled()) aeweapon::prepare(player::g.weaponType);
}
void grantAll() {
    for (int i=0;i<Count;i++) {
        int t=guns[i].type;
        if (active.inv.at(scm::Inventory::slot(t))) active.parked[i]=501;
        else active.inv.give(t,500);
        active.rounds[i]=guns[i].capacity;
    }
    active.inv.give(46,1);
    active.inv.selected=22;
}
void reload() {
    int i=selected();
    if (i<0 || loading || active.rounds[i]>=clipSize(i) ||
        active.rounds[i]>=active.inv.ammo(guns[i].type)) return;
    duration=loading=combat_rules::reloadTicks(guns[i],pc_scm::rules().playerCombat.fastReload);
    auto& p=player::g;
    if (audio::enabled()) aeweapon::reload(guns[i].type,false,p.x,p.y,p.z+1);
}
static mp::HitFrame carFrame(const pc_car::Car& c) {
    return mp::HitFrame({c.x,c.y,c.z,c.heading*57.29578f,0,c.pitch,c.roll});
}
static void seatWorld(const pc_car::Car& car,unsigned seat,float height,float (&out)[3]) {
    pc_car::seatPoint(pc_car::modelFor(car.type),seat,out);
    out[2]+=height;
    carFrame(car).world(out);
    out[0]+=car.x; out[1]+=car.y; out[2]+=car.z;
}
void muzzlePoint(float (&out)[3]) {
    const auto& p=player::g;
    out[0]=p.x; out[1]=p.y; out[2]=p.z+muzzleHeight();
    if (!vehicleAim) return;
    const auto& car=pc_car::current();
    seatWorld(car,mp_playing() ? mp_game::seat() : car.doorSeat,muzzleHeight(),out);
}

// Road collision spheres extend across the glass. Only bypass a sphere
// when the ray enters this occupant's cabin between the sill and roof.
static bool throughWindow(const pc_car::Car& car,const float* a,const float* direction,float depth) {
    const auto& m=pc_car::modelFor(car.type);
    if (m.bike() || m.boat() || m.ide.type==2) return true;
    float o[]={a[0]-car.x,a[1]-car.y,a[2]-car.z};
    float d[]={direction[0],direction[1],direction[2]};
    auto frame=carFrame(car);
    frame.local(o); frame.local(d);
    const float width=fabsf(m.seat[0])+.43f;
    const float rear=m.hasRearSeat ? m.rearSeat[1]-.55f : m.seat[1]-.65f;
    float enter=0,leave=depth;
    auto slab=[&](int i,float lo,float hi) {
        if (fabsf(d[i])<.00001f) return o[i]>=lo && o[i]<=hi;
        float t=(lo-o[i])/d[i],u=(hi-o[i])/d[i];
        enter=fmaxf(enter,fminf(t,u));
        leave=fminf(leave,fmaxf(t,u));
        return enter<=leave;
    };
    if (!slab(0,-width,width) || !slab(1,rear,m.seat[1]+.72f)) return false;
    const float z=o[2]+enter*d[2];
    return z>m.seat[2]+.24f && z<m.roofZ;
}
// CPlayerPed::FindTargetPriority. Attack and arrest tasks are represented
// here by active combat poses and pursuing officers.
static float lockPriority(int h,const pc_ped::State& s) {
    const auto* combat=pc_ped::combatRules(h);
    if (combat && combat->priority) return 1.f;
    if (s.aiming || s.fired || s.motion==pc_ped::Counter ||
        (pc_police::officer(h) && player::g.wantedLevel)) return .8f;
    const auto& group=pc_scm::runtime().groups().entries[0];
    if (group.used && group.slot(h)>=0) return .05f;
    if (pc_ped::actorType(h)==8) return .06f;
    return s.missionOwned ? .25f : .1f;
}
bool lock(float& yaw,float& pitch,float range) {
    bool found=false;
    float best=0.f,sy=sinf(yaw),cy=cosf(yaw),cp=cosf(pitch),sp=sinf(pitch);
    float a[3]; muzzlePoint(a);
    for (int h=2;h<pc_police::Officer+pc_police::Capacity;h++) {
        auto* s=pc_ped::lookup(h);
        if (!s || s->health<=0 || s->motion==pc_ped::Seated || (s->rules&scm::EntityRules::NoTarget)) continue;
        float x=s->x-a[0],y=s->y-a[1],z=s->z+(s->duck ? .65f : 1.f)-a[2],d=sqrtf(x*x+y*y+z*z);
        if (d>range || d<.1f) continue;
        // CPlayerPed::EvaluateTarget. Keep the camera cone as a candidate
        // filter, then rank by priority, horizontal angle and fourth-root distance.
        if (((x*sy+y*cy)*cp-z*sp)/d<=.96f) continue;
        const float angle=fabsf(atan2f(x*cy-y*sy,x*sy+y*cy));
        const float score=lockPriority(h,*s)*(1.f-angle*(180.f/(140.f*3.14159265f)))/
                          (d>1.f ? sqrtf(sqrtf(d)) : 1.f);
        if (score<=best) continue;
        col::Hit wall;
        const float b[]={s->x,s->y,a[2]+z};
        if (col::castSegment(a,b,wall)) continue;
        best=score;
        found=true;
        yaw=atan2f(x,y);
        pitch=atan2f(-z,hypotf(x,y));
    }
    if (!found) best=.96f;
    if (!found) for (int h=1;h<=scm::ObjectPool::Capacity;h++) {
        float b[3];
        if (!pc_scm::targetPoint(h,b)) continue;
        float x=b[0]-a[0],y=b[1]-a[1],z=b[2]-a[2],d=sqrtf(x*x+y*y+z*z);
        if (d<.1f || d>range || d>25) continue;
        float score=((x*sy+y*cy)*cp-z*sp)/d;
        col::Hit wall;
        if (score<=best || (col::castSegment(a,b,wall) && wall.object!=h)) continue;
        best=score;
        yaw=atan2f(x,y);
        pitch=atan2f(-z,hypotf(x,y));
        found=true;
    }
    return found;
}
// Ray against the same car body spheres used for road collisions.
void markVehicle(int target,unsigned part,const float* from,float yaw,float pitch,float depth,bool playerShot) {
    if (!target || (target<0 && part)) return;
    auto* ped=target>0 ? pc_ped::lookup(target) : nullptr;
    int handle=target<0 ? -target : ped ? ped->car : 0;
    if (handle<1 || handle>pc_car::Capacity) return;
    auto& c=pc_car::cars[handle-1];
    if (!c.exists || !pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Bullet,playerShot)) return;
    float hit[]={from[0]+depth*sinf(yaw)*cosf(pitch),from[1]+depth*cosf(yaw)*cosf(pitch),from[2]-depth*sinf(pitch)};
    pc_car::bulletMark(c,from,hit);
}

int trace(const float a[3],float yaw,float pitch,float range,float* depth=nullptr,int shooter=1,int ownCar=0,unsigned* part=nullptr,unsigned* object=nullptr,bool playerShot=false) {
    unsigned piece=0;
    if (!ownCar && shooter) ownCar=pc_scm::mountedCar(shooter);
    float dx=sinf(yaw)*cosf(pitch),dy=cosf(yaw)*cosf(pitch),dz=-sinf(pitch);
    const float b[]={a[0]+dx*range,a[1]+dy*range,a[2]+dz*range};
    col::Hit wall;
    const bool blocked=col::castSegment(a,b,wall);
    if (blocked) range*=wall.t;
    int victim=0;
    const float direction[]={dx,dy,dz};
    auto sphere=[&](float x,float y,float z,float r,int id) {
        x-=a[0]; y-=a[1]; z-=a[2];
        float t=x*dx+y*dy+z*dz;
        float q=r*r-x*x-y*y-z*z+t*t;
        if (t<=0 || q<0) return;
        t=fmaxf(0,t-sqrtf(q));
        if (t<range) { range=t; victim=id; piece=0; }
    };
    if (mp_playing()) {
        for (int i=0;i<mp_game::capacity();i++) {
            auto* s=mp_game::actor(i);
            if (!s || s->health<=0 || (vehicleAim && s->car==pc_car::selected+1)) continue;
            float before=range;
            if (mp_game::traceBody(i,a,direction,range)) {
                if (range<before) victim=i+1;
            } else if (s->car) {
                sphere(s->x,s->y,s->z+.35f,.21f,i+1);
                sphere(s->x,s->y,s->z+.62f,.16f,i+1);
            } else for (int n=0;n<(s->duck ? 2 : 4);n++) sphere(s->x,s->y,s->z+.31f+.4f*n,.32f,i+1);
        }
    } else {
        if (shooter!=1 && pc_car::current().occupied && ownCar!=pc_car::selected+1) {
            auto& car=pc_car::current();
            float pos[3];
            seatWorld(car,car.doorSeat,.45f,pos);
            sphere(pos[0],pos[1],pos[2],.27f,1);
        } else if (shooter!=1 && !pc_car::current().occupied) {
            const auto& p=player::g;
            for (int n=0;n<4;n++) sphere(p.x,p.y,p.z+.31f+.4f*n,.32f,1);
        }
        for (int h=2;h<pc_police::Officer+pc_police::Capacity;h++) {
            if (h==shooter) continue;
            auto* s=pc_ped::lookup(h);
            if (!s || s->health<=0 || !world::visibleInArea(s->area,world::area()) ||
                (ownCar && s->car==ownCar)) continue;
            float origin[]={a[0]-s->x,a[1]-s->y,a[2]-s->z};
            float t=fminf(range,fmaxf(0,-origin[0]*dx-origin[1]*dy-origin[2]*dz));
            float x=origin[0]+t*dx,y=origin[1]+t*dy,z=origin[2]+t*dz;
            if (x*x+y*y+z*z>6.25f) continue;
            if (auto* pose=pc_ped::shotPose(h)) {
                float ray[]={dx,dy,dz};
                mp::HitFrame frame({s->x,s->y,s->z,s->heading*57.29578f});
                frame.local(origin);
                frame.local(ray);
                if (unsigned hit=pose->trace(origin,ray,range)) { victim=h; piece=hit; }
            } else if (s->motion==pc_ped::Seated) {
                sphere(s->x,s->y,s->z+.45f,.27f,h);
            } else if (!s->prone()) {
                // Missing animation data must never grant a critical hit.
                for (int n=0;n<(s->duck ? 2 : 4);n++) sphere(s->x,s->y,s->z+.31f+.4f*n,.32f,h);
            }
        }
    }
    for (int i=0;i<pc_car::Capacity;i++) {
        auto& c=pc_car::cars[i];
        if (!c.exists || c.noCollision || i+1==ownCar || (shooter==1 && vehicleAim && c.occupied)) continue;
        bool occupant=false;
        if (victim>0) {
            auto* s=mp_playing() ? mp_game::actor(victim-1) : pc_ped::lookup(victim);
            occupant=s ? s->car==i+1 : victim==1 && c.occupied;
        }
        if (traceVehicle(c,a,direction,occupant,range,piece)) victim=-i-1;
    }
    if (object) *object=blocked && !victim ? wall.object : 0;
    if (playerShot && blocked && !victim && !wall.object) pc_scm::runtime().buildingHit(wall.model);
    if (part) *part=victim!=1 ? piece : 0;
    if (depth) *depth=range;
    return victim;
}
// CPedDamageResponseCalculator::ComputeWillForceDeath. The player
// never takes forced headshot death. Assisted aim locks onto the torso.
bool criticalHit(int h,int weapon,unsigned part,bool manual) {
    if (h<=1 || part!=9 || !((weapon>=22 && weapon<=34) || weapon==38)) return false;
    auto* s=pc_ped::lookup(h);
    if (!s || (s->rules&scm::EntityRules::NoCritical)) return false;
    if (manual || s->car || weapon==33 || weapon==34) return true;
    static unsigned seed=0x6251u;
    seed=1664525u*seed+1013904223u;
    return (seed>>29)==0;
}
void puncture(pc_car::Car& car,unsigned mask) {
    if (!vehicle_action::puncture(car.burst,mask,car.rules&scm::EntityRules::ProtectTyres)) return;
    pc_audio::event(car,aeveh::EV_TYRE_BURST);
}
static void spray(const float* origin,float yaw,float pitch,float depth) {
    if (mp_playing() || world::area()) return;
    const float dir[]={sinf(yaw)*cosf(pitch),cosf(yaw)*cosf(pitch),-sinf(pitch)};
    pc_scm::runtime().sprayTag(origin,dir,depth);
}

void instantHit(const Gun& g,const float* muzzle,float yaw,float pitch,int shooter,int ownCar) {
    const bool playerShot=shooter==1;
    // CWeapon::FireInstantHit pellet counts. Trace before applying damage
    // so a kill never lets the rest of the blast pass through the victim.
    unsigned parts[15]{};
    int hits[15]={},n=combat_rules::pellets(g.type);
    for (int k=0;k<n;k++) {
        float angle=k*2.4f,r=.05f*sqrtf(float(k)/n);
        float y=yaw+r*cosf(angle),p=pitch+r*sinf(angle),depth=0;
        hits[k]=trace(muzzle,y,p,g.range,&depth,shooter,ownCar,&parts[k],nullptr,playerShot);
        const float end[]={muzzle[0]+depth*sinf(y)*cosf(p),muzzle[1]+depth*cosf(y)*cosf(p),muzzle[2]-depth*sinf(p)};
        pc_heavy::shot(g.type,muzzle,end,hits[k]<0 ? 2 : hits[k]>0 ? 1 : 0,k==0);
        markVehicle(hits[k],parts[k],muzzle,y,p,depth,playerShot);
    }
    for (int k=0;k<n;k++) {
        int h=hits[k],count=1;
        if (!h) continue;
        bool critical=criticalHit(h,g.type,parts[k],playerShot && freeAim);
        for (int j=k+1;j<n;j++) if (hits[j]==h && (h>0 || parts[j]==parts[k])) {
            hits[j]=0; ++count;
            critical|=criticalHit(h,g.type,parts[j],playerShot && freeAim);
        }
        const int damage=combat_rules::damage(g,count);
        if (h>0) pc_ped::scriptHit(h,damage,!playerShot || pc_ped::actorType(h)>=7,g.type,shooter,false,critical);
        else {
            auto& car=pc_car::cars[-h-1];
            if (!car.health || !pc_scm::rules().allowsCar({car.rules},scm::EntityRules::Bullet,playerShot)) continue;
            if (parts[k]) {
                puncture(car,parts[k]);
            } else {
                // Keep a burning engine alive until the five-second fuse expires.
                car.health=car.health>damage ? car.health-damage : 1;
            }
            car.playerDamage=playerShot;
            if (playerShot) pc_street::report(
                pc_police::groundUnit(car.type) ? pc_street::Crime::ShootCop : pc_street::Crime::Shooting,h);
            auto& log=pc_scm::runtime().damage;
            log.record(scm::Parent::Car,-h,scm::Parent::Char,shooter);
            log.setCause(scm::Parent::Car,-h,g.type);
        }
    }
}
void fire(const Gun& g,float yaw,float pitch) {
    const auto& p=player::g;
    if (g.type!=41 && audio::enabled()) {
        if (g.type==38) miniFire();
        else aeweapon::fire(g.type,p.x,p.y,p.z+1);
    }
    float muzzle[3]; muzzlePoint(muzzle);
    if (freeAim) {
        // The mouse points through the screen centre. Converge the muzzle
        // on that surface, then trace again so cover can still block a shot.
        float eye[3],depth;
        aimEye(yaw,pitch,eye);
        trace(eye,yaw,pitch,g.range+(vehicleAim ? 8.f : pc_weapon_zoom()>1.f ? 0.f : 3.f),&depth);
        float x=eye[0]-muzzle[0]+depth*sinf(yaw)*cosf(pitch);
        float y=eye[1]-muzzle[1]+depth*cosf(yaw)*cosf(pitch);
        float z=eye[2]-muzzle[2]-depth*sinf(pitch);
        // A steep shot can pass directly above the muzzle. Reject
        // convergence behind the shooter along the full sight ray.
        if ((x*sinf(yaw)+y*cosf(yaw))*cosf(pitch)-z*sinf(pitch)<=0) return;
        yaw=atan2f(x,y);
        pitch=atan2f(-z,hypotf(x,y));
    }
    if (g.type==41) {
        float depth;
        trace(muzzle,yaw,pitch,g.range,&depth);
        spray(muzzle,yaw,pitch,depth);
        return;
    }
    if (!mp_playing()) pc_street::gunshot(1,g.type,muzzle[0],muzzle[1],muzzle[2]);
    if (pc_heavy::handles(g.type)) {
        aimYaw=yaw; aimPitch=pitch;
        pc_heavy::fire(1,g.type,muzzle,yaw,pitch);
        return;
    }
    if (mp_playing()) {
        float depth;
        int h=trace(muzzle,yaw,pitch,g.range,&depth);
        float hit[]={muzzle[0]+depth*sinf(yaw)*cosf(pitch),
                     muzzle[1]+depth*cosf(yaw)*cosf(pitch),muzzle[2]-depth*sinf(pitch)};
        pc_heavy::shot(g.type,muzzle,hit,h<0 ? 2 : h>0 ? 1 : 0);
        mp_game::fire(h-1,g.type,muzzle,hit,h<0 ? -h : 0);
        return;
    }
    instantHit(g,muzzle,yaw,pitch,1,0);
}
}
bool traceVehicle(const pc_car::Car& c,const float* a,const float* direction,bool occupant,float& range,unsigned& piece) {
    const float before=range;
    float bodyDepth=before;
    const bool body=pc_car::traceBody(c,a,direction,bodyDepth) && bodyDepth<before;
    float local[]={a[0]-c.x,a[1]-c.y,a[2]-c.z},ray[]={direction[0],direction[1],direction[2]};
    auto frame=carFrame(c);
    frame.local(local);
    frame.local(ray);
    float tyreDepth=before;
    unsigned tyre=pc_car::traceTyre(c,local,ray,tyreDepth);
    // Body spheres can overlap the outer sidewall.
    if (tyre && tyreDepth<before && tyreDepth<=bodyDepth+.18f) {
        range=tyreDepth;
        piece=tyre;
        return true;
    }
    if (!body || (occupant && throughWindow(c,a,direction,before))) return false;
    range=bodyDepth;
    piece=0;
    return true;
}
int scriptRay(const float* a,const float* b,int vehicle,float* end,unsigned& object) {
    float x=b[0]-a[0],y=b[1]-a[1],z=b[2]-a[2],horizontal=hypotf(x,y);
    float length=hypotf(horizontal,z),depth=length;
    if (!(length>.001f && std::isfinite(length))) return 0;
    int h=trace(a,atan2f(x,y),atan2f(-z,horizontal),length,&depth,0,vehicle,nullptr,&object);
    for (int i=0;i<3;i++) end[i]=a[i]+(b[i]-a[i])*depth/length;
    pc_heavy::shot(0,a,end,h<0 ? 2 : h>0 ? 1 : 0,false);
    return h;
}
int cameraTrace(const float eye[3],float yaw,float pitch,float& depth,int ownCar) {
    return trace(eye,yaw,pitch,depth,&depth,1,ownCar);
}
scm::Inventory* inventory(int h) {
    if (h==1) return &active.inv;
    auto* actor=pc_ped::scriptActor(h);
    return actor ? &actor->weapons : nullptr;
}
int parkedAmmo(int h,int t) {
    int i=indexOf(t);
    return h==1 && i>=0 ? active.parked[i]-1 : -1;
}
// CPed::AttachPedToEntity / DettachPedFromEntity. Preserve the slot
// displaced by the turret, including a parked YOLO gun and partial clip.
void MountGear::equipFor(int h,int type,float limit) {
    auto* inv=inventory(h);
    if (!inv) return;
    actor=h;
    pitch=limit;
    previous=inv->selected;
    weapon=scm::Inventory::supported(type) ? type : 0;
    if (weapon) {
        slotType=inv->at(scm::Inventory::slot(weapon));
        ammo=inv->ammo(slotType);
        int i=indexOf(weapon);
        if (h==1 && i>=0) {
            rounds=active.rounds[i];
            parked=active.parked[i];
            active.parked[i]=0;
        }
        inv->give(weapon,30000);
    } else inv->selected=0;
    changed(h,weapon,true);
}
void MountGear::restore() {
    if (auto* inv=inventory(actor)) {
        if (weapon) {
            inv->remove(weapon);
            if (slotType) {
                inv->give(slotType,0);
                inv->setAmmo(slotType,ammo);
            }
            const int i=indexOf(weapon);
            if (actor==1 && i>=0) {
                active.rounds[i]=rounds;
                active.parked[i]=parked;
            }
        }
        inv->selected=inv->has(previous) ? previous : 0;
        changed(actor,inv->selected);
    }
    *this={};
}
void activate(int h,int t) {
    if (h!=1 || !yolo || !scm::Inventory::supported(t)) return;
    int old=active.inv.at(scm::Inventory::slot(t));
    if (old==t) return;
    int prev=indexOf(old),next=indexOf(t);
    if (prev>=0) active.parked[prev]=active.inv.ammo(old)+1;
    if (next>=0 && active.parked[next]) {
        active.inv.give(t,active.parked[next]-1);
        active.parked[next]=0;
    }
}
void changed(int h,int t,bool replaced) {
    if (h!=1) return;
    int i=indexOf(t);
    if (t==-1) active={};
    if (i>=0) {
        int total=active.inv.ammo(t);
        if (replaced) active.rounds[i]=clipSize(i);
        if (active.rounds[i]>total) active.rounds[i]=total;
    }
    if (player::g.weaponType!=(vehicleAim ? active.inv.at(4) : active.inv.selected)) equip();
    else sync();
}
void setAmmo(int h,int t,int n) {
    if (parkedAmmo(h,t)>=0) {
        int i=indexOf(t);
        n=n<0 ? 0 : n>65535 ? 65535 : n;
        active.parked[i]=n+1;
        if (active.rounds[i]>n) active.rounds[i]=n;
    } else if (auto* inv=inventory(h)) {
        inv->setAmmo(t,n);
        changed(h,t);
    }
}
void remove(int h,int t) {
    if (auto* inv=inventory(h)) {
        if (parkedAmmo(h,t)>=0) active.parked[indexOf(t)]=0;
        inv->remove(t);
        changed(h,t);
    }
}
// Only fire after a wind-up and a clear line through the world, traffic
// and other pedestrians. The SCM firing flag survives all substeps.
int remoteRange(int type,unsigned& intervalMs) {
    const int i=indexOf(type);
    if (i<0) return 0;
    intervalMs=unsigned(guns[i].interval*1000/60);
    return guns[i].range;
}
int magazine(int type) {
    int i=indexOf(type);
    return i<0 ? 0 : guns[i].capacity;
}
bool shielded(float x,float y,float z,float tx,float ty,float tz,int car,int actor) {
    const float a[]={x,y,z};
    float dx=tx-x,dy=ty-y,dz=tz-z,d=hypotf(dx,dy);
    return trace(a,atan2f(dx,dy),atan2f(-dz,d),hypotf(d,dz),nullptr,actor)==-car;
}
// CPed and CCopPed defaults. SET_CHAR_ACCURACY stores percent + 1.
static unsigned spreadSeed=0x5a17u;
static float spreadSample() {
    spreadSeed=1664525u*spreadSeed+1013904223u;
    return float(spreadSeed>>8)*(1.f/16777216.f);
}
static void npcSpread(int h,int model,float& yaw,float& pitch) {
    const auto* rules=h>1 ? pc_ped::combatRules(h) : nullptr;
    int accuracy=rules && rules->accuracy ? rules->accuracy-1 :
        model==285 ? 68 : model==286 ? 76 : model==287 ? 84 : 60;
    if (accuracy>=100) return;
    // Approximate the aim error with a uniform angular disc. At the
    // default accuracy the outer edge is about 50 cm at ten metres.
    float radius=.00125f*(100-accuracy)*sqrtf(spreadSample());
    float angle=6.2831853f*spreadSample();
    yaw+=radius*cosf(angle);
    pitch+=radius*sinf(angle);
}

bool shootAt(pc_ped::State& s,int h,int target,float x,float y,float z,bool shoot,int rate) {
    int t=s.weapons.selected,i=indexOf(t);
    if (i<0 || (shoot && !s.weapons.ammo(t))) return false;
    const auto& gun=guns[i];
    float a[]={s.x,s.y,s.z+(s.duck ? .72f : 1.15f)};
    if (s.car) seatWorld(pc_car::cars[s.car-1],s.seat+1,.58f,a);
    const float dx=x-a[0],dy=y-a[1],d=hypotf(dx,dy);
    if (d<.1f || d>gun.range) return false;
    float yaw=atan2f(dx,dy);
    if (s.car && hypotf(d,a[2]-z)>=gun.range) return false;
    float pitch=atan2f(a[2]-z,d);
    pc_scm::limitMountedAim(h,yaw,pitch);
    if (s.car) {
        const auto& c=pc_car::cars[s.car-1];
        const auto aim=seatAim(carFrame(c),pc_car::modelFor(c.type).seatYaw(s.seat+1),-yaw,pitch);
        s.seatYaw=aim.yaw;
        s.aimPitch=aim.pitch;
    } else {
        s.heading=-yaw;
        s.aimPitch=pitch;
    }
    unsigned part=0;
    float depth=0;
    int hit=trace(a,yaw,pitch,gun.range,&depth,h,s.car,&part);
    // Never fire through a bystander, a wall or the wrong vehicle.
    if (target && hit!=target) return false;
    if (s.gunType!=t) {
        s.gunType=t;
        s.rounds=gun.capacity;
        s.delay=36;
    }
    const auto* combat=pc_ped::combatRules(h);
    s.gunSkill=combat ? combat->skill : 0;
    s.aiming=true;
    s.speed=0;
    if ((s.delay && --s.delay) || !shoot) return true;
    if (!s.rounds) s.rounds=gun.capacity;
    --s.rounds;
    s.weapons.setAmmo(t,s.weapons.ammo(t)-1);
    s.fired=true;
    s.shotAge=0;
    if (t==41) {
        spray(a,yaw,pitch,depth);
        s.delay=gun.interval;
        return true;
    }
    // Keep the windup and line-of-fire check independent of pellet spread.
    const bool localShot=!mp_playing() && h!=1 && !pc_heavy::handles(t);
    if (localShot) npcSpread(h,s.model,yaw,pitch);
    else if (!pc_heavy::handles(t)) {
        const float end[]={a[0]+depth*sinf(yaw)*cosf(pitch),a[1]+depth*cosf(yaw)*cosf(pitch),a[2]-depth*sinf(pitch)};
        pc_heavy::shot(t,a,end,hit<0 ? 2 : hit>0 ? 1 : 0);
    }
    int pause=rate>0 ? 65-(rate>100 ? 100 : rate)*3/5 : 30;
    if (t>=28 && t<=32 && s.rounds%3) pause=0;
    s.delay=gun.interval+(s.rounds ? pause : gun.load);
    pc_street::gunshot(h,t,s.x,s.y,a[2]);
    if (audio::enabled()) aeweapon::fire(t,s.x,s.y,a[2]);
    if (pc_heavy::handles(t)) pc_heavy::fire(h,t,a,yaw,pitch);
    else if (localShot) instantHit(gun,a,yaw,pitch,h,s.car);
    else if (hit>0) pc_ped::scriptHit(hit,gun.damage,true,t,h,false,criticalHit(hit,t,part,false));
    else if (hit<0) {
        auto& car=pc_car::cars[-hit-1];
        if (car.health>0 && pc_scm::rules().allowsCar({car.rules},scm::EntityRules::Bullet,false)) {
            if (part) {
                puncture(car,part);
            } else car.health=car.health>gun.damage ? car.health-gun.damage : 1;
            car.playerDamage=false;
            auto& log=pc_scm::runtime().damage;
            log.record(scm::Parent::Car,-hit,scm::Parent::Char,h);
            log.setCause(scm::Parent::Car,-hit,t);
        }
    }
    return true;
}
bool engage(pc_ped::State& s,int h,float d,int victim) {
    if (d<2.5f || d>20) return false;
    if (victim==1) {
        auto& p=player::g;
        if (p.health<=0 || pc_vehicle_busy() || pc_car::current().occupied || player::isSwimming()) return false;
        return shootAt(s,h,1,p.x,p.y,p.z+1,true);
    }
    auto* o=pc_ped::lookup(victim);
    return o && o->health>0 && shootAt(s,h,victim,o->x,o->y,o->z+(o->duck ? .65f : 1.f),true);
}
// Return the streamed body under the manual sight. Never acquire a lock.
int networkTarget() {
    if (!sight || !available() || selected()<0) return 0;
    float eye[3];
    aimEye(aimYaw,aimPitch,eye);
    const float boom=pc_weapon_zoom()==1.f ? (vehicleAim ? 8.f : 3.f) : 0.f;
    return trace(eye,aimYaw,aimPitch,guns[selected()].range+boom);
}
int target(unsigned* object) {
    if (object) *object=0;
    if (mp_playing() || !available()) return 0;
    if (meleeTarget && selected()<0) {
        const auto* actor=pc_ped::lookup(meleeTarget);
        return actor && actor->health>0 ? meleeTarget : 0;
    }
    if (!sight || selected()<0) return 0;
    auto& p=player::g;
    float origin[]={p.x,p.y,p.z+muzzleHeight()};
    if (freeAim) aimEye(aimYaw,aimPitch,origin);
    int hit=trace(origin,aimYaw,aimPitch,guns[selected()].range+(freeAim && pc_weapon_zoom()==1.f ? (vehicleAim ? 8.f : 3.f) : 0.f),nullptr,1,0,nullptr,object);
    if (hit>0 && (pc_ped::lookup(hit)->rules&scm::EntityRules::NoTarget)) return 0;
    return hit;
}
void network(bool enter) {
    pc_heavy::clear();
    static Loadout offline;
    static bool savedYolo;
    if (enter) {
        offline=active;
        savedYolo=yolo;
        active={};
        yolo=false;
    } else {
        active=offline;
        yolo=savedYolo;
    }
    vehicleAim=false;
    equip();
}
void reset(bool newGame) {
    if (newGame) spreadSeed=0x5a17u;
    pc_heavy::clear();
    player::g.fired=false;
    vehicleAim=false;
    if (newGame) {
        yolo=false;
        for (auto& d:drops) d={};
    }
    active=backup={};
    if (yolo) grantAll();
    equip();
}
bool armed() { return selected()>=0 && available(); }
bool driving() { return vehicleAim && available(); }
pc_ped::State::Barrel localBarrel() { return localSpin; }
// CPlayerPed::ProcessControl and CPed::PreRender use 50 Hz time units.
void spinBarrel(pc_ped::State::Barrel& barrel,bool active,float dt) {
    const float ticks=fminf(.25f,dt)*50.f;
    barrel.speed=fminf(.45f,fmaxf(0.f,barrel.speed+ticks*(active ? .025f : -.003f)));
    barrel.angle=fmodf(barrel.angle+ticks*barrel.speed,6.2831853f);
}
void beginFrame(const pc_actions& input,float dt) {
    pc_heavy::update(dt);
    if (player::g.weaponType==38) spinBarrel(localSpin,aiming(),dt);
    // CPed::RemoveWeaponWhenEnteringVehicle(true). Borrow the SMG
    // or pistol slot for the task, keeping the inventory and clips intact.
    if (pc_jetpack::active()) {
        if (active.savedWeapon<0) {
            auto& inv=active.inv;
            active.savedWeapon=inv.selected;
            const int smg=inv.at(4);
            int t=(smg==28 || smg==32) && inv.ammo(smg)>0 ? smg :
                  inv.ammo(22)>0 ? 22 : inv.ammo(26)>0 ? 26 : 0;
            active.jetWeapon=mp_playing() || pc_scm::rules().controls.driveBy ? t : 0;
            inv.selected=active.jetWeapon;
            equip();
        }
    } else if (active.savedWeapon>=0) {
        // A script or the server may have explicitly replaced the weapon.
        if (active.inv.selected==active.jetWeapon) {
            active.inv.selected=active.inv.has(active.savedWeapon) ? active.savedWeapon : 0;
            equip();
        }
        active.savedWeapon=-1;
    }
    if (vehicleAim && (!pc_car::current().occupied || pc_vehicle_busy() ||
        !pc_scm::rules().controls.driveBy || !active.inv.at(4))) {
        vehicleAim=false;
        equip();
    }
    player::g.fired=false;
    if (!input.aim || !available()) { sight=false; meleeTarget=0; }
    for (int h=2;h<pc_police::Officer+pc_police::Capacity;++h)
        if (auto* s=pc_ped::scriptActor(h)) s->fired=false;
    if (miniTime>0) {
        if (!input.attack || !available() || dt>=miniTime || !player::g.weapon.total) stopMini();
        else miniTime-=dt;
    }
}
extern "C" float pc_weapon_zoom() {
    return !vehicleAim && sight && active.inv.selected==34 && armed() ? 3.f : 1.f;
}
unsigned skillTier(int type,unsigned level) {
    const int i=indexOf(type);
    if (i<0) return 1;
    const auto& levels=mobility[i];
    if (levels[2].speed && level>=levels[2].threshold) return 2;
    return levels[0].speed && level<levels[1].threshold ? 0 : 1;
}
static unsigned localTier(int i) {
    if (mp_playing()) return skillTier(guns[i].type,onlineSkill(guns[i].type));
    const unsigned skill=pc_scm::rules().playerCombat.skill; // 081A
    return skill && skill<=4 ? skill-1 : 1;
}
static const Mobility& weaponMobility(int i,unsigned tier) {
    const auto& levels=mobility[i];
    return tier<4 && levels[tier].speed ? levels[tier] : levels[1];
}
static const Mobility& weaponMobility(int i) { return weaponMobility(i,localTier(i)); }
// CWeapon::GetWeaponRange for a pedestrian on foot.
float targetRange(int type,unsigned tier) {
    const int i=indexOf(type);
    if (i<0) return 0.f;
    const float range=weaponMobility(i,tier).targetRange;
    return range>0 && range<=1000 ? range : guns[i].range;
}
unsigned shotTicks(int type,unsigned tier,bool duck) {
    const int i=indexOf(type);
    if (i<0) return HoldTicks;
    const auto& m=weaponMobility(i,tier);
    const int ticks=(duck ? m.duck : m.standing).ticks();
    return ticks>HoldTicks ? ticks : HoldTicks;
}
bool jetWeapon(int type) {
    const int i=indexOf(type);
    return i>=0 && (weaponMobility(i).flags&2);
}
float aimRate() {
    int i=selected();
    if (i<0) return 0;
    const auto& m=weaponMobility(i);
    if (!m.speed) return 1.f;
    if (!(m.flags & (cooldown ? 0x20 : 0x10))) return 0;
    // CTaskSimpleUseGun uses the default playback speed for bAimWithArm.
    return (m.flags&2) ? 1.f : m.speed;
}
bool aiming() { return !rolling() && !sprinting && armed() && (sight || cooldown>0 || loading>0 || hold>0); }
// CTaskSimpleUseGun::AimGun blends ordinary arm IK over 250 ms.
float advanceAim(float weight,float seconds,bool aim,bool fired) {
    if (fired) return 1.f;
    return aim ? fminf(1.f,weight+4.f*seconds) : fmaxf(0.f,weight-6.f*seconds);
}
float aimBlend() { return !rolling() && armed() ? raise : 0.f; }
float shotYaw() { return aimYaw; }
float shotPitch() { return aimPitch; }
int shotAge() { return fireAge; }
bool reloading() { return loading>0; }
const char* weaponLabel(int type) {
    if (type==0) return "FISTS";
    if (type==4) return "KNIFE";
    if (type==16) return "GRENADE";
    if (type==46) return "PARACHUTE";
    int i=indexOf(type);
    return i<0 ? nullptr : guns[i].label;
}
const char* name() {
    if (!vehicleAim && active.inv.selected==46) return "PARACHUTE";
    if (mp_playing() && !vehicleAim && active.inv.selected==4) return "KNIFE";
    if (mp_playing() && !vehicleAim && active.inv.selected==16) return "GRENADE";
    return selected()<0 ? "FISTS" : guns[selected()].label; }
void aimEye(float yaw,float pitch,float eye[3]) {
    const auto& p=player::g;
    if (vehicleAim) { std::memcpy(eye,cameraEye,sizeof cameraEye); return; }
    const float pivot[]={p.x,p.y,p.z+muzzleHeight()};
    if (pc_scm::mountedCar() || pc_weapon_zoom()>1.f) { std::memcpy(eye,pivot,sizeof pivot); return; }
    // Shorten the boom while looking up instead of sinking through
    // the street. Keep the shoulder offset even when crouched.
    const float drop=fmaxf(.1f,muzzleHeight()-.28f);
    const float boom=sinf(pitch)<-drop/2.65f ? -drop/sinf(pitch) : 2.65f;
    const float back=boom*cosf(pitch);
    constexpr float shoulder=.95f;
    const float goal[]={p.x-back*sinf(yaw)+shoulder*cosf(yaw),
                        p.y-back*cosf(yaw)-shoulder*sinf(yaw),pivot[2]+boom*sinf(pitch)};
    col::Hit hit;
    float t=col::castSegment(pivot,goal,hit) ? fmaxf(.02f,hit.t-.065f) : 1.f;
    for (int i=0;i<3;i++) eye[i]=pivot[i]+t*(goal[i]-pivot[i]);
}
float reticleOffset(const pc_world_view& view,float height,float* vertical) {
    if (vertical) *vertical=0;
    if (freeAim || pc_weapon_zoom()>1.f) return 0;
    // Project the actual sight line from the displaced shoulder camera.
    float distance=0;
    float muzzle[3]; muzzlePoint(muzzle);
    trace(muzzle,aimYaw,aimPitch,guns[selected()].range,&distance);
    float x=muzzle[0]-view.x,y=muzzle[1]-view.y,z=muzzle[2]-view.z;
    float s=sinf(view.yaw),c=cosf(view.yaw);
    x+=distance*sinf(aimYaw)*cosf(aimPitch);
    y+=distance*cosf(aimYaw)*cosf(aimPitch);
    z-=distance*sinf(aimPitch);
    float forward=x*s+y*c;
    float depth=forward*cosf(view.pitch)-z*sinf(view.pitch);
    float scale=height/(1.4f*fmaxf(.1f,depth));
    if (vertical) *vertical=-(forward*sinf(view.pitch)+z*cosf(view.pitch))*scale;
    return (x*c-y*s)*scale;
}
void drop(const pc_ped::State& s) {
    int t=s.weapons.selected,n=s.weapons.ammo(t);
    if (indexOf(t)<0 || !n) return;
    Drop* dest=drops;
    for (auto& d:drops) if (d.life<dest->life) dest=&d;
    *dest={s.x,s.y,s.z,t,n,60*60};
}
void tick(const pc_actions& input,float& yaw,float& pitch) {
    sight=false;
    meleeTarget=0;
    if (!available()) return;
    auto& p=player::g;
    if (!vehicleAim && !mp_playing()) for (auto& d:drops) if (d.life) {
        if (!pc_scm::rules().playerCombat.persistDrops) --d.life;
        if (fabsf(p.z-d.z)<1.4f && hypotf(p.x-d.x,p.y-d.y)<1.1f) {
            pickup(d.type,d.count);
            d.life=0;
        }
    }
    int i=selected();
    if (i<0) {
        if (input.aim && combat_rules::assisted(mp_playing(),input.free_aim)) meleeTarget=pc_ped::target(-yaw,5.f);
        return;
    }
    auto& g=guns[i];
    if (active.rounds[i]>clipSize(i)) sync();
    // CTaskSimplePlayerOnFoot::ProcessPlayerWeapon. Keep the weapon
    // clock running while sprinting, but cancel the sustained gun pose.
    sprinting=!vehicleAim && input.sprint && !input.walk && (input.world_x || input.world_y);
    if (sprinting || rolling()) hold=0;
    sight=input.aim && !sprinting && !rolling();
    // Online aim is manual on every input device, including drive-bys.
    freeAim=!combat_rules::assisted(mp_playing(),input.free_aim);
    // Without a lock (e.g. an aircraft), use the same centre ray as
    // the mouse so the displaced drive-by camera cannot bias the shot.
    if (sight && !freeAim) freeAim=g.type==41 || !lock(yaw,pitch,targetRange(g.type,localTier(i)));
    if (!vehicleAim) pc_scm::limitMountedAim(1,yaw,pitch);
    aimYaw=yaw; aimPitch=pitch;
    if (cooldown) --cooldown;
    if (hold) --hold;
    if (fireAge>=0 && ++fireAge>=fireDuration) fireAge=-1;
    raise=advanceAim(raise,1.f/60,aiming(),false);
    if (loading) {
        if (!--loading) {
            active.rounds[i]=combat_rules::magazine(active.inv.ammo(g.type),clipSize(i));
            sync();
            if (audio::enabled()) aeweapon::reload(g.type,true,p.x,p.y,p.z+1);
        }
        return;
    }
    if (cooldown || !active.inv.ammo(g.type)) return;
    if (!active.rounds[i]) { reload(); return; }
    if (!combat_rules::trigger(input.attack,rolling(),sprinting,vehicleAim,input.aim,pc_scm::rules().controls.fire)) return;
    cooldown=g.interval;
    fireAge=0;
    fireDuration=vehicleAim ? HoldTicks : shotTicks(g.type,localTier(i),player::isCrouching());
    if (!vehicleAim) hold=fireDuration;
    raise=1;
    if (g.type!=40) {
        --active.rounds[i];
        active.inv.setAmmo(g.type,active.inv.ammo(g.type)-1);
    }
    sync();
    p.fired=true;
    fire(g,yaw,pitch);
}

// The street inventory keeps its selected slot while the driver uses
// slot four. Advancing the same timer after release prevents rapid retries.
void vehicleTick(const pc_world_view& view,const pc_actions& input,int steps) {
    if (!pc_scm::rules().controls.driveBy || !active.inv.at(4) || !pc_car::current().health) return;
    if (!vehicleAim) {
        if (!input.aim || input.interact || (mp_playing() ? !mp_game::weaponsAllowed() || !mp_game::controllable() || mp_typing() || mp_modal() : !pc_scm::controlEnabled())) return;
        vehicleAim=true;
        equip();
    }
    pc_actions action=input;
    if (input.interact) action.attack=action.aim=0;
    cameraEye[0]=view.x; cameraEye[1]=view.y; cameraEye[2]=view.z;
    for (int k=0;k<steps;++k) {
        float yaw=view.yaw,pitch=view.pitch;
        tick(action,yaw,pitch);
    }
}
extern "C" int pc_weapon_yolo() { return yolo; }
extern "C" void pc_weapon_toggle() {
    if (mp_playing() || vehicleAim || pc_scm::mountedCar() || !available()) return;
    if (!yolo) { backup=active; active={}; grantAll(); }
    else active=backup;
    // Preserve a Story unlock when F6 temporarily switches the loadout.
    static bool storyWars;
    auto& vm=pc_scm::runtime();
    if (!yolo) storyWars=vm.rules().gangWars;
    yolo=!yolo;
    vm.enableGangWars(yolo || storyWars);
    equip();
}
static bool weaponControls() {
    return mp_playing() ? mp_game::controllable() : pc_scm::controlEnabled();
}
extern "C" void pc_weapon_reload() { if (weaponControls() && armed() && (!pc_jetpack::active() || pc_jetpack::canShoot(player::g.weaponType))) reload(); }
extern "C" void pc_weapon_cycle(int dir) {
    if (!weaponControls() || vehicleAim || pc_chute::airborne() || pc_jetpack::active() || pc_scm::mountedCar() || !available() || !pc_scm::rules().controls.cycle || !dir) return;
    if (mp_playing()) {
        int slot=scm::Inventory::slot(active.inv.selected);
        for (int k=0;k<scm::Inventory::Slots;k++) {
            slot=(slot+(dir>0 ? 1 : scm::Inventory::Slots-1))%scm::Inventory::Slots;
            int t=active.inv.at(slot);
            if (slot && t!=46 && heldMesh(t)<0) continue;
            active.inv.selected=t;
            equip();
            break;
        }
        return;
    }
    int i=active.inv.selected==46 ? Count+1 : selected()+1;
    for (int k=0;k<Count+2;k++) {
        i=(i+(dir>0 ? 1 : Count+1))%(Count+2);
        int t=i==Count+1 ? 46 : i ? guns[i-1].type : 0;
        if (!active.inv.has(t) && parkedAmmo(1,t)<0) continue;
        activate(1,t);
        active.inv.selected=t;
        equip();
        break;
    }
}

original_world& multiplayerAssets() { return extra; }
bool loadStep(original_world& world) {
    if (job==AssetCount) return true;
    if (!job) loadMobility(world);
    if (job<8) {
        static const char* names[]={
            "Gang_DrivebyLHS_Fwd","Gang_DrivebyLHS","Gang_DrivebyLHS_Bwd","Gang_DrivebyTop_LHS",
            "Gang_DrivebyRHS_Fwd","Gang_DrivebyTop_RHS","Gang_DrivebyRHS_Bwd","Gang_DrivebyRHS"
        };
        int block=animstore::openArchive("drivebys.ifp");
        if (block>=0) driveClips[job/4][job%4]=animstore::acquire(block,names[job]);
    }
    if (job==0 && gamefiles_init(&extra.files,world.files.root) &&
        gamefiles_resolve(&extra.files,"SAMP/SAMP.img",extra.files.archives[0]))
    {
        original_world_load_archive(&extra,0);
        // SAMP.img mixes uppercase DFF names and lowercase IDE names.
        for (size_t i=0;i<extra.archive_count[0];i++)
            for (char& ch:extra.archives[0][i].name)
                if (ch>='A' && ch<='Z') ch+=32;
    }
    const Prop* prop=job>=PropStart && job<PickupStart ? &props[job-PropStart] : nullptr;
    auto& source=prop && prop->action==24 ? extra : world;
    if (&source==&extra && !extra.archives[0]) { ++job; return false; }
    Gun g{};
    if (job>=PickupStart) {
        const auto& mesh=pickupMeshes[job-PickupStart];
        // Keep staging names in the pickup manifest, reuse the firing mesh.
        if (indexOf(scm::Inventory::fromModel(mesh.id))>=0) { ++job; return false; }
        g.model=mesh.name;
    }
    else if (prop) g.model=prop->model;
    else if (job<Count) g=guns[job];
    else g.model=job==Count ? "knifecur" : "grenade";
    if (g.type==35 && audio::enabled()) {
        aebank::find(ae::BANK_GENRL_WEAPONS,68);
        aebank::find(ae::BANK_GENRL_WEAPONS,49);
        aebank::find(ae::BANK_GENRL_EXPLOSIONS,3);
        aebank::find(ae::BANK_GENRL_EXPLOSIONS,0);
    }
    if (g.type==38 && audio::enabled()) {
        aebank::find(ae::BANK_GENRL_WEAPONS,11);
        aebank::find(ae::BANK_GENRL_WEAPONS,12);
    } else if (g.type && g.type!=41) aeweapon::prepare(g.type);
    auto& a=assets[job++];
    int block=g.block ? animstore::openArchive(g.block) : -1;
    if (block>=0) {
        a.fire=animstore::acquire(block,g.fire);
        if (g.reload) a.reload=animstore::acquire(block,g.reload);
        // CAnimManager weapon association groups in the existing IFP blocks.
        auto variants=[&](const char* duck,const char* load,const char* poor) {
            a.duckFire=animstore::acquire(block,duck);
            if (load) a.duckReload=animstore::acquire(block,load);
            if (poor) a.poorFire=animstore::acquire(block,poor);
        };
        switch (g.type) {
        case 22: case 26: case 28: case 32:
            variants("colt45_crouchfire","colt45_crouchreload",nullptr);
            a.proDuck=animstore::acquire(block,"2guns_crouchfire");
            if (g.type==22) a.copFire=animstore::acquire(block,"colt45_fire_2hands");
            break;
        case 23: variants("SilenceCrouchfire","CrouchReload",nullptr); break;
        case 24: variants("python_crouchfire","python_crouchreload","python_fire_poor"); break;
        case 25: variants("shotgun_crouchfire",nullptr,"shotgun_fire_poor"); break;
        case 27: variants("buddy_crouchfire","buddy_crouchreload",nullptr); break;
        case 29: variants("UZI_crouchfire","UZI_crouchreload","UZI_fire_poor"); break;
        case 30: case 31: variants("RIFLE_crouchfire","RIFLE_crouchload","RIFLE_fire_poor"); break;
        }

    }
    ide_object obj{};
    std::strcpy(obj.name,g.model);
    if (!original_world_load_mesh(&source,&obj,&a.mesh) || !a.mesh.geometry_count) {
        fprintf(stderr,"Missing weapon model %s\n",g.model);
        return false;
    }
    // The first atomic is usually gunflash, including on the shotgun.
    for (unsigned j=0;j<a.mesh.atomic_count;j++) {
        const auto& atom=a.mesh.atomics[j];
        if (atom.frame>=a.mesh.frame_count || atom.geometry>=a.mesh.geometry_count) continue;
        if (!strcmp(a.mesh.frames[atom.frame].name,"gunflash") ||
            !strcmp(a.mesh.frames[atom.frame].name,"minigun2")) continue;
        a.body=&a.mesh.geometries[atom.geometry];
        break;
    }
    if (!a.body) return false;
    auto& mesh=*a.body;
    if (g.type) {
        // The flash dummy is in the same gun-local frame as the body.
        for (unsigned v=0;mesh.vertices && v<mesh.vertex_count;v++)
            a.muzzle[0]=fmaxf(a.muzzle[0],float(mesh.vertices[3*v]));
        for (unsigned k=0;k<a.mesh.frame_count;k++) {
            const auto& frame=a.mesh.frames[k];
            if (strcasecmp(frame.name,"gunflash") || frame.pos[0]<=.01) continue;
            for (int j=0;j<3;j++) a.muzzle[j]=float(frame.pos[j]);
            break;
        }
    }
    // Normalize the cuff mesh once. Its longest axis spans both hands,
    // independent of the pivot and axis convention in the local DFF.
    if (prop && prop->action==24 && mesh.vertex_count && mesh.vertices) {
        double lo[3]={},hi[3]={};
        for (unsigned v=0;v<mesh.vertex_count;v++) for (int k=0;k<3;k++) {
            double value=mesh.vertices[3*v+k];
            if (!v || value<lo[k]) lo[k]=value;
            if (!v || value>hi[k]) hi[k]=value;
        }
        int axis=0;
        for (int k=1;k<3;k++) if (hi[k]-lo[k]>hi[axis]-lo[axis]) axis=k;
        for (unsigned v=0;v<mesh.vertex_count;v++) {
            auto* p=mesh.vertices+3*v;
            double q[3];
            for (int k=0;k<3;k++) q[k]=p[k]-.5*(hi[k]+lo[k]);
            for (int k=0;k<3;k++) p[k]=q[(axis+k)%3];
        }
    }
    for (unsigned m=0;m<mesh.material_count;m++) {
        uint8_t* pixels=nullptr;
        uint16_t w,h;
        const char* tex=mesh.materials[m].texture;
        if (!*tex || !original_world_load_texture(&source,prop ? prop->txd : g.model,tex,&pixels,&w,&h)) continue;
        glGenTextures(1,&a.texture);
        glBindTexture(GL_TEXTURE_2D,a.texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        free(pixels);
        break;
    }
    if (!a.texture || (g.fire && !a.fire) || (g.reload && !a.reload))
        fprintf(stderr,"Incomplete weapon %s texture=%u fire=%d reload=%d\n",g.model,unsigned(a.texture),!!a.fire,!!a.reload);
    return false;
}
void close() {
    stopMini();
    for (auto& set:driveClips) for (auto& clip:set) {
        if (clip) animstore::release(clip);
        clip=nullptr;
    }
    for (auto& a:assets) {
        for (auto* clip:{a.fire,a.reload,a.duckFire,a.duckReload,a.poorFire,a.proDuck,a.copFire})
            if (clip) animstore::release(clip);
        if (a.texture) glDeleteTextures(1,&a.texture);
        dff_free_model(&a.mesh);
        a={};
    }
    original_world_close(&extra);
    job=0;
}
float reloadWeight(int type,int age,bool local) {
    const int i=indexOf(type);
    if (i<0 || !assets[i].reload) return 0;
    return local ? reloadBlend(duration-loading,duration) : reloadBlend(age,guns[i].load);
}
static void overlay(const anim::Skeleton& rig,anim::Local** poses,int count,int i,
                    int shot,int reloadAge,float weight,bool local,bool duck,unsigned tier) {
    if (i<0 || weight<=0) return;
    const auto& a=assets[i];
    const auto& m=weaponMobility(i,tier);
    auto* fire=a.fire;
    if (duck) {
        if (tier==2 && a.proDuck) fire=a.proDuck;
        else if (a.duckFire) fire=a.duckFire;
    } else if (!tier && a.poorFire) fire=a.poorFire;
    else if (tier==3 && a.copFire) fire=a.copFire;
    const int time=(duck ? m.duck : m.standing).sample(shot);
    const float mix=reloadWeight(guns[i].type,reloadAge,local);
    auto layer=[&](animstore::Clip* clip,bool reload,float amount) {
        anim::Player playback{};
        if (!clip || !anim::play(playback,&rig,animstore::entry(clip))) return;
        // Keep the root and legs on the movement cycle.
        for (int j=0;j<rig.numBones;j++) {
            int id=rig.nodes[j].boneId;
            if (id<2 || id>=40) playback.nodeSeq[j]={};
        }
        if (reload) {
            int length=local ? duration : guns[i].load;
            playback.time=reloadAge*playback.duration/length;
        } else playback.time=time<playback.duration ? time : playback.duration;
        anim::overlayRotations(&rig,playback,poses,count,lroundf(4096*amount));
    };
    if (mix<1) layer(fire,false,weight);
    if (mix>0) layer(duck && a.duckReload ? a.duckReload : a.reload,true,mix*weight);
}
int driveReloadAge() { return loading>0 ? duration-loading : -1; }
DriveAim localDriveAim() {
    const auto& c=pc_car::current();
    const unsigned seat=mp_playing() ? mp_game::seat() : c.doorSeat;
    return seatAim(carFrame(c),pc_car::modelFor(c.type).seatYaw(seat),-aimYaw,aimPitch);
}
bool driveClipReady(float yaw,bool right) { return driveClip(yaw,right)!=nullptr; }
static bool drivePose(const anim::Skeleton& rig,anim::Local** poses,int count,float yaw,bool right,int age,float weight) {
    auto* clip=driveClip(yaw,right);
    anim::Player playback{};
    if (!clip || !anim::play(playback,&rig,animstore::entry(clip))) return false;
    // CTaskSimpleGangDriveBy holds at .267 s, fires at .30 s, loops at .433 s.
    for (int j=0;j<rig.numBones;j++) {
        int id=rig.nodes[j].boneId;
        if (id<2 || id>=40) playback.nodeSeq[j]={};
    }
    playback.time=age>=0 && age<8 ? 18+age : 16;
    if (playback.time>playback.duration) playback.time=playback.duration;
    anim::overlayRotations(&rig,playback,poses,count,lroundf(4096*weight));
    return true;
}
void pose(const anim::Skeleton& rig,anim::Local** poses,int count) {
    float weight=aimBlend();
    if (weight>0 && vehicleAim && !loading) {
        const auto& c=pc_car::current();
        unsigned seat=mp_playing() ? mp_game::seat() : c.doorSeat;
        const float yaw=localDriveAim().yaw;
        if (drivePose(rig,poses,count,yaw,seat&1,shotAge(),weight)) return;
    }
    const int i=selected();
    if (weight>0 && i>=0) overlay(rig,poses,count,i,shotAge(),duration-loading,weight,true,player::isCrouching(),localTier(i));
}
void npcPose(const pc_ped::State& s,const anim::Skeleton& rig,anim::Local* locals) {
    const int i=indexOf(s.weapons.selected);
    if (i>=0 && s.motion==pc_ped::Seated && s.reloadAge<0 &&
        drivePose(rig,&locals,1,s.seatYaw,s.driveRight,s.shotAge,s.aimBlend)) return;
    if (i>=0) overlay(rig,&locals,1,i,s.shotAge,s.reloadAge,mp_playing() ? s.aimBlend : 1.f,false,s.duck,s.gunSkill ? s.gunSkill-1 : 1);
}
static void draw(int i,const dff_geometry* geometry=nullptr,float spin=0) {
    if (i<0 || !assets[i].body) return;
    // The barrel is a separate atomic. Align its authored axis with
    // the wrist's +X direction, then spin only the child geometry.
    if (!geometry && i<Count && guns[i].type==38) {
        const auto& mesh=assets[i].mesh;
        for (unsigned j=0;j<mesh.atomic_count;j++) {
            const auto& atom=mesh.atomics[j];
            if (atom.frame>=mesh.frame_count || atom.geometry>=mesh.geometry_count) continue;
            const auto& frame=mesh.frames[atom.frame];
            if (strcmp(frame.name,"minigun2")) continue;
            double inverse[16]={},child[16]={};
            inverse[15]=child[15]=1;
            for (int k=0;k<9;k++) {
                inverse[k%3*4+k/3]=frame.rot[k];
                child[k/3*4+k%3]=frame.rot[k];
            }
            for (int k=0;k<3;k++) child[12+k]=frame.pos[k];
            glPushMatrix();
            glMultMatrixd(inverse);
            draw(i,assets[i].body);
            glMultMatrixd(child);
            glRotatef(spin*57.29578f,1,0,0);
            draw(i,&mesh.geometries[atom.geometry]);
            glPopMatrix();
            return;
        }
    }
    const auto& g=geometry ? *geometry : *assets[i].body;
    if (!g.vertices || !g.triangles) return;
    bool textured=g.uvs && assets[i].texture;
    if (textured) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,assets[i].texture);
        glColor4ub(255,255,255,255);
    } else {
        glDisable(GL_TEXTURE_2D);
        glColor4ub(75,75,80,255);
    }
    pc_mesh::Triangles batch(textured);
    for (unsigned t=0;t<g.triangle_count;t++) {
        const auto* id=g.triangles+4*t;
        if (id[0]>=g.vertex_count || id[1]>=g.vertex_count || id[2]>=g.vertex_count) continue;
        for (int j=0;j<3;++j) {
            if (textured) batch.uv(g.uvs+2*id[j]);
            batch.vertex(g.vertices+3*id[j]);
        }
    }
    batch.end();
    glEnable(GL_TEXTURE_2D);
}
static const Prop* lookupProp(unsigned special) {
    if (special==13) special=11;
    for (auto& p:props) if (special==p.action) return &p;
    return nullptr;
}
bool hasProp(unsigned special) {
    auto* p=lookupProp(special);
    return p && assets[PropStart+(p-props)].body;
}
static void drawPack(int i,bool running) {
    // Two separate nozzle frames and the pack on the root frame.
    const auto& mesh=assets[i].mesh;
    for (unsigned n=0;n<mesh.atomic_count;n++) {
        const auto& atom=mesh.atomics[n];
        if (atom.frame>=mesh.frame_count || atom.geometry>=mesh.geometry_count) continue;
        const auto& f=mesh.frames[atom.frame];
        glPushMatrix();
        glTranslatef(f.pos[0],f.pos[1],f.pos[2]);
        draw(i,&mesh.geometries[atom.geometry]);
        if (running && !strncmp(f.name,"jetball",7)) {
            const float length=.38f+.055f*sinf(90.f*pc_actor_phase()+n);
            glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT);
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_CULL_FACE);
            glBegin(GL_TRIANGLES);
            for (int axis=0;axis<2;axis++) {
                float x=axis ? .065f : 0, y=axis ? 0 : .065f;
                glColor4ub(120,210,255,255);
                glVertex3f(x,y,-.07f);
                glVertex3f(-x,-y,-.07f);
                glColor4ub(255,150,42,255);
                glVertex3f(0,0,-length);
            }
            glEnd();
            glPopAttrib();
        }
        glPopMatrix();
    }
}
static void gunFlash(int i,int age) {
    if (!particles::enabled || unsigned(age)>=3 || unsigned(i)>=Count) return;
    const int type=guns[i].type;
    if (pc_heavy::handles(type)) return;
    const bool mist=type==41;
    const auto* p=assets[i].muzzle;
    const float length=(mist ? .75f : type==23 ? .065f : type>=25 && type<=27 ? .43f : type>=30 ? .31f : .21f)*(1-age*.21f);
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    glDepthMask(GL_FALSE);
    glBegin(GL_TRIANGLES);
    for (int k=0;k<6;k++) {
        float angle=k*1.04719755f+age*.65f;
        float y=.29f*length*cosf(angle),z=.29f*length*sinf(angle);
        if (mist) glColor4f(.23f,.95f,.34f,.36f);
        else glColor4f(1,.96f,.66f,1);
        glVertex3f(p[0],p[1],p[2]);
        if (mist) glColor4f(.18f,.83f,.25f,.16f);
        else glColor4f(1,.6f,.08f,.8f);
        glVertex3f(p[0]+length*.25f,p[1]+y,p[2]+z);
        if (mist) glColor4f(.21f,.78f,.31f,0);
        else glColor4f(1,.24f,.02f,0);
        glVertex3f(p[0]+length,p[1],p[2]);
    }
    glEnd();
    glPopAttrib();
}
static void drawHand(const anim::Skeleton& rig,const s32* world,int i,int bone=24,float spin=0,int age=-1) {
    for (int j=0;j<rig.numBones;j++) if (rig.nodes[j].boneId==bone) {
        double m[16]={};
        m[15]=1;
        for (int k=0;k<12;k++) m[k/3*4+k%3]=world[12*j+k]/4096.;
        if (i>=PropStart && props[i-PropStart].action==24) {
            // Keep the chain centred between the two wrists across skin sizes.
            for (int k=0;k<rig.numBones;k++) if (rig.nodes[k].boneId==34) {
                double d[3];
                for (int axis=0;axis<3;axis++) {
                    d[axis]=world[12*k+9+axis]/4096.-m[12+axis];
                    m[12+axis]+=.5*d[axis];
                }
                // Construct an orthonormal frame from the wrist line and
                // actor up. Avoid unstable roll if the hands are vertical.
                double xy=hypot(d[0],d[1]),len=hypot(xy,d[2]);
                if (xy>.001) {
                    for (int axis=0;axis<3;axis++) m[axis]=d[axis]/len;
                    m[4]=-d[1]/xy; m[5]=d[0]/xy; m[6]=0;
                    m[8]=-m[2]*m[5]; m[9]=m[2]*m[4]; m[10]=xy/len;
                }
                break;
            }
        }
        glPushMatrix();
        glMultMatrixd(m);
        if (bone==34 && i<Count) glRotatef(180,1,0,0);
        // The flame DFF pipe is inclined relative to the wrist's +X axis.
        if (i>=0 && i<Count && guns[i].type==37) {
            glTranslatef(0,0,.065f);
            glRotatef(30,0,1,0);
        }
        if (i>=PropStart) {
            switch (props[i-PropStart].action) {
            case 2: // CTaskSimpleJetPack::RenderJetPack
                glTranslatef(.1f,.08f,0);
                glRotatef(90,0,1,0);
                break;
            case 11: break;
            // 070A, right-hand bone space with the full hand rotation.
            case 20: glTranslatef(.05f,.03f,-.30f); break;
            case 22: glTranslatef(.05f,.03f,-.05f); break;
            case 23: glTranslatef(.04f,.10f,-.02f); break;
            }
        }
        if (i>=PropStart && props[i-PropStart].action==2) {
            drawPack(i,true);
        } else draw(i,nullptr,spin);
        gunFlash(i,age);
        glPopMatrix();
        break;
    }
}
void drawProp(unsigned special,const anim::Skeleton& rig,const s32* world) {
    if (auto* p=lookupProp(special)) drawHand(rig,world,PropStart+int(p-props),p->bone);
}
void hand(const anim::Skeleton& rig,const s32* world) {
    if ((armed() || mp_playing()) && !pc_scm::rules().playerCombat.hideWeapon) {
        int type=player::g.weaponType;
        drawHand(rig,world,heldMesh(type),24,localSpin.angle,shotAge());
        if (!vehicleAim && twin(type)) drawHand(rig,world,heldMesh(type),34,0,shotAge());
    }
}
void npcHand(const pc_ped::State& s,const anim::Skeleton& rig,const s32* world) {
    if (!mp_playing()) for (int h=2;h<pc_police::Officer+pc_police::Capacity;h++) {
        if (pc_ped::lookup(h)!=&s) continue;
        auto* combat=pc_ped::combatRules(h);
        if (combat && combat->hideWeapon) return;
        break;
    }
    drawHand(rig,world,heldMesh(s.weapons.selected),24,s.barrel.angle,s.shotAge);
    if (s.motion!=pc_ped::Seated && twin(s.weapons.selected,&s)) drawHand(rig,world,heldMesh(s.weapons.selected),34,0,s.shotAge);
}
static int pickupIndex(int model) {
    if (model==335) return Count;
    if (model==342) return Count+1;
    if (model==370) return PropStart;
    if (model==330) return PropStart+1; // cellphone, also used by MAIN before TASK_USE_MOBILE_PHONE
    if (model<321 || model>372) return -1;
    int i=indexOf(scm::Inventory::fromModel(model));
    if (i>=0) return i;
    for (int k=PickupStart;k<AssetCount;k++)
        if (pickupMeshes[k-PickupStart].id==model) return k;
    return -1;
}
void drawCharge() { draw(indexOf(39)); }
void drawGrenade() { draw(Count+1); }
void drawDrops() {
    if (mp_playing()) return;
    pc_heavy::draw();
    for (auto& d:drops) if (d.life) {
        glPushMatrix();
        glTranslatef(d.x,d.z+.55f,-d.y);
        glRotatef(d.life*2.f,0,1,0);
        glRotatef(-90,1,0,0);
        draw(indexOf(d.type));
        glPopMatrix();
    }
}
} // namespace pc_weapons

bool pc_pickup::weaponResident(int model) {
    int index=pc_weapons::pickupIndex(model);
    return index>=0 && pc_weapons::assets[index].body;
}
bool pc_pickup::weapon(int model) {
    return pc_weapons::pickupIndex(model)>=0;
}
void pc_pickup::drawWeapon(int model,float x,float y,float z,uint32_t time) {
    int index=pc_weapons::pickupIndex(model);
    if (index<0) return;
    glPushMatrix();
    glTranslatef(x,z+lift(time),-y);
    glRotatef(float(time%4000)*.09f,0,1,0);
    glRotatef(-90,1,0,0);
    if (model==370) pc_weapons::drawPack(index,false);
    else pc_weapons::draw(index);
    glPopMatrix();
}

bool pc_jetpack::canShoot(int type) { return pc_weapons::jetWeapon(type); }
