#include "platform/pc/checkpoints.h"
#include "game/sprint_energy.h"
#include "platform/collision_source.h"
#include "platform/pc/script_audio.h"
#include "audio/audioengine.h"
#include "audio/aebankloader.h"
#include "platform/pc/script_hud.h"
#include "game/text/gxt.h"
#include "platform/pc/script_world.h"
#include "platform/pc/scm_cutscene.h"
#include "platform/pc/game_state_bridge.h"
#include "platform/pc/script_tasks.h"
#include "platform/pc/script_stream.h"
#include "platform/pc/group_commands.h"
#include "game/combat_rules.h"
#include "game/anim.h"
#include "game/animstore.h"
#include "game/scm_player_rules.h"
#include "platform/pc/pad_state.h"
#include "platform/pc/fight.h"
#include "platform/pc/audio.h"
#include "platform/pc/vehicle_velocity.h"
#include "platform/pc/street.h"
#include "platform/pc/jetpack.h"
#include "platform/pc/heavy.h"
#include "platform/pc/pickup_render.h"
#include "platform/pc/weapons.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/mp_projection.h"
#include "multiplayer/coordinates.h"
#include "platform/pc/police.h"
#include "platform/pc/police_chase.h"
#include "platform/pc/radar.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/gait.h"
#include "platform/pc/car.h"
#include "game/tuning.h"
#include "game/player.h"
#include "game/world.h"
#include "game/waterlevel.h"
#include "game/collision.h"
#include "game/collision_types.h"
#include "game/collision_internal.h"
#include "game/zones.h"
#include "platform/pc/population.h"
#include "game/hospitals.h"
#include "game/scm_vm.h"
#include "game/carrec.h"
#include "game/contact_geometry.h"
extern "C" {
#include "tools/portable/enex.h"
}
#include "platform/pc/script_rails.h"
#include <strings.h>
#include <stdlib.h>
#include "game/scm_host.h"
#include "platform/pc/scm.h"
#include "platform/pc/surf_pose.h"
#include "game/weather.h"
#include "mem/mem.h"
#include <platform/files.h>
#include <math.h>
#include <algorithm>
#include <GL/gl.h>
#include "platform/pc/checkpoint_render.h"
#include <stddef.h>
#include "platform/save_codec.h"

namespace pc_car {
namespace {
#include "platform/pc/scm_model_ids.inc"
constexpr float Deg=57.2957795f;
static_assert(Capacity==scm::Host::CarSlots);
static_assert(pc_ped::Capacity+pc_police::Capacity==scm::DamageHistory::StreetActors);
// CStuntJumpManager. Keep the camera and landing delay separate from
// the DS ambient events tick, which is disabled in the desktop host.
struct UniqueJump {
    int index=-1,vehicle=-1,found=0,completed=0;
    unsigned elapsed=0,settle=0,notice=0;
    bool reached=false,landing=false;
    uint8_t seen[10]{};
    char text[96]{};
} jump;
struct VehicleHost final : scm::Host {
    void buildClothes(const scm::Clothes& clothes) override {
        player::g.highFade=clothes.parts[1].texture==scm::Clothes::key("highfade");
        pc_actor_outfit(clothes);
    }
    bool highFade() override { return player::g.highFade; }
#include "scm_characters.inc"
#include "scm_cars.inc"
#include "scm_world.inc"
#include "scm_trains.inc"
#include "scm_flight.inc"
    entity_limits::VehicleMask syncedTrailers{};
    entity_limits::VehicleMask pendingBikeGround{};
    void placeLinked(int h,const scm::ObjectPose& pose,int parent) override {
        // Keep SCM towing queries intact while packet 210 owns the transform.
        if (links[h-1].trailer && (syncedTrailers&entity_limits::vehicleBit(h-1))) return;
        scm::Host::placeLinked(h,pose,parent);
        if (!mp_playing()) setCarOrientation(h,pose);
    }
    void clipCamera(scm::CameraView& view) const override {
        col::Hit hit;
        if (col::castCamera(view.target,view.eye,hit)) view.shorten(hit.t);
    }
    int stuntVehicle(bool& air) override {
        const auto& c=current();
        const auto& model=modelFor(c.type);
        if (!c.occupied || c.doorSeat || c.stage!=Stage::Free || c.noCollision ||
            !c.health || model.plane() || model.rotor() || model.boat()) return -1;
        air=!c.contacts && !c.supported;
        return selected+1;
    }
    static const StockObjectPhysics* objectPhysics(int model) {
        const int id=modelId(model);
        const auto* end=stockObjectPhysicsIds+sizeof stockObjectPhysicsIds/sizeof *stockObjectPhysicsIds;
        const auto* found=std::lower_bound(stockObjectPhysicsIds,end,id,[](const auto& row,int value) { return row[0]<value; });
        return found!=end && (*found)[0]==id ? &stockObjectPhysics[(*found)[1]] : nullptr;
    }
    void initObjectPhysics(scm::Object& o) override {
        if (const auto* physics=objectPhysics(o.model)) {
            o.mass=physics->mass;
            o.turnMass=physics->turnMass;
        }
    }
    uint32_t pickupMinutes() override { return scene ? scene->clock.minutes_passed : 0; }
    bool heldBone(int h,int node,scm::ObjectPose& out) override {
        return mp_game::scriptBone(h,node,out);
    }
    bool objectInWater(const scm::Object& o) override {
        float level;
        return !world::area() && (!o.area || o.area==13) &&
               water::levelAt(o.pos[0],o.pos[1],level) && o.pos[2]<level;
    }
    void objectBounds(const scm::Object& o,float* box) override {
        const int model=mp_game::collisionModel(o.model);
        const auto* shape=model>=0 ? col::residentModel(model) : nullptr;
        if (!shape) return;
        for (int i=0;i<3;++i) {
            box[i]=shape->bmin[i]/128.f;
            box[i+3]=shape->bmax[i]/128.f;
        }
    }
    animstore::Clip* objectClips[scm::ObjectPool::Capacity]{};
    int bindObjectClip(int h,const char* name,const char* block) override {
        if (!objects.get(h)) return 0;
        const int id=animstore::scriptBlock(block);
        auto* clip=id>=0 ? animstore::acquire(id,name) : nullptr;
        if (!clip) return 0;
        const int length=anim::objectDuration(animstore::entry(clip));
        if (!length) { animstore::release(clip); return 0; }
        releaseObjectClip(h);
        objectClips[h-1]=clip;
        return length;
    }
    void releaseObjectClip(int h) override {
        if (h<=0 || h>scm::ObjectPool::Capacity || !objectClips[h-1]) return;
        animstore::release(objectClips[h-1]);
        objectClips[h-1]=nullptr;
    }
    unsigned propGeneration[scm::ObjectPool::Capacity]{};
    void deleteObject(int h) override {
        if (h>0 && h<=scm::ObjectPool::Capacity) ++propGeneration[h-1];
        pc_scm::clearObjectSupport(h);
        radar.detach(Radar::Object,h);
        Host::deleteObject(h);
        col::invalidateObjects();
    }
    void clearProps() {
        for (int i=1;i<=scm::ObjectPool::Capacity;++i)
            if (objects.get(i)) deleteObject(i);
        for (auto& r:hoists) r={};
        liftObjects=0;
    }
    int createPickup(int model,int type,float x,float y,float z,int ammo) override {
        if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
        if (z<=-100.f) z=getGroundZ(x,y,player::g.z)+.5f;
        int h=Host::createPickup(model,type,x,y,z,ammo);
        if (h) pickups.extra[h-1-scm::Pickups::Stock].droppedAt=ticks;
        return h;
    }
    void detonateProjectiles() override { pc_heavy::detonate(1); }
    void triggerCharge(const scm::WorldEffects::Charge& charge) override {
        if (charge.vehicle<0) pc_heavy::blast(charge.x,charge.y,charge.z,true);
        else if (charge.vehicle<Capacity) {
            const auto& c=cars[charge.vehicle];
            if (c.exists && c.health) pc_heavy::blast(c.x,c.y,c.z,true);
        }
    }
#include "platform/pc/scm_audio.inc"
    bool oneOffSound(int event,const float* xyz) override {
        pc_audio::scriptSound(event,xyz[0],xyz[1],xyz[2]);
        return true;
    }
    void typedExplosion(float x,float y,float z,int type,bool sound) override {
        pc_heavy::blast(x,y,z,sound,type,0,true); // No player source in this opcode.
    }
    void setCharVelocity(int h,const float* v) override {
        if (h==1) {
            if (!current().occupied && player::g.health>0) pc_walk_launch(v[0],v[1],v[2]);
        } else if (!mp_playing()) {
            auto* s=pc_ped::scriptActor(h);
            if (s && !s->car && !s->frozen && s->health>0)
                s->launch={v[0],v[1],v[2],true};
        }
    }
    void charVelocity(int h,float (&v)[3]) override {
        if (h==1 && !current().occupied) pc_walk_velocity(v);
        else if (charInAnyCar(h)) Host::charVelocity(h,v);
        else if (const auto* s=mp_playing() ? mp_game::remote(h) : pc_ped::lookup(h)) {
            v[0]=s->launch.active ? s->launch.x : -sinf(s->heading)*s->speed;
            v[1]=s->launch.active ? s->launch.y : cosf(s->heading)*s->speed;
            v[2]=s->launch.active ? s->launch.z : -s->jetFall;
        }
    }
    void giveWeapon(int t,int n) override { giveCharWeapon(1,t,n); }
    void setWeapon(int t) override { setCharWeapon(1,t); }
    void giveCharWeapon(int h,int t,int n) override {
        if (auto* inv=pc_weapons::inventory(h)) {
            pc_weapons::activate(h,t);
            const bool fresh=!inv->has(t);
            if (t==39 && !inv->has(40)) giveCharWeapon(h,40,1);
            inv->give(t,n);
            pc_weapons::changed(h,t,fresh);
        }
    }
    void setCharWeapon(int h,int t) override {
        auto* inv=pc_weapons::inventory(h);
        if (pc_weapons::parkedAmmo(h,t)>=0) pc_weapons::activate(h,t);
        if (inv && scm::player_rules::selectWeapon(*inv,t)) pc_weapons::changed(h,t);
    }
    int getCharWeapon(int h) override {
        if (mp_playing() && h!=1) { auto* s=mp_game::remote(h); return s ? s->weapons.selected : 0; }
        if (h==1 && pc_weapons::driving()) return player::g.weaponType;
        auto* inv=pc_weapons::inventory(h);
        return inv ? inv->selected : 0;
    }
    bool hasItem(int h,int t) override {
        auto* inv=pc_weapons::inventory(h);
        return inv && (inv->has(t) || pc_weapons::parkedAmmo(h,t)>=0);
    }
    int weaponInSlot(int h,int slot) override {
        auto* inv=pc_weapons::inventory(h);
        return inv ? inv->at(slot) : 0;
    }
    int getCharWeaponAmmo(int h,int t) override {
        auto* inv=pc_weapons::inventory(h);
        int reserve=pc_weapons::parkedAmmo(h,t);
        return reserve>=0 ? reserve : inv ? inv->ammo(t) : 0;
    }
    void setCharAmmo(int h,int t,int n) override {
        pc_weapons::setAmmo(h,t,n);
    }
    void removeCharWeapon(int h,int t) override { pc_weapons::remove(h,t); }
    bool shooting(int h) override {
        if (h==1) return player::g.fired;
        const auto* actor=mp_playing() ? mp_game::remote(h) : pc_ped::lookup(h);
        return actor && actor->fired;
    }
    // CCheckpoints::PlaceMarker. Keep one-frame LOCATE markers separate
    // from script handles and from the server's two checkpoint slots.
    // CTheScripts::AddScriptSphere / RemoveScriptSphere. The low six bits
    // identify gates (0..31) or script cylinders (32..47) across generations.
    scm::Checkpoint gates[32],locations[16],spheres[16];
    int sphereArea[16]{};
    int markerId(int slot) {
        generation=generation%0x1ffffff+1;
        return int(generation*64)+slot;
    }
    int addSphere(float x,float y,float z,float radius) override {
        scm::Checkpoint m{-1,1,x,y,z,radius,0,0,0,clockMs};
        if (!m.valid()) return 0;
        for (int i=0;i<16;i++) if (spheres[i].id<0) {
            m.id=markerId(32+i);
            sphereArea[i]=objectArea();
            spheres[i]=m;
            return m.id;
        }
        return 0;
    }
    void removeSphere(int h) override {
        if (h>0 && spheres[h%16].id==h) spheres[h%16]={};
    }
    void clearSpheres() {
        for (auto& m:spheres) m={};
    }
    int gateArea[32]{};
    unsigned generation=0,locationCount=0;
    scm::Checkpoint* gate(int h) {
        if (h<=0) return nullptr;
        auto& m=gates[h%32];
        return m.id==h ? &m : nullptr;
    }
    int createCheckpoint(int type,float x,float y,float z,float nx,float ny,float nz,float r) override {
        scm::Checkpoint m{-1,type,x,y,z,r,nx,ny,nz,clockMs};
        if (!m.valid()) return 0;
        for (int i=0;i<32;i++) if (gates[i].id<0) {
            m.id=markerId(i);
            gateArea[i]=objectArea();
            gates[i]=m;
            return m.id;
        }
        return 0;
    }
    void deleteCheckpoint(int h) override {
        if (auto* m=gate(h)) *m={};
    }
    void moveCheckpoint(int h,float x,float y,float z) override {
        if (auto* m=gate(h)) m->move(x,y,z);
    }
    void setCheckpointHeading(int h,float degrees) override {
        if (auto* m=gate(h)) {
            m->nextX=m->x-sinf(degrees/Deg);
            m->nextY=m->y+cosf(degrees/Deg);
            m->nextZ=m->z;
        }
    }
    void drawLocation(float x,float y,float z,float r) override {
        scm::Checkpoint m{0,2,x,y,z,r};
        if (locationCount>=16 || !m.valid()) return;
        if (z<=-100.f) m.z=getGroundZ(x,y,player::g.z)+.5f;
        locations[locationCount++]=m;
    }
    struct Corner { float x,y,z; } corners[16];
    unsigned cornerCount=0;
    void drawAreaCorner(float x,float y) override {
        const auto& p=player::g;
        if (cornerCount>=16 || !isfinite(x+y) || hypotf(x-p.x,y-p.y)>60) return;
        col::Hit hit;
        if (col::groundAt(x,y,p.z+5,p.z-5,hit)) corners[cornerCount++]={x,y,hit.z+.06f};
    }
    bool playerJetpack(bool scripted) override {
        return player::g.health>0 && !getPlayerCarHandle() && !pc_scm::mountedCar() &&
               (mp_playing() ? mp_game::specialAction()==2 : scripted);
    }
    bool playerTarget(scm::Parent kind,int h) override {
        unsigned object=0;
        int hit=pc_weapons::target(&object);
        bool prop=object && pc_scm::targetPoint(int(object),nullptr);
        if (kind==scm::Parent::Object) return prop && int(object)==h;
        return kind==scm::Parent::None ? hit!=0 || prop : kind==scm::Parent::Char && hit>0 && hit==h;
    }
    int actorType(int h) override { return pc_ped::actorType(h); }
    const char* turfText=nullptr;
    unsigned turfMs=0;
    bool ambientEvents() override {
        return !mp_playing() && !mp_connecting() && pc_scm::runtime().events.pieceCount;
    }
    bool setPiece(const scm::WorldEvents::Piece& piece) override {
        using Piece=scm::WorldEvents::Piece;
        const auto& cj=player::g;
        if (!pc_police::ready || !pc_scm::rules().streaming || pc_pop::noCops(cj.x,cj.y)) return false;
        bool sent=false;
        for (int i=0;i<piece.units();++i) {
            const auto* pair=piece.xy+4+4*i;
            const float x=pair[0]*.125f,y=pair[1]*.125f,tx=pair[2]*.125f,ty=pair[3]*.125f;
            const float d=hypotf(x-cj.x,y-cj.y);
            col::Hit floor;
            if (d<6 || d>75 || (x==tx && y==ty) || pc_pop::noCops(x,y) ||
                !col::groundAt(x,y,cj.z+6,cj.z-6,floor)) continue;
            if (piece.foot()) {
                if (auto* officer=pc_police::officer(pc_police::create(x,y,floor.z))) {
                    officer->chasing=true;
                    officer->cop.heading=atan2f(x-tx,ty-y);
                    officer->approachX=tx; officer->approachY=ty;
                    officer->approachTicks=600;
                    sent=true;
                }
            } else if (!current().occupied || (x-cj.x)*vx(current())+(y-cj.y)*vy(current())>0) {
                sent|=pc_police::scriptedUnit(x,y,floor.z,tx,ty,piece.type==Piece::Block || piece.type==Piece::BlockPair);
            }
        }
        return sent;
    }
    bool gangDefense() override { return !mp_playing() && !mp_connecting(); }
    bool gangOpposition(int gang,float,float) override {
        return gangDefense() && pc_ped::gangOpposition(gang);
    }
    void gangNotice(const char* text) override {
        turfText=text; // VM notices are string literals.
        turfMs=3000;
    }
    int gangZoneIndex(const char* key) override {
        int16_t bounds[4];
        return zones::findInfo(key,bounds);
    }
    peddata::Zone* gangZones(int& count) override { return pc_pop::zonesTable(count); }
    int cityAt(float x,float y,float z) override { return zones::cityAt(x,y,z); }
    bool inZone(const char* key,float x,float y,float z,bool info) override {
        return zones::contains(key,x,y,z,info);
    }
    void zoneName(float x,float y,float z,bool info,char out[8]) override {
        zones::scriptName(x,y,z,info,out);
    }
    // The pedestrian tick already reads live zone and clock values.
    void refreshPopulation(bool reset) override { if (reset) pc_pop::resetZones(); }
    int populationZone(float x,float y) override { return pc_pop::typeAt(x,y); }
    peddata::Zone* scriptZone(const char* key) override { return pc_pop::scriptZone(key); }
    scm::ScriptRadar radar;
    using Radar=scm::ScriptRadar;
    Radar* scriptRadar() override { return &radar; }
    bool doesBlipExist(int h) override { return radar.get(h)!=nullptr; }
    void removeBlip(int h) override;
    void detach(Radar::Target kind,int h);
    int addBlipForCoord(float x,float y,float z,int sprite) override {
        if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
        return radar.add(Radar::Coord,sprite>0 && sprite<=64 ? sprite : 0,x,y,z,0);
    }
    int addBlipForCar(int h) override {
        float x=0,y=0,z=0;
        return getCarPos(h,x,y,z) ? radar.add(Radar::Car,h,x,y,z,0) : 0;
    }
    int addBlipForChar(int h) override {
        float x=0,y=0,z=0;
        return getCharPos(h,x,y,z) ? radar.add(Radar::Char,h,x,y,z,0) : 0;
    }
    scm::SpriteCommands spriteQueue{};
    scm::SpriteCommands* sprites() override { return &spriteQueue; }
    bool mouseInverted() override { return pc_mouse_inverted(); }
    bool playerControlOn() const override {
        return controlEnabled && cut.phase!=cut.Playing;
    }
    bool playerHorn() override {
        const auto& c=current();
        return c.occupied && !c.doorSeat && c.hornHeld && !c.alarm && !c.mods.hydraulics() && c.health>0;
    }
    int buildingIndex(int id) override { return mp_game::collisionModel(id); }
    int language() override { return pc_game_language(); }
    bool widescreenOption() override { return pc_game_widescreen(); }
    bool subtitlesOn() override { return pc_game_subtitles(); }
    void loadMissionText(const char* table) override {
        TheText.loadMission(pc_game_text_path(),table);
    }
    const char* messageText(const char* key) override { return pc_scm::messageText(key); }
    int addBlipForObject(int h) override {
        auto* o=objects.get(h);
        return o ? radar.add(Radar::Object,h,o->pos[0],o->pos[1],o->pos[2],o->area) : 0;
    }
    int addBlipForPickup(int h) override {
        auto* p=pickups.get(h);
        return p && p->live() ? radar.add(Radar::Pickup,h,p->x,p->y,p->z,0) : 0;
    }
    void removePickup(int h) override {
        Host::removePickup(h);
        radar.detach(Radar::Pickup,h);
    }
    void trackBlips() {
        for (auto& m:radar.slots) {
            if (m.target==Radar::Object) {
                auto* o=objects.get(m.handle);
                if (!o) radar.detach(Radar::Object,m.handle);
                else if (m.x!=o->pos[0] || m.y!=o->pos[1] || m.z!=o->pos[2] || m.area!=o->area) {
                    m.x=o->pos[0]; m.y=o->pos[1]; m.z=o->pos[2]; m.area=o->area;
                    ++radar.version;
                }
                continue;
            }
            if (m.target==Radar::Pickup) {
                auto* p=pickups.get(m.handle);
                if (!p || !p->live()) radar.detach(Radar::Pickup,m.handle);
                continue;
            }
            if (m.target!=Radar::Car && m.target!=Radar::Char) continue;
            float x=0,y=0,z=0;
            bool found=m.target==Radar::Car ? getCarPos(m.handle,x,y,z) : getCharPos(m.handle,x,y,z);
            if (!found) { detach(m.target,m.handle); continue; }
            if (x!=m.x || y!=m.y || z!=m.z) {
                m.x=x; m.y=y; m.z=z;
                ++radar.version;
            }
        }
    }
    void* allocBytes(size_t n) override { return mem::alloc(n,mem::TAG_WORLD); }
    void freeBytes(void* p) override { mem::free(p); }
    int typeFor(int id) {
        for (int i=pc_police::Bike;i<pc_police::End;i++)
            if (id==pc_police::vehicles[i-pc_police::Bike] && pc_police::available(i)) return i;
        for (int i=0;i<ModelCount;i++) if (id>0 && modelFor(i).ide.id==id) return i;
        int type=onlineType(id);
        return type>=ModelCount ? type : trafficModelType(id);
    }
#include "platform/pc/scm_scene.inc"
    // CTheScripts::UpdateObjectIndices. Packed worlds retain IDE IDs only.
    static int modelId(int id) {
        if (id>=0) return id;
        const auto& h=pc_scm::runtime().header();
        constexpr unsigned count=sizeof scriptModelIds/sizeof *scriptModelIds;
        const unsigned index=0u-unsigned(id);
        return h.seg1UsedObjects==scriptModelSegment && h.numUsedObjects==count &&
               index<count && scriptModelIds[index] ? scriptModelIds[index] : -1;
    }
    int modelRequestKey(int id) override {
        const int resolved=modelId(id);
        return resolved<0 ? id : resolved;
    }
    bool modelDefined(int id) override {
        id=modelId(id);
        if (id<0 || !scene) return false;
        if (!id) return true;
        if (id<300) return pc_ped::definedPed(id);
        if (pc_pickup::weapon(id)) return true;
        if (id>=400 && id<=611) return paints[id-400].name[0]!=0;
#if defined(__vita__) || defined(__3DS__)
        return pc_packed_mesh_state(id)>=0;
#else
        return original_world_model(&scene->world,id)!=nullptr;
#endif
    }
    uint8_t vehicleType(int id) override {
        if (id>=400 && id<=611 && paints[id-400].name[0]) return paints[id-400].type;
        return vehdata::VEH_UNKNOWN;
    }
    void loadSpecialCharacter(int slot,const char* name) override { pc_ped::specialName(slot,name); }
    bool specialLoaded(int slot) override { return pc_ped::specialLoaded(slot); }
    void unloadSpecialCharacter(int slot) override { pc_ped::specialName(slot,""); }
    ModelState modelState(int id,int) override {
        id=modelId(id);
        if (!id) return Ready;
        if (id<0 || !scene) return Failed;
        if (id<300) return pc_ped::cachedSkin(id)>=0 ? Ready : Pending;
        if (pc_pickup::weapon(id)) return pc_pickup::weaponResident(id) ? Ready : Failed;
        if (id>=400 && id<=611) return typeFor(id)>=0 ? Ready : Pending;
#if defined(__vita__) || defined(__3DS__)
        int state=pc_packed_mesh_state(id);
        return state<0 ? Failed : state ? Ready : Pending;
#else
        if (!original_world_model(&scene->world,id)) return Failed;
        for (unsigned i=0;i<scene->model_limit;++i) {
            const auto& slot=scene->cache[i];
            if (slot.loaded && slot.id==id) return slot.loaded>0 ? Ready : Failed;
        }
        return Pending;
#endif
    }
    bool closestRoad(float x,float y,float z,int rank,float* out) override {
        return pc_car::closestRoad(x,y,z,rank,out);
    }
    bool modelResident(int id) override { return modelState(id,0)==Ready; }
    int requestModel(int id) override {
        return modelState(id,0)==Failed ? ModelMissing : modelId(id);
    }
    int createCar(int id,float x,float y,float z) override {
        int type=typeFor(id);
        if (type<0 || !isfinite(x+y+z)) return 0;
        for (int i=0;i<Capacity;i++) if (!cars[i].exists) {
            resetDamage(i);
            cars[i]={};
            cars[i].exists=true;
            cars[i].missionOwned=pc_scm::runtime().inMissionThread();
            cars[i].rules|=scm::EntityRules::ProvidesCover;
            cars[i].type=type;
            // Fixed liveries (including police cars) use the sole carcols pair.
            if (id>=400 && id<=611 && paints[id-400].count==1 && !mp_playing() && !mp_connecting())
                changeCarColour(i+1,paints[id-400].first,paints[id-400].second);
            cars[i].extras=pc_scm::runtime().extras().take(id);
            cars[i].plate=pc_scm::runtime().takePlate(id);
            setCarPos(i+1,x,y,z);
            return i+1;
        }
        return 0;
    }
    bool carPose(int h,scm::ObjectPose& pose) override {
        if (!getCarPos(h,pose.pos[0],pose.pos[1],pose.pos[2])) return false;
        const auto& c=cars[h-1];
        pose.rotate(c.pitch*Deg,c.roll*Deg,getCarHeading(h));
        return true;
    }
    // 0464/06A7 use continuous attachment updates. Do not reset the
    // camera, the walk cycle or collision streaming on every frame.
    void placeMounted(int h,float x,float y,float z,float heading) override {
        if (h!=1) return Host::placeMounted(h,x,y,z,heading);
        if (current().occupied || !isfinite(x+y+z+heading)) { detachChar(h); return; }
        auto& p=player::g;
        p.x=x; p.y=y; p.z=z; p.heading=heading/Deg; p.speed=0;
    }
    pc_weapons::MountGear gear[sizeof mounts/sizeof *mounts]{};
    void mountChanged(int h,bool) override {
        // Also restore the old slot when replacing a live mount.
        for (auto& g:gear) if (g.actor==h) g.restore();
        if (h==1) clearSurf(0);
    }
    void armMount(int h,int type,float pitch) override {
        if (auto* m=mountFor(h))
            gear[m-mounts].equipFor(h,type,fminf(90.f,fabsf(pitch))/Deg);
    }
    bool doesCarExist(int h) override { return h>0 && h<=Capacity && cars[h-1].exists; }
    bool isCarDead(int h) override { return !doesCarExist(h) || !cars[h-1].health; }
    void tryUnstick(int h) override {
        if (isCarDead(h) || mp_playing()) return;
        auto& c=cars[h-1];
        if (!c.occupied && c.stage==Stage::Free && magnitude(c)<1) { c.speed=-2; c.coast=30; }
    }
    bool recoverCar(int h,int nodes) override {
        return !mp_playing() && !isCarDead(h) && recoverOnRoad(h-1,nodes);
    }
    bool carInWater(int h) override {
        return doesCarExist(h) && waterState(cars[h-1])!=WaterState::Dry;
    }
    float carMass(int h) override {
        return doesCarExist(h) ? modelFor(cars[h-1].type).handling.mass : 0.f;
    }
    // 07D5, CPhysical::ApplyForce. The SCM offset is a world-space
    // lever from the centre of mass. Convert 50 Hz increments to SI.
    void forceCar(int h,const float* force,const float* offset) override {
        if (isCarDead(h)) return;
        auto& c=cars[h-1];
        if (mp_playing() && (c.remoteDriver || (c.occupied && mp_game::passenger()))) return;
        const auto& model=modelFor(c.type);
        const auto& m=model.handling;
        if (!(m.mass>0 && m.turn_mass>0)) return;
        float speed[]={vx(c),vy(c),c.vertical},arm[3],impulse[3];
        for (int i=0;i<3;i++) {
            arm[i]=fmaxf(-12.f,fminf(12.f,offset[i]));
            const float dv=50*fmaxf(-2.f,fminf(2.f,force[i]/m.mass));
            impulse[i]=dv*m.mass;
            const float limit=fmaxf(250.f,fabsf(speed[i]));
            speed[i]=fmaxf(-limit,fminf(limit,speed[i]+dv));
        }
        if (!impulse[0] && !impulse[1] && !impulse[2]) return;
        const float co=cosf(c.heading),si=sinf(c.heading);
        c.speed=speed[1]*co-speed[0]*si;
        c.lateral=speed[0]*co+speed[1]*si;
        c.vertical=speed[2];
        setWorldTurn(c,(arm[1]*impulse[2]-arm[2]*impulse[1])/m.turn_mass,
                       (arm[2]*impulse[0]-arm[0]*impulse[2])/m.turn_mass,
                       (arm[0]*impulse[1]-arm[1]*impulse[0])/m.turn_mass,true);
        if (!c.occupied && !c.traffic) c.coast=70;
    }
    void setCarHeavy(int h,bool on) override {
        if (doesCarExist(h)) cars[h-1].heavy=on;
    }
    void setCarCollision(int h,bool on) override {
        if (!doesCarExist(h)) return;
        auto& car=cars[h-1];
        car.noCollision=!on;
        if (!on) {
            car.contacts=car.sliding=car.spinning=car.locked=0;
            car.supported=false;
        } else if (!car.occupied && !car.traffic && (magnitude(car)>0 || car.vertical))
            car.coast=70;
    }
    int getCarHealth(int h) override { return doesCarExist(h) ? cars[h-1].health : 0; }
    void explodeCar(int h) override {
        if (!doesCarExist(h) || cars[h-1].health<=0) return;
        cars[h-1].playerDamage=h==rc.handle;
        pc_car::explode(cars[h-1]);
    }
    void setCarHealth(int h,int hp) override {
        if (!doesCarExist(h)) return;
        auto& c=cars[h-1];
        c.health=hp>0 ? hp : 0;
        if (c.health>=250) c.burnTicks=c.wreckTicks=0;
        if (!c.health) c.speed=0;
    }
    void setCarRules(int h,uint16_t mask,uint16_t value) override {
        if (doesCarExist(h)) cars[h-1].rules=(cars[h-1].rules&~mask)|(value&mask);
    }
    void setTyreBurst(int h,int tyre,bool burst) override {
        if (!doesCarExist(h)) return;
        auto& c=cars[h-1];
        auto mask=scm::tyreMask(tyre);
        if (!burst) c.burst&=~mask;
        else if (!(c.rules&scm::EntityRules::ProtectTyres)) c.burst|=mask;
    }
    bool tyreBurst(int h,int tyre) override {
        return doesCarExist(h) && (cars[h-1].burst&scm::tyreMask(tyre));
    }
    void setDoorRatio(int h,int i,float ratio) override {
        if (doesCarExist(h)) setDoor(cars[h-1],i,ratio);
    }
    scm::DoorInfo carDoorInfo(int h,int i) override {
        if (!doesCarExist(h) || unsigned(i)>=6) return {};
        const auto& c=cars[h-1];
        bool missing=c.missing&Doors[i];
        return {missing ? 0.f : c.doors[i],bool(c.damaged&Doors[i]),missing};
    }
    void changeCarPart(int h,bool panel,int i,scm::PartAction action,bool debris) override {
        if (!doesCarExist(h) || unsigned(i)>=(panel ? 7u : 6u)) return;
        auto& c=cars[h-1];
        unsigned bit=panel ? Panels[i] : Doors[i];
        if (action==scm::PartAction::Repair) {
            c.dent(bit)=0;
            c.damaged&=~bit;
            c.missing&=~bit;
        } else {
            if ((c.rules&scm::EntityRules::HideDamage) || (c.missing&bit)) return;
            if (action==scm::PartAction::Damage) { c.damaged|=bit; return; }
            removePart(c,bit,debris);
            return;
        }
        if (!panel) { c.doors[i]=0; c.freeDoors&=~(1u<<i); }
    }
    void controlDoor(int h,int i,int state,float ratio) override {
        if (!doesCarExist(h) || unsigned(i)>=6 || unsigned(state)>4 || !isfinite(ratio)) return;
        using Action=scm::PartAction;
        if (state==4) { changeCarPart(h,false,i,Action::Remove,false); return; }
        auto& c=cars[h-1];
        if ((c.missing&Doors[i]) || state<2) changeCarPart(h,false,i,Action::Repair,false);
        if (state>=2) changeCarPart(h,false,i,Action::Damage,false);
        setDoor(c,i,ratio);
        c.freeDoors=(c.freeDoors&~(1u<<i))|((state&1)<<i);
    }
    bool carVisiblyDamaged(int h) override { return doesCarExist(h) && cars[h-1].damaged; }
    void fixCar(int h) override { if (doesCarExist(h)) repair(cars[h-1]); }
    void deleteCar(int h) override {
        if (h && h==rc.handle) { rc.created=false; endRemote(); }
        if (doesCarExist(h) && (!cars[h-1].occupied || exitCar())) {
            pendingBikeGround&=~entity_limits::vehicleBit(h-1);
            forgetVehicle(h);
            releaseMounts(scm::Parent::Car,h);
            clearSurf(h);
            detach(Radar::Car,h);
            for (auto& c:cars) if (c.order.target==h) c.stopOrder();
            pc_ped::clearPassengers(h);
            cars[h-1]={};
        }
    }
    bool getCarPos(int h,float& x,float& y,float& z) override {
        if (!doesCarExist(h)) return false;
        const auto& car=cars[h-1];
        x=car.x; y=car.y; z=car.z;
        return true;
    }
    void setCarPos(int h,float x,float y,float z) override {
        if (!doesCarExist(h) || !isfinite(x+y+z)) return;
        auto& car=cars[h-1];
        placeCarOrigin(car,x,y,z);
        if (modelFor(car.type).bike() && !mp_playing() && !mp_connecting() && !groundBike(car))
            pendingBikeGround|=entity_limits::vehicleBit(h-1);
    }
    // CREATE_CAR / SET_CAR_COORDINATES can supply a road surface before
    // collision streams in. Parked bikes have no suspension tick until mounted.
    static bool groundBike(Car& car) {
        const float height=modelFor(car.type).rideHeight;
        col::Hit ground{};
        if (!col::groundAt(car.x,car.y,car.z+.25f,car.z-height,ground)) return false;
        if (ground.nz>=.68f) {
            car.z=ground.z+height;
            car.groundZ=ground.z;
            settle(car);
        }
        return true;
    }
    void retryBikeGround() {
        for (auto bits=pendingBikeGround;bits;bits&=bits-1) {
            int i=entity_limits::firstVehicle(bits);
            auto& c=cars[i];
            if (c.exists && !c.occupied && !c.traffic && !c.speed && !c.vertical && !c.lateral &&
                modelFor(c.type).bike()) {
                if (fabsf(c.x-player::g.x)>40 || fabsf(c.y-player::g.y)>40) continue;
                if (!groundBike(c)) continue;
            }
            pendingBikeGround&=~entity_limits::vehicleBit(i);
        }
    }
    void placeCarOrigin(Car& car,float x,float y,float z) {
        pendingBikeGround&=~entity_limits::vehicleBit(&car-cars);
        car.x=x; car.y=y; car.z=z;
        car.vertical=car.pitchRate=car.rollRate=0;
        car.contacts=0;
        car.supported=false;
        car.balanceZ=car.balanceTicks=0;
        car.groundZ=z;
    }
    void setCarExact(int h,float x,float y,float z) override {
        if (!doesCarExist(h) || !isfinite(x+y+z)) return;
        auto& car=cars[h-1];
        placeCarOrigin(car,x,y,z);
        car.speed=car.lateral=car.yawRate=0;
        if (car.occupied && h==selected+1 && scene)
            pc_walk_restart(scene,x,y,z,car.heading);
    }
    float getCarHeading(int h) override {
        return doesCarExist(h) ? fmodf(cars[h-1].heading*Deg+360,360) : 0;
    }
    void setCarHeading(int h,float degrees) override {
        if (doesCarExist(h)) setWorldHeading(cars[h-1],degrees);
    }
    bool isCarUpsideDown(int h) override {
        return doesCarExist(h) && cars[h-1].upZ()<-.5f;
    }
    bool allWheelsDown(int h) override {
        if (isCarDead(h)) return false;
        const auto& c=cars[h-1];
        const auto& m=modelFor(c.type);
        return !m.boat() && c.contacts==(m.bike() ? 5 : 15);
    }
    bool carAirborne(int h) override {
        if (!doesCarExist(h) || !col::available()) return false;
        const auto& c=cars[h-1];
        if (c.contacts || c.supported || (!mp_playing() && !c.occupied && !c.coast && !c.vertical)) return false;
        col::Hit ground;
        return !col::groundAt(c.x,c.y,c.z,c.z-modelFor(c.type).rideHeight-.45f,ground);
    }
    // CTheScripts::IsVehicleStopped and IsPedStopped. Match the DS host's
    // 0.2 m/s threshold using PC velocities in metres per second.
    static constexpr float stoppedSpeedSq=.2f*.2f;
    bool carStopped(int h) override {
        if (!doesCarExist(h)) return false;
        const auto& c=cars[h-1];
        return c.speed*c.speed+c.lateral*c.lateral+c.vertical*c.vertical < stoppedSpeedSq;
    }
    bool charStopped(int h) override {
        if (!doesCharExist(h)) return false;
        if (const int car=carUsing(h)) return carStopped(car);
        if (passengerBusy(h)) return false;
        if (h==1) {
            if (pc_scm::rules().playerFrozen) return true;
            const int motion=pc_actor_motion();
            if (player::isClimbing() || player::inAir() || motion==PC_LAUNCH ||
                motion==PC_JUMP || motion==PC_LAND || motion==PC_PLANT) return false;
        } else if (!mp_playing()) {
            if (const auto* actor=pc_ped::lookup(h); actor && actor->frozen) return true;
        }
        float v[3]{};
        charVelocity(h,v);
        return v[0]*v[0]+v[1]*v[1]+v[2]*v[2] < stoppedSpeedSq;
    }
    float getCarSpeed(int h) override {
        return doesCarExist(h) ? hypotf(magnitude(cars[h-1]),cars[h-1].vertical) : 0;
    }
    scm::CarMods* carMods(int h) override {
        return doesCarExist(h) ? &cars[h-1].mods : nullptr;
    }
    bool upgradeReady(int part) override { return pc_car::upgradeReady(part); }
    void paintjob(int h,int job) override {
        if (doesCarExist(h)) cars[h-1].paintjob=job>=0 && job<scm::paintCount(carInfo(h).model) ? job : -1;
    }
    int currentPaint(int h) override {
        if (!doesCarExist(h)) return -1;
        const int job=cars[h-1].paintjob;
        return paintReady(carInfo(h).model,job) ? job : -1;
    }
    void changeCarColour(int h,int first,int second) override {
        if (!doesCarExist(h)) return;
        if (unsigned(first)<256) cars[h-1].primaryColor=first;
        if (unsigned(second)<256) cars[h-1].secondaryColor=second;
    }
    // Preserve the desktop -1 palette sentinel alongside all 256 network colours.
    void snapshotPaint(int h,bool restore) override {
        auto& c=cars[h-1];
        if (restore) {
            c.primaryColor=c.savedColours[0];
            c.secondaryColor=c.savedColours[1];
            c.paintjob=int(c.mods.savedPaint)-1;
        } else {
            c.savedColours[0]=c.primaryColor;
            c.savedColours[1]=c.secondaryColor;
            c.mods.savedPaint=c.paintjob+1;
        }
    }
    void setCarLock(int h,int mode) override {
        if (!doesCarExist(h) || unsigned(mode)>scm::CarAccess::DamageableLock) return;
        auto& c=cars[h-1];
        c.access.lock=mode;
        if (mode==scm::CarAccess::ForceShut)
            for (int i=2;i<6;i++) setDoor(c,i,0);
    }
    int carLock(int h) override { return doesCarExist(h) ? cars[h-1].access.lock : 0; }
    void switchCarSiren(int h,bool on) override {
        if (doesCarExist(h)) cars[h-1].siren=on;
    }
    void forceCarLights(int h,int mode) override {
        if (doesCarExist(h) && unsigned(mode)<=scm::CarLights::On) cars[h-1].lightControl.forced=mode;
    }
    void setCarLights(int h,bool on) override {
        if (doesCarExist(h)) cars[h-1].lightControl.manual=on ? scm::CarLights::On : scm::CarLights::Off;
    }
    void setCarEngineOn(int h,bool on) override {
        if (!doesCarExist(h)) return;
        auto& car=cars[h-1];
        if (on && (car.mods.engineBroken || !car.health)) return;
        // 081D already holds the motor off until the damage is cleared.
        if (!car.mods.engineBroken)
            car.ignition=on ? Car::Ignition::On : Car::Ignition::Off;
        if (!car.engineOn()) car.engineRatio=car.power=0;
    }
    void setCarTraction(int h,float factor) override {
        // 0423 affects AI control only, as in veh::setAITraction.
        if (doesCarExist(h)) cars[h-1].aiTraction=factor;
    }
    void spinRotor(int h) override {
        if (isCarDead(h)) return;
        auto& c=cars[h-1];
        const auto& m=modelFor(c.type);
        if ((!m.rotor() && !m.plane()) || c.mods.engineBroken) return;
        c.ignition=Car::Ignition::On;
        c.rotorRPM=1;
        if (!c.occupied) c.coast=70;
    }
    void planeThrottle(int h,float value) override {
        if (isCarDead(h) || !modelFor(cars[h-1].type).plane()) return;
        auto& c=cars[h-1];
        c.scriptThrottle=value;
        if (!c.occupied && c.engineOn()) c.coast=70;
    }
    void setCarForwardSpeed(int h,float v) override {
        if (!isCarDead(h) && isfinite(v)) {
            auto& car=cars[h-1];
            // Match veh::setForwardSpeed. SCM replaces the velocity along
            // the forward axis even when the tyres are currently sliding.
            v=fmaxf(-250.f,fminf(250.f,v));
            car.speed=v*cosf(car.pitch);
            car.vertical=v*sinf(car.pitch);
            car.lateral=0;
        }
    }
    // 07DA/07DB arrive in world axes after the VM applies the car basis.
    void setCarTurn(int h,const float* v,bool add) override {
        if (!doesCarExist(h)) return;
        pc_car::setWorldTurn(cars[h-1],v[0],v[1],v[2],add);
    }
    void carVelocity(int h,float (&v)[3]) override {
        if (!doesCarExist(h)) { v[0]=v[1]=v[2]=0; return; }
        const auto& car=cars[h-1];
        v[0]=vx(car); v[1]=vy(car); v[2]=car.vertical;
    }
    scm::VehicleInfo carInfo(int h) override {
        scm::VehicleInfo info{};
        if (doesCarExist(h)) {
            const auto& car=cars[h-1];
            const auto& model=modelFor(car.type);
            using Info=scm::VehicleInfo;
            info.kind=model.rotor() ? Info::Heli : model.plane() ? Info::Plane :
                      model.boat() ? Info::Boat : model.train() ? Info::Train :
                      model.bike() ? Info::Bike : Info::Other;
            info.burning=burning(car);
            info.carClass=model.ide.car_class;
            info.primary=car.primaryColor;
            info.secondary=car.secondaryColor;
            info.model=mp_playing() ? mp_game::model(h) : model.ide.id;
            const float horizontal=cosf(car.pitch);
            info.forwardX=-sinf(car.heading)*horizontal;
            info.forwardY=cosf(car.heading)*horizontal;
            info.upZ=cosf(car.roll)*horizontal;
            info.modelFlags=model.handling.model_flags;
            info.handlingFlags=model.handling.handling_flags;
        }
        return info;
    }
    // CRemote::GivePlayerRemoteControlledCar. Drive through the normal
    // physics path, but keep the return transform outside the vehicle pool.
    struct Remote {
        int handle{};
        bool created{},contact{};
        float x{},y{},z{},heading{};
    } rc;
    int remoteCar() override { return rc.handle; }
    bool playerRemote() override {
        return rc.handle && rc.handle==getPlayerCarHandle() && !mp_playing();
    }
    void endRemote() override {
        if (!rc.handle) return;
        auto old=rc;
        rc={};
        if (current().occupied && selected+1==old.handle) {
            current().occupied=false;
            current().hornHeld=false;
            current().coast=70;
            if (scene) pc_walk_restart(scene,old.x,old.y,old.z,old.heading);
        }
        if (old.created && doesCarExist(old.handle)) deleteCar(old.handle);
    }
    void takeRemote(int h,bool created) override {
        if (mp_playing() || mp_connecting() || !scene || isCarDead(h) || h==rc.handle) return;
        endRemote();
        const auto& p=player::g;
        Remote next{h,created,false,p.x,p.y,p.z,p.heading};
        if (!scriptBoard(h,0,-1,true)) {
            if (created) deleteCar(h);
            return;
        }
        rc=next;
        current().traffic=false;
        current().stopOrder();
        current().hornHeld=false;
        scene->yaw=-current().heading;
        orbitCamera(*scene);
    }
    int getPlayerCarHandle() override { return current().occupied ? selected+1 : 0; }
    bool isPlayerInAnyCar() override { return current().occupied; }
    bool isPlayerInCar(int h) override { return h>0 && getPlayerCarHandle()==h; }
    pc_world_view* scene=nullptr;
    pc_scm::Cutscene cut{};
    unsigned introWait{};
    bool skipDown{},skipEdge{};
    bool skipPressed() override { return skipEdge; }
    void loadCutscene(const char* name) override {
        if (!mp_playing() && !mp_connecting()) cut.request(name);
    }
    bool hasCutsceneLoaded() override { return cut.phase!=cut.Idle && !cut.loading(); }
    void startCutscene() override { cut.start(); }
    void sceneOffset(float* xyz) override {
        if (cut.offsetFound) memcpy(xyz,cut.offset,sizeof cut.offset);
    }
    uint32_t getCutsceneTimeMs() override { return cut.elapsed; }
    bool hasCutsceneFinished() override {
        return cut.phase==cut.Finished || cut.phase==cut.Missing || cut.phase==cut.Idle;
    }
    bool cutsceneSkipped() override { return cut.skipped; }
    void clearCutscene() override { cut.clear(); }
    void faceCamera(bool front) override {
        if (!scene || mp_playing()) return;
        const float heading=current().occupied ? current().heading : player::g.heading;
        scene->yaw=remainderf(-heading+(front ? 3.14159265f : 0.f),6.2831853f);
        scene->pitch=.18f;
        if (current().occupied) orbitCamera(*scene);
        else pc_walk_camera(scene,0,0,0);
    }
    scm::CameraView gameCamera() override {
        scm::CameraView out{};
        if (!scene) return out;
        // Start FOV blends at the gameplay projection, including scope zoom.
        out.fov=atanf(pc_game_half_height(pc_weapon_zoom())/.75f)*114.591559f;
        out.eye[0]=scene->x; out.eye[1]=scene->y; out.eye[2]=scene->z;
        float d=4.3f*cosf(scene->pitch);
        out.target[0]=scene->x+d*sinf(scene->yaw);
        out.target[1]=scene->y+d*cosf(scene->yaw);
        out.target[2]=scene->z-4.3f*sinf(scene->pitch);
        return out;
    }
    // CCam::Process_FollowPed_SA stores the orbit angles in radians.
    bool unfixedCamera(float vertical,float horizontal) override {
        if (!scene) return false;
        scene->pitch=fminf(1.12f,fmaxf(pc_weapons::FootPitchMin,-vertical));
        scene->yaw=atan2f(-cosf(horizontal),-sinf(horizontal));
        if (current().occupied) orbitCamera(*scene);
        else pc_walk_camera(scene,0,0,0);
        return true;
    }
    void getTimeOfDay(int& h,int& m) override {
        h=scene->clock.hour;
        m=scene->clock.minute;
    }
    void setTimeOfDay(int h,int m) override {
        scene->clock.hour=(h%24+24)%24;
        scene->clock.minute=(m%60+60)%60;
        scene->clock_fraction=0;
    }
    // CStats stores integer and floating point identifiers separately.
    int intStats[343]{};
    float floatStats[256]{};
    float getFloatStat(int id) override {
        const auto& g=player::g;
        if (id==21) return g.fat;
        if (id==22) return g.fitness.stamina;
        if (id==23) return g.muscle;
        if (id==24) return g.fitness.healthStat;
        if (id==64 && floatStats[id]<0) return pc_weapon_yolo() ? 1000.f : 0.f;
        return unsigned(id)<256 ? floatStats[id] : 0.f;
    }
    void setFloatStat(int id,float value) override {
        auto& g=player::g;
        const float bounded=fminf(1000.f,fmaxf(0.f,value));
        if (id==21) g.fat=bounded;
        else if (id==22) g.fitness.stamina=bounded;
        else if (id==23) g.muscle=bounded;
        else if (id==24) g.fitness.setHealthStat(int(fmaxf(569.f,bounded)),g.maxHealth,g.health);
        else if (unsigned(id)<256) floatStats[id]=id==64 ? bounded : value;
    }
    float totalRespect() override { return fmaxf(getFloatStat(64),player::g.missionRespect*10.f); }
    bool canDismiss(int h) override { return pc_ped::canDismiss(h); }
    int getIntStat(int id) override {
        if (id==144) return jump.found;
        if (id==145) return jump.completed;
        return unsigned(id)<343 ? intStats[id] : 0;
    }
    void setIntStat(int id,int value) override {
        if (id==326 && unsigned(value)>=11) value=0;
        if (id==144) jump.found=value;
        else if (id==145) jump.completed=value;
        else if (unsigned(id)<343) intStats[id]=id==229 ? (value<0 ? 0 : value>1000 ? 1000 : value) : value;
    }
    void advanceDay() override { sa_clock_next_day(&scene->clock); }
    void readClock(scm::ClockSnapshot& c) override {
        getTimeOfDay(c.hour,c.minute);
        c.second=int(scene->clock_fraction*60);
        c.day=scene->clock.day;
        c.month=scene->clock.month;
        c.weekday=scene->clock.weekday;
    }
    void restoreClock(const scm::ClockSnapshot& c) override {
        setTimeOfDay(c.hour,c.minute);
        scene->clock_fraction=c.second/60.f;
        scene->clock.day=c.day;
        scene->clock.month=c.month;
        scene->clock.weekday=c.weekday;
    }
    void forceWeather(int id,bool now) override {
        if (id<0 || id>=weather::NUM_WEATHERS) return;
        if (now) weather::forceWeatherNow(weather::Type(id));
        else weather::forceWeather(weather::Type(id));
    }
    void releaseWeather() override { weather::releaseWeather(); }
    void appropriateWeather() override { weather::setToAppropriateTypeNow(player::g.x,player::g.y); }
    bool emergencyVehicle(int h) override {
        return doesCarExist(h) && (pc_police::driver(h) ||
            scm::TrafficRules::emergencyModel(modelFor(cars[h-1].type).ide.id));
    }
    unsigned clockMs=0,quietMs=0,ticks=0,remainder=0;
    unsigned bulletHundredths=0;
    unsigned chaos=0,paroleMs=0,paroleChaos=0;
    // CWanted::ClearWantedLevelAndGoOnParole
    void suspendWanted() override {
        if (mp_playing() || (!chaos && !paroleMs)) return;
        if (chaos) paroleChaos=chaos;
        paroleMs=20000;
        chaos=quietMs=0;
        reports={};
        syncStars();
    }
    unsigned deathMs=0;
    scm::RestartPoint destination{};
    wanted_rules::Queue<> reports;
    void applyCrime(const wanted_rules::Report& event);
    void updateCrimes();
    void syncStars();
    bool arrested(int h) override {
        if (h==1) return pc_police::detained;
        const auto* state=actorCombat(h);
        return state && state->detained && !isCharDead(h);
    }
    int createChar(int type,int model,float x,float y,float z) override {
        using namespace pc_police;
        if (mp_playing() || !isfinite(x+y+z)) return 0;
        const int h=ready && type==6 && model==pc_police::Model && !world::area()
            ? create(x,y,z) : pc_ped::createScript(type,model,x,y,z);
        if (auto* actor=pc_ped::scriptActor(h)) actor->missionOwned=pc_scm::runtime().inMissionThread();
        return h;
    }
    void retainActor(int h) override {
        if (auto* actor=pc_ped::scriptActor(h)) actor->missionOwned=false;
    }
    void deleteChar(int h) override { if (!mp_playing()) pc_ped::removeScript(h,false); }
    void releaseChar(int h) override {
        if (mp_playing()) return;
        retainActor(h);
        pc_ped::removeScript(h,true);
    }
    void stayOnBike(int h,bool on) override {
        if (auto* p=pc_ped::scriptActor(h)) p->stayOnBike=on;
    }
    void freezeChar(int h,bool on) override {
        if (auto* p=pc_ped::scriptActor(h)) p->frozen=on;
    }
    void loadCharCollision(int h,bool on) override {
        if (auto* p=pc_ped::scriptActor(h)) p->skipCollision=!on;
        if (h==1 && on) col::resetScene();
    }
    int passengerCar(int h) override {
        if (mp_playing()) return mp_game::carOf(h);
        auto* patrol=pc_police::officer(h);
        const auto* s=pc_ped::lookup(h);
        return patrol ? patrol->unit : s ? s->car : 0;
    }
    void shuffleSeat(int actor,int car) override {
        if (isCarDead(car) || carUsing(actor)!=car || passengerBusy(actor) || shuffling(actor)) return;
        // CTaskSimpleCarShuffle moves left to right within the current row.
        int next=driverOf(car)==actor ? 0 : seatOccupant(car,1)==actor ? 2 : -1;
        if (next<0 || !seatFree(car,next)) return;
        if (mp_playing()) {
            if (actor==1) mp_game::switchSeat();
        } else if (actor==1) current().shuffleTicks=36;
        else pc_ped::shuffle(actor,next);
    }
    bool shuffling(int actor) override {
        return actor==1 ? current().shuffleTicks!=0 : pc_ped::ordered(actor,0x0676);
    }
    bool seatFree(int car,int seat) override {
        return !isCarDead(car) && seat>=0 && seat<passengerCapacity(car) &&
            (mp_playing() ? !mp_game::occupant(car,seat) : !pc_ped::reserved(car,seat));
    }
    int passengerCapacity(int car) override {
        if (!doesCarExist(car)) return 0;
        return mp_playing() ? mp_game::passengerCount(car) : modelFor(cars[car-1].type).passengers();
    }
    int seatOccupant(int car,int seat) override {
        if (mp_playing()) return mp_game::occupant(car,seat);
        if (!doesCarExist(car) || seat<0 || seat>=passengerCapacity(car)) return 0;
        if (isPlayerInCar(car) && int(current().doorSeat)==seat+1) return 1;
        return pc_ped::occupant(car,seat);
    }
    void passengerTask(int h,int car,int seat,int timeout,bool warp) {
        if (seat< -1 || isCarDead(car) || isCharDead(h) || (mp_playing() && h!=1)) return;
        if (!warp && !cars[car-1].access.canEnter(h==1)) return;
        if (seat==-1) {
            for (int i=0;i<passengerCapacity(car);++i) if (seatFree(car,i)) { seat=i; break; }
        }
        if (seat<0 || seat>=passengerCapacity(car)) return;
        if (mp_playing() ? (seatOccupant(car,seat) && seatOccupant(car,seat)!=h) : pc_ped::reserved(car,seat,h)) return;
        if (h==1) scriptBoard(car,seat+1,timeout,warp);
        else if (warp) pc_ped::board(h,car,seat);
        else pc_ped::enterPassenger(h,car,timeout,seat);
    }
    void warpPassenger(int h,int car,int seat) override { passengerTask(h,car,seat,-1,true); }
    bool passengerBusy(int h) override {
        if (h==1) return current().stage!=Stage::Free;
        return pc_ped::ordered(h,0x05CA) || pc_ped::ordered(h,0x05CB) || pc_ped::ordered(h,0x05CD);
    }
    void taskEnterPassenger(int h,int car,int timeout,int seat) override { passengerTask(h,car,seat,timeout,false); }
    int firstScriptPed() const override { return 2; }
    void taskClear(int h) override { clearTasks(h,false); }
    void taskClearSmooth(int h) override { clearTasks(h,true); }
    void clearTasks(int h,bool smooth) {
        if (h<=0) return;
        if (h>1) for (auto& c:cars) {
            if (c.order.driver==h) c.stopOrder();
            if (c.temporary.ticks && driverOf(int(&c-cars)+1)==h) c.temporary={};
        }
        if (!mp_playing()) mp_game::stopScriptPose(h,smooth);
        if (h==1) { goal={}; cancelBoard(); pc_fight::cancelFall(); }
        else { pc_ped::endRecovery(h); pc_ped::cancel(h); }
    }
    void taskRecover(int h,int op,bool front,float x,float y,int ms) override {
        if (op==0x0673 && !mp_playing()) { pc_ped::dive(h,x,y,ms); return; }
        if (op!=0x05BB || mp_playing()) return;
        if (h==1) pc_fight::fall(front,ms);
        else pc_ped::fall(h,front,ms);
    }
    int recoveryTask(int h) override {
        if (pc_ped::diving(h)) return 0x0673;
        if (h==1 && (current().stage==Stage::JumpOut || (player::isDown() &&
            (pc_actor_motion()==PC_ROLLOUT_L || pc_actor_motion()==PC_ROLLOUT_R)))) return 0x0622;
        if (h==1) return pc_fight::recovering() ? 0x05BB : 0;
        const auto* actor=pc_ped::lookup(h);
        return actor && actor->recovering() ? 0x05BB : 0;
    }
    void taskAimOrder(int h,int op,const scm::AimOrder& q) override { pc_ped::order(h,op,q); }
    void taskAim(int h,int target,int ms) override {
        scm::AimOrder q{};
        q.actor=target; q.ms=ms;
        pc_ped::order(h,0x0635,q);
    }
    void taskShootPoint(int h,float x,float y,float z,int ms) override {
        scm::AimOrder q{};
        q.point[0]=x; q.point[1]=y; q.point[2]=z;
        q.ms=ms; q.fire=true;
        pc_ped::order(h,0x0668,q);
    }
    struct PlayerGoal {
        float x,y,lastX,lastY;
        int mode,ms,stalled;
        bool active;
    } goal{};
    void taskBailout(int h,int car) override {
        if (h==1 && !mp_playing() && charInCar(h,car) && scriptBailout()) return;
        taskLeaveNow(h,car);
    }
    void taskWalk(int h,float x,float y,float z,int mode,int op,int ms) override {
        if (mp_playing()) return;
        if (h==1 && op==0x05D3) {
            if (!current().occupied && !isPlayerDead() && isfinite(x+y+z)) goal={x,y,player::g.x,player::g.y,mode,ms,0,true};
            return;
        }
        pc_ped::walkOrder(h,op,x,y,z,mode,ms);
    }
    void setCharReaction(int h,int id,scm::Reaction profile) override {
        if (!mp_playing()) pc_ped::setDecision(h,id,profile);
    }
    bool walkingToGoal(int h) override { return h==1 ? goal.active : pc_ped::walkingToGoal(h); }
    bool walkActive(int h,int op) override {
        if (h==1 && op==0x05D3) return goal.active;
        if (h>1) for (const auto& c:cars) {
            if (op==0x06C7 && c.temporary.ticks && driverOf(int(&c-cars)+1)==h) return true;
            if (c.order.driver!=h) continue;
            int code=c.order.opcode;
            if (code==op || (op==0x05D1 && (code==0x00A7 || code==0x02C2 || code==0x0704))) return true;
        }
        return pc_ped::ordered(h,op);
    }
    scm::Combat* actorCombat(int h) override { return pc_ped::combatRules(h); }
    bool playerClimbing() override { return player::isClimbing(); }
    void climbPlayer() override { player::scriptClimb(); }
    bool climbTarget(int h,float& x,float& y,float& z) override {
        float a,b,c;
        return getCharPos(h,a,b,c) && player::climbTarget(a,b,c,getCharHeading(h)/Deg,x,y,z);
    }
    bool swimSurface(float x,float y,float& z) override { return water::levelAt(x,y,z); }
    bool charInWater(int h) override {
        float x,y,z,level;
        return getCharPos(h,x,y,z) && water::levelAt(x,y,level) && z<level;
    }
    bool charSwimming(int h) override { return h==1 && player::isSwimming(); }
    int swimState(int h) override { return h==1 ? player::swimState() : 0; }
    void scriptTrace(const float* a,const float* b,int damage,int source) override {
        if (source && !doesCarExist(source)) return;
        unsigned object=0;
        float end[3];
        int target=pc_weapons::scriptRay(a,b,source,end,object);
        // A local SCM visual must never issue multiplayer damage reports.
        if (damage<=0 || mp_playing()) return;
        if (target>0) {
            auto* actor=pc_ped::lookup(target);
            if (!actor && target!=1) return;
            auto proof=target==1 ? pc_scm::rules().player : scm::EntityRules{actor->rules};
            if (!proof.allows(scm::EntityRules::Bullet)) return;
            int before=getCharHealth(target);
            const bool previous=localEvents;
            localEvents=source && source==getPlayerCarHandle();
            damageChar(target,damage,true);
            localEvents=previous;
            if (getCharHealth(target)<before) {
                auto& log=pc_scm::runtime().damage;
                log.record(scm::Parent::Char,target,scm::Parent::Car,source);
                log.setCause(scm::Parent::Char,target,scm::UnknownDamage);
            }
        } else if (target<0) {
            auto& c=cars[-target-1];
            if (!c.health || !pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Bullet)) return;
            auto& log=pc_scm::runtime().damage;
            log.record(scm::Parent::Car,-target,scm::Parent::Car,source);
            log.setCause(scm::Parent::Car,-target,scm::UnknownDamage);
            bulletMark(c,a,end);
            c.playerDamage=source && source==getPlayerCarHandle();
            if (damage>=c.health) explode(c);
            else c.health-=damage;
        } else if (object) {
            if (auto* o=objects.get(object)) o->hit(damage,scm::EntityRules::Bullet,scm::UnknownDamage,false);
        }
    }
    // 06BD shares the DS host's five category flags. Online scene slots
    // belong to the object mask, including those with server-provided COL.
    bool clearSight(const float* a,const float* b,int mask) override {
        using S=scm::Sight;
        float d[3],length2=0;
        for (int k=0;k<3;k++) {
            if (!(fabsf(a[k])<=16000 && fabsf(b[k])<=16000)) return false;
            d[k]=b[k]-a[k];
            length2+=d[k]*d[k];
        }
        col::Hit hit;
        if ((mask&(S::Buildings|S::Objects)) &&
            col::castSegment(a,b,hit,mask&S::Buildings,mask&S::Objects)) return false;
        auto sphere=[&](float x,float y,float z,float r) {
            x-=a[0]; y-=a[1]; z-=a[2];
            float dot=x*d[0]+y*d[1]+z*d[2];
            float t=dot<=0 ? 0 : dot>=length2 ? 1 : dot/length2;
            x-=t*d[0]; y-=t*d[1]; z-=t*d[2];
            return x*x+y*y+z*z<=r*r;
        };
        float range=sqrtf(length2);
        const float scale=range>0 ? 1.f/range : 0.f;
        const float ray[]={d[0]*scale,d[1]*scale,d[2]*scale};
        if (mask&S::Cars) for (auto& c:cars) {
            if (c.exists && !c.noCollision && traceBody(c,a,ray,range)) return false;
        }
        if (mask&S::Chars) {
            auto body=[&](const auto& p,bool duck) {
                return sphere(p.x,p.y,p.z+.4f,.43f) || (p.health>0 &&
                    (sphere(p.x,p.y,p.z+.95f,.43f) || (!duck && sphere(p.x,p.y,p.z+1.5f,.35f))));
            };
            if (body(player::g,ducking(1))) return false;
            const bool online=mp_playing();
            const int count=online ? mp_game::capacity() : pc_police::Officer+pc_police::Capacity-2;
            for (int i=0;i<count;i++) {
                auto* p=online ? mp_game::actor(i) : pc_ped::lookup(i+2);
                if (!p) continue;
                float limit=range;
                if (online && range>0 && mp_game::traceBody(i,a,ray,limit)) {
                    if (limit<range) return false;
                } else if (body(*p,p->duck)) return false;
            }
        }
        if (mask&S::Particles) for (const auto& s:pc_scm::runtime().effects.slots)
            if (s.area==world::area() && (s.playing || s.remaining) && sphere(s.x,s.y,s.z,.5f)) return false;
        return true;
    }
    float getGroundZ(float x,float y,float z) override {
        float floor;
        return pc_scm::groundZ(x,y,z,floor) ? floor : z;
    }
    bool inAir(int h) override {
        if (!doesCharExist(h) || carUsing(h) || charSwimming(h)) return false;
        if (h==1) return player::inAir() && !pc_scm::mountedCar();
        float x,y,z;
        if (!getCharPos(h,x,y,z)) return false;
        return z-getGroundZ(x,y,z)>.12f;
    }
    bool jumping(int h) override { return h==1 && player::jumping(); }
    void taskJump(int h,bool) override { if (h==1) player::scriptJump(); }
    void toggleDuck(int h,bool on) override {
        if (h==1) player::scriptCrouch(on);
        else pc_ped::duck(h,on);
    }
    bool ducking(int h) override {
        if (h==1) return player::isCrouching();
        if (mp_playing()) {
            auto* peer=mp_game::remote(h);
            return peer && peer->duck;
        }
        auto* s=pc_ped::lookup(h);
        return s ? s->duck : Host::ducking(h);
    }
    int driverOf(int h) override {
        if (mp_playing()) return mp_game::occupant(h,-1);
        int actor=pc_police::driver(h);
        if (actor) return actor;
        if (isPlayerInCar(h) && !current().doorSeat) return 1;
        return doesCarExist(h) ? pc_ped::occupant(h,-1) : 0;
    }
    bool canWarpDriver(int actor,int car) override {
        return actor>0 && !isCarDead(car) && !isCharDead(actor) &&
            (mp_playing() ? actor==1 && (!driverOf(car) || driverOf(car)==1) :
             driverOf(car)==actor || !pc_ped::reserved(car,-1,actor));
    }
    void taskEnterDriver(int actor,int h,int timeout,bool warp) override {
        if (!canWarpDriver(actor,h) || (!warp && !cars[h-1].access.canEnter(actor==1))) return;
        if (actor==1) scriptBoard(h,0,timeout,warp);
        else if (auto* patrol=pc_police::officer(actor)) pc_police::assign(*patrol,h);
        else if (warp) pc_ped::board(actor,h,-2);
        else pc_ped::enterPassenger(actor,h,timeout,-2);
    }
    void taskLeaveCar(int actor,int h) override {
        if (h<=0 || carUsing(actor)!=h) return;
        if (actor==1) scriptLeave();
        else if (auto* patrol=pc_police::officer(actor)) patrol->leave();
        else pc_ped::leaveSeat(actor);
    }
    void taskApproach(int actor,int op,int target,int ms,float radius) override {
        if (mp_playing()) return;
        if (op!=0x06E4) {
            if (op==0x0772 ? doesCarExist(target) : doesCharExist(target))
                pc_ped::moveOrder(actor,op,target,0,0,0,4,ms,radius);
            return;
        }
        if (auto* patrol=pc_police::officer(actor); patrol && op==0x06e4 && target==1) {
            patrol->chasing=true;
            patrol->hold={};
        }
    }
    void setCruiseSpeed(int h,float speed) override {
        if (doesCarExist(h)) cars[h-1].cruise=fmaxf(0,fminf(speed,40));
    }
    void setDrivingStyle(int h,int style) override {
        if (doesCarExist(h)) cars[h-1].style=style;
    }
    void loadedCars(scm::LoadedCarChoices& choices) override { loadedTraffic(choices); }
    void carIdle(int h) override {
        if (!mp_playing() && doesCarExist(h)) cars[h-1].stopOrder();
    }
    void carWander(int h) override { carMission(0,h,0,1,0,-1); }
    void carEscort(int h,int target,scm::Escort side) override {
        if (mp_playing() || isCarDead(h) || isCarDead(target) || h==target) return;
        const int actor=driverOf(h);
        if (actor<=1 || pc_ped::occupant(h,-1)!=actor) return;
        carMission(actor,h,target,29+int(side),10,2);
        auto& c=cars[h-1];
        if (c.order.driver==actor && c.order.target==target && c.mission==29+int(side))
            c.order.opcode=0x05F1+int(side);
    }
    void followCar(int h,int target,float gap) override {
        if (mp_playing()) return;
        carEscort(h,target,scm::Escort::Rear);
        if (!doesCarExist(h)) return;
        auto& o=cars[h-1].order;
        if (o.opcode==0x05F3 && o.target==target) {
            o.opcode=0x07F8;
            o.gap=fmaxf(3,fminf(120,gap));
        }
    }
    void carMission(int actor,int h,int target,int mission,float speed,int style) override {
        if (mp_playing() || mission<0 || mission>68 || !isfinite(speed)) return;
        const bool direct=!actor && style==-1;
        if (!direct && h<=0) h=passengerCar(actor);
        if (isCarDead(h)) return;
        auto& c=cars[h-1];
        if (direct) {
            actor=driverOf(h);
            // PCDRIVE assigns the patrol mission before the officer boards.
            if (!actor || pc_police::officer(actor)) { c.mission=mission; return; }
            speed=c.cruise>0 ? c.cruise : 8;
            if (c.order.target>0) target=c.order.target;
        }
        const auto* ped=pc_ped::lookup(actor);
        if (actor<=1 || !ped || !ped->health || ped->area!=world::area() ||
            c.traffic || (c.occupied && !c.doorSeat)) return;
        if (!mission || mission==6 || mission==7 || mission==10 || mission==11 ||
            mission==19 || speed<=0) {
            if (driverOf(h)==actor) carIdle(h);
            return;
        }
        if (scm::planeMission(mission) || scm::heliMission(mission) || mission==21 ||
            mission==64 || mission==34 || target==h || (target>0 && isCarDead(target))) return;
        const bool tracking=scm::formationMission(mission) || (mission>=15 && mission<=18);
        const bool shoot=mission==60 || mission==61;
        if (tracking && target<=0) return;
        Car::ScriptDrive order{actor,0,0x06E1,10,0,0};
        if (scm::coordinateMission(mission)) {
            if (target>0) { order.x=cars[target-1].x; order.y=cars[target-1].y; }
            else if (c.order.driver && scm::coordinateMission(c.mission)) {
                order.x=c.order.x; order.y=c.order.y;
            } else return;
            if (scm::parkingMission(mission)) speed=fminf(3,speed);
        } else if (mission==54 || mission==55) {
            const int person=target>0 ? driverOf(target) : 1;
            if (!person || person==actor || isCharDead(person)) return;
            order.target=-person;
        } else if (tracking || (shoot && target>0)) order.target=target;
        if (driverOf(h)!=actor) {
            taskEnterDriver(actor,h,-1,true);
            if (driverOf(h)!=actor) return;
        }
        if (c.order.driver) {
            const float rolling=c.speed;
            c.stopOrder();
            c.speed=rolling;
        }
        c.order=order;
        c.coast=0;
        c.mission=mission;
        setCruiseSpeed(h,speed);
        if (!direct) setDrivingStyle(h,style);
        if (shoot) {
            scm::AimOrder aim{};
            if (target>0) aim.car=target;
            else aim.actor=1;
            aim.ms=-1; aim.fire=true;
            taskAimOrder(actor,0x0713,aim);
        }
    }
    int wantedLevel() override { return player::g.wantedLevel; }
    void setWanted(int level,bool noDrop) override;
    void setCharMoney(int h,int amount) override {
        if (h==1) player::g.money=amount;
        else pc_ped::setCash(h,amount);
    }
    const char* serverInfo(bool name,int& port) override { return mp_game::serverInfo(name,port); }
    void clickTextDraw(unsigned id) override { mp_game::clickTextDraw(id); }
    int padState(int pad,int button) override { return pc_pad_value(pad,button); }
    bool isButtonPressed(int pad,int button) override { return padState(pad,button)!=0; }
    void readSticks(int pad,int32_t& x,int32_t& y,int32_t& rx,int32_t& ry) override {
        x=padState(pad,0); y=padState(pad,1);
        rx=padState(pad,2); ry=padState(pad,3);
        if (pc_script_panel()) {
            if (!x) x=(!!padState(pad,11)-!!padState(pad,10))*128;
            if (!y) y=(!!padState(pad,9)-!!padState(pad,8))*128;
        }
    }
    int networkUI(unsigned op,int arg) override { return mp_game::networkUI(op,arg); }
    void networkChat(const char* line) override { mp_game::networkChat(line); }
    void setNetworkAction(unsigned action) override { mp_game::setNetworkAction(action); }
    int networkAction(unsigned id) override { return mp_game::networkAction(id); }
    void networkTuning(const scm::Param* args) override { mp_game::networkTuning(args); }
    void networkEdit(bool attached,const scm::Param* args) override { mp_game::networkEdit(attached,args); }
    int networkStat(int id,bool ping) override { return mp_game::playerStat(id,ping); }
    bool scoreboardVisible() override { return mp_scores_open(); }
    void showScoreboard(bool show) override { mp_scores(show); }
    int getMoney() override { return player::g.money; }
    void addMoney(int delta) override {
        player::g.money=scm::player_rules::moneyAfter(player::g.money,delta);
    }
    int getPlayerHealth() override { return scm::player_rules::points(player::g.health); }
    void increasePlayerLimit(bool armour,int amount) override {
        scm::player_rules::increaseLimit(player::g,armour,amount);
    }
    int playerMaxArmour() override { return scm::player_rules::points(player::g.maxArmour); }
    int charArmour(int actor) override {
        if (mp_playing() && actor!=1) { auto* s=mp_game::remote(actor); return s ? s->armour : 0; }
        if (actor==1) return scm::player_rules::points(player::g.armour);
        auto* ped=pc_ped::lookup(actor);
        return ped ? ped->armour : 0;
    }
    void addArmour(int actor,int amount) override {
        auto& p=player::g;
        if (actor==1) p.armour=fmaxf(0,fminf(p.maxArmour,p.armour+amount));
        else pc_ped::addArmour(actor,amount);
    }
    void setPlayerHealth(int hp) override {
        bool hit=hp<getPlayerHealth();
        player::g.health=fmaxf(0,fminf(hp,player::g.maxHealth));
        if (hit) pc_ped::playerHit();
    }
    void setMaxHealth(int actor,int hp) override {
        if (actor!=1) return pc_ped::setMaxHealth(actor,hp);
        if (hp<=0) return;
        player::g.maxHealth=hp;
        player::g.health=fminf(player::g.health,player::g.maxHealth);
    }
    bool doesCharExist(int h) override { return h==1 || (mp_playing() ? mp_game::remote(h) : pc_ped::lookup(h)); }
    bool isPlayerDead() override { return player::g.health<=0; }
    int getCharHealth(int h) override {
        if (mp_playing() && h!=1) { auto* s=mp_game::remote(h); return s ? s->health : 0; }
        if (h==1) return getPlayerHealth();
        auto* p=pc_ped::lookup(h);
        return p ? p->health : 0;
    }
    bool isCharDead(int h) override { return h==1 ? isPlayerDead() : getCharHealth(h)<=0; }
    void setCharHealth(int h,int hp) override {
        if (h==1) setPlayerHealth(hp);
        else pc_ped::setHealth(h,hp);
    }
    void setCharRules(int h,uint16_t mask,uint16_t bits) override {
        pc_ped::setRules(h,mask,bits);
    }
    // PCDRIVE's only NPC damage events are player hits. Independent
    // SCM programs have no implied attacker for DAMAGE_CHAR.
    bool localEvents=false;
    void damageChar(int h,int amount,bool armour) override {
        const auto* actor=pc_ped::lookup(h);
        if (h!=1 && !actor) return;
        const auto rules=h==1 ? pc_scm::rules().player : scm::EntityRules{actor->rules};
        // scriptHit already checked the weapon's proof mask. The last
        // parameter of 0851 controls armour absorption, not damage type.
        const bool playerEvent=localEvents || pc_scm::runtime().inEvent();
        if (!rules.allows(0,playerEvent)) return;
        int before=getCharHealth(h);
        const int model=actor ? actor->model : -1;
        Host::damageChar(h,amount,armour);
        if (h!=1 && getCharHealth(h)<before) {
            pc_ped::alertGang(h);
            // CDarkel::RegisterKillByPlayer. Count the live-to-dead transition,
            // not each hit queued before the next VM update.
            if (playerEvent && !actor->health && !mp_playing()) {
                auto& game=pc_scm::runtime();
                game.modelKills.add(model);
                game.frenzyEvent(model,int(game.damage.cause[game.damage.key(scm::Parent::Char,h)])-1);
                if (gangDefense())
                    pc_scm::runtime().gangCasualty(pc_ped::actorType(h)-7,actor->x,actor->y,actor->z);
            }
        }
    }
    void taskFlee(int h,int source,float,int ms) override {
        if (source==1) pc_ped::respond(h,false,ms);
    }
    void taskKillChar(int h,int target) override {
        pc_ped::attack(h,target);
    }
    void changeAttitude(int h,int value,int to,bool clear) override {
        pc_ped::changeAttitude(h,value,to,clear);
    }
    // SCM 00A1 / 0972 / 08C7 / 09BC. The walker keeps its origin at the feet.
    int getArea() override { return world::area(); }
    int objectArea() const override { return world::area(); }
    void setArea(int area) override {
        if (world::validArea(area)) world::setArea(area);
    }
    int charArea(int h) override {
        if (h==1 || (mp_playing() && mp_game::remote(h))) return getArea();
        const auto* p=pc_ped::lookup(h);
        return p ? p->area : 0;
    }
    void setCharArea(int h,int area) override {
        if (h==1) return setArea(area);
        if (world::validArea(area))
            if (auto* p=pc_ped::scriptActor(h)) p->area=area;
    }
    void setPlayerPos(float x,float y,float z) override {
        if (!isfinite(x+y+z)) return;
        goal={};
        if (current().occupied) return setCarPos(selected+1,x,y,z);
        if (scene) pc_walk_restart(scene,x,y,z,player::g.heading);
        else pc_walk_resume(x,y,z);
    }
    void setCharPos(int h,float x,float y,float z) override {
        if (h==1) return setPlayerPos(x,y,z);
        if (!isfinite(x+y+z)) return;
        if (auto* p=pc_ped::scriptActor(h)) { p->x=x; p->y=y; p->z=z; p->speed=0; p->launch={}; }
    }
    // SCM 0173 uses degrees. Walking and the chase camera use opposite signs.
    void setPlayerHeading(float degrees) override {
        if (!isfinite(degrees)) return;
        if (current().occupied) setCarHeading(selected+1,degrees);
        player::g.heading=remainderf(degrees,360)/Deg;
        if (scene) scene->yaw=-player::g.heading;
    }
    void setCharHeading(int h,float degrees) override {
        if (h==1) return setPlayerHeading(degrees);
        if (isfinite(degrees)) if (auto* p=pc_ped::scriptActor(h))
            p->heading=remainderf(degrees,360)/Deg;
    }
    bool getCharPos(int h,float& x,float& y,float& z) override {
        if (mp_playing() && h!=1) {
            auto* s=mp_game::remote(h);
            if (!s) return false;
            x=s->x; y=s->y; z=s->z;
            return true;
        }
        if (auto* p=pc_ped::lookup(h)) {
            // A script may move the car and query its passengers in the same tick.
            if (p->car) return getCarPos(p->car,x,y,z);
            x=p->x; y=p->y; z=p->z;
            return true;
        }
        return Host::getCharPos(h,x,y,z);
    }
    bool modelInArchive(int model) override { return pc_ped::loadedSkin(model)>=0; }
    void requestAnimation(const char* name) override { animstore::requestScriptBlock(name); }
    bool animationLoaded(const char* name) override { return animstore::scriptBlock(name)!=animstore::NO_BLOCK; }
    void removeAnimation(const char* name) override { animstore::removeScriptBlock(name); }
    bool animationBlocked(int h) override {
        return mp_game::animationCommand(h,0x062e,nullptr,0x0812)==1;
    }
    bool deferAnimation(int h,const scm::Animation& request) override {
        return animationBlocked(h) || (!mp_playing() && animstore::scriptBlockPending(request.block));
    }
    void playAnimation(int actor,const scm::Animation& anim) override {
        if (doesCharExist(actor) && !animationBlocked(actor)) mp_game::playAnimation(actor,anim);
    }
    float animationCommand(int actor,int op,const char* name,float value) override {
        return mp_game::animationCommand(actor,op,name,value);
    }
    int charModel(int h) override {
        if (mp_playing() && h==1) return mp_game::localSkin();
        if (mp_playing() && h!=1) { auto* s=mp_game::remote(h); return s ? s->model : 0; }
        auto* p=pc_ped::lookup(h);
        return p ? p->model : h==1 ? 0 : -1;
    }
    float charSpeed(int h) override {
        if (mp_playing() && h!=1) { auto* s=mp_game::remote(h); return s ? s->speed : 0; }
        if (auto* p=pc_ped::lookup(h)) return p->speed;
        return h==1 ? player::g.speed : 0;
    }
    float getPlayerHeading() override { return current().occupied ? getCarHeading(selected+1) : fmodf(360+player::g.heading*Deg,360); }
    float getCharHeading(int h) override {
        if (mp_playing() && h!=1) { auto* s=mp_game::remote(h); return s ? fmodf(360+s->heading*Deg,360) : 0; }
        auto* p=pc_ped::lookup(h);
        return p ? fmodf(360+p->heading*Deg,360) : Host::getCharHeading(h);
    }
    void getPlayerPos(float& x,float& y,float& z) override {
        if (current().occupied && getCarPos(selected+1,x,y,z)) return;
        x=player::g.x; y=player::g.y; z=player::g.z;
    }
};
VehicleHost host;
scm::Vm vm;
constexpr uint8_t patrolGlobal(int i) { return uint8_t(72+4*i); }
constexpr uint8_t Objective=patrolGlobal(pc_police::Capacity);

#include "platform/pc/campaign_save.inc"
bool wantCampaign=false;
scm::Param driveWords[Objective/4+1]{};
bool driveActive();
int driveInt(unsigned off);
void setDriveInt(unsigned off,int n);

// Script handles are slot indices. Clear references before a slot can be reused.
void VehicleHost::removeBlip(int h) {
    if (!radar.get(h)) return;
    radar.remove(h);
    if (!driveActive()) return;
    for (int g=72;g<=Objective;g+=4) if (driveInt(g)==h) setDriveInt(g,0);
}
void VehicleHost::detach(Radar::Target kind,int h) {
    radar.detach(kind,h);
    if (scene && driveActive()) for (int g=72;g<Objective;g+=4)
        if (!radar.get(driveInt(g))) setDriveInt(g,0);
}

// CWanted::ReportCrimeNow and UpdateWantedLevel. Direct SCM overrides
// use the level presets, ordinary offences accumulate independently.
void VehicleHost::syncStars() {
    if (mp_playing()) return;
    const unsigned max=wanted_rules::limit(vm.rules().maxWanted);
    if (chaos>max) chaos=max;
    player::g.wantedLevel=wanted_rules::stars(chaos);
}
void VehicleHost::applyCrime(const wanted_rules::Report& event) {
    const auto& rules=vm.rules();
    if (!rules.maxWanted || rules.wanted<=0 || rules.war.local.phase==scm::GangWar::Fighting) return;
    chaos=wanted_rules::score(chaos,event.type,rules.wanted,event.reduced,rules.maxWanted);
    if (paroleMs) {
        if (chaos<paroleChaos) chaos=paroleChaos;
        paroleMs=0;
    }
    syncStars();
}
// CWanted::UpdateCrimesQ. Unsigned subtraction also handles clock wrap.
void VehicleHost::updateCrimes() {
    reports.update(clockMs,[this](const auto& e){ applyCrime(e); });
}
void VehicleHost::setWanted(int level,bool noDrop) {
    if (!scm::player_rules::applyWanted(wantedLevel(),level,noDrop)) return;
    reports={};
    paroleMs=0;
    chaos=wanted_rules::preset(level,vm.rules().maxWanted);
    quietMs=0;
    syncStars();
}

// A resident free-roam SCM thread. Inputs are stored in globals 0..16,
// results in 20..68, patrol and objective blips from 72 onward. Keep MAIN disabled until its other host services exist.
constexpr uint8_t G=scm::PARAM_GLOBAL_VAR;
constexpr uint8_t I=scm::PARAM_INT8;
constexpr uint8_t L=scm::PARAM_LOCAL_VAR;
// Negative SCM labels are relative to the start of each event thread.
constexpr uint8_t label(unsigned offset) { return uint8_t(0u-offset); }
struct Hit {
    uint8_t check[29],fatal[35],fall[21],alive[20],flee[28];
};
struct TraceProgram {
    uint8_t car[22],foot[22],remove[7];
    // REMOVE_BLIP, ADD_BLIP_FOR_CAR/CHAR, CHANGE_BLIP_COLOUR.
    constexpr TraceProgram(int slot) :
        car{0x64,1,G,patrolGlobal(slot),0, 0x86,1,L,0,0,G,patrolGlobal(slot),0,
            0x65,1,G,patrolGlobal(slot),0,I,2, 0x4e,0},
        foot{0x64,1,G,patrolGlobal(slot),0, 0x87,1,L,0,0,G,patrolGlobal(slot),0,
             0x65,1,G,patrolGlobal(slot),0,I,0, 0x4e,0},
        remove{0x64,1,G,patrolGlobal(slot),0, 0x4e,0} {}
};
struct Program {
    uint8_t drive[119],wallet[10];
    Hit hit;
    uint8_t counter[12],collect[23],remove[7];
    uint8_t patrol[73],foot[28],exit[17],bust[30],death[30];
    TraceProgram traces[pc_police::Capacity];
    uint8_t coord[21],sprite[24],removeObjective[7],grant[19],jetpack[6];
};
constexpr Program program={{
    0x01,5,I,0,I,1, // SET_PLAYER_CAN_DO_DRIVE_BY
    0x15,9, // SET_WEATHER_TO_APPROPRIATE_TYPE_NOW at the actual player spawn
    0xf0,1,I,6, // SET_MAX_WANTED_LEVEL
    0xa5,0, G,0,0, G,4,0, G,8,0, G,12,0, G,20,0, // CREATE_CAR
    0x75,1, G,20,0, G,16,0,                       // SET_CAR_HEADING
    0x41,4, G,20,0, G,24,0,                       // GET_CAR_MODEL
    0xaa,0, G,20,0, G,28,0, G,32,0, G,36,0,       // GET_CAR_COORDINATES
    0x74,1, G,20,0, G,40,0,                       // GET_CAR_HEADING
    0xe3,2, G,20,0, G,44,0,                       // GET_CAR_SPEED
    0xc0,3, scm::PARAM_INT8,1, G,48,0,             // STORE_CAR_CHAR_IS_IN_NO_SAVE
    0x27,2, G,20,0, G,52,0,                       // GET_CAR_HEALTH
    0xa2,6, G,20,0, G,56,0, G,60,0, G,64,0,       // GET_CAR_SPEED_VECTOR
    0xc0,1,I,0,G,68,0,                           // STORE_WANTED_LEVEL
    0x01,0, scm::PARAM_INT8,0,                     // WAIT 0
    0x02,0,I,37 // GOTO first query
},{
    0xfe,3,L,0,0,L,1,0, // SET_CHAR_MONEY
    0x4e,0
},{{
    0x18,0x81,L,0,0, // NOT IS_CHAR_DEAD (another queued hit may have killed this actor)
    0x4d,0,I,label(offsetof(Hit,fall)-2),
    0x51,8,L,0,0,L,1,0,L,4,0, // DAMAGE_CHAR, L4 selects armour absorption
    0x18,1,L,0,0,           // IS_CHAR_DEAD
    0x4d,0,I,label(offsetof(Hit,fall))
},{
    0xa0,0,L,0,0,L,5,0,L,6,0,L,7,0, // GET_CHAR_COORDINATES
    0xe1,2,L,5,0,L,6,0,L,7,0,L,3,0,I,0,L,8,0, // CREATE_MONEY_PICKUP (temporary)
    0x4e,0
},{
    0x39,0,L,9,0,I,1, // Only a surviving knockdown starts TASK_FALL_AND_GET_UP.
    0x4d,0,I,label(offsetof(Hit,alive)),
    0xbb,5,L,0,0,I,0,scm::PARAM_INT16,combat_rules::floorMs&255,combat_rules::floorMs>>8
},{
    0x39,0,L,2,0,I,1,
    0x4d,0,I,label(offsetof(Hit,flee)),
    0xe2,5,L,0,0,I,1, // TASK_KILL_CHAR_ON_FOOT
    0x4e,0
},{
    0x39,0,L,2,0,I,0, // A suppressed damage response keeps the current task.
    0x4d,0,I,label(offsetof(Hit,fall)-2),
    0xdd,5,L,0,0,I,1,scm::PARAM_FLOAT,0,0,0xa0,0x41,scm::PARAM_INT16,0xb8,0x0b,
    0x4e,0
}},{
    0x51,8,I,1,L,0,0,L,1,0, // counter, L1 selects armour absorption
    0x4e,0
},{
    0x14,2,L,0,0,          // HAS_PICKUP_BEEN_COLLECTED
    0x4d,0,I,label(21),
    0x09,1,I,0,L,1,0,      // ADD_SCORE
    0x15,2,L,0,0,          // REMOVE_PICKUP
    0x4e,0
},{
    0x15,2,L,0,0,
    0x4e,0
},{
    0x0f,1,I,0,I,0,   // IS_WANTED_LEVEL_GREATER
    0x4d,0,I,label(71),
    0xa5,0,L,0,0,L,1,0,L,2,0,L,3,0,L,4,0, // CREATE_CAR
    0x75,1,L,4,0,L,5,0,
    0x29,1,L,4,0,I,6,L,6,0,L,7,0,          // CREATE_CHAR_INSIDE_CAR
    0xad,0,L,4,0,L,8,0,                    // cruise speed
    0xae,0,L,4,0,I,2,                      // emergency driving style
    0xaf,0,L,4,0,L,9,0,                    // pursuit mission
    0x4e,0
},{
    0x9a,0,I,6,L,0,0,L,1,0,L,2,0,L,3,0,L,4,0,
    0xe4,6,L,4,0,I,1, // TASK_CHAR_ARREST_CHAR
    0x4e,0
},{
    0xcd,5,L,0,0,L,1,0, // TASK_LEAVE_CAR
    0xe4,6,L,0,0,I,1,
    0x4e,0
},{
    0x41,7,I,1, // HAS_CHAR_BEEN_ARRESTED
    0x4d,0,I,label(28),
    0x10,1,I,0, // CLEAR_WANTED_LEVEL
    0xba,0,scm::PARAM_SHORT_STR,'B','U','S','T','E','D',0,0,scm::PARAM_INT16,0xb8,0x0b,I,1,
    0x4e,0
},{
    0x18,1,I,1, // IS_CHAR_DEAD
    0x4d,0,I,label(28),
    0x10,1,I,0, // CLEAR_WANTED_LEVEL
    0xba,0,scm::PARAM_SHORT_STR,'W','A','S','T','E','D',0,0,scm::PARAM_INT16,0xb8,0x0b,I,1,
    0x4e,0
},{
    0,1,2,3,4,5,6,7,8,9
},{
    0x64,1,G,Objective,0,
    0x8a,1,L,0,0,L,1,0,L,2,0,G,Objective,0, // ADD_BLIP_FOR_COORD
    0x4e,0
},{
    0x64,1,G,Objective,0,
    0xa8,2,L,0,0,L,1,0,L,2,0,L,3,0,G,Objective,0, // ADD_SPRITE_BLIP_FOR_COORD
    0x4e,0
},{
    0x64,1,G,Objective,0,0x4e,0
},{
    0xb2,1,I,1,L,0,0,L,1,0, // GIVE_WEAPON_TO_CHAR
    0xb9,1,I,1,L,0,0,       // SET_CURRENT_CHAR_WEAPON
    0x4e,0
},{
    0xa7,7,I,1, // TASK_JETPACK
    0x4e,0
}};

int driveInt(unsigned off) { return vm.hasEvents(&program) ? driveWords[off/4].i : vm.globalInt(off); }
float driveFloat(unsigned off) { return vm.hasEvents(&program) ? driveWords[off/4].f : vm.globalFloat(off); }
void setDriveInt(unsigned off,int n) {
    if (!vm.hasEvents(&program)) vm.setGlobalInt(off,n);
    else driveWords[off/4].i=n;
}
void setDriveFloat(unsigned off,float n) {
    if (!vm.hasEvents(&program)) vm.setGlobalFloat(off,n);
    else driveWords[off/4].f=n;
}

bool driveActive() { return vm.usesBuffer(&program) || vm.hasEvents(&program); }
// Each event owns its arguments, including simultaneous pedestrian spawns.
scm::Param* event(unsigned ip,const char* name) {
    if (!host.scene || !host.scene->draw_vehicle || !driveActive()) return nullptr;
    int id=vm.hasEvents(&program) ? vm.startEvent(ip,name) : vm.startThread(ip,ip,name);
    return id<0 ? nullptr : vm.thread(id)->locals;
}
}
void resetDamage(int slot) {
    host.pendingBikeGround&=~entity_limits::vehicleBit(slot);
    host.forgetVehicle(slot+1);
    for (auto& c:cars) if (c.order.target==slot+1) c.stopOrder();
    pc_ped::clearPassengers(slot+1);
    host.detach(scm::ScriptRadar::Car,slot+1);
    vm.effects.detach(-slot-1);
    vm.damage.remove(scm::Parent::Car,slot+1);
}

bool reportImpact(Car& victim,const Car* source,bool& visual) {
    const bool player=source && source->occupied;
    if (!vm.rules().allowsCar({victim.rules},scm::EntityRules::Collision,player)) return false;
    visual=!(victim.rules&scm::EntityRules::HideDamage);
    const int id=int(&victim-cars)+1;
    if (host.rc.handle==id && source && vm.rules().controls.rcContact && !modelFor(source->type).specialized())
        host.rc.contact=true;
    vm.damage.vehicleImpact(id,source ? int(source-cars)+1 : 0,player ? 1 : 0);
    vm.damage.setCause(scm::Parent::Car,id,scm::Rammed);
    return true;
}
// Same stock 1.0 MAIN block as Vm's DS world event index. Only read
// these 5,600 bytes because this host runs its own small SCM program.
static void loadJumps(scm::WorldEvents& events) {
    jump={};
    events.jumpCount=0;
    FILE* f=files::open("game:/data/script/main.scm","rb");
    if (!f) return;
    if (!fseek(f,206815,SEEK_SET)) {
        uint8_t row[80];
        while (events.jumpCount<70 && fread(row,1,sizeof row,f)==sizeof row) {
            if (row[0]!=0x14 || row[1]!=8 || row[77]!=5) break;
            float v[15];
            bool valid=true;
            for (int i=0;i<15;i++) {
                if (row[2+i*5]!=6) valid=false;
                memcpy(v+i,row+3+i*5,4);
            }
            if (!valid || !events.add(true,row[78]+256*row[79],v)) break;
        }
    }
    fclose(f);
    if (events.jumpCount!=70) events.jumpCount=0;
}

static void updateJump(unsigned ms) {
    auto& e=vm.events;
    auto& s=jump;
    s.notice=s.notice>ms ? s.notice-ms : 0;
    bool air=false;
    const auto& c=current();
    int vehicle=host.stuntVehicle(air);
    float level=0;
    if (vehicle<0 || world::area() || host.isPlayerDead() || !host.playerControlOn() ||
        pc_police::detained || (water::levelAt(c.x,c.y,level) && c.z<level)) {
        s.index=-1;
        return;
    }
    const int pos[]={e.fixed(c.x),e.fixed(c.y),e.fixed(c.z)};
    if (s.index<0) {
        if (!air || hypotf(magnitude(c),c.vertical)<20) return;
        for (int i=0;i<e.jumpCount;i++) {
            if (!e.jumps[i].contains(0,pos)) continue;
            s.index=i; s.vehicle=vehicle;
            s.elapsed=s.settle=0;
            s.landing=s.reached=false;
            if (!(s.seen[i/8]&(1u<<(i%8)))) {
                s.seen[i/8]|=1u<<(i%8);
                ++s.found;
            }
            break;
        }
        return;
    }
    const int i=s.index;
    if (vehicle!=s.vehicle || i>=e.jumpCount || s.elapsed>=15000) { s.index=-1; return; }
    if (!s.landing) {
        s.elapsed+=ms;
        s.landing=!air && s.elapsed>=100;
        if (!s.landing) s.reached|=e.jumps[i].contains(6,pos);
    }
    if (!s.landing) return;
    s.settle+=ms;
    if (s.settle<300) return;
    s.index=-1;
    if (!s.reached || (e.done[i/8]&(1u<<(i%8)))) return;
    e.done[i/8]|=1u<<(i%8);
    ++s.completed;
    const bool all=s.completed==e.jumpCount;
    const int prize=all ? 10000 : e.jumps[i].reward;
    host.addMoney(prize);
    pc_audio::scriptSound(1058,0,0,0);
    s.notice=5000;
    snprintf(s.text,sizeof s.text,"%s   $%d",all ? "All unique stunts completed!" : "Unique stunt bonus!",prize);
}

// Online trains share 07C7 projection and bogie placement without owning SCM handles.
bool RailPose::locate(const Car& c) {
    track=host.rails.nearest(c.x,c.y,c.z,distance);
    if (track<0) return false;
    const auto& line=host.rails.tracks[track];
    auto a=line.at(distance-1),b=line.at(distance+1);
    sign=(b.y-a.y)*cosf(c.heading)-(b.x-a.x)*sinf(c.heading)<0 ? -1.f : 1.f;
    return true;
}
void RailPose::advance(float seconds) {
    distance=host.rails.tracks[track].wrap(distance+sign*speed*50*seconds);
}
void RailPose::place(Car& c,float offset) const {
    host.placeRailCar(c,host.rails.tracks[track],distance-sign*offset,sign,speed);
}

bool loadScriptVehicles(original_world& map) {
    return host.loadVehicleData(map) && host.rails.loadStep(map.files);
}

bool startScript(pc_world_view& view,float x,float y,float z) {
    world::setArea(0);
    host.turfMs=0;
    host.pendingBikeGround=0;
    host.goal={};
    host.scene=&view;
    host.playerEntry=host.outsideDoor=0;
    host.doorLatch=false;
    checkpoints::reset();
    host.bulletHundredths=0;
    host.controlEnabled=true;
    memset(host.intStats,0,sizeof host.intStats);
    memset(host.floatStats,0,sizeof host.floatStats);
    host.floatStats[64]=-1;
    host.radar.reset();
    host.spriteQueue.clear();
    host.rc={};
    host.clearCutscene();
    host.skipDown=host.skipEdge=false;
    pc_ped::resetSpecials();
    host.cancelScene(host.nextScene);
    host.collisionOnly.ticks=0;
    host.cornerCount=host.locationCount=0;
    host.deathMs=host.clockMs=host.ticks=host.remainder=0;
    host.setWanted(0,false);
    host.clearProps();
    host.pickups.reset();
    host.clearSpheres();
    for (auto& m:host.gates) m={};
    vm.setHost(&host);
    char archive[PATH_MAX];
    const bool resume=campaignSave::pending;
    bool campaign=wantCampaign || resume;
    campaignSave::pending=false;
    wantCampaign=false;
    auto* code=reinterpret_cast<const uint8_t*>(&program);
    if (campaign) {
        campaign=gamefiles_resolve(&view.world.files,"data/script/main.scm",archive) &&
                 vm.openFile(archive) && vm.header().fileSize==SA10_MAIN_BYTES &&
                 vm.header().numMissions>2;
        if (campaign) campaign=campaignSave::identify(archive,resume);
        if (resume && !campaign) {
            fprintf(stderr,"Cannot resume campaign with a different MAIN. Loading player state only.\n");
            campaignSave::mismatch=true;
        }
        if (campaign) {
            memset(driveWords,0,sizeof driveWords);
            vm.attachEvents(code,sizeof program,driveWords,sizeof driveWords/sizeof *driveWords);
        } else fprintf(stderr,"Story MAIN unavailable, starting free roam.\n");
    }
    if (!campaign && !vm.openBuffer(code,sizeof program,Objective+4,false)) return false;
    if (gamefiles_resolve(&view.world.files,"data/script/script.img",archive))
        vm.openScriptImg(archive);
    host.introWait=campaign && !resume ? 30000 : 0;
    if (campaign && !resume) jump={}; // INITIAL registers jumps via 0814.
    else loadJumps(vm.events);
    setDriveInt(0,Greenwood);
    setDriveFloat(4,x); setDriveFloat(8,y); setDriveFloat(12,z);
    setDriveFloat(16,90);
    if ((campaign ? vm.startEvent(0,"PCDRIVE") : vm.startThread(0,0,"PCDRIVE"))<0) return false;
    vm.update(0);
    // CTheScripts::StartNewScript. The first normal game tick services
    // LOAD_SCENE after the remaining player, pedestrian and HUD jobs.
    if (campaign && resume) return campaignSave::restore();
    if (campaign && vm.startThread(vm.header().mainEntry,0,"main")<0) return false;
    return driveInt(20)==1 && driveInt(24)==Greenwood;
}
bool wasted() { return host.deathMs!=0; }
bool deathBanner() {
    const auto& msg=vm.missionHud().big;
    return wasted() && (!host.scene || (msg.active() && !strncmp(msg.key,"WASTED",6)));
}

// CRestart: choose once, before the camera or any other script moves CJ.
// Free roam has all cities unlocked. Use the DS defaults until MAIN
// registers hospital stations via 016C.
static void beginDeath() {
    auto& p=player::g;
    auto& dest=host.destination;
    if (!vm.restarts().choose(false,p.x,p.y,p.heading,3,dest)) {
        dest=scm::k_hospitals[0];
        for (const auto& h:scm::k_hospitals)
            if (h.distance2(p.x,p.y)<dest.distance2(p.x,p.y)) dest=h;
    }
    pc_police::standDown();
    p.speed=0;
    host.bulletHundredths=0;
    host.deathMs=3000;
}

void advanceDeath(pc_world_view& view,unsigned ms) {
    // Vehicle loading is optional. Keep the hospital fallback usable on
    // foot even when there is no PCDRIVE thread to run the HUD event.
    if (!host.scene && !wasted() && host.isPlayerDead()) {
        beginDeath();
        host.setWanted(0,false);
    }
    if (!wasted()) return;
    if (ms<host.deathMs) { host.deathMs-=ms; return; }
    host.deathMs=0;
    auto& p=player::g;
    auto& rules=vm.restarts();
    const int fee=rules.restartFine(false,0);
    if (fee) p.money=p.money>fee ? p.money-fee : 0;
    if (rules.deathPenalties) {
        p.armour=0;
        pc_weapons::reset(false);
    }
    auto& car=current();
    if (car.occupied || car.stage!=Stage::Free) {
        car.occupied=false;
        car.shuffleTicks=0;
        car.entryTimeout=-1;
        car.stage=Stage::Free;
        car.entryDoor()=car.speed=car.lateral=car.yawRate=car.power=0;
    }
    auto& clock=view.clock;
    clock.minutes_passed+=720;
    clock.hour+=12;
    if (clock.hour>=24) {
        clock.hour-=24;
        sa_clock_next_day(&clock);
    }
    p.health=p.maxHealth;
    p.breath=p.maxBreath;
    player::refillSprint();
    const auto& d=host.destination;
    pc_walk_restart(&view,d.x,d.y,d.z,d.heading);
}

// CPickup::Update. These rewards belong only to offline scripts.
// Network pickups are acknowledged by RPC 131 and the server grants rewards.
static void updateItem(scm::Pickups::Point& p,scm::Pickups::Extra& e) {
    auto& cj=player::g;
    const bool near=p.near(cj.x,cj.y,cj.z,1.25f);
    const unsigned age=host.ticks-e.droppedAt;
    if (p.collected) {
        if ((e.type==2 || e.type==15) && !near &&
            age>=60u*(e.type==15 && e.model!=1247 ? 36u : 30u)) p.collected=false;
        return;
    }
    if ((e.type==4 && age>=60*20) || (e.type==5 && age>=60*120)) {
        p.removed=true;
        return;
    }
    if (!near || cj.health<=0 || !e.available(host.ticks)) return;
    switch (e.type) {
    case 2: case 3: case 4: case 5: case 6: case 8: case 15: case 19: case 22: break;
    default: return;
    }
    if (e.model==370) {
        if (host.getPlayerCarHandle() || pc_scm::mountedCar() || vm.rules().playerCombat.jetpack ||
            (e.type==5 && age<45) ||
            !event(offsetof(Program,jetpack),"PCJET")) return;
    } else if (e.model==1240) {
        if (cj.health>=cj.maxHealth) return;
        cj.health=cj.maxHealth;
    } else if (e.model==1242) {
        if (cj.armour>=cj.maxArmour) return;
        cj.armour=cj.maxArmour;
    } else if (e.model==1247) {
        if (!host.wantedLevel()) return;
        host.setWanted(host.wantedLevel()-1,false);
    } else if (e.model==1212) host.addMoney(e.amount>0 ? e.amount : 100);
    else if (int type=scm::Inventory::fromModel(e.model)) {
        if (host.getPlayerCarHandle() || !scm::Inventory::supported(type)) return;
        // CPickups::AmmoForWeapon_OnStreet, indexed by weapon type.
        static constexpr unsigned short defaults[]={
            0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,8,8,8,8,4,4,30,10,10,15,10,10,
            60,60,80,80,60,20,10,4,3,100,500,5,1,500,500,36,0,0,1
        };
        host.giveWeapon(type,e.amount>0 ? e.amount : defaults[type]);
    }
    p.collected=true;
    e.droppedAt=host.ticks;
}

// CRoadBlocks. Stream each half independently and release only owned cars.
static void scriptBlocks() {
    const auto& blocks=vm.rules().roadblocks;
    for (auto& c:cars) if (c.exists && c.scriptBlock) {
        if (c.occupied || c.order.driver || c.stage!=Stage::Free) c.scriptBlock=0;
        else if (c.blockGeneration!=blocks.generation || world::area() ||
                 hypotf(c.x-player::g.x,c.y-player::g.y)>100) host.deleteCar(int(&c-cars)+1);
    }
    if (world::area()) return;
    for (int i=0;i<blocks.count;i++) {
        const auto& line=blocks.lines[i];
        const int model=line.type==2 ? 427 : 596;
        if (vm.rules().traffic.blocked(model)) continue;
        const float len=hypotf(line.dx,line.dy);
        for (int part=0;part<(len>=11 ? 2 : 1);part++) {
            const int key=2*i+part+1;
            const float f=len<11 ? 0.f : (part ? 3.f : -3.f)/len;
            const float x=line.x+line.dx*f,y=line.y+line.dy*f;
            const float d=hypotf(x-player::g.x,y-player::g.y);
            if (d<6 || d>40 || fabsf(line.z-player::g.z)>8) continue;
            bool busy=false;
            for (auto& c:cars) if (c.exists && (c.scriptBlock==key ||
                (hypotf(c.x-x,c.y-y)<5 && fabsf(c.z-line.z)<3))) busy=true;
            if (busy) continue;
            col::Hit ground;
            if (!col::groundAt(x,y,line.z+3,line.z-3,ground)) continue;
            const int h=host.createCar(model,x,y,ground.z);
            if (!h) continue;
            auto& c=cars[h-1];
            c.z+=modelFor(c.type).rideHeight;
            c.heading=atan2f(-line.dx,line.dy);
            c.scriptBlock=key; c.blockGeneration=blocks.generation;
        }
    }
}

// Capture riders before running the VM so its moving platforms can be
// resolved against the old collision placement. A script teleport takes precedence.
struct PropRider {
    int handle=0;
    unsigned generation=0;
    float position[3]{}, anchor[3]{}, heading=0;
    bool capture(int object,float x,float y,float z) {
        scm::ObjectPose pose;
        if (!pc_scm::supportPose(object,pose)) return false;
        handle=object; generation=host.propGeneration[object-1];
        position[0]=x; position[1]=y; position[2]=z;
        mp_game::supportOffset(pose,x,y,z,anchor);
        heading=pose.heading;
        return true;
    }
    bool carry(float& x,float& y,float& z,float& yaw,const scm::ObjectPose& before) const {
        scm::ObjectPose pose;
        if (!handle || generation!=host.propGeneration[handle-1] ||
            x!=position[0] || y!=position[1] || z!=position[2] ||
            !pc_scm::supportPose(handle,pose)) return false;
        if (!memcmp(pose.pos,before.pos,sizeof pose.pos) &&
            !memcmp(pose.basis,before.basis,sizeof pose.basis)) return false;
        float nx,ny,nz;
        mp_game::supportPoint(pose,anchor,nx,ny,nz);
        if (hypotf(nx-x,ny-y)>6 || fabsf(nz-z)>4) return false;
        x=nx; y=ny; z=nz;
        yaw=remainderf(yaw+(pose.heading-heading)/Deg,6.283185307f);
        return true;
    }
};
struct PropRiders {
    PropRider peds[scm::DamageHistory::StreetActors], vehicles[Capacity];
    scm::ObjectPose poses[scm::ObjectPool::Capacity]{};
    void capture() {
        if (mp_playing() || mp_connecting()) return;
        struct NearbyProp { float x,y,z,radius; } nearby[scm::ObjectPool::Capacity];
        int count=0;
        for (int i=1;i<=scm::ObjectPool::Capacity;++i) {
            auto& pose=poses[i-1];
            if (!pc_scm::supportPose(i,pose)) continue;
            float bounds[6]{};
            host.objectBounds(host.objects.slots[i-1],bounds);
            float radiusSquared=0;
            for (int k=0;k<3;++k) {
                const float extent=fmaxf(fabsf(bounds[k]),fabsf(bounds[k+3]));
                radiusSquared+=extent*extent;
            }
            if (radiusSquared>0) nearby[count++]={pose.pos[0],pose.pos[1],pose.pos[2],sqrtf(radiusSquared)};
        }
        if (!count) return;
        auto nearProp=[&](float x,float y,float z,float margin) {
            for (int i=0;i<count;++i) {
                const auto& prop=nearby[i];
                const float reach=prop.radius+margin;
                if (fabsf(x-prop.x)<=reach && fabsf(y-prop.y)<=reach && fabsf(z-prop.z)<=reach) return true;
            }
            return false;
        };
        for (int i=0;i<scm::DamageHistory::StreetActors;++i) {
            auto* p=pc_ped::scriptActor(i+2);
            if (!p || p->car || p->frozen || p->skipCollision || p->launch.active || p->jetFall || p->special==2 || !nearProp(p->x,p->y,p->z,.25f)) continue;
            col::Hit floor;
            if (col::groundAt(p->x,p->y,p->z+.12f,p->z-.12f,floor) && floor.nz>.55f)
                peds[i].capture(floor.object,p->x,p->y,p->z);
        }
        for (int i=0;i<Capacity;++i) {
            const auto& c=cars[i];
            if (!c.exists || !c.contacts || c.held() || c.noCollision || fabsf(c.vertical)>2) continue;
            const auto& m=modelFor(c.type);
            if (!nearProp(c.x,c.y,c.z,fmaxf(2.f,m.wheelbase))) continue;
            int object=0;
            bool supported=true;
            // Require every contacting tyre to share the same platform.
            for (int w=0;w<4;++w) if (c.contacts&(1<<w)) {
                float x,y,z;
                const float wheel[]={m.wheel[w][0],m.wheel[w][1],m.wheel[w][2]};
                deckPoint(c,wheel,x,y,z);
                col::Hit floor;
                const float radius=.5f*(w<2 ? m.ide.wheel_front : m.ide.wheel_rear);
                if (!col::groundAt(x,y,z+.25f,z-radius-.45f,floor) || floor.nz<.55f ||
                    !floor.object || (object && object!=floor.object)) { supported=false; break; }
                object=floor.object;
            }
            if (supported) vehicles[i].capture(object,c.x,c.y,c.z);
        }
    }
    bool carry() const {
        bool moved=false;
        for (int i=0;i<scm::DamageHistory::StreetActors;++i) if (peds[i].handle) {
            auto* p=pc_ped::scriptActor(i+2);
            if (p && !p->car && !p->frozen && !p->skipCollision && !p->launch.active)
                moved|=peds[i].carry(p->x,p->y,p->z,p->heading,poses[peds[i].handle-1]);
        }
        for (int i=0;i<Capacity;++i) if (vehicles[i].handle) {
            auto& c=cars[i];
            const float z=c.z;
            if (c.exists && !c.held() && !c.noCollision && vehicles[i].carry(c.x,c.y,c.z,c.heading,poses[vehicles[i].handle-1])) {
                moved=true;
                c.groundZ+=c.z-z;
                if (c.occupied) {
                    player::g.x=c.x; player::g.y=c.y; player::g.z=c.z; player::g.heading=c.heading;
                }
            }
        }
        return moved;
    }
};

using contacts::Vec;
static Vec propVector(const float* v) { return {v[0],v[1],v[2]}; }

// CPhysical::GetSpeed, GetMass and ApplyForce. Object SCM angular rates
// are in degrees/sec while contact velocities and inertia use radians.
struct PropContact {
    scm::Object& object;
    Vec arm;
    float invMass() const { return 1.f/fmaxf(.01f,object.mass); }
    float invTurnMass() const { return 1.f/fmaxf(.01f,object.turnMass); }
    Vec velocity() const {
        return propVector(object.velocity)+(propVector(object.angular)*(1.f/Deg)).cross(arm);
    }
    float inverse(Vec direction) const {
        const Vec lever=arm.cross(direction);
        return invMass()+lever.dot(lever)*invTurnMass();
    }
    void apply(Vec impulse) {
        const Vec linear=impulse*invMass(), angular=arm.cross(impulse)*(invTurnMass()*Deg);
        object.velocity[0]+=linear.x; object.velocity[1]+=linear.y; object.velocity[2]+=linear.z;
        object.angular[0]+=angular.x; object.angular[1]+=angular.y; object.angular[2]+=angular.z;
    }
};

// CPhysical::ApplyCollision / ApplyFriction. Recompute the tangential
// slip after the normal reaction and limit friction by the normal impulse.
// The gravity impulse supplies the normal load of a resting floor contact.
static float propImpulse(PropContact a,Vec normal,float friction,float elasticity,PropContact* b=nullptr) {
    const auto velocity=[&] { return a.velocity()-(b ? b->velocity() : Vec{}); };
    const auto inverse=[&](Vec dir) { return a.inverse(dir)+(b ? b->inverse(dir) : 0.f); };
    const auto apply=[&](Vec impulse) { a.apply(impulse); if (b) b->apply(impulse*(-1.f)); };
    const float closing=-velocity().dot(normal);
    if (closing<=0) return 0;
    const float restitution=closing>.5f ? elasticity : 0.f;
    const float normalImpulse=(1.f+restitution)*closing/inverse(normal);
    apply(normal*normalImpulse);
    const Vec relative=velocity(), slip=relative-normal*relative.dot(normal);
    const float speed=slip.length();
    if (speed>.0001f) {
        const Vec tangent=slip*(1.f/speed);
        apply(tangent*(-fminf(speed/inverse(tangent),friction*normalImpulse)));
    }
    return closing;
}

// CPhysical::ProcessCollision. Advance all dynamic props on the same
// time axis so pair sweeps compare matching intervals.
struct PropMotion {
    scm::ObjectPose before{};
    float bounds[6]{},radius=0, centreZ=0, air=1, elasticity=.25f;
    uint8_t surface=63,response=0;
    bool tracked=false,active=false;
};
static void advanceProp(scm::Object& o,int h,const PropMotion& motion,float dt,uint16_t dynamicMask) {
    const auto& before=motion.before;
    const auto& bounds=motion.bounds;
    // CPhysical::ApplyAirResistance uses 50 Hz game time and movement
    // in metres per tick. Keep our velocity in metres per second.
    const float dragBase=motion.air<=.1f ? fmaxf(0.f,1.f-propVector(o.velocity).length()*motion.air/50.f) : motion.air;
    const float drag=powf(dragBase,dt*50.f);
    const float turnDrag=motion.air<=.1f ? powf(.99f,dt*50.f) : drag;
    for (int i=0;i<3;++i) { o.velocity[i]*=drag; o.angular[i]*=turnDrag; }
    o.turn(dt);
    if (motion.response==9) o.velocity[2]=0; // COL_SPECIAL_RESPONSE_OB_COL_POOLBALL
    else if (o.mass<99998.f) o.velocity[2]-=9.81f*dt;
    for (int i=0;i<3;++i)
        o.pos[i]+=o.velocity[i]*dt+motion.centreZ*(before.basis[2][i]-o.basis[2][i]);

    col::Hit hit{};
    float contactOffset[3]{}, contactPoint[3]{};
    unsigned contacts=0;
    bool blocked=false;
    if (o.collision && col::available()) {
        auto sweep=[&](const float local[3]) {
            float a[3],b[3],delta[3];
            for (int i=0;i<3;++i) {
                a[i]=before.pos[i]; b[i]=o.pos[i];
                for (int j=0;j<3;++j) {
                    a[i]+=local[j]*before.basis[j][i];
                    b[i]+=local[j]*o.basis[j][i];
                }
                delta[i]=b[i]-a[i];
            }
            // Recover shallow floor overlap and allow for COL quantisation.
            if (delta[2]<0) a[2]+=.04f;
            col::Hit candidate;
            if (!col::castSegment(a,b,candidate,true,true,h,dynamicMask)) return;
            const float closing=delta[0]*candidate.nx+delta[1]*candidate.ny+delta[2]*candidate.nz;
            if (closing>=-1.e-6f) return;
            const bool same=blocked && candidate.object==hit.object && candidate.model==hit.model &&
                candidate.surface==hit.surface && fabsf(candidate.t-hit.t)<.0001f &&
                candidate.nx*hit.nx+candidate.ny*hit.ny+candidate.nz*hit.nz>.999f;
            if (!same && blocked && candidate.t>=hit.t) return;
            if (!same) {
                hit=candidate;
                contacts=0;
                memset(contactOffset,0,sizeof contactOffset);
                memset(contactPoint,0,sizeof contactPoint);
            }
            // Simultaneous coplanar probes form a contact patch. Using its
            // centroid avoids a spurious torque from a flat, centred landing.
            hit.t=fminf(hit.t,candidate.t);
            const float point[]={candidate.x,candidate.y,candidate.z};
            for (int i=0;i<3;++i) { contactOffset[i]+=local[i]; contactPoint[i]+=point[i]; }
            ++contacts;
            blocked=true;
        };
        // Sweep face centres and corners of the oriented COL bounds.
        // In particular, top and side contacts must precede the origin.
        const float centre[]={.5f*(bounds[0]+bounds[3]),.5f*(bounds[1]+bounds[4]),.5f*(bounds[2]+bounds[5])};
        for (int axis=0;axis<3;++axis) for (int side=0;side<2;++side) {
            float local[]={centre[0],centre[1],centre[2]};
            local[axis]=bounds[axis+3*side];
            sweep(local);
        }
        for (int corner=0;corner<8;++corner) {
            const float local[]={bounds[(corner&1)?3:0],bounds[(corner&2)?4:1],bounds[(corner&4)?5:2]};
            sweep(local);
        }
    }
    if (blocked) {
        const Vec normal{hit.nx,hit.ny,hit.nz};
        const Vec n=normal*(1.f/normal.length());
        static_cast<scm::ObjectPose&>(o)=before;
        o.turn(dt*hit.t);
        const Vec point=propVector(contactPoint)*(1.f/contacts);
        Vec arm{};
        for (int j=0;j<3;++j) arm=arm+propVector(o.basis[j])*(contactOffset[j]/contacts);
        const Vec position=point+n*.01f-arm;
        o.pos[0]=position.x; o.pos[1]=position.y; o.pos[2]=position.z;
        const float closing=propImpulse({o,arm-propVector(o.basis[2])*motion.centreZ},n,bodyFriction(motion.surface,hit.surface),motion.elasticity);
        o.impact(closing);
        if (auto* other=host.objects.get(hit.object)) other->impact(closing);
        if (!o.health || (hit.nz>.65f && propVector(o.velocity).length()<.25f &&
            propVector(o.angular).length()*motion.radius/Deg<.25f)) o.rest();
    }
}

// Use the centre of the facing support feature, clamped toward the
// other body on axes tangent to the separating plane.
static Vec propFeature(const scm::Object& o,const PropMotion& m,Vec direction,Vec target) {
    const Vec origin=propVector(o.pos);
    Vec point=origin;
    for (int k=0;k<3;++k) {
        const Vec axis=propVector(o.basis[k]);
        const float facing=axis.dot(direction);
        const float local=facing>.001f ? m.bounds[k+3] : facing<-.001f ? m.bounds[k] :
            fminf(m.bounds[k+3],fmaxf(m.bounds[k],(target-origin).dot(axis)));
        point=point+axis*local;
    }
    return point;
}
static Vec propCentre(const scm::Object& o,const PropMotion& m) {
    Vec point=propVector(o.pos);
    for (int k=0;k<3;++k) point=point+propVector(o.basis[k])*(.5f*(m.bounds[k]+m.bounds[k+3]));
    return point;
}

// Swept separating axes for two oriented COL bounds. The final basis is
// held over this short substep, with the local centre translated from its
// previous pose. Return the first contact or separate an existing overlap.
struct PropPairContact {
    Vec normal{};
    bool impacted=false;
    int first=0,second=0;
};
static void collideProps(scm::Object& a,scm::Object& b,const PropMotion& ma,const PropMotion& mb,PropPairContact& contact) {
    if (!a.health || !b.health || !a.collision || !b.collision || (!a.dynamic && !b.dynamic)) return;
    float start[3]{},end[3]{},half[2][3]{};
    const scm::Object* objects[]={&a,&b};
    const PropMotion* motions[]={&ma,&mb};
    for (int i=0;i<2;++i) {
        const auto& o=*objects[i];
        const auto& m=*motions[i];
        const float sign=i==0 ? 1.f : -1.f;
        for (int j=0;j<3;++j) half[i][j]=.5f*(m.bounds[j+3]-m.bounds[j]);
        for (int k=0;k<3;++k) {
            float from=m.before.pos[k],to=o.pos[k];
            for (int j=0;j<3;++j) {
                const float centre=.5f*(m.bounds[j+3]+m.bounds[j]);
                from+=centre*m.before.basis[j][k]; to+=centre*o.basis[j][k];
            }
            start[k]+=sign*from; end[k]+=sign*to;
        }
    }
    const float radius=ma.radius+mb.radius;
    for (int k=0;k<3;++k)
        if (fminf(start[k],end[k])>radius || fmaxf(start[k],end[k])< -radius) return;
    float enter=-1.e10f,leave=1,depth=1.e10f,normal[3]{},overlapNormal[3]{};
    auto axisTest=[&](float x,float y,float z) {
        const float len=sqrtf(x*x+y*y+z*z);
        if (len<1.e-5f) return true;
        const float axis[]={x/len,y/len,z/len};
        float reach=0,from=0,to=0;
        for (int k=0;k<3;++k) {
            from+=axis[k]*start[k]; to+=axis[k]*end[k];
            for (int i=0;i<2;++i) {
                const auto& row=objects[i]->basis[k];
                reach+=half[i][k]*fabsf(axis[0]*row[0]+axis[1]*row[1]+axis[2]*row[2]);
            }
        }
        const float overlap=reach-fabsf(to);
        if (overlap<depth) {
            depth=overlap;
            for (int k=0;k<3;++k) overlapNormal[k]=axis[k]*(to<0 ? -1.f : 1.f);
        }
        const float delta=to-from;
        if (fabsf(delta)<1.e-6f) return fabsf(from)<=reach;
        const float lo=(-reach-from)/delta,hi=(reach-from)/delta;
        const float first=fminf(lo,hi);
        if (first>enter) {
            enter=first;
            for (int k=0;k<3;++k) normal[k]=axis[k]*(delta>0 ? -1.f : 1.f);
        }
        leave=fminf(leave,fmaxf(lo,hi));
        return enter<=leave;
    };
    for (int k=0;k<3;++k) {
        if (!axisTest(a.basis[k][0],a.basis[k][1],a.basis[k][2]) ||
            !axisTest(b.basis[k][0],b.basis[k][1],b.basis[k][2])) return;
    }
    for (const auto& u:a.basis) for (const auto& v:b.basis)
        if (!axisTest(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])) return;
    if (enter<0 && depth<=0) return;
    if (enter<0) memcpy(normal,overlapNormal,sizeof normal);
    const float invA=1.f/fmaxf(.01f,a.mass),invB=1.f/fmaxf(.01f,b.mass),invSum=invA+invB;
    if (enter>0) for (int k=0;k<3;++k) {
        a.pos[k]=ma.before.pos[k]+(a.pos[k]-ma.before.pos[k])*enter;
        b.pos[k]=mb.before.pos[k]+(b.pos[k]-mb.before.pos[k])*enter;
    }
    const Vec n=propVector(normal);
    contact.normal=n;
    const Vec point=(propFeature(a,ma,n*(-1.f),propCentre(b,mb))+propFeature(b,mb,n,propCentre(a,ma)))*.5f;
    const float shift=(enter>=0 ? .01f : fminf(.3f,fmaxf(0.f,depth))+.01f)/invSum;
    for (int k=0;k<3;++k) {
        a.pos[k]+=normal[k]*shift*invA; b.pos[k]-=normal[k]*shift*invB;
    }
    PropContact first{a,point-propVector(a.pos)-propVector(a.basis[2])*ma.centreZ},
                second{b,point-propVector(b.pos)-propVector(b.basis[2])*mb.centreZ};
    const float closing=propImpulse(first,n,bodyFriction(ma.surface,mb.surface),.5f*(ma.elasticity+mb.elasticity),&second);
    if (closing<=0) return;
    contact.impacted=true;
    a.impact(closing); b.impact(closing);
    if (a.health) a.dynamic=a.dirty=true;
    if (b.health) b.dynamic=b.dirty=true;
}

static bool stepObjects(unsigned ms) {
    bool changed=false;
    PropMotion motions[scm::ObjectPool::Capacity]{};
    uint16_t dynamicMask=0;
    auto& objects=host.objects.slots;
    auto moving=[](const scm::Object& o) {
        return o.used && o.dynamic && o.health && !o.frozen && !o.locked && o.parent==scm::Parent::None &&
               world::visibleInArea(o.area,world::area());
    };
    for (int i=0;i<scm::ObjectPool::Capacity;++i) {
        auto& o=objects[i];
        if (!o.used) continue;
        if (o.dirty) {
            changed|=!o.dynamic || o.frozen;
            o.dirty=false;
        }
        if (!moving(o)) continue;
        auto& m=motions[i];
        m.bounds[2]=-.25f;
        host.objectBounds(o,m.bounds);
        const int model=mp_game::collisionModel(o.model);
        if (const auto* shape=model>=0 ? col::residentModel(model) : nullptr) {
            const auto geometry=col::internal::view(shape);
            if (shape->numFaces) m.surface=geometry.face[0].surface;
            else if (shape->numBoxes) m.surface=geometry.box[0].surface;
            else if (shape->numSpheres) m.surface=geometry.sph[0].surface;
        }
        float radiusSquared=0;
        for (int k=0;k<3;++k) {
            m.bounds[k]*=o.scale; m.bounds[k+3]*=o.scale;
            const float extent=fmaxf(fabsf(m.bounds[k]),fabsf(m.bounds[k+3]));
            radiusSquared+=extent*extent;
        }
        m.radius=sqrtf(radiusSquared);
        if (const auto* data=host.objectPhysics(o.model)) {
            m.air=fmaxf(0.f,fminf(1.f,data->air));
            m.elasticity=fmaxf(0.f,fminf(1.f,data->elasticity));
            m.response=data->response;
            // CObjectData::SetObjectData / CObject::Init use a lower COM
            // for hanging models and tree/palm objects that sway in wind.
            if (data->sway && o.mass<99998.f) m.centreZ=m.bounds[2]+.2f*(m.bounds[5]-m.bounds[2]);
            else if (m.response==8) m.centreZ=.8f*m.bounds[2];
        }
        m.tracked=true;
        dynamicMask|=contacts::Log::bit(i+1);
    }
    float remaining=fminf(float(ms),100.f)*.001f;
    for (int steps=0;remaining>1.e-6f && steps<32;++steps) {
        float travel=0;
        bool any=false;
        for (int i=0;i<scm::ObjectPool::Capacity;++i) {
            auto& o=objects[i]; auto& m=motions[i];
            m.active=m.tracked && o.health;
            if (!m.active) continue;
            m.before=o;
            if (!moving(o)) continue;
            any=true;
            const float speed=hypotf(hypotf(o.velocity[0],o.velocity[1]),o.velocity[2]);
            const float spin=hypotf(hypotf(o.angular[0],o.angular[1]),o.angular[2]);
            travel=fmaxf(travel,speed+m.radius*spin*.01745329252f+9.81f*remaining);
        }
        if (!any) break;
        const float dt=fminf(remaining,fmaxf(remaining/(32-steps),fminf(.02f,.3f/fmaxf(travel,.01f))));
        remaining-=dt;
        for (int i=0;i<scm::ObjectPool::Capacity;++i) if (motions[i].active && moving(objects[i])) {
            advanceProp(objects[i],i+1,motions[i],dt,dynamicMask);
            changed=true;
        }
        constexpr int capacity=scm::ObjectPool::Capacity;
        PropPairContact pairs[capacity*(capacity-1)/2];
        int count=0;
        for (int i=0;i<capacity;++i) if (motions[i].active)
            for (int j=i+1;j<capacity;++j) if (motions[j].active) {
                PropPairContact contact{};
                collideProps(objects[i],objects[j],motions[i],motions[j],contact);
                if (contact.normal.dot(contact.normal)>.5f) {
                    contact.first=i; contact.second=j;
                    pairs[count++]=contact;
                }
            }
        // A later pair can push a body back into an earlier contact. Revisit
        // the active constraints without rewinding positions or adding bounce.
        for (int pass=0;pass<2;++pass) for (int k=0;k<count;++k) {
            auto& pair=pairs[k];
            auto& a=objects[pair.first]; auto& b=objects[pair.second];
            if (!a.health || !b.health || !a.collision || !b.collision) continue;
            const auto& ma=motions[pair.first]; const auto& mb=motions[pair.second];
            const Vec n=pair.normal;
            const Vec pa=propFeature(a,ma,n*(-1.f),propCentre(b,mb));
            const Vec pb=propFeature(b,mb,n,propCentre(a,ma));
            if ((pa-pb).dot(n)>.04f) continue;
            const Vec point=(pa+pb)*.5f;
            PropContact first{a,point-propVector(a.pos)-propVector(a.basis[2])*ma.centreZ},
                second{b,point-propVector(b.pos)-propVector(b.basis[2])*mb.centreZ};
            const float closing=propImpulse(first,n,bodyFriction(ma.surface,mb.surface),0.f,&second);
            if (closing<=0) continue;
            if (!pair.impacted) { a.impact(closing); b.impact(closing); pair.impacted=true; }
            if (a.health) a.dynamic=a.dirty=true;
            if (b.health) b.dynamic=b.dirty=true;
        }
    }
    if (changed) col::invalidateObjects();
    return changed;
}

// CTaskSimpleGoToPoint uses the normal on-foot solver even with input disabled.
// INTRO2 normally waits for BARB and the pizza shop scripts to signal a sale.
// Keep the handoff scoped to the linked Ganton interiors in the stock campaign.
enum class RyderShop { None, Barber, Pizza };
static RyderShop ryderShop() {
    if (!host.outsideDoor || host.outsideDoor>host.entrancesUsed || !vm.hasEvents(&program) ||
        !vm.campaignBusy() || mp_playing() || mp_connecting()) return RyderShop::None;
    const auto& door=host.entrances[host.outsideDoor-1];
    for (int i=0;i<scm::MAX_THREADS;i++) {
        const auto* t=vm.thread(i);
        if (!t->active || !t->isMission || t->baseIp!=vm.missionOffset(12)) continue;
        if (world::area()==2 && hypotf(door.pos[0]-2070.86f,door.pos[1]+1793.84f)<1)
            return RyderShop::Barber;
        if (world::area()==5 && hypotf(door.pos[0]-2105.32f,door.pos[1]+1806.49f)<1)
            return RyderShop::Pizza;
        break;
    }
    return RyderShop::None;
}

static const char* ryderCounter(bool interact) {
    const auto shop=ryderShop();
    if (shop==RyderShop::None || !pc_scm::controlEnabled() || current().occupied ||
        player::isDown() || player::inAir() || player::isClimbing()) return nullptr;
    const auto& p=player::g;
    if (shop==RyderShop::Barber && vm.barber().branch==1) {
        if (vm.globalInt(2704)==1) return "Leave the barber shop";
        const auto& visit=vm.barber();
        const float x=visit.actor ? visit.chair[0] : 414.3f;
        const float y=visit.actor ? visit.chair[1] : -19.9f;
        if (hypotf(p.x-x,p.y-y)>1.5f) return "Walk to the barber chair";
        if (interact && vm.haircut(true,true)) vm.setGlobalInt(2704,1);
        return "Interact - High fade";
    }
    if (shop==RyderShop::Pizza && vm.globalInt(352)==1) {
        constexpr float x=372.9f,y=-118.8f,z=1000.57f;
        if (hypotf(p.x-x,p.y-y)>1.f) return "Walk to the pizza counter";
        if (interact && vm.ryderMeal()) {
            vm.setGlobalFloat(2712,x);
            vm.setGlobalFloat(2716,y);
            vm.setGlobalFloat(2720,z);
            vm.setGlobalInt(352,3);
        }
        return "Interact - Pizza";
    }
    return nullptr;
}

bool scriptWalk(pc_actions& input,float dt) {
    if (input.interact && ryderCounter(true)) input.interact=0;
    auto& g=host.goal;
    if (!g.active) return false;
    const auto& p=player::g;
    float x=g.x-p.x,y=g.y-p.y,d=hypotf(x,y);
    if (current().occupied || p.health<=0 || vm.rules().playerRemoved || d<=.4f || !g.ms) {
        g={};
        return false;
    }
    input={};
    if (vm.rules().playerFrozen || col::nearPending()) return true;
    const int ms=int(dt*1000+.5f);
    if (g.ms>0) g.ms=std::max(0,g.ms-ms);
    else if (hypotf(p.x-g.lastX,p.y-g.lastY)>.5f) {
        g.lastX=p.x;
        g.lastY=p.y;
        g.stalled=0;
    } else if ((g.stalled+=ms)>=4000) {
        // Match the DS host's guard against an untimed task walking into a wall.
        g={};
        return true;
    }
    input.walk=g.mode<6;
    input.sprint=g.mode>=7;
    float scale=(input.walk ? .5f : 1.f)/d;
    input.world_x=x*scale;
    input.world_y=y*scale;
    return true;
}

void updateScript(unsigned ms) {
    if (!mp_playing() && !mp_connecting()) ms=pc_audio::rideStep(ms);
    if (!mp_playing() && !mp_connecting() && (!vm.rules().processWorld || vm.tripBusy())) {
        host.serviceScene();
        vm.update(ms);
        return;
    }
    if (!mp_playing() && !mp_connecting()) {
        if (host.pendingBikeGround) host.retryBikeGround();
        scriptBlocks();
    }
    host.cornerCount=host.locationCount=0;
    host.turfMs=host.turfMs>ms ? host.turfMs-ms : 0;
    host.clockMs+=ms;
    for (auto& gate:host.gates)
        gate.animate(host.clockMs,{player::g.x,player::g.y,player::g.z});
    host.paroleMs=ms<host.paroleMs ? host.paroleMs-ms : 0;
    host.remainder+=ms*60;
    host.ticks+=host.remainder/1000;
    host.remainder%=1000;
    if (!mp_playing() && host.chaos) host.quietMs+=ms;
    if (!mp_playing() && host.chaos && host.quietMs>=1000) {
        // CWanted::Update. In remote regions pursuit decays twice as
        // fast, except above one star in a police vehicle or aircraft.
        bool remote=world::area() || weather::g.region==weather::REGION_DEFAULT || weather::g.region==weather::REGION_DESERT;
        const auto& c=current();
        bool exposed=remote && host.wantedLevel()>1 && c.occupied &&
            (pc_police::lawVehicle(c.type) || modelFor(c.type).rotor() || modelFor(c.type).plane());
        // Keep a single pending check while police are close. Time spent
        // under observation must never turn into a backlog of decay ticks.
        if (!exposed && pc_police::nearby()) host.quietMs=1000;
        else {
            host.chaos=wanted_rules::decay(host.chaos,host.quietMs/1000,remote,exposed);
            host.quietMs%=1000;
            host.syncStars();
        }
    }
    if (!mp_playing()) host.updateCrimes();
    auto& pool=host.pickups;
    const unsigned revision=pool.revision;
    const auto& cj=player::g;
    for (int i=scm::Pickups::Stock;i<scm::Pickups::Capacity;i++) {
        auto& p=pool.points[i];
        if (p.removed || mp_playing()) continue;
        auto& e=pool.extra[i-scm::Pickups::Stock];
        if (p.kind==scm::Pickups::Income) {
            pool.accrue(i,host.pickupMinutes());
            if (p.area!=host.objectArea() || !p.near(cj.x,cj.y,cj.z,1.6f)) e.inside=false;
            else if (p.live() && !e.inside && e.amount>0 && cj.health>0) {
                host.addMoney(e.amount);
                e.amount=0;
                e.inside=e.notified=true;
            }
            continue;
        }
        if (p.area!=host.objectArea()) continue;
        if (p.kind==scm::Pickups::Item) {
            updateItem(p,e);
            continue;
        }
        if (!p.live() || p.kind!=scm::Pickups::Cash) continue;
        if (e.type) {
            if (cj.health>0 && p.near(cj.x,cj.y,cj.z,1.25f)) {
                if (e.amount>0) host.addMoney(e.amount);
                p.collected=true;
            }
            continue;
        }
        if (e.expired(host.ticks) || e.amount<=0) {
            if (auto* a=event(offsetof(Program,remove),"PCEXPIRE")) a[0].i=i+1;
        } else if (e.available(host.ticks) && cj.health>0 && p.near(cj.x,cj.y,cj.z,1.25f)) {
            if (auto* a=event(offsetof(Program,collect),"PCCASH")) {
                p.collected=true;
                a[0].i=i+1;
                a[1].i=e.amount;
            }
        }
    }
    if (driveActive()) setDriveInt(20,selected+1);
    if (!wasted() && host.isPlayerDead() && event(offsetof(Program,death),"PCDEATH"))
        beginDeath();
    const bool pursuing=pc_police::wanted();
    for (int i=0;i<pc_police::Capacity;i++) {
        auto& patrol=pc_police::patrols[i];
        const auto base=offsetof(Program,traces)+sizeof(TraceProgram)*i;
        auto* trace=host.radar.get(driveInt(patrolGlobal(i)));
        if (!pursuing || patrol.passenger || !patrol.pursuing()) {
            if (trace) event(base+offsetof(TraceProgram,remove),"PCUNMARK");
            continue;
        }
        int target=patrol.unit ? patrol.unit : patrol.actor();
        auto type=patrol.unit ? scm::ScriptRadar::Car : scm::ScriptRadar::Char;
        if (trace && trace->target==type && trace->handle==target) continue;
        auto offset=patrol.unit ? offsetof(TraceProgram,car) : offsetof(TraceProgram,foot);
        if (auto* a=event(base+offset,"PCPATBL")) a[0].i=target;
    }
    host.localEvents=vm.usesBuffer(&program);
    animstore::serviceScriptBlocks();
    if (host.rc.handle) {
        if (host.rc.contact) host.explodeCar(host.rc.handle);
        if (!host.playerRemote() || host.isCarDead(host.rc.handle)) host.endRemote();
    }
    host.cut.step(ms,host.skipEdge);
    if (host.introWait) {
        if (host.cut.phase==host.cut.Playing || host.cut.phase==host.cut.Missing || ms>=host.introWait)
            host.introWait=0;
        else host.introWait-=ms;
    }
    host.serviceScene();
    PropRiders riders{};
    if (ms) riders.capture();
    vm.update(ms);
    if (ms && !mp_playing() && !mp_connecting()) host.walkDoors();
    if (ryderShop()==RyderShop::Barber) vm.enterBarber(1);
    else if (vm.barber().branch) vm.leaveBarber();
    host.skipEdge=false;
    host.localEvents=false;
    if (!mp_playing() && !mp_connecting()) {
        if (!vm.rules().processWorld || vm.tripBusy()) return;
        host.stepVehicles(ms);
        if (host.linked) host.updateAttachments();
        const bool movedProps=stepObjects(ms);
        const bool carried=riders.carry();
        if ((movedProps || carried) && !vm.rules().skipPlayerCollisionLoad)
            col::update(player::g.x,player::g.y,player::g.z);
    }
    updateJump(ms);
    host.trackBlips();
    if (wasted()) advanceDeath(*host.scene,ms);
    if (pc_police::detained && !pc_police::banner()) pc_police::release();
    if (pool.revision!=revision) {
        for (int i=scm::Pickups::Stock;i<scm::Pickups::Capacity;i++) {
            auto& e=pool.extra[i-scm::Pickups::Stock];
            if (pool.points[i].kind!=scm::Pickups::Cash || e.type || e.deathDrop!=scm::Pickups::None) continue;
            e.deathDrop=scm::Pickups::Temporary;
            e.droppedAt=host.ticks;
        }
    }
}
void stopScript() {
    host.clearSpheres();
    host.endRemote();
    host.clearCutscene();
    mp_game::stopScriptPose(0);
    TheText.loadMission(nullptr,nullptr);
    host.radar.reset();
    host.spriteQueue.clear();
    pc_ped::resetSpecials();
    host.cancelScene(host.nextScene);
    host.collisionOnly.ticks=0;
    host.deathMs=0;
    host.controlEnabled=true;
    if (host.scene) weather::releaseWeather();
    host.clearProps();
    animstore::clearScriptBlocks();
    host.resetVehicles();
    vm.shutdown();
    host.scene=nullptr;
}
}

extern "C" pc_vehicle_status pc_vehicle_state() {
    using namespace pc_car;
    if (!current().exists) return {};
    if (mp_playing()) return pc_vehicle_by_handle(selected+1);
    return {driveInt(20),driveInt(24),driveInt(48),driveFloat(28),
            driveFloat(32),driveFloat(36),driveFloat(40),driveFloat(44),
            driveInt(52),{driveFloat(56),driveFloat(60),driveFloat(64)}};
}

extern "C" pc_vehicle_status pc_vehicle_by_handle(int h) {
    using namespace pc_car;
    pc_vehicle_status result{};
    if (!host.getCarPos(h,result.x,result.y,result.z)) return {};
    result.handle=h;
    result.model=host.carInfo(h).model;
    result.occupied_handle=host.getPlayerCarHandle();
    result.heading=host.getCarHeading(h);
    result.speed=host.getCarSpeed(h);
    result.health=host.getCarHealth(h);
    host.carVelocity(h,result.velocity);
    return result;
}

void pc_ped::scriptWallet(int h,int amount) {
    using namespace pc_car;
    if (auto* a=event(offsetof(Program,wallet),"PCWALLET")) {
        a[0].i=h;
        a[1].i=amount;
    } else setCash(h,amount);
}

void pc_weapons::pickup(int type,int count) {
    using namespace pc_car;
    if (auto* a=event(offsetof(Program,grant),"PCGUN")) {
        a[0].i=type;
        a[1].i=count;
    } else host.giveWeapon(type,count);
}

void pc_street::report(Crime type,int victim,bool reduced) {
    using namespace pc_car;
    if (mp_playing() || !vm.rules().maxWanted || vm.rules().wanted<=0 ||
        vm.rules().ignoresPlayer(true) || vm.rules().war.local.phase==scm::GangWar::Fighting || host.isPlayerDead()) return;
    const bool witnessed=pc_police::nearby(float(radius(type)));
    host.reports.add(host.clockMs,type,victim,reduced,witnessed,[](const auto& e){ host.applyCrime(e); });
    // Immediate detection retains the deduplication key.
    const auto detected=wanted_rules::detect(host.chaos,type,witnessed,vm.rules().maxWanted);
    if (detected!=host.chaos) {
        host.chaos=detected;
        host.syncStars();
    }
}

void pc_ped::scriptHit(int h,int damage,bool retaliate,int weapon,int attacker,bool knock,bool critical) {
    using namespace pc_car;
    if (damage<=0 || host.isCharDead(h)) return;
    {
        auto* actor=lookup(h);
        if (!actor && h!=1) return;
        auto rules=h==1 ? pc_scm::rules().player : scm::EntityRules{actor->rules};
        const auto proof=scm::EntityRules::proofFor(weapon);
        if (!rules.allows(proof,attacker==1)) return;
        if (proof==scm::EntityRules::Bullet && !mp_playing() && host.charInAnyCar(h)) {
            const auto* combat=h==1 ? &vm.rules().playerCombat : host.actorCombat(h);
            if (combat && combat->protectedInCar) return;
        }
        // CPedDamageResponseCalculator::AccountForPedDamageStats runs
        // before armour. Keep the fraction across hits in our integer VM.
        // Explicit 0851 amounts and multiplayer damage bypass this path.
        if (!mp_playing() && ((weapon>=22 && weapon<=34) || weapon==38)) {
            if (h==1 && attacker!=1) {
                unsigned scaled=unsigned(damage)*33+host.bulletHundredths;
                host.bulletHundredths=scaled%100;
                damage=int(scaled/100);
            } else if (h!=1) {
                unsigned scaled=unsigned(damage)*defencePercent(actor->model);
                if (attacker==1 && vm.groups().entries[0].slot(h)>=0) {
                    scaled/=10;
                    if (scaled>1250) scaled=1250;
                }
                damage=int((scaled+50)/100);
            }
            if (!damage) return;
        }
        // CPedDamageResponseCalculator applies normal armour loss before
        // forcing death. Keep the original cause for SCM damage queries.
        if (critical && actor && !(actor->rules&scm::EntityRules::NoCritical)) {
            host.addArmour(h,-damage);
            damage=actor->health;
        } else critical=false;
        if (attacker==1 && h!=1 && damage>0) {
            const bool cop=pc_police::officer(h);
            const bool gang=pc_ped::actorType(h)>=7;
            // CEventDamage::ReportCriminalEvent groups hits by cause and victim.
            auto type=wanted_rules::damage(cop,weapon,weapon==scm::Rammed || weapon==scm::RunOver);
            pc_street::report(type,h,gang);
        }
        // 051B tracks the impacting car. 051A resolves its current driver
        // through DamageHistory::byChar. A drive-by still belongs to the shooter.
        int vehicle=0;
        if (weapon==scm::Rammed || weapon==scm::RunOver)
            vehicle=attacker==1 ? host.getPlayerCarHandle() : host.passengerCar(attacker);
        if (vehicle>0) vm.damage.record(scm::Parent::Char,h,scm::Parent::Car,vehicle);
        else vm.damage.record(scm::Parent::Char,h,scm::Parent::Char,attacker);
        vm.damage.setCause(scm::Parent::Char,h,weapon);
    }
    // AccountForPedArmour includes unarmed strikes. Forced deaths
    // already charged armour above. Preserve the multiplayer hit policy.
    const bool absorb=!critical && (mp_playing() ? weapon!=0 : weapon!=scm::Fall && weapon!=scm::Drowning);
    const int task=h!=1 && !mp_playing() ? decisionTask(h,attacker,9) : -1;
    if (task>=0) retaliate=task==1200 || task==1502 || task==1700;
    const bool flee=task<0 || task==726 || task==927 || task==427 || task==603;
    if (h!=1 && attacker!=1) {
        // The local PCMELEE thread always attributes crimes to CJ. Rival
        // hits use the same armour/health path without assigning a crime.
        int cash=lookup(h)->cash;
        host.Host::damageChar(h,damage,absorb);
        if (host.isCharDead(h)) {
            if (cash>0) if (auto* a=event(offsetof(Program,hit)+offsetof(Hit,fatal),"PCLOOT")) {
                a[0].i=h;
                a[3].i=cash;
            }
        } else if (retaliate) attack(h,attacker);
        alertGang(h,attacker);
        return;
    }
    if (h==1) {
        if (auto* a=event(offsetof(Program,counter),"PCCOUNTR")) {
            a[0].i=damage;
            a[1].i=absorb;
            return;
        }
    } else if (auto* a=event(offsetof(Program,hit),"PCMELEE")) {
        a[0].i=h;
        a[1].i=damage;
        a[2].i=retaliate ? 1 : flee ? 0 : -1;
        a[3].i=lookup(h)->cash;
        a[4].i=absorb;
        a[9].i=knock;
        return;
    }
    host.localEvents=true;
    host.damageChar(h,damage,absorb);
    host.localEvents=false;
    if (knock) fall(h,false,combat_rules::floorMs);
    if (h!=1 && (retaliate || flee)) respond(h,retaliate,3000);
}

void pc_ped::drawCash() {
    using namespace pc_car;
    if (!host.scene) return;
    if (host.cornerCount) {
        glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_CULL_FACE);
        glColor3ub(255,188,42);
        glBegin(GL_TRIANGLES);
        for (unsigned i=0;i<host.cornerCount;++i) {
            auto c=host.corners[i];
            for (int j=0;j<8;++j) {
                float a=j*.78539816f,b=(j+1)*.78539816f;
                glVertex3f(c.x,c.z+.12f,-c.y);
                glVertex3f(c.x+.22f*cosf(a),c.z,-c.y+.22f*sinf(a));
                glVertex3f(c.x+.22f*cosf(b),c.z,-c.y+.22f*sinf(b));
            }
        }
        glEnd();
        glPopAttrib();
    }
    if (mp_playing() || mp_visible()) return;
    // Draw the same active triggers used by walkDoors, including a
    // temporary way back from an unpaired interior.
    if (host.playerControlOn() && !host.entriesDisabled) {
        const auto& car=current();
        using Host=decltype(host);
        const unsigned vehicle=!car.occupied ? 0u : modelFor(car.type).bike() ? Host::AllowBike : Host::AllowCar;
        bool drawing=false;
        auto arrow=[&](const auto& e,bool direct) {
            if (e.source!=world::area() || fabsf(e.pos[2]-player::g.z)>8) return;
            float dx=e.pos[0]-player::g.x,dy=e.pos[1]-player::g.y;
            if (dx*dx+dy*dy>35*35) return;
            if (!direct && (!host.openDoor(e,vehicle) ||
                (&host.entryDestination(e)==&e && e.area==e.source))) return;
            if (!drawing) {
                glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT);
                glDisable(GL_TEXTURE_2D);
                glDisable(GL_CULL_FACE);
                glBegin(GL_TRIANGLES);
                drawing=true;
            }
            const float z=e.pos[2]+1.45f+.12f*sinf(host.clockMs*.005f);
            for (int j=0;j<8;j++) {
                float a=j*.78539816f,b=a+.78539816f;
                glColor3ub(255,185+8*j,30);
                glVertex3f(e.pos[0],z-.65f,-e.pos[1]);
                glVertex3f(e.pos[0]+.3f*cosf(a),z,-e.pos[1]+.3f*sinf(a));
                glVertex3f(e.pos[0]+.3f*cosf(b),z,-e.pos[1]+.3f*sinf(b));
            }
        };
        for (unsigned i=0;i<host.entrancesUsed;i++) arrow(host.entrances[i],false);
        if (const auto* exit=host.activeExit()) arrow(*exit,true);
        if (drawing) { glEnd(); glPopAttrib(); }
    }
    pc_checkpoint::Vec pos{player::g.x,player::g.y,player::g.z};
    for (int i=0;i<32;i++) if (host.gates[i].id>=0 && host.gateArea[i]==host.objectArea())
        pc_checkpoint::draw(host.gates[i],host.clockMs,pos,host.scene->yaw);
    // CTheScripts::DrawScriptSpheres uses a pulsing cylinder marker.
    for (int i=0;i<16;i++) if (host.spheres[i].id>=0 && host.sphereArea[i]==host.objectArea()) {
        auto m=host.spheres[i];
        m.radius*=1.f+.1f*sinf(float((host.clockMs-m.created)%2048)*(6.28318531f/2048.f));
        pc_checkpoint::draw(m,host.clockMs,pos,host.scene->yaw);
    }
    for (unsigned i=0;i<host.locationCount;i++)
        pc_checkpoint::draw(host.locations[i],host.clockMs,pos,host.scene->yaw);
    for (int i=scm::Pickups::Stock;i<scm::Pickups::Capacity;i++) {
        const auto& p=host.pickups.points[i];
        if (p.kind!=scm::Pickups::Item || !p.live() || p.area!=host.objectArea()) continue;
        if (p.near(player::g.x,player::g.y,p.z,90))
            pc_pickup::drawWeapon(host.pickups.extra[i-scm::Pickups::Stock].model,
                                  p.x,p.y,p.z,host.clockMs);
    }
}

namespace scm_host {
bool objectIgnoresVehicle(int h,int vehicle) {
    const auto* o=pc_car::host.objects.get(h);
    return o && o->ignoredCar>0 && o->ignoredCar==vehicle+1;
}
bool objectSolid(int h) {
    const auto* o=pc_car::host.objects.get(h);
    return o && o->collision && o->health && !o->removal && !o->detail &&
           o->parent==scm::Parent::None &&
           world::visibleInArea(o->area,world::area()) && !mp_playing() && !mp_connecting();
}
bool objectContact(int h,int body,float speed,int vx,int vy) {
    // Some vehicle pool slots have no entry in the small pair-contact log.
    // Keep their actual impacts, but ignore overlap-only probes.
    if (!objectSolid(h) || (unsigned(body)>=contacts::Bodies && speed<=0)) return false;
    auto* o=pc_car::host.objects.get(h);
    contacts::recent.object(body,h);
    const bool driven=pc_car::current().occupied && (body<0 || body==contacts::car(pc_car::selected));
    o->impact(speed,driven,scm::Rammed);
    if (o->health) {
        if (!o->uprooted || o->locked || o->frozen || speed<1) return false;
        const float transfer=(50.f/4096)*750/(1000+fmaxf(1,o->mass));
        const float x=vx*transfer,y=vy*transfer;
        o->setMotion(false,o->dynamic,x,y,fminf(speed*.18f,4));
        o->setMotion(true,true,-y*36,x*36,0);
    }
    col::invalidateObjects();
    return true;
}
}

namespace pc_scm {
static scm::ObjectPose propPose(int i) {
    const auto& o=pc_car::host.objects.slots[i];
    const auto* clip=pc_car::host.objectClips[i];
    s32 pos[3],q[4],m[9];
    if (!clip || !anim::objectPose(animstore::entry(clip),o.anim.time/1000,pos,q)) return o;
    anim::quatToMat(q,m);
    scm::ObjectPose local{},pose{};
    for (int k=0;k<3;k++) {
        local.pos[k]=pos[k]/4096.f;
        for (int j=0;j<3;j++) local.basis[k][j]=m[3*k+j]/4096.f;
    }
    pose.compose(o,local);
    return pose;
}

void blastObjects(float x,float y,float z,float radius,float force,bool byPlayer) {
    if (!(radius>0 && force>0)) return;
    col::blastProps(x,y,z,radius,force);
    for (auto& o:pc_car::host.objects.slots) {
        if (!o.used || !o.health || !world::visibleInArea(o.area,world::area()) ||
            !o.rules.allows(scm::EntityRules::Explosion,byPlayer)) continue;
        const contacts::Vec offset{o.pos[0]-x,o.pos[1]-y,o.pos[2]-z};
        const float distance=offset.length();
        if (distance>=radius) continue;
        const float falloff=fminf(1.f,2.f*(radius-distance)/radius);
        o.hit(int(falloff*300.f),scm::EntityRules::Explosion,scm::Blast,byPlayer);
        const auto* data=pc_car::host.objectPhysics(o.model);
        const bool uproot=data ? force>data->uproot : o.uprooted;
        if (!o.health || !o.collision || o.frozen || o.locked || o.parent!=scm::Parent::None ||
            o.mass>=99998.f || (data && data->response==9) || (!o.dynamic && !uproot)) continue;
        contacts::Vec direction=offset*(1.f/fmaxf(.01f,distance));
        if (direction.z<.1f) direction.z=.2f;
        // CWorld::TriggerExplosionSectorList. Convert force from original
        // 50 Hz velocity units and reduce it for a prop already moving away.
        float impulse=o.mass/1400.f*falloff*force;
        const float moving=pc_car::propVector(o.velocity).dot(direction)*o.mass/50.f;
        if (moving>4*impulse) impulse=fmaxf(0.f,impulse-moving);
        direction=direction*(impulse*50.f);
        const float invMass=1.f/fmaxf(.01f,o.mass);
        const contacts::Vec linear=direction*invMass;
        float bounds[6]{}; pc_car::host.objectBounds(o,bounds);
        float radiusSquared=0;
        for (int k=0;k<3;++k) {
            const float extent=fmaxf(fabsf(bounds[k]),fabsf(bounds[k+3]))*o.scale;
            radiusSquared+=extent*extent;
        }
        const contacts::Vec turn=contacts::Vec{0,0,.5f*sqrtf(radiusSquared)}.cross(direction)*
            (fminf(1.f,o.turnMass*invMass)*57.2957795f/fmaxf(.01f,o.turnMass));
        o.setMotion(false,true,linear.x,linear.y,linear.z);
        o.setMotion(true,true,turn.x,turn.y,turn.z);
    }
    col::invalidateObjects();
}

bool coupledRail(const pc_car::Car& first,const pc_car::Car& second) {
    if (!pc_car::modelFor(first.type).train() || !pc_car::modelFor(second.type).train()) return false;
    int a=-1,b=-1;
    for (int i=0;i<pc_car::Capacity;++i) {
        if (&pc_car::cars[i]==&first) a=i;
        if (&pc_car::cars[i]==&second) b=i;
    }
    return a>=0 && b>=0 && pc_car::host.trains[a].head && pc_car::host.trains[a].head==pc_car::host.trains[b].head;
}

bool supportPose(int handle,scm::ObjectPose& pose) {
    if (!scm_host::objectSolid(handle)) return false;
    pose=propPose(handle-1);
    return true;
}

int objectSectors(world::SectorView* out,int capacity) {
    static world::Instance instances[scm::ObjectPool::Capacity]{};
    int count=0;
    for (int i=0;i<scm::ObjectPool::Capacity && count<capacity;i++) {
        if (!scm_host::objectSolid(i+1)) continue;
        const auto& o=pc_car::host.objects.slots[i];
        const int model=mp_game::collisionModel(o.model);
        if (model<0 || model>65535) continue;
        const auto pose=propPose(i);
        if (!(fabsf(pose.pos[0])<32768 && fabsf(pose.pos[1])<32768 && fabsf(pose.pos[2])<32768)) continue;
        auto& v=instances[i];
        v.model=model;
        v.ipl=65535;
        for (int k=0;k<3;k++) {
            v.pos[k]=lroundf(pose.pos[k]*4096);
            const auto& r=pose.basis[k];
            v.m[3*k]=lroundf(r[0]*4096);
            v.m[3*k+1]=lroundf(r[2]*4096);
            v.m[3*k+2]=lroundf(-r[1]*4096);
        }
        out[count++]={&v,1,{v.pos[0]/256,v.pos[1]/256,v.pos[2]/256},32768,uint16_t(i+1)};
    }
    return count;
}
}

int pc_pickup::offline(mp_placement* out,int capacity) {
    using namespace pc_car;
    if (!host.scene || mp_playing() || mp_connecting()) return 0;
    int count=0;
    for (int i=0;i<scm::ObjectPool::Capacity && count<capacity;i++) {
        const auto& o=host.objects.slots[i];
        if (!o.used || !o.visible || !o.health || o.detail || o.model<=0 ||
            !world::visibleInArea(o.area,world::area())) continue;
        const auto pose=pc_scm::propPose(i);
        auto& entry=out[count++];
        entry={};
        entry.model=o.model;
        entry.distance=300;
        auto* m=entry.matrix;
        for (int k=0;k<3;k++) {
            const auto& r=pose.basis[k];
            const int j=k==0 ? 0 : k==1 ? 8 : 4;
            const float scale=k==1 ? -o.scale : o.scale;
            m[j]=scale*r[0]; m[j+1]=scale*r[2]; m[j+2]=-scale*r[1];
        }
        m[12]=pose.pos[0]; m[13]=pose.pos[2]; m[14]=-pose.pos[1]; m[15]=1;
    }
    for (int i=scm::Pickups::Stock;i<scm::Pickups::Capacity && count<capacity;i++) {
        auto& p=host.pickups.points[i];
        if (!p.live() || p.area!=host.objectArea()) continue;
        if (p.kind==scm::Pickups::Income) {
            if (host.pickups.extra[i-scm::Pickups::Stock].amount>0)
                place(out[count++],1274,p.x,p.y,p.z+.46f,host.clockMs);
            continue;
        }
        if (p.kind!=scm::Pickups::Cash && p.kind!=scm::Pickups::Item) continue;
        int id=p.kind==scm::Pickups::Cash ? 1212 : host.pickups.extra[i-scm::Pickups::Stock].model;
        if (!weapon(id)) place(out[count++],id,p.x,p.y,p.z+(p.kind==scm::Pickups::Cash ? .46f : 0.f),host.clockMs);
    }
    return count;
}

void pc_jetpack::dropPickup() {
    // CTaskSimpleJetPack::DropJetPack, PICKUP_ONCE_TIMEOUT_SLOW.
    auto& host=pc_car::host;
    const auto& p=player::g;
    float x=p.x,y=p.y,z=p.z;
    for (int i=0;i<4;i++) {
        const float a=p.heading+i*1.5707963f;
        const float from[]={p.x,p.y,p.z+.7f},to[]={p.x+1.6f*sinf(a),p.y-1.6f*cosf(a),p.z+.7f};
        col::Hit hit;
        if (!col::castSegment(from,to,hit) && col::groundAt(to[0],to[1],p.z+.7f,p.z-1,hit) && hit.nz>.55f) {
            x=to[0]; y=to[1]; z=hit.z;
            break;
        }
    }
    host.createPickup(370,5,x,y,z+.55f,0);
}

namespace world {
static int currentArea;
int area() { return currentArea; }
void setArea(int id) {
    if (id==currentArea || unsigned(id)>255) return;
    currentArea=id;
    auto& radar=pc_car::host.radar;
    radar.area=id;
    ++radar.version;
    col::resetScene();
}
}
extern "C" int pc_current_area() { return world::area(); }

namespace pc_scm {
scm::SpriteCommands& scriptSprites() { return pc_car::host.spriteQueue; }
const char* messageText(const char* key) {
    const auto* value=reinterpret_cast<const char*>(TheText.get(key));
    return value && *value && strcmp(value,"MISSING") ? value : nullptr;
}
bool markerPosition(const scm::ScriptRadar::Marker& m,float& x,float& y,float* worldZ) {
    using Radar=scm::ScriptRadar;
    const auto& host=pc_car::host;
    const auto& radar=host.radar;
    x=m.x; y=m.y;
    if (worldZ) *worldZ=m.z;
    if (m.entry<0 || unsigned(m.entry)>=host.entrancesUsed)
        return worldZ ? radar.worldMarker(m,radar.area) : radar.visible(m);
    if (m.target==Radar::Free || (radar.onMission && m.target==Radar::Contact) ||
        !(m.display&(worldZ ? 1 : 2))) return false;
    const auto& door=host.entrances[m.entry];
    if (radar.area==door.source) {
        x=door.pos[0]; y=door.pos[1];
        if (worldZ) *worldZ=door.pos[2];
        return true;
    }
    const auto* back=host.returnDoor(door);
    const auto& destination=back ? *back : host.entryDestination(door);
    return (!worldZ && radar.allLevels) || (radar.area==destination.area &&
        (!radar.area || !host.outsideDoor || host.outsideDoor==m.entry+1));
}
bool jumpActive() { return !mp_playing() && pc_car::jump.index>=0; }
const char* hudNotice() {
    if (mp_playing()) return nullptr;
    if (auto* prompt=pc_car::ryderCounter(false)) return prompt;
    if (pc_car::host.turfMs && rules().gangWars) return pc_car::host.turfText;
    return pc_car::jump.notice ? pc_car::jump.text : nullptr;
}
float bikeSkill() { return pc_car::host.getIntStat(229)*.001f; }
void sampleStunt(bool driver) {
    auto& stats=runtime().stunts;
    const auto& c=pc_car::current();
    bool air=false;
    int id=driver ? pc_car::host.stuntVehicle(air) : -1;
    // PC uses FL FR RL RR, SCM uses FL RL FR RR and metres per 50 Hz tick.
    unsigned mask=(c.contacts&9) | ((c.contacts&2)<<1) | ((c.contacts&4)>>1);
    // Alternate 17,16,17 ms to avoid accumulating drift at 60 Hz.
    static unsigned fraction=0;
    unsigned ms=fraction==1 ? 16 : 17;
    fraction=(fraction+1)%3;
    stats.sample(id,id>=0 && pc_car::modelFor(c.type).bike(),mask,c.pitch,-c.roll,
                 c.speed/50.f,ms,c.x,c.y);
}
bool groundZ(float x,float y,float z,float& floor) {
    col::Hit hit{};
    const bool online=mp_playing() || mp_connecting();
    if (online && !mp::inWorld(x,y,z)) return false;
    const float bottom=online ? mp::WorldBottom : -150.f;
    float top=z+.08f;
    // Keep Q12 local transforms and 16-bit hit fractions accurate at high
    // altitude. Skip empty vertical space using the gathered instance boxes.
    if (online && top-bottom>2048.f) {
        int count=0;
        const auto* near=col::nearInstances(count);
        if (!near) return false;
        const int cx=int(x*128),cy=int(y*128);
        while (top>bottom) {
            float start=bottom;
            for (int i=0;i<count;++i) {
                const auto& n=near[i];
                if (cx<n.lo[0] || cx>n.hi[0] || cy<n.lo[1] || cy>n.hi[1] || n.lo[2]/128.f>top) continue;
                start=fmaxf(start,fminf(top,n.hi[2]/128.f+1.f));
            }
            if (start<=bottom) return false;
            float end=fmaxf(bottom,start-512.f);
            if (col::groundAt(x,y,start,end,hit)) { floor=hit.z; return true; }
            if (end<=bottom) return false;
            top=end+.0625f;
        }
        return false;
    }
    if (top<=bottom || !col::groundAt(x,y,top,bottom,hit)) return false;
    floor=hit.z;
    return true;
}
void onlineLinks(bool entering) {
    if (entering) { pc_car::host.endRemote(); pc_car::host.clearCutscene(); }
    pc_car::host.syncedTrailers=0;
    static char savedShop[9];
    if (entering) memcpy(savedShop,runtime().loadedShopName(),sizeof savedShop);
    runtime().selectShop(entering ? "" : savedShop);
    static scm::DamageHistory savedDamage;
    if (entering) {
        savedDamage=runtime().damage;
        runtime().damage={};
    } else runtime().damage=savedDamage;
    static scm::StuntStats savedStats;
    if (entering) {
        savedStats=runtime().stunts;
        runtime().stunts={};
    } else runtime().stunts=savedStats;
    auto& h=pc_car::host;
    static decltype(h.links) saved;
    static decltype(h.mounts) mounts;
    static decltype(h.gear) gear;
    static decltype(h.linked) mask;
    static uint32_t mounted;
    if (entering) {
        memcpy(gear,h.gear,sizeof gear);
        for (auto& g:h.gear) g={};
        mounted=h.mounted;
        memcpy(mounts,h.mounts,sizeof mounts);
        h.mounted=0;
        for (auto& m:h.mounts) m={};
        mask=h.linked;
        memcpy(saved,h.links,sizeof saved);
        h.linked=0;
        for (auto& l:h.links) l={};
    } else {
        memcpy(h.gear,gear,sizeof gear);
        h.mounted=mounted;
        memcpy(h.mounts,mounts,sizeof mounts);
        h.linked=mask;
        memcpy(h.links,saved,sizeof saved);
    }
}
// Use the same hitch, drawbar, angle limits and query state as 0893/07AB/07AC.
void towVehicles(const int* parents,entity_limits::VehicleMask synced) {
    pc_car::host.syncedTrailers=synced;
    auto& h=pc_car::host;
    for (int i=0;i<pc_car::Capacity;i++) {
        auto& l=h.links[i];
        if (l.trailer && l.parent!=parents[i]) h.unlinkCar(i+1);
    }
    for (int i=0;i<pc_car::Capacity;i++)
        if (parents[i] && !h.towing(i+1,parents[i]))
            h.linkCar(i+1,scm::Parent::Car,parents[i],{},true);
    if (h.linked) h.updateAttachments();
}
void playerLook(float& yaw,float& pitch) {
    yaw=pc_car::host.playerLook.yaw;
    pitch=pc_car::host.playerLook.pitch;
}
void releaseActor(int actor) {
    if (actor>1) for (auto& c:pc_car::cars)
        if (c.order.driver==actor || c.order.target==-actor) c.stopOrder();
    // A recycled pedestrian slot must not inherit the previous victim's key.
    pc_car::host.reports.forget(actor);
    if (actor>0) pc_car::vm.effects.detach(actor);
    pc_car::vm.conversationActorRemoved(actor);
    pc_car::host.releaseMounts(scm::Parent::Char,actor);
}
int mountedCar(int actor) {
    auto& host=pc_car::host;
    auto* m=host.mountFor(actor);
    return m && m->kind==scm::Parent::Car ? m->handle : 0;
}
void limitMountedAim(int actor,float& yaw,float& pitch) {
    auto& host=pc_car::host;
    auto* m=host.mountFor(actor);
    if (!m || m->kind!=scm::Parent::Car) return;
    const auto& g=host.gear[m-host.mounts];
    if (g.actor==actor) pitch=fmaxf(-g.pitch,fminf(g.pitch,pitch));
    host.turnChar(actor,-yaw*pc_car::Deg);
    yaw=remainderf(-host.getCharHeading(actor)/pc_car::Deg,6.2831853f);
}
extern "C" int pc_scene_scan(float* x,float* y) {
    const auto& d=pc_car::host.sceneTarget;
    if (!d.ticks || d.scanned || mp_playing() || mp_connecting()) return 0;
    *x=d.x; *y=d.y;
    return 1;
}
extern "C" void pc_scene_offer(int model,int area,float x,float y,float z) {
    auto& d=pc_car::host.sceneTarget;
    if (model>=300 && !(model>=400 && model<=611) && world::visibleInArea(area,d.area))
        d.consider(model,x,y,z);
}
extern "C" unsigned pc_scene_models(int* ids) {
    auto& d=pc_car::host.sceneTarget;
    if (!d.ticks || mp_playing() || mp_connecting()) return 0;
    d.scanned=true;
    for (unsigned i=0;i<d.count;i++) ids[i]=d.list[i].id;
    return d.count;
}
extern "C" int pc_tag_layer(float x,float y,float z) {
    return !mp_playing() && pc_scm::runtime().tagProgress(x,y,z)==100 ? 1 : 0;
}

extern "C" unsigned pc_script_models(int* ids) {
    static_assert(scm::Vm::ModelCapacity==PC_SCRIPT_MODELS);
    if (mp_playing() || mp_connecting()) return 0;
    unsigned count=pc_car::vm.requestedModels(ids);
    for (unsigned i=0;i<count;++i) ids[i]=pc_car::host.modelId(ids[i]);
    return count;
}
extern "C" int pc_ambient_streaming() {
    return mp_playing() || mp_connecting() || pc_car::vm.rules().streaming;
}
void requestCampaign(bool enabled) { pc_car::wantCampaign=enabled; }
unsigned markerTimeMs() { return pc_car::host.clockMs; }
scm::Vm& runtime() { return pc_car::vm; }
int suspendedStars(bool blink) {
    auto& h=pc_car::host;
    if (!h.paroleMs || mp_playing() || (blink && (h.clockMs/100)%2)) return 0;
    int n=wanted_rules::stars(h.paroleChaos);
    return n>rules().maxWanted ? rules().maxWanted : n;
}
bool entranceEnabled(float x,float y) {
    auto& h=pc_car::host;
    if (h.entriesDisabled) return false;
    int i=h.closestDoor(x,y,.25f);
    return i<0 || h.openDoor(h.entrances[i]);
}
int audioZone(float x,float y,float z) { return pc_car::host.zoneAt(x,y,z); }
const scm::WorldRules& rules() { return runtime().rules(); }
// Use the same host operations as 048F, 0555, 01B2, 017B and 01B9.
void applyGear(const scm::Inventory& gear,bool reset) {
    auto& h=pc_car::host;
    if (reset) h.removeCharWeapon(1,-1);
    auto* inv=pc_weapons::inventory(1);
    for (int slot=0;slot<scm::Inventory::Slots;slot++) {
        int old=inv->at(slot),t=gear.at(slot);
        if (old!=t) {
            if (old) h.removeCharWeapon(1,old);
            if (t) h.giveCharWeapon(1,t,gear.ammo(t));
        } else if (t && inv->ammo(t)!=gear.ammo(t)) h.setCharAmmo(1,t,gear.ammo(t));
    }
    h.setCharWeapon(1,gear.selected);
}
void applyHit(float& hp,float& armour,int damage) {
    // Multiplayer owns damage and death reporting. Preserve the server's
    // fractional values when applying the same armour-first rule as 0851.
    const float absorbed=fminf(armour,damage);
    armour-=absorbed;
    const float old=hp;
    hp=fmaxf(0,hp-(damage-absorbed));
    player::g.health=hp;
    setPlayerArmour(armour);
    if (hp<old) pc_ped::playerHit();
}
void setPlayerArmour(float value) {
    auto& p=player::g;
    p.armour=fmaxf(0,fminf(mp_playing() ? 255.f : p.maxArmour,value));
}
void placePlayer(float x,float y,float z,float degrees,float health) {
    auto& h=pc_car::host;
    h.setCharHeading(1,degrees);
    h.setCharCentre(1,x,y,z);
    player::g.health=fmaxf(0,health);
}
int remoteCar() { return pc_car::host.remoteCar(); }
void remoteWreck(int h) {
    auto& host=pc_car::host;
    if (host.rc.handle!=h) return;
    // Do not erase the source vehicle while its blast is being resolved.
    host.rc.created=false;
    host.endRemote();
}
bool targetPoint(int h,float* xyz) {
    auto* o=pc_car::host.objects.get(h);
    if (!o || !o->targetable || !o->visible || !o->health || o->area!=world::area()) return false;
    if (xyz) memcpy(xyz,o->pos,sizeof o->pos);
    return true;
}
bool cutsceneInput(bool down) {
    auto& host=pc_car::host;
    host.skipEdge=down && !host.skipDown && !mp_playing() && !mp_connecting();
    host.skipDown=down;
    return host.cut.phase==host.cut.Playing;
}
bool cutscenePlaying() { return !mp_playing() && !mp_connecting() && pc_car::host.cut.phase==Cutscene::Playing; }
int cutsceneTrack() {
    if (!cutscenePlaying()) return 0;
    const char* name=pc_car::host.cut.label;
    if (!strcasecmp(name,"prolog1")) return 706;
    if (!strcasecmp(name,"prolog3")) return 708;
    if (!strcasecmp(name,"intro1a")) return 703;
    if (!strcasecmp(name,"intro1b")) return 704;
    if (!strcasecmp(name,"intro2a")) return 705;
    return 0;
}
bool startingStory() { return !mp_playing() && !mp_connecting() && pc_car::host.introWait; }
bool prologuePose(float* origin,int& time,int* fraction) {
    const auto& cut=pc_car::host.cut;
    if (!cutscenePlaying() || !cut.hasCast()) return false;
    memcpy(origin,cut.offset,sizeof cut.offset);
    origin[2]+=1.f; // CCutsceneMgr::SetupCutsceneToStart
    time=int(cut.elapsed*60/1000);
    if (fraction) *fraction=int((cut.elapsed*60%1000)*4096/1000);
    return true;
}
const char* cutsceneCaption() { return pc_car::host.cut.caption(); }
bool controlEnabled() {
    auto& host=pc_car::host;
    return host.playerControlOn();
}
bool cameraView(scm::CameraView& out) {
    auto& vm=runtime();
    if (!pc_car::host.scene) return false;
    if (pc_car::host.cut.view(out)) return true;
    if (!vm.camera().active()) {
        const auto& events=vm.events;
        if (!jumpActive()) return false;
        const auto& jump=events.jumps[pc_car::jump.index];
        const auto& c=pc_car::current();
        out={};
        for (int i=0;i<3;i++) out.eye[i]=jump.xyz[12+i]*.125f;
        out.target[0]=c.x; out.target[1]=c.y; out.target[2]=c.z;
        if (vm.rules().presentation.fixedCollision) pc_car::host.clipCamera(out);
        return true;
    }
    vm.refreshCamera();
    if (!vm.camera().active()) return false;
    out=pc_car::host.gameCamera();
    vm.camera().apply(out);
    const auto& camera=vm.camera();
    if (vm.rules().presentation.fixedCollision && !camera.rig.active() &&
        (camera.positioned || camera.move.enabled || pc_car::host.garageCamera()))
        pc_car::host.clipCamera(out);
    return true;
}
}

namespace pc_radar {
using namespace pc_car;
const scm::ScriptRadar& traces() { return host.radar; }
const scm::HudVisibility& visibility() { return vm.visibility(); }
void forgetChar(int h) { host.detach(scm::ScriptRadar::Char,h); }
bool objective(float x,float y,float z,int sprite) {
    if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return false;
    auto* a=event(sprite ? offsetof(Program,sprite) : offsetof(Program,coord),"PCGOAL");
    if (!a) return false;
    a[0].f=x; a[1].f=y; a[2].f=z; a[3].i=sprite;
    return true;
}
bool clearObjective() { return event(offsetof(Program,removeObjective),"PCNOGOAL")!=nullptr; }
}

namespace pc_police {
using namespace pc_car;

bool wanted() { return !mp_playing() && vm.rules().traffic.emergency && vm.rules().pursuit(host.wantedLevel()) && !host.isPlayerDead(); }
// Mirror the desktop projection, with a margin for the next camera step.
// Reject the whole bounding sphere even when only its edge could appear.
bool offCamera(float x,float y,float z,float radius) {
    if (!host.scene) return false;
    const auto& v=*host.scene;
    float dx=x-v.x,dy=y-v.y,dz=z-v.z;
    float s=sinf(v.yaw),c=cosf(v.yaw);
    float forward=dx*s+dy*c;
    float depth=forward*cosf(v.pitch)-dz*sinf(v.pitch);
    float side=fabsf(dx*c-dy*s);
    float slope=.7f*(v.aspect>0 ? v.aspect : 16.f/9.f)+.25f;
    return depth < -radius || side>depth*slope+radius*sqrtf(1+slope*slope);
}

bool dispatch(const Car& spawn) {
    if (!vm.rules().streaming || !vm.rules().traffic.emergency) return false;
    auto* a=event(offsetof(Program,patrol),"PCPATROL");
    if (!a) return false;
    a[0].i=modelFor(spawn.type).ide.id; a[1].f=spawn.x; a[2].f=spawn.y; a[3].f=spawn.z;
    a[5].f=spawn.heading*Deg; a[6].i=pc_police::Model; a[8].f=cruiseSpeed(player::g.wantedLevel,modelFor(spawn.type).handling.max_vel);
    a[9].i=spawn.mission;
    return true;
}
bool callFoot(float x,float y,float z) {
    if (!vm.rules().streaming || !vm.rules().traffic.emergency) return false;
    auto* a=event(offsetof(Program,foot),"PCFOOT");
    if (!a) return false;
    a[0].i=pc_police::Model; a[1].f=x; a[2].f=y; a[3].f=z;
    return true;
}
void dismount(int actor,int unit) {
    if (auto* a=event(offsetof(Program,exit),"PCEXIT")) {
        a[0].i=actor; a[1].i=unit;
    }
}
bool arrestPlayer() { return event(offsetof(Program,bust),"PCBUST")!=nullptr; }
bool banner() {
    auto& msg=vm.missionHud().big;
    return msg.active() && !strncmp(msg.key,"BUSTED",6);
}
}

int pc_ped::recruitLimit() {
    return pc_scm::runtime().groups().recruitLimit(pc_car::host.totalRespect());
}

namespace pc_audio {
const aesound::Sound* scriptVoice(int slot) {
    auto& host=pc_car::host;
    return unsigned(slot)<7 && host.voicePlaying(slot) ? host.voices[slot] : nullptr;
}
}

#include "platform/pc/checkpoints.inc"
