#include "game/scm_host.h"
#include "game/scm_follow.h"
#include "backend/prop_motion.h"

#include <math.h>
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "audio/aeweaponaudio.h"
#include "audio/audioengine.h"
#include "audio/aestream.h"
#include "audio/aeambience.h"
#include "audio/audiozones.h"
#include "game/animstore.h"
#include "game/zones.h"
#include "game/cj.h"
#include "game/carrec.h"
#include "game/scriptanim.h"
#include "render/scriptsprites.h"
#include "game/collision.h"
#include "game/collision_types.h"
#include "game/cutscene.h"
#include "game/entryexits.h"
#include "game/missions.h"
#include "game/hud/hudfont.h"
#include "game/hud/chud.h"
#include "game/menu/menu.h"
#include "audio/aebankloader.h"
#include "mem/budget.h"
#include "audio/aesoundmanager.h"
#include "game/hud/radar.h"
#include "game/particles.h"
#include "game/peds.h"
#include "game/peddata.h"
#include "game/pedmodel.h"
#include "game/player.h"
#include "game/trig.h"
#include "game/pedmove_core.h"
#include "game/pedroute.h"
#include "game/sfx.h"
#include "game/text/gxt.h"
#include "game/vehicle.h"
#include "game/vehicledata.h"
#include "game/weaponmodel.h"
#include "game/vehiclemodel.h"
#include "game/workshop.h"
#include "game/weather.h"
#include "game/waterlevel.h"
#include "game/world.h"
#include "hud/hud.h"
#include "mem/mem.h"
#include "platform/input.h"
#include "platform/video.h"
#include "platform/timing.h"

namespace scm_host {

static constexpr float RAD_TO_DEG = 180.0f / 3.14159265358979323846f;
static constexpr float DEG_TO_RAD = 3.14159265358979323846f / 180.0f;
static constexpr int MAX_SCRIPT_CARS = scm::Vm::MAX_SCRIPT_CARS;
static constexpr int MAX_SCRIPT_PEDS = scm::DamageHistory::Peds;
static constexpr int MAX_SCRIPT_SPHERES = 8;
static constexpr int MAX_SCRIPT_CARGENS = 64;
using Radar = scm::ScriptRadar;
static constexpr int MAX_STATS = 256;
static constexpr int MAX_INT_STATS = 343; // Race results extend through 301, story flags through 342.

using Stage = peds::PassengerStage;

enum class Trip : uint8_t { None, Board, Drive, Exit, Escort, Flight, Playback };

struct ScriptPed {
	scm::ActorState state;
	scm::Attitudes attitudes;
	bool recruited, groupRide, hidden, restoring, holdPosition, keepTask, customMoney;
	uint16_t money;
	int16_t area;
	bool activeArea() const { return world::visibleInArea(area,world::area()); }
	uint16_t entryPlusOne; // zero means no entrance, including after a pool reset
	uint8_t declinedCar;
	int retryMs;
	scm::Submersion air;
	uint8_t waterTicks;
	scm::EntityRules rules;
	int decision;
	scm::Reaction reaction;
	bool used;
	int8_t worldPed; // real 3D ped index in peds.cpp (-1 if off-world/fallback)
	int pedType, modelId;
	float x, y, z, heading;
	int health;
	int16_t animGroup;
	uint8_t approachMode, blockedScans;
	uint16_t pendingRecovery;
	uint8_t recoveryWait;
	bool recoveryFront;
	int recoveryHold;
	bool hasGoal, frozen;
	scm::CollisionLoad collisionLoad;
	bool held() const { return frozen || collisionLoad.frames; }
	int16_t threat;
	float fleeRadius, lookHeading;
	float escapeRange;
	uint16_t escapeRetry, burstMs, cooldownMs;
	uint32_t escapePhase;
	uint16_t lookPhase, arrestMs;
	Trip trip;
	uint8_t escortCar, mission;
	bool stayOnBike;
	scm::Escort escortSide;
	uint8_t walkMode;
	bool roadLeg, bypass;
	scm::DriveMode driveMode;
	float driveSpeed, bestDistance;
	uint16_t goalCommand;
	scm::AimOrder aim;
	scm::FootFollow follow;
	uint16_t companionMs;
	bool driveBy; // Overlay on a seated driver or passenger, independent of the route.
	int goalTimeout;
	float gx, gy, gz;
	uint8_t car, seat; // reserved through the end of the exit animation
	Stage stage;
	bool instant, takeover, releaseAfterExit, trafficPassenger;
	uint8_t waitingCar;
	int8_t requestedSeat;
	int waitMs;
};

struct ScriptCarGen {
	scm::CarGenerator spec;
	uint32_t readyAt;
	bool used;
	uint8_t remaining; // 101 means unlimited
	int8_t spawnedVeh;
	bool oneShot=false;
};

struct ScriptSphere {
	bool used, checkpoint;
	float x, y, z, radius;
	float dirX=0, dirZ=0;
};

static char s_sceneName[17];
enum class SceneState { Idle, Staged, Missing, Queued };
static float s_stagedOffset[3];
static SceneState s_sceneState;
struct Flight {
	float x, y, z, radius;
	int actor, car;
	float low=0, high=0;
	bool land=false, view=false, chase=false, crash=false;
	scm::PlaneOrder::Mode plane=scm::PlaneOrder::None;
	float ground=0;
	uint16_t attack=0,wait=0;
};
static Flight s_flights[MAX_SCRIPT_CARS];
extern "C" int vehPlaneSlew(int current,int target,int delta);
static float planeSlew(float current,float target,float delta) {
	return vehPlaneSlew(int(current*4096),int(target*4096),int(delta*4096))*(1.f/4096);
}
extern "C" uint64_t vehHeliRange2(int32_t dx,int32_t dy);
extern "C" void vehHeliAdvance(int32_t delta[3],unsigned gain,int32_t climb);
struct PoliceFlight {
	int id=-1;
	unsigned retry=0,depart=0;
	scm::Searchlights::Light beam{};
};
static PoliceFlight s_air;
#ifdef GTASADS_POLICEFLIGHTTEST
int debugPoliceFlight(bool& light) {
	light=s_air.beam.handle!=0;
	return s_air.id;
}
#endif
static int s_cars[MAX_SCRIPT_CARS];
int garageVehicle(int handle) {
	return handle>0 && handle<=MAX_SCRIPT_CARS ? s_cars[handle-1] : -1;
}
static scm::Garages s_garages;
scm::Garages& garages() { return s_garages; }
static carrec::Bank s_recordings;
carrec::Bank& recordings() { return s_recordings; }
static carrec::Track s_tracks[MAX_SCRIPT_CARS];
// A street car may carry followers without becoming owned by the mission.
enum class CarRef : uint8_t { Mission, Ride, Search };
static CarRef s_refs[MAX_SCRIPT_CARS];
static ScriptPed s_peds[MAX_SCRIPT_PEDS];

// CJ has no ScriptPed slot. Keep the same routing and arrival rules as NPCs.
static struct {
	pedroute::Route route;
	float x,y;
	int timeout, target;
	float lastX, lastY;
	int stalledMs;
	uint16_t op;
	uint8_t mode;
} s_playerGoal;

static bool facing(int op) { return op==0x0639 || op==0x06BA; }
static bool coordinateTask(int op) { return op==0x06E2 || op==0x074C || op==0x05CF || op==0x05D3 || op==0x05F5 || op==0x0603 || op==0x0A2E; }

int playerWalk(float& dx,float& dy) {
	auto& g=s_playerGoal;
	if (!g.op || facing(g.op) || (g.op==0x05CF && player::vehicleId()>=0)) return 0;
	const auto& p=player::g;
	if (!g.route.steer(p.x,p.y,p.z,g.x,g.y,false,1,dx,dy)) {
		g.op=0;
		return 0;
	}
	return dx*dx+dy*dy<=1.f ? 4 : g.mode;
}
using Pool = scm::Pickups;
static uint8_t s_nearby[Pool::Capacity];
static int s_nearCount;
static char s_prompt[48];
static uint32_t s_promptUntil;
static ScriptSphere s_spheres[MAX_SCRIPT_SPHERES];
// LOCATE draw flags last one script tick and never consume checkpoint handles.
static ScriptSphere s_locations[4];
static unsigned s_locationCount;
static ScriptCarGen s_carGens[MAX_SCRIPT_CARGENS];
static int32_t s_intStats[MAX_INT_STATS];
static float s_floatStats[MAX_STATS];
static char s_text[96], s_printKey[17];
static uint32_t s_textUntil;
static uint32_t s_generatorCheck;
static uint32_t s_lastVbl;


static animstore::Clip* s_objectClips[scm::ObjectPool::Capacity];

void objectPose(int slot, const scm::Object& o, scm::ObjectPose& out) {
	const auto* clip = s_objectClips[slot];
	s32 pos[3], q[4], m[9];
	if (!clip || !anim::objectPose(animstore::entry(clip), o.anim.time / 1000, pos, q)) {
		out = o;
		return;
	}
	anim::quatToMat(q, m);
	scm::ObjectPose local{};
	for (int i = 0; i < 3; ++i) {
		local.pos[i] = pos[i] / 4096.f;
		for (int j = 0; j < 3; ++j) local.basis[i][j] = m[i*3+j] / 4096.f;
	}
	out.compose(o, local);
}

// Player-operated CVehicle equipment. Borrow pool handles only while in use.
struct Equipment {
	int owner=0,cargo=0,fork=0;
	bool borrowed=false;
};
static Equipment s_gear;

class DsHost final : public scm::Host {
public:
	scm::SpriteCommands* sprites() override { return &scriptsprites::commands; }
	void* allocBytes(size_t bytes) override {
		if (!bytes) return nullptr;
		void* p = mem::alloc(bytes, mem::TAG_WORLD);
		if (!p && world::releaseRam((uint32_t)bytes, true)) p = mem::alloc(bytes, mem::TAG_WORLD);
		return p;
	}
	void freeBytes(void* p) override { mem::free(p); }
	void log(const char* msg) override { hud::log("scm: %s", msg); }
	void onUnknownOpcode(uint16_t op, uint32_t ip, const char* tn) override {
		hud::log("scm: unknown op 0x%04X @ %lu (%s)", op, (unsigned long)ip, tn ? tn : "?");
	}

	// Player
	void removePlayer() override {
		if (player::vehicleId()>=0) player::leaveVehicleNow();
		objects.detachChildren(scm::Parent::Char,1);
		cj::scriptTrack().stop();
	}
	void setPlayerPos(float x, float y, float z) override {
		player::teleport(x, y, z, player::g.heading);
		if (scm_host::rules().skipPlayerCollisionLoad) player::loadCollision(false);
	}
	void getPlayerPos(float& x, float& y, float& z) override { x = player::g.x; y = player::g.y; z = player::g.z; }
	void setPlayerHeading(float deg) override { player::g.heading = deg * DEG_TO_RAD; }
	float getPlayerHeading() override { return player::g.heading * RAD_TO_DEG; }
	void resetUponResurrection() override { player::resetUponResurrection(); }
	void increasePlayerLimit(bool armour,int amount) override {
		auto& g=player::g;
		float& limit=armour ? g.maxArmour : g.maxHealth;
		limit=fmaxf(armour ? 0.f : 1.f,limit+amount);
		(armour ? g.armour : g.health)=limit;
	}
	int playerMaxArmour() override {
		return player::g.maxArmour>=float(INT32_MAX) ? INT32_MAX : int(player::g.maxArmour);
	}
	int buildingIndex(int model) override { return world::scriptModel(model); }
	bool playerTarget(scm::Parent kind,int h) override {
		const auto& lock=player::aimLock();
		if (kind==scm::Parent::None) return lock.active();
		if (kind==scm::Parent::Object) return lock.object==h && objects.get(h);
		return kind==scm::Parent::Char && lock.ped>=0 && h>=100 && doesCharExist(h) &&
		       s_peds[h-100].worldPed==lock.ped;
	}
	float waterHeight(float x,float y,bool /*waves*/) override {
		// The packed water mesh supplies the base surface only.
		float z=0;
		return fabsf(x)<=32768.f && fabsf(y)<=32768.f && water::levelAt(x,y,z) ? z : 0.f;
	}
	void setPlayerHealth(int hp) override { player::g.health = (float)hp; }
	int getPlayerHealth() override { return (int)player::g.health; }
	bool isPlayerDead() override { return player::g.health <= 0.0f; }
	bool canStartMission() override {
		return !cutscene::active() && s_sceneState != SceneState::Queued && player::canStartMission();
	}
	bool playerHorn() override {
		const auto* v = player::driving() ? veh::get(player::vehicleId()) : nullptr;
		return v && v->horn;
	}
	int rcHandle = 0;
	bool pendingRemote = false, createdRemote = false;

	int remoteCar() override {
		if (rcHandle && pendingRemote) return rcHandle;
		return playerRemote() ? getPlayerCarHandle() : 0;
	}
	void forgetRemote(int h) {
		if (!h || h!=rcHandle) return;
		const bool driving=!pendingRemote && playerRemote() && player::vehicleId()==s_cars[h-1];
		rcHandle=0;
		pendingRemote=createdRemote=false;
		if (driving) player::leaveVehicleNow();
	}
	void endRemote() override {
		const int h=rcHandle;
		const bool remove=createdRemote;
		if (h) forgetRemote(h);
		else if (playerRemote()) player::leaveVehicleNow();
		if (remove && doesCarExist(h)) deleteCar(h);
	}
	void takeRemote(int h, bool created) override {
		if (isCarDead(h) || rcHandle==h) return;
		endRemote();
		rcHandle=h;
		pendingRemote=true;
		createdRemote=created;
	}
	void updateRemote() {
		if (!rcHandle) return;
		if (isCarDead(rcHandle)) { endRemote(); return; }
		const int id=s_cars[rcHandle-1];
		if (!pendingRemote) {
			if (!playerRemote() || player::vehicleId()!=id) endRemote();
			return;
		}
		const auto* model=vehmdl::get(veh::get(id)->model);
		if (!model || model->state==vehmdl::STATE_FAILED) { endRemote(); return; }
		if (model->state!=vehmdl::STATE_READY) return;
		detachChar(1);
		if (player::takeRemote(id)) pendingRemote=false;
		else endRemote();
	}
	void fireDamage(int owner) override {
		if (owner<0) {
			if (!isCarDead(-owner) && rules().allowsCar(veh::get(s_cars[-owner-1])->rules,scm::EntityRules::Fire))
				explodeCar(-owner);
			return;
		}
		if (owner<100 || !doesCharExist(owner) || !s_peds[owner-100].rules.allows(scm::EntityRules::Fire)) return;
		const int hp=getCharHealth(owner);
		if (hp<=5) taskDie(owner,false);
		else setCharHealth(owner,hp-5);
		vm().damage.record(scm::Parent::Char,owner,scm::Parent::None,0);
		vm().damage.setCause(scm::Parent::Char,owner,player::WEAPON_FLAMETHROWER);
	}
	int extraFires(const scm::FireRegion& r, scm::WorldEffects& effects) override {
		int count=weaponmodel::countFires(r);
		for (int id=0; id<veh::MAX; ++id) {
			const auto* v=veh::get(id);
			if (!v || !v->inArea(world::area()) || !veh::onFire(id) ||
			    !r.contains(v->pos[0],v->pos[1],v->pos[2])) continue;
			bool attached=false;
			for (int i=0; i<MAX_SCRIPT_CARS; ++i)
				if (s_cars[i]==id && effects.attached(-i-1)) { attached=true; break; }
			if (!attached) ++count;
		}
		return count;
	}
	bool playerRemote() override { return player::hiddenInVehicle(); }
	bool playerClimbing() override { return player::isClimbing(); }
	bool charEnteringCar(int actor) override {
		if (actor == 1) return player::enteringCar();
		if (!doesCharExist(actor)) return false;
		const auto& p = s_peds[actor - 100];
		return p.car && p.stage >= Stage::Walk && p.stage <= Stage::CloseIn;
	}
	bool updateDrowning(ScriptPed& p, int actor, unsigned dv) {
		p.waterTicks += dv;
		if (p.waterTicks < 15) return false;
		p.waterTicks -= 15;
		bool submerged = false;
		if (!p.area && p.health > 0 && p.rules.canDrown() && !p.collisionLoad.frames) {
			if (p.car && (p.stage == Stage::Seated || p.stage == Stage::GetOut)) {
				if (const auto* v = veh::get(s_cars[p.car - 1])) submerged = veh::cabinSubmerged(*v);
			} else {
				float x, y, z, level;
				submerged = getCharPos(actor, x, y, z) && water::levelAt(x, y, level) && z + 1.6f < level;
			}
		}
		const int loss = p.air.sample(submerged);
		if (!loss) return false;
		const int hp = getCharHealth(actor);
		if (hp <= 0) return false;
		if (hp <= loss) taskDie(actor, false);
		else setCharHealth(actor, hp - loss);
		vm().damage.record(scm::Parent::Char, actor, scm::Parent::None, 0);
		vm().damage.setCause(scm::Parent::Char, actor, scm::Drowning);
		return hp <= loss;
	}
	bool waterDepth(int actor,float& depth) {
		float x,y,z,level;
		if (world::area() || !doesCharExist(actor) || charArea(actor) ||
		    !getCharPos(actor,x,y,z) || !water::levelAt(x,y,level)) return false;
		depth=level-z;
		return true;
	}
	bool charSwimming(int actor) override {
		if (actor==1) return player::isSwimming();
		float depth;
		return waterDepth(actor,depth) && depth>1.f && !charInAnyCar(actor) &&
		       !isCharDead(actor) && !mountFor(actor) && !s_peds[actor-100].held();
	}
	bool charInWater(int actor) override {
		if (world::area() || !doesCharExist(actor)) return false;
		if (charInAnyCar(actor)) {
			const auto* v=veh::get(actor==1 ? player::vehicleId() : s_cars[passengerCar(actor)-1]);
			return v && veh::cabinSubmerged(*v);
		}
		float depth;
		return waterDepth(actor,depth) && depth>.05f;
	}
	bool skipPressed() override { return cutscene::skipPressed(input::get().frameDown); }
	bool tripPressed() override {
		const auto& in=input::get();
		return (in.held & input::WALK) && (in.frameDown & input::RIGHT);
	}
	bool tripEligible(const scm::TripSkip& trip) override {
		if (world::area() || cutscene::active() || entryexits::busy() || playerRemote() ||
		    player::isBusted() || vm().activePanel()) return false;
		if (!player::driving()) return trip.afterMission && player::isSwimming();
		const auto* v=veh::get(player::vehicleId());
		return v && !v->held() && !v->playback && v->status!=veh::STATUS_WRECKED &&
		       (v->cls==veh::CLS_AUTOMOBILE || v->cls==veh::CLS_BIKE) &&
		       (!trip.car || isPlayerInCar(trip.car));
	}
	bool prepareTrip(const scm::TripSkip& s) override {
		if (!s.timer) col::resetScene();
		const bool restoring=s.phase==scm::TripSkip::Restoring;
		const bool models=world::preloadAreaStep(s.x,s.y,s.z,false,!restoring);
		const bool collision=col::preloadAreaStep(s.x,s.y,s.z);
		if (!models || (!collision && col::available() && col::pendingAt(s.x,s.y))) return false;
		if (restoring) return true;
		col::Hit hit{};
		if (!col::groundAt(s.x,s.y,s.z+3.f,s.z-20.f,hit)) return false;
		world::setExitFloor(hit.model);
		return true;
	}
	void finishTrip(const scm::TripSkip& s) override {
		const float yaw=s.heading*DEG_TO_RAD;
		const float ground=getGroundZ(s.x,s.y,s.z);
		if (player::driving()) {
			veh::placeOnRoad(player::vehicleId(),s.x,s.y,ground,-sinf(yaw),cosf(yaw));
			player::syncTripSeat();
		} else {
			player::teleport(s.x,s.y,ground,yaw);
			player::placeOnGround();
			player::positionEntryCamera(yaw);
		}
		world::requestScene(s.x,s.y,s.heading);
	}
	bool cutsceneSkipped() override { return cutscene::wasSkipped(); }
	void addMoney(int delta) override { player::g.money += delta; }
	int getMoney() override { return player::g.money; }
	int wantedLevel() override { return player::g.wantedLevel; }
	bool arrested(int actor) override {
		if (actor==1) return player::isBusted();
		const auto* c=actorCombat(actor);
		return c && c->detained && !isCharDead(actor);
	}
	bool detain(int actor) {
		auto* c=actorCombat(actor);
		if (!c || c->detained || isCharDead(actor) || charInAnyCar(actor)) return false;
		taskClear(actor);
		taskStand(actor,-1);
		c->wanted=false;
		c->detained=true;
		return true;
	}
	bool policeVehicleInBox(const float* lo, const float* hi) override {
		if (world::area()) return false;
		for (int i = 0; i < veh::MAX; ++i) {
			const auto* v = veh::get(i);
			if (!v || v->status == veh::STATUS_WRECKED || !scm::TrafficRules::policeModel(v->modelId)) continue;
			const float* p = v->pos;
			if (p[0] >= lo[0] && p[0] <= hi[0] && p[1] >= lo[1] && p[1] <= hi[1] &&
			    p[2] >= lo[2] && p[2] <= hi[2]) return true;
		}
		return false;
	}
	void suspendWanted() override { player::suspendWanted(); }
	void setWanted(int level, bool noDrop) override {
		if (!noDrop || level > player::g.wantedLevel) player::setWantedLevel(level);
	}
	void giveWeapon(int weaponId, int ammo) override { player::giveWeapon(weaponId, ammo); }
	bool isPlayerInAnyCar() override { return player::driving(); }
	bool isPlayerInCar(int carHandle) override {
		if (carHandle < 1 || carHandle > MAX_SCRIPT_CARS) return false;
		const int id = s_cars[carHandle - 1];
		return id >= 0 && player::driving() && player::vehicleId() == id;
	}
	static scm::VehicleInfo describe(int slot) {
		const auto* v=veh::get(slot);
		scm::VehicleInfo info;
		if (!v || v->status == veh::STATUS_FREE) return info;
		switch (v->cls) {
		case veh::CLS_BIKE: info.kind = scm::VehicleInfo::Bike; break;
		case veh::CLS_BOAT: info.kind = scm::VehicleInfo::Boat; break;
		case veh::CLS_HELI: info.kind = scm::VehicleInfo::Heli; break;
		case veh::CLS_PLANE: info.kind = scm::VehicleInfo::Plane; break;
		case veh::CLS_TRAIN: info.kind = scm::VehicleInfo::Train; break;
		}
		info.model = v->modelId;
		info.carClass=vehdata::carClass(v->vehIndex);
		if (const auto* m=vehmdl::get(v->model)) {
			info.modelFlags=m->info.modelFlags;
			info.handlingFlags=m->info.handlingFlags;
		}
		info.primary = v->colPrim;
		info.secondary = v->colSec;
		info.forwardX = v->fwd[0];
		info.forwardY = v->fwd[1];
		info.upZ = v->up[2];
		info.burning = veh::onFire(slot);
		return info;
	}
	scm::VehicleInfo carInfo(int car) override {
		return describe(doesCarExist(car) ? s_cars[car - 1] : -1);
	}
	int modelValue(int model) override {
		const int index=vehdata::findModel(model);
		if (index<0) return 0;
		for (int i=0;i<vehmdl::MAX_MODELS;++i) {
			const auto* m=vehmdl::get(i);
			if (m && m->vehIndex==index && m->info.modelId==model) return m->info.value;
		}
		vehdata::Info data;
		return vehdata::read(index,data) ? data.value : 0;
	}
	void claimCar(int h) override {
		if (!doesCarExist(h)) return;
		s_refs[h-1]=CarRef::Mission;
		veh::get(s_cars[h-1])->scriptOwned=true;
	}
	int randomCar(const scm::CarSearch& query,uint32_t random,bool claim) override {
		int ids[veh::MAX],count=0;
		for (int id=0;id<veh::MAX;++id) {
			const auto* v=veh::get(id);
			if (!v || v->status!=veh::STATUS_PHYSICS || v->hidden || v->scriptOwned ||
			    v->playerOwned || id==player::vehicleId() || !v->inArea(world::area()) ||
			    !vehmdl::ready(v->model) || !query.matches(v->modelId,v->pos)) continue;
			ids[count++]=id;
		}
		if (!count) return -1;
		return referenceCar(ids[random%count],claim);
	}
	int referenceCar(int id,bool claim) {
		if (!veh::get(id)) return -1;
		// Reuse the same handle until removal. A search never pins a pool slot.
		int slot=-1;
		for (int i=MAX_SCRIPT_CARS-1;i>=0;--i) {
			if (s_cars[i]==id) { slot=i; break; }
			if (slot<0 && s_cars[i]<0) slot=i;
		}
		if (slot<0) return -1;
		if (s_cars[slot]!=id) {
			s_cars[slot]=id;
			s_refs[slot]=CarRef::Search;
		}
		if (claim) claimCar(slot+1);
		return slot+1;
	}
	scm::VehicleInfo occupiedVehicle(int actor) override {
		// Ambient vehicles do not necessarily have a script handle.
		if (actor == 1) return describe(player::driving() ? player::vehicleId() : -1);
		return carInfo(passengerCar(actor));
	}
	void debugStep(const char* name,uint32_t ip,uint16_t op) override {
		hud::log("SCM %.8s %08lx %04x",name,(unsigned long)ip,(unsigned)op);
	}
	void mouseDelta(float& x,float& y) override {
		if (hud::screen()!=hud::Screen::GAME) return;
		const auto& in=input::get();
		x=in.touchDx;
		y=in.touchDy;
	}
	bool mouseInverted() override { return FrontEndMenuManager.m_bInvertMouseY; }

	bool rumblePak=false;
	uint32_t rumbleUntil=0;
	uint8_t rumbleStrength=0, rumblePhase=0;
	void shakePad(int ms,int intensity) override {
		if (!rumbleStrength) rumblePhase=254;
		rumbleStrength=ms && rumblePak ? intensity : 0;
		rumbleUntil=timing::vblanks()+(ms*60+999)/1000;
	}
	void pulsePad(uint32_t now) {
		if (!rumbleStrength) return;
		if (int32_t(now-rumbleUntil)>=0) { rumbleStrength=0; return; }
		// The original Slot-2 Pak fires on a rising edge. Never leave it on.
		const uint8_t maxStrength=rumbleGetMaxRawStrength();
		if (maxStrength==1) {
			const int phase=rumblePhase+rumbleStrength;
			rumblePhase=phase>=255 ? phase-255 : phase;
			if (phase<255) return;
		}
		rumbleTick((rumbleStrength*maxStrength+254)/255);
	}
	bool panelTap(int& x,int& y) override {
		const auto& in=input::get();
		if (!in.tapped || hud::screen()!=hud::Screen::GAME) return false;
		x=in.touchX; y=in.touchY;
		return true;
	}
	void readSticks(int pad, int32_t& x, int32_t& y, int32_t& rx, int32_t& ry) override {
		if (pad != 0) return;
		const auto& in = input::get();
		x = 128 * (int(bool(in.held & input::RIGHT)) - int(bool(in.held & input::LEFT)));
		y = 128 * (int(bool(in.held & input::DOWN)) - int(bool(in.held & input::UP)));
		if (in.touching) {
			rx = in.touchX - 128;
			ry = (in.touchY - 96) * 4 / 3;
		}
	}
	int getPlayerCarHandle() override {
		if (!player::driving()) return 0;
		const int vid = player::vehicleId();
		for (int i = 0; i < MAX_SCRIPT_CARS; i++)
			if (s_cars[i] == vid) return i + 1;
		return 0;
	}
	void warpPlayerIntoCar(int carHandle) override {
		if (carHandle < 1 || carHandle > MAX_SCRIPT_CARS) return;
		if (s_cars[carHandle - 1] >= 0) {
			detachChar(1);
			player::enterVehicleNow(s_cars[carHandle - 1]);
		}
	}
	bool widescreenOption() override { return FrontEndMenuManager.m_bWidescreenOn; }
	bool usingJoypad() override { return FrontEndMenuManager.m_ControlMethod == eController::JOYPAD; }
	int padState(int pad, int button) override {
		if (pad != 0) return 0;
		const auto held = input::get().held;
		if (button == 0) return 128 * (int(!!(held & input::RIGHT)) - int(!!(held & input::LEFT)));
		if (button == 1) return 128 * (int(!!(held & input::DOWN)) - int(!!(held & input::UP)));
		return Host::padState(pad,button);
	}
	bool isButtonPressed(int pad, int buttonId) override {
		if (pad != 0) return false;
		const uint32_t held = input::get().held;
		switch (buttonId) {
		case 4: return (held & input::WALK) != 0;
		case 6: return (held & input::AIM) != 0;
		case 8: return (held & input::UP) != 0;
		case 9: return (held & input::DOWN) != 0;
		case 10: return (held & input::LEFT) != 0;
		case 11: return (held & input::RIGHT) != 0;
		case 12: return (held & input::PAUSE) != 0;
		case 13: return (held & input::SCREEN) != 0;
		case 14: return (held & input::JUMP) != 0;
		case 15: return (held & input::INTERACT) != 0;
		case 16: return (held & input::PRIMARY) != 0;
		case 17: return (held & input::SECONDARY) != 0;
		default: return false;
		}
	}

	scriptanim::Track* track(int handle) {
		if (handle == 1) return &cj::scriptTrack();
		if (handle < 100 || !doesCharExist(handle)) return nullptr;
		const auto& p = s_peds[handle - 100];
		return p.worldPed >= 0 ? peds::scriptTrack(p.worldPed) : nullptr;
	}
	void threatScanner(int actor, bool foot, bool car, bool scripted) override {
		if (actor < 100 || !doesCharExist(actor)) return;
		auto& p = s_peds[actor-100];
		p.blockedScans = (!foot ? 1 : 0) | (!car ? 2 : 0) | (!scripted ? 4 : 0);
		if (p.worldPed >= 0) peds::setScannerMask(p.worldPed, p.blockedScans);
	}
	void stopFacialTalk(int actor) override {
		if (actor == 1) cj::scriptTrack().stopFace();
		else if (actor >= 100 && doesCharExist(actor)) {
			const int idx = s_peds[actor - 100].worldPed;
			if (idx >= 0) peds::stopScriptFace(idx);
		}
	}
	static void ensureActor(ScriptPed& p) {
		if (p.worldPed < 0 && !p.hidden && p.activeArea() && !p.car && p.health > 0) {
			p.worldPed = peds::spawnReadyScriptPed(p.modelId, p.x, p.y, p.z);
			if (p.worldPed >= 0) {
				peds::setScriptPedHeading(p.worldPed, p.heading * DEG_TO_RAD);
				restoreActor(p);
			}
		}
	}
	bool animationBlocked(int handle) override {
		auto* t=track(handle);
		return t && !t->interruptible();
	}
	bool deferAnimation(int handle, const scm::Animation& request) override {
		if (animationBlocked(handle)) return true;
		if (animstore::scriptBlockPending(request.block)) return true;
		if (handle>=100 && doesCharExist(handle)) {
			auto& ped=s_peds[handle-100];
			ensureActor(ped);
			return ped.worldPed<0;
		}
		return false;
	}
	void playAnimation(int handle, const scm::Animation& request) override {
		if (handle == 1) cj::playScriptAnimation(request);
		else if (handle >= 100 && doesCharExist(handle)) {
			auto& p = s_peds[handle - 100];
			ensureActor(p);
			if (p.worldPed >= 0 && peds::playScriptAnimation(p.worldPed, request) && request.task != 0x0967 && request.task != 0x0A1A) {
				p.hasGoal = false;
				if (!p.car) peds::clearScriptPedTasks(p.worldPed);
			}
		}
	}
	float animationCommand(int handle, int op, const char* name, float value) override {
		if (op == 0x062E && value == 0x04EB) {
			const bool active = handle == 1 ? player::isCrouching() :
				handle >= 100 && doesCharExist(handle) && s_peds[handle - 100].state.duckRequested;
			return active && !isCharDead(handle) ? 1 : 7;
		}
		auto* t = track(handle);
		if (!t) return op == 0x062E ? 7 : 0;
		const float result = t->command(op, name, value);
		if (op == 0x0613 && result < 0) {
			if (!name || !*name || t->fullWeight()) return 0;
			const float phase = handle == 1 ? cj::clipPhase(name) :
				peds::clipPhase(s_peds[handle - 100].worldPed, name);
			return phase < 0 ? 0 : phase;
		}
		if (op != 0x0611 || result || !name || !*name || t->fullWeight()) return result;
		// A locomotion clip remains visible under partial and secondary overlays.
		return handle == 1 ? cj::clipTime(name) >= 0 :
		       peds::playingClip(s_peds[handle - 100].worldPed, name);
	}
	void requestAnimation(const char* name) override { animstore::requestScriptBlock(name); }
	bool animationLoaded(const char* name) override { return animstore::scriptBlock(name) != animstore::NO_BLOCK; }
	void removeAnimation(const char* name) override { animstore::removeScriptBlock(name); }
	int charEvent(int handle) override {
		if (handle < 100 || handle >= 100 + MAX_SCRIPT_PEDS) return -1;
		const auto& p = s_peds[handle - 100];
		return p.used && p.worldPed >= 0 ? peds::scriptEvent(p.worldPed) : -1;
	}
	void setCharReaction(int handle, int decision, scm::Reaction reaction) override {
		if (handle < 100 || handle >= 100 + MAX_SCRIPT_PEDS) return;
		auto& p = s_peds[handle - 100];
		if (!p.used) return;
		p.decision = decision;
		p.reaction = reaction;
		if (p.worldPed >= 0) peds::setScriptReaction(p.worldPed, p.decision, reaction);
	}

	// Script Characters (player = 1, script NPCs = 100..115 -> real 3D peds in peds.cpp!)
	bool allowMapBrains() override {
		return !missions::active() && !missions::busy() && !entryexits::busy() && !player::waitingCollision();
	}
	static void placementPose(const world::Instance& in,scm::ObjectPose& pose) {
		for (int k=0; k<3; ++k) {
			pose.pos[k]=in.pos[k]/4096.f;
			pose.basis[k][0]=in.m[k*3]/4096.f;
			pose.basis[k][1]=-in.m[k*3+2]/4096.f;
			pose.basis[k][2]=in.m[k*3+1]/4096.f;
		}
		pose.updateHeading();
	}
	int streetFurniture(int model,int task,float x,float y,float z,float radius,scm::ObjectPose& pose) override {
		world::Instance in;
		const int id=world::streetFurniture(model,task,x,y,z,radius,in);
		if (id) placementPose(in,pose);
		// The backrest is on local +X for stonebench1 and parkbench1,
		// on +Y for CJ_blocker_bench. Normalize it to the approach axis.
		if (id==1256 || id==1280) {
			for (int i=0;i<3;++i) {
				const float right=pose.basis[0][i];
				pose.basis[0][i]=-pose.basis[1][i];
				pose.basis[1][i]=right;
			}
			pose.updateHeading();
		}
		return id;
	}
	int nearbyMapShop(scm::ObjectPose& pose) override {
		world::Instance in;
		const auto& p=player::g;
		const int model=world::nearbyMapShop(p.x,p.y,p.z,in,vm().events);
		if (model) placementPose(in,pose);
		return model;
	}
	bool nearbyGates(scm::ObjectPose (&poses)[2]) override {
		world::Instance in[2];
		const auto& p=player::g;
		if (!world::nearbyGates(p.x,p.y,p.z,in)) return false;
		for (int i=0;i<2;++i) placementPose(in[i],poses[i]);
		return true;
	}
	bool ambientEvents() override { return !cutscene::active() && s_sceneState == SceneState::Idle; }
	bool charMale(int h) override {
		if (h==1) return true;
		if (h<100 || !doesCharExist(h)) return false;
		const int index=peddata::findModel(s_peds[h-100].modelId);
		const auto* m=index>=0 ? peddata::model(index) : nullptr;
		return m ? m->pedType!=peddata::PT_CIVFEMALE && m->pedType!=peddata::PT_PROSTITUTE : Host::charMale(h);
	}
	void setCharMoney(int h,int amount) override {
		if (h==1) { player::g.money=amount; return; }
		if (h<100 || !doesCharExist(h)) return;
		auto& p=s_peds[h-100];
		p.customMoney=true;
		p.money=(uint16_t)(amount>65535 ? 65535 : amount);
		if (p.worldPed>=0) peds::setScriptMoney(p.worldPed,p.money);
	}
	void moveScripted(int h,float x,float y,float z) override {
		if (h!=1) { setCharPos(h,x,y,z); return; }
		player::g.x=x; player::g.y=y; player::g.z=z;
		if (vm().scriptedSwim(1)>=0) player::scriptSwim(z);
	}
	void climbPlayer() override { player::scriptClimb(); }
	bool climbTarget(int h,float& tx,float& ty,float& tz) override {
		float x,y,z;
		return h>=100 && doesCharExist(h) && !s_peds[h-100].held() && world::visibleInArea(charArea(h),world::area()) &&
		       getCharPos(h,x,y,z) && player::climbTarget(x,y,z,getCharHeading(h)*DEG_TO_RAD,tx,ty,tz);
	}
	bool swimSurface(float x,float y,float& level) override {
		return !world::area() && fabsf(x)<=32768.f && fabsf(y)<=32768.f && water::levelAt(x,y,level);
	}
	int actorType(int actor) override {
		return actor == 1 ? 0 : doesCharExist(actor) ? s_peds[actor-100].pedType : -1;
	}
	int randomPed(float x,float y,float z,uint32_t roll) override {
		int candidates[pedmodel::MAX], count = 0;
		for (int i = 0; i < pedmodel::MAX; ++i) {
			if (!pedmodel::ready(i)) continue;
			const auto* m = peddata::model(pedmodel::get(i)->pedIndex);
			if (!m || (m->pedType != peddata::PT_CIVMALE && m->pedType != peddata::PT_CIVFEMALE)) continue;
			candidates[count++] = i;
		}
		if (!count) return 0;
		const auto* m = peddata::model(pedmodel::get(candidates[roll%count])->pedIndex);
		if (z < -100) z = getGroundZ(x,y,player::g.z);
		const int h = createChar(m->pedType,m->modelId,x,y,z);
		if (h && s_peds[h-100].worldPed < 0) { deleteChar(h); return 0; }
		return h;
	}
	void scriptExplosion(float x,float y,float z,bool sound) override {
		weaponmodel::spawnExplosion(x,y,z,8.5f,140.f,sound,false);
	}
	int firstPed(const scm::FireRegion& bounds,bool buyers) override {
		if (world::area()) return 0;
		for (int i=0;i<peds::MAX;++i) {
			peds::Info info{};
			if (!peds::canRunBrain(i) || !peds::info(i,info) || !bounds.contains(info.x,info.y,info.z)) continue;
			if (buyers) {
				const int index=peddata::findModel(info.modelId);
				const auto* model=index<0 ? nullptr : peddata::model(index);
				if (!model || !(model->flags&1)) continue; // peds.ide BuysDrugs
			}
			return adoptPed(i);
		}
		return 0;
	}
	int nearestIdlePed(float x,float y,float z,float radius) override {
		if (world::area()) return 0;
		float best=radius*radius;
		int nearest=-1;
		for (int i=0;i<peds::MAX;++i) {
			peds::Info info{};
			// A running streamed brain has already adopted its owner.
			if (!peds::canRunBrain(i) || !peds::info(i,info)) continue;
			const float dx=info.x-x,dy=info.y-y,dz=info.z-z;
			const float d=dx*dx+dy*dy+dz*dz;
			if (d<=best) { best=d; nearest=i; }
		}
		return nearest<0 ? 0 : adoptPed(nearest);
	}
	bool gangMission() override { return missions::active(); }
	void gangNotice(const char* text) override {
		s_printKey[0]=0;
		snprintf(s_text,sizeof s_text,"%s",text);
		s_textUntil=timing::vblanks()+150;
		++radar::script().version;
	}
	bool gangOpposition(int gang,float x,float y) override {
		return peds::gangOpposition(gang,x,y);
	}
	int findPed(const char* zone,float x,float y,float z,float radius,unsigned mask,uint32_t roll) override {
		if (world::area()) return 0;
		int matches[peds::MAX], count = 0;
		for (int i = 0; i < peds::MAX; ++i) {
			peds::Info info{};
			if (!peds::canRunBrain(i) || !peds::info(i,info)) continue;
			const int t = info.pedType;
			const unsigned kind = t == peddata::PT_CIVMALE || t == peddata::PT_CIVFEMALE ? 1 :
			                      peddata::isGang(t) ? 2 : t == peddata::PT_CRIMINAL ||
			                      (zone && t == peddata::PT_PROSTITUTE) ? 4 : 0;
			if (!(mask & kind)) continue;
			const float dx = info.x-x, dy = info.y-y, dz = info.z-z;
			if (zone ? !inZone(zone,info.x,info.y,info.z,false) : dx*dx+dy*dy+dz*dz > radius*radius) continue;
			matches[count++] = i;
		}
		return count ? adoptPed(matches[roll%count]) : 0;
	}
	int adoptPed(int i) {
		peds::Info info{};
		if (!peds::canRunBrain(i) || !peds::info(i,info)) return 0;
		int slot = -1;
		for (int k = 0; k < MAX_SCRIPT_PEDS; ++k) if (!s_peds[k].used) { slot = k; break; }
		if (slot < 0) return 0;
		auto& p = s_peds[slot];
		p = {};
		p.used = true; p.worldPed = i;
		p.modelId = info.modelId; p.pedType = info.pedType;
		p.x = info.x; p.y = info.y; p.z = info.z;
		p.health = (int)info.health;
		p.animGroup = -1;
		peds::bindScriptActor(i,p.pedType,&p.attitudes, &p.state);
		return 100+slot;
	}
	int borrowPed(int model, float radius) override {
		if (world::area()) return 0;
		for (int i = 0; i < peds::MAX; ++i) {
			peds::Info info{};
			if (!peds::canRunBrain(i) || !peds::info(i,info) || info.modelId != model) continue;
			const float dx = info.x-player::g.x, dy = info.y-player::g.y;
			if (dx*dx + dy*dy > radius*radius || fabsf(info.z-player::g.z) > 5) continue;
			return adoptPed(i);
		}
		return 0;
	}
	int stuntVehicle(bool& air) override {
		const int id = player::vehicleId();
		const auto* v = player::driving() ? veh::get(id) : nullptr;
		if (!v || v->status == veh::STATUS_WRECKED ||
		    (v->type > vehdata::VEH_QUAD && v->type != vehdata::VEH_BIKE && v->type != vehdata::VEH_BMX)) return -1;
		air = true;
		for (float compression : v->susp) if (compression < 1.f) air = false;
		return id;
	}
	bool setPiece(const scm::WorldEvents::Piece& piece) override {
		// CSetPiece::Update. Each unit has its own spawn and approach target.
		const auto& policy=rules();
		const auto& g=player::g;
		const auto* here=peddata::zoneAt(g.x,g.y);
		if (world::area() || !ambientEvents() || !policy.streaming || !policy.traffic.emergency ||
		    !policy.pursuit(g.wantedLevel) || !piece.eligible(g.wantedLevel,player::driving()) ||
		    (here && here->noCops) || player::isDown() || player::isBusted()) return false;
		bool sent=false;
		for (int i=0;i<piece.units();++i) {
			const auto* pair=piece.xy+4+i*4;
			const float x=pair[0]*.125f,y=pair[1]*.125f,tx=pair[2]*.125f,ty=pair[3]*.125f;
			const float dx=x-g.x,dy=y-g.y,d2=dx*dx+dy*dy;
			if (d2<36.f || d2>75.f*75.f || (x==tx && y==ty)) continue;
			const auto* zone=peddata::zoneAt(x,y);
			if (zone && zone->noCops) continue;
			if (piece.foot()) sent|=peds::dispatchOfficer(x,y,tx,ty);
			else {
				const auto* car=veh::get(player::vehicleId());
				if (car && player::driving() && dx*car->moveSpeed[0]+dy*car->moveSpeed[1]<=0.f) continue;
				sent|=veh::dispatchPatrol(piece.type,x,y,tx,ty);
			}
		}
		return sent;
	}
	bool prepareVendor(int model) override {
		const int index=peddata::findModel(model);
		if (index<0) return false;
		const int slot=pedmodel::find(index);
		if (slot>=0) return pedmodel::ready(slot);
		int h=pedmodel::request(index);
		if (h<0 && peds::freePopulationModel()) h=pedmodel::request(index);
		if (h>=0) pedmodel::release(h);
		return false;
	}
	int createVendor(int type,int model,float x,float y,float z) override {
		return spawnActor(type,model,x,y,z,true);
	}
	int createChar(int pedType, int modelId, float x, float y, float z) override {
		return spawnActor(pedType,modelId,x,y,z,false);
	}
	int spawnActor(int pedType,int modelId,float x,float y,float z,bool vendor) {
		for (int i = 0; i < MAX_SCRIPT_PEDS; i++) {
			if (s_peds[i].used) continue;
			const int wp = !vendor && world::area() == 0 ? peds::spawnScriptPed(modelId, x, y, z) :
			               peds::spawnReadyScriptPed(modelId, x, y, z);
			// A cart must never sell food through an invisible actor handle.
			if (vendor && wp<0) return 0;
			if (vendor) peds::setScriptStay(wp,true);
			ScriptPed& p = s_peds[i];
			p = {};
			p.used = true;
			p.area = world::area();
			p.worldPed = (int8_t)wp;
			p.pedType = pedType;
			p.modelId = modelId;
			// spawnNear can queue the model and return no world ped. Retry
			// through the normal streaming tick even for stationary actors.
			p.restoring = wp < 0 && modelId > 0 && peddata::findModel(modelId) >= 0;
			p.x = x; p.y = y; p.z = z;
			p.health = 100;
			if (wp >= 0) peds::bindScriptActor(wp, pedType, &p.attitudes, &p.state);
			p.animGroup = -1;
			return 100 + i;
		}
		return 0;
	}
	// Stock IDE ranges. Never treat a world index as a ped/vehicle handle.
	static bool vehicleId(int id) { return id >= 400 && id <= 611; }
	static bool pedId(int id) { return id > 0 && id < 300; }
	// 0488 tests CModelInfo::GetModelInfo, independently of streaming.
	bool modelDefined(int id) override {
		if (id == 0) return true;
		if (vehicleId(id)) return vehdata::findModel(id) >= 0;
		if (pedId(id)) return peddata::findModel(id) >= 0;
		return world::scriptModelDefined(id);
	}
	bool modelInArchive(int id) override {
		if (id == 0) return false; // CJ is assembled from clothing parts
		if (vehicleId(id)) return vehdata::inArchive(vehdata::findModel(id));
		if (pedId(id)) return pedmodel::inArchive(peddata::findModel(id));
		return world::scriptModelAvailable(id,false);
	}
	bool modelResident(int id) override {
		if (id == 0) return true;
		if (pedId(id)) return pedmodel::ready(pedmodel::find(peddata::findModel(id)));
		if (!vehicleId(id)) return world::scriptModelAvailable(id,true);
		for (int i = 0; i < vehmdl::MAX_MODELS; ++i) {
			const auto* m = vehmdl::get(i);
			if (m && m->state == vehmdl::STATE_READY && !m->cutsceneName[0] && m->info.modelId == id) return true;
		}
		return false;
	}
	int requestModel(int id) override {
		if (id == 0) return 0;
		if (vehicleId(id)) {
			const int index = vehdata::findModel(id);
			return vehdata::inArchive(index) ? vehmdl::request(index) : ModelMissing;
		}
		if (pedId(id)) {
			const int index = peddata::findModel(id);
			if (index < 0) return ModelMissing;
			int h = pedmodel::request(index);
			if (h < 0 && peds::freePopulationModel()) h = pedmodel::request(index);
			return h;
		}
		return world::pinModel(id);
	}
	ModelState modelState(int id, int handle) override {
		if (id == 0) return Ready;
		if (vehicleId(id)) {
			const auto* m = vehmdl::get(handle);
			if (!m || m->state == vehmdl::STATE_FAILED || m->info.modelId != id) return Failed;
			return m->state == vehmdl::STATE_READY ? Ready : Pending;
		}
		if (pedId(id)) {
			const auto* m = pedmodel::get(handle);
			if (!m || m->state == pedmodel::STATE_FAILED || pedmodel::find(m->pedIndex) != handle) return Failed;
			return m->state == pedmodel::STATE_READY ? Ready : Pending;
		}
		const int state = world::pinnedState(handle);
		return state < 0 ? Failed : state ? Ready : Pending;
	}
	void releaseModel(int id, int handle) override {
		if (id == 0) return;
		if (vehicleId(id)) vehmdl::release(handle);
		else if (pedId(id)) pedmodel::release(handle);
		else world::unpinModel(handle);
	}
	uint8_t vehicleType(int id) override { return vehdata::type(vehdata::findModel(id)); }
	void loadedCars(scm::LoadedCarChoices& choices) override {
		static_assert(vehmdl::MAX_MODELS <= scm::LoadedCarChoices::Capacity);
		const auto* zone = peddata::zoneAt(player::g.x, player::g.y);
		peddata::PopRow row{};
		const int day = player::g_weekday, hour = (int)player::g_clockH;
		const bool weekend = day == 0 || day == 7 || (day == 1 && hour < 20) || (day == 6 && hour >= 20);
		if (!zone || !peddata::popRow(zone->popType, weekend, hour / 2, row)) return;
		for (int i = 0; i < vehmdl::MAX_MODELS; ++i) {
			const auto* m = vehmdl::get(i);
			if (!m || m->state != vehmdl::STATE_READY || m->cutsceneName[0]) continue;
			const int index = m->vehIndex;
			if (vehdata::type(index) == vehdata::VEH_BOAT) continue;
			if (!peddata::carInZone(index, *zone, row)) continue;
			// Unreferenced ready entries remain cached until replaced by request().
			choices.add(vehdata::modelId(index), vehdata::carClass(index), vehdata::frequency(index), !m->refs);
		}
	}
	bool specialLoaded(int slot) override { return pedmodel::specialLoaded(slot); }
	void unloadSpecialCharacter(int slot) override { pedmodel::setSpecialName(slot, ""); }
	void setAnimGroup(int handle, const char* name) override {
		if (handle < 100 || !doesCharExist(handle)) return;
		const int group = peddata::findAnimGroup(name);
		if (group < 0) return;
		auto& p = s_peds[handle - 100];
		p.animGroup = group;
		if (p.worldPed >= 0) peds::setScriptAnimGroup(p.worldPed, group);
	}
	static void restoreActor(ScriptPed& p) {
		if (p.worldPed < 0) return;
		peds::bindScriptActor(p.worldPed, p.pedType, &p.attitudes, &p.state, p.recruited);
		peds::setScriptArea(p.worldPed,p.area);
		peds::setScriptPedHealth(p.worldPed, p.health);
		if (p.customMoney) peds::setScriptMoney(p.worldPed,p.money);
		peds::holdScriptPosition(p.worldPed, p.holdPosition);
		if (p.state.stay) peds::setScriptStay(p.worldPed, true);
		peds::setScannerMask(p.worldPed, p.blockedScans);
		peds::setScriptReaction(p.worldPed, p.decision, p.reaction);
		peds::setScriptRules(p.worldPed, p.rules);
		peds::freezeScriptPed(p.worldPed, p.held());
		if (p.animGroup >= 0) peds::setScriptAnimGroup(p.worldPed, p.animGroup);
		if (p.pendingRecovery) {
			if (!p.hasGoal && !p.car && p.health>0)
				peds::scriptRecover(p.worldPed,p.pendingRecovery,p.recoveryFront,p.recoveryHold);
			p.pendingRecovery=0;
		}
	}
	void loadSpecialCharacter(int slot, const char* name) override {
		pedmodel::setSpecialName(slot, name);
	}
	int carUsing(int actor) override {
		if (actor==1) {
			if (!player::driving() && !player::enteringCar()) return 0;
			const int id=player::vehicleId();
			if (!veh::get(id)) return 0;
			for (int i=0; i<MAX_SCRIPT_CARS; ++i) if (s_cars[i]==id) return i+1;
			// An ambient ride gets a temporary handle, never ownership of the vehicle.
			for (int i=MAX_SCRIPT_CARS-1; i>=0; --i) if (s_cars[i]<0) {
				s_cars[i]=id;
				s_refs[i]=CarRef::Ride;
				return i+1;
			}
			return 0;
		}
		if (actor<100 || !doesCharExist(actor) || isCharDead(actor)) return 0;
		const auto& p=s_peds[actor-100];
		const int car=p.car ? p.car : p.waitingCar;
		return isCarDead(car) ? 0 : car;
	}
	int passengerCapacity(int car) override {
		if (isCarDead(car)) return 0;
		const auto* v=veh::get(s_cars[car-1]);
		const auto* m=vehmdl::get(v->model);
		return m && m->state==vehmdl::STATE_READY && !veh::isRemote(v->modelId) ?
		       vehmdl::passengerCount(*m) : 0;
	}
	int seatOccupant(int car,int seat) override {
		if (seat<0 || seat>=passengerCapacity(car)) return 0;
		for (int i=0; i<MAX_SCRIPT_PEDS; ++i) {
			const auto& p=s_peds[i];
			if (p.used && p.car==car && p.seat==seat && passengerCar(100+i)==car) return 100+i;
		}
		return 0;
	}
	bool seatFree(int car,int seat) override {
		const int count=passengerCapacity(car);
		if (!count || seat < -1 || seat>=count) return false;
		unsigned taken=0;
		for (const auto& p : s_peds) {
			if (!p.used) continue;
			// Approaching actors reserve seats before they count as occupants.
			if (p.car==car) {
				taken|=1u<<p.seat;
				if (p.stage==Stage::Shuffle) taken|=1u<<p.requestedSeat;
			}
			if (p.waitingCar==car && p.requestedSeat>=0) taken|=1u<<p.requestedSeat;
		}
		if (seat<0) return (taken & ((1u<<count)-1))!=((1u<<count)-1);
		return !(taken & (1u<<seat));
	}
	void shuffleSeat(int actor,int car) override {
		if (actor<100 || car<=0 || passengerCar(actor)!=car) return;
		auto& p=s_peds[actor-100];
		if (p.stage!=Stage::Seated) return;
		const int next=p.seat==peds::DRIVER_SEAT ? 0 : p.seat==1 ? 2 : -1;
		if (next<0 || !seatFree(car,next)) return;
		if (p.worldPed<0) { warpPassenger(actor,car,next); return; }
		if (p.seat==peds::DRIVER_SEAT) carIdle(car);
		p.trip=Trip::None;
		p.driveBy=false;
		p.requestedSeat=next;
		p.stage=Stage::Shuffle;
	}
	bool shuffling(int actor) override {
		return actor>=100 && doesCharExist(actor) && s_peds[actor-100].stage==Stage::Shuffle;
	}
	void stopShuffle(ScriptPed& p) {
		if (p.stage!=Stage::Shuffle) return;
		p.stage=Stage::Seated;
		peds::setScriptPassenger(p.worldPed,s_cars[p.car-1],p.seat);
	}
	void everyoneLeave(int car) override {
		if (!doesCarExist(car)) return;
		const int id=s_cars[car-1];
		auto* v=veh::get(id);
		// Traffic normally draws a driver without allocating a ped. Borrow a
		// resident actor for the door animation and release it after the exit.
		if (v->npcDriver && !isCarDead(car) && v->inArea(world::area())) {
			const int driver=createChar(4,-1,v->pos[0],v->pos[1],v->pos[2]);
			veh::setDriver(id,false);
			if (driver) {
				auto& d=s_peds[driver-100];
				d.car=car; d.seat=peds::DRIVER_SEAT; d.stage=Stage::Seated;
				d.releaseAfterExit=true;
				peds::setScriptPassenger(d.worldPed,id,d.seat);
			}
		}
		for (int i=0; i<MAX_SCRIPT_PEDS; ++i) {
			auto& p=s_peds[i];
			if (!p.used || (p.car!=car && p.waitingCar!=car)) continue;
			p.trip=Trip::None;
			p.driveBy=p.hasGoal=false;
			p.declinedCar=car;
			taskLeaveCar(100+i,car);
		}
		if (player::vehicleId()==id) player::requestScriptExit();
	}
	void leaveAndFlee(int actor,int car,float x,float y,float z) override {
		if (car<=0 || carUsing(actor)!=car || !isfinite(x) || !isfinite(y) || !isfinite(z)) return;
		if (actor==1) {
			player::requestScriptExit();
			if (player::vehicleId()<0 || player::vehicleTransition()) taskWalk(1,x,y,z,7,0x05CF,-1);
			return;
		}
		if (actor<100) return;
		auto& p=s_peds[actor-100];
		p.driveBy=p.hasGoal=false;
		taskLeaveCar(actor,car);
		if (!p.car) { taskWalk(actor,x,y,z,7,0x05CF,-1); return; }
		p.trip=Trip::Exit;
		p.goalCommand=0x05CF;
		p.gx=x; p.gy=y; p.gz=z;
		p.walkMode=7;
	}

	int occupiedVehicleSlot(int actor) override {
		if (actor == 1) return player::driving() ? player::vehicleId() : -1;
		const int car = passengerCar(actor);
		return car > 0 ? s_cars[car-1] : -1;
	}
	int passengerCar(int handle) override {
		if (handle < 100 || !doesCharExist(handle)) return 0;
		const ScriptPed& p = s_peds[handle - 100];
		// The script keeps the seat until the exit door has closed.
		const bool inside = p.stage == Stage::Shuffle || p.stage == Stage::Seated || p.stage == Stage::GetOut || p.stage == Stage::CloseOut;
		return inside && !isCarDead(p.car) && !isCharDead(handle) ? p.car : 0;
	}

	// Cancellation and cleanup must release the reservation synchronously.
	void detach(ScriptPed& p,bool keepPosition=false) {
		p.driveBy=false;
		p.companionMs=0;
		if (!p.car) return;
		const veh::Vehicle* v = veh::get(s_cars[p.car - 1]);
		if (p.worldPed >= 0) {
			float heading, health;
			peds::getScriptPed(p.worldPed, p.x, p.y, p.z, heading, health);
		}
		if (p.trip==Trip::Flight) cancelFlight(p.car-1);
		if (p.trip==Trip::Playback) stopPlayback(p.car,false);
		if (v && v->scriptDriver && p.seat == peds::DRIVER_SEAT)
			veh::setDriver(s_cars[p.car - 1], false);
		if (!keepPosition && v && (p.stage==Stage::Shuffle || p.stage == Stage::Seated || p.stage == Stage::GetOut)) {
			float local[3] = {};
			const vehmdl::Model* m = vehmdl::get(v->model);
			if (m && p.seat == peds::DRIVER_SEAT) local[1] = m->seat[1];
			else if (m) vehmdl::passengerPosition(*m, p.seat, local);
			local[0] = p.seat == 1 || p.seat == peds::DRIVER_SEAT ? -1.7f : 1.7f;
			local[2] = 0;
			float w[3];
			veh::toWorld(*v, local, w);
			p.x = w[0]; p.y = w[1]; p.z = w[2];
		}
		p.car = 0;
		p.groupRide = false;
		p.stage = Stage::None;
		p.approachMode=0;
		if (p.worldPed >= 0) {
			peds::setScriptPassenger(p.worldPed, -1, 0);
			peds::setScriptPedPos(p.worldPed, p.x, p.y, p.z);
		}
	}

	int driverOf(int car) override {
		if (isCarDead(car)) return 0;
		if (isPlayerInCar(car)) return 1;
		for (int i = 0; i < MAX_SCRIPT_PEDS; ++i) {
			const auto& p = s_peds[i];
			if (p.used && p.seat == peds::DRIVER_SEAT && passengerCar(100 + i) == car) return 100 + i;
		}
		return 0;
	}
	bool canCreateDriver(int car) override {
		// Check reservations before allocating a ped, even while the model streams.
		if (!canDrive(0, car, true, true)) return false;
		const auto* m = vehmdl::get(veh::get(s_cars[car - 1])->model);
		return m && m->state != vehmdl::STATE_FAILED;
	}
	bool canDrive(int actor, int car, bool allowCraft=false, bool allowBorrowed=false, bool takeover=false) {
		if (isCarDead(car) || (actor && !world::shareArea(charArea(actor),vehicleArea(car)))) return false;
		const int id = s_cars[car - 1];
		const auto* v = veh::get(id);
		if ((!allowBorrowed && !v->scriptOwned) || (v->npcDriver && !takeover) || v->status != veh::STATUS_PHYSICS ||
		    player::vehicleId() == id || veh::isRemote(v->modelId) ||
		    (v->type != vehdata::VEH_CAR && v->type != vehdata::VEH_MTRUCK &&
		     v->type != vehdata::VEH_QUAD && v->cls != veh::CLS_BIKE &&
		     !(allowCraft && (v->cls==veh::CLS_HELI || v->cls==veh::CLS_PLANE || v->cls==veh::CLS_BOAT)))) return false;
		for (const auto& p : s_peds) {
			if (!p.used || actor == 100 + int(&p - s_peds)) continue;
			if (p.waitingCar==car && p.requestedSeat==peds::DRIVER_SEAT) return false;
			if (p.car!=car || p.seat!=peds::DRIVER_SEAT) continue;
			if (!takeover || p.stage!=Stage::Seated || p.held() ||
			    (p.rules.flags & (scm::EntityRules::NoDrag | scm::EntityRules::StayWhenJacked))) return false;
		}
		return true;
	}
	void boardCar(int actor, int car, int timeout, int seat, int mode) override {
		if (seat==-2 && actor>=100 && !isCarDead(car)) {
			const auto* v=veh::get(s_cars[car-1]);
			const bool takeover=!world::area() && !v->playerOwned && !v->policePursuit &&
			                    (v->type==vehdata::VEH_CAR || v->type==vehdata::VEH_MTRUCK);
			requestSeat(actor,car,timeout,peds::DRIVER_SEAT,false,false,takeover);
		} else scm::Host::boardCar(actor, car, timeout, seat, mode);
		if (actor >= 100 && doesCharExist(actor)) s_peds[actor - 100].approachMode = mode;
	}
	bool canWarpDriver(int actor,int car) override {
		if (!doesCharExist(actor) || isCharDead(actor) || isCarDead(car) ||
		    !world::shareArea(charArea(actor),vehicleArea(car))) return false;
		const auto* v=veh::get(s_cars[car-1]);
		const auto* m=vehmdl::get(v->model);
		if (!m || m->state==vehmdl::STATE_FAILED || veh::isRemote(v->modelId)) return false;
		if (actor==1 && isPlayerInCar(car)) return true;
		// Respect an occupied or reserved seat before cancelling the old task.
		return canDrive(actor,car,true,true);
	}
	void taskEnterDriver(int actor, int car, int timeout, bool instant) override {
		if (actor == 1) {
			if (instant || (doesCarExist(car) && veh::get(s_cars[car - 1])->access.canEnter(true)))
				warpPlayerIntoCar(car);
			return;
		}
		requestSeat(actor, car, timeout, peds::DRIVER_SEAT, instant);
	}
	void taskEnterPassenger(int handle, int car, int timeout, int seat) override {
		if (seat <= 2) requestSeat(handle, car, timeout, seat, false);
	}
	void warpPassenger(int handle, int car, int seat) override {
		if (seat>=-1 && seat<=2) requestSeat(handle, car, -1, seat, true);
	}
	void requestSeat(int handle, int car, int timeout, int seat, bool instant, bool automatic = false, bool takeover = false) {
		if (handle < 100 || !doesCharExist(handle) || isCharDead(handle) || isCarDead(car) ||
		    seat < -1 || seat > peds::DRIVER_SEAT) return;
		if (!world::shareArea(charArea(handle), vehicleArea(car))) return;
		if (!instant && !veh::get(s_cars[car - 1])->access.canEnter(false)) return;
		const bool driver = seat == peds::DRIVER_SEAT;
		if (driver && !canDrive(handle, car, true, instant || takeover, takeover)) return;
		if (automatic && mountFor(handle)) return;
		ScriptPed& p = s_peds[handle - 100];
		if (!automatic && p.car == car && (seat == -1 || p.seat == seat)) p.groupRide = false;
		if (p.car == car && ((seat == -1 && p.seat != peds::DRIVER_SEAT) || p.seat == seat) &&
		    (!instant || p.stage == Stage::Seated)) { p.waitingCar=0; return; }
		const veh::Vehicle* v = veh::get(s_cars[car - 1]);
		const vehmdl::Model* m = vehmdl::get(v->model);
		if (!m || m->state == vehmdl::STATE_FAILED || veh::isRemote(v->modelId)) return;
		if (m->state != vehmdl::STATE_READY && !(instant && driver)) {
			if (timeout != 0) {
				// Keep the current seat until a streamed warp can actually commit.
				if (!instant) detach(p);
				p.waitMs = timeout;
				p.waitingCar = car;
				p.requestedSeat = seat;
				p.takeover=takeover;
				p.instant = instant;
			}
			return;
		}
		if (!driver) {
			unsigned taken = 0;
			for (auto& other : s_peds) {
				if (!other.used || other.car != car || &other == &p) continue;
				if (other.stage==Stage::Shuffle) {
					taken|=(1u<<other.seat) | (1u<<other.requestedSeat);
					continue;
				}
				// An explicit mission seat takes precedence over a follower.
				if (!automatic && other.groupRide && other.seat == seat) {
					detach(other);
					other.retryMs = 1000;
				} else taken |= 1u << other.seat;
			}
			seat = vehmdl::choosePassengerSeat(*m, seat, taken);
		}
		if (seat < 0) return;
		detachChar(handle);
		if (auto* t = track(handle)) t->stop();
		p.waitingCar=0;
		if (p.car && (p.car != car || !driver)) p.trip = Trip::None;
		detach(p);
		p.waitMs = timeout;
		p.takeover=takeover;
		p.car = car;
		p.groupRide = automatic;
		p.approachMode = 0;
		p.seat = seat;
		p.hasGoal = false;
		const bool animate = !instant && world::area() == 0 &&
		                     (v->type == vehdata::VEH_CAR || v->type == vehdata::VEH_MTRUCK);
		p.state.duckRequested = false;
		p.stage = animate ? Stage::Walk : Stage::Seated;
		if (driver && instant && !v->scriptOwned) claimCar(car);
		if (!animate) getCarPos(car, p.x, p.y, p.z);
		if (p.worldPed < 0 && world::area() == 0) {
			p.worldPed = peds::spawnScriptPed(p.modelId, p.x, p.y, p.z);
			restoreActor(p);
		}
		if (!animate && p.worldPed >= 0) peds::setScriptPassenger(p.worldPed, s_cars[car - 1], seat);
	}

	void dismissCompanions() override {
		const int car=getPlayerCarHandle();
		if (!car) return;
		for (int i=0;i<MAX_SCRIPT_PEDS;++i) {
			auto& p=s_peds[i];
			if (!p.used || p.pedType!=peddata::PT_PROSTITUTE || p.groupRide) continue;
			if (p.waitingCar==car && p.requestedSeat!=peds::DRIVER_SEAT) p.waitingCar=0;
			if (p.car==car && p.seat!=peds::DRIVER_SEAT) taskLeaveCar(100+i,car);
		}
	}
	void taskBailout(int actor,int car) override {
		if (isCarDead(car)) { taskLeaveNow(actor,car); return; }
		if (actor==1) {
			if (isPlayerInCar(car)) player::scriptBailout();
			return;
		}
		if (actor<100 || !doesCharExist(actor)) return;
		auto& p=s_peds[actor-100];
		const auto* v=veh::get(s_cars[car-1]);
		const bool roll=passengerCar(actor)==car && fabsf(v->speedFwd)>=.06f &&
		                (v->cls==veh::CLS_AUTOMOBILE || v->cls==veh::CLS_BIKE);
		const bool left=p.seat==1 || p.seat==peds::DRIVER_SEAT;
		taskLeaveNow(actor,car);
		if (roll) peds::rollFromCar(p.worldPed,*v,left);
	}
	void taskLeaveNow(int actor, int car) override {
		if (actor == 1) {
			if (isPlayerInCar(car)) player::leaveVehicleNow();
			return;
		}
		if (actor < 100 || !doesCharExist(actor) || car <= 0) return;
		auto& p = s_peds[actor - 100];
		if (p.car != car && p.waitingCar != car) return;
		p.declinedCar = car;
		p.waitingCar = 0;
		p.trip = Trip::None;
		detach(p);
	}
	void taskLeaveAny(int actor) override {
		if (actor == 1) { player::requestScriptExit(); return; }
		if (actor < 100 || !doesCharExist(actor)) return;
		auto& p = s_peds[actor - 100];
		if (!p.car && !p.waitingCar) return;
		p.driveBy = p.hasGoal = false;
		taskLeaveCar(actor, p.car ? p.car : p.waitingCar);
	}
	void taskLeaveCar(int handle, int car) override {
		if (handle < 100 || !doesCharExist(handle) || !car) return;
		ScriptPed& p = s_peds[handle - 100];
		if (p.car == car) { stopShuffle(p); p.declinedCar = car; }
		if (p.trip != Trip::Exit && (p.waitingCar == car || p.car == car)) p.trip = Trip::None;
		if (p.waitingCar == car) p.waitingCar = 0;
		if (p.car != car || p.stage == Stage::GetOut || p.stage == Stage::CloseOut) return;
		const veh::Vehicle* v = veh::get(s_cars[car - 1]);
		if (p.seat == peds::DRIVER_SEAT && v && v->scriptDriver)
			veh::scriptDrive(s_cars[car - 1], 0, 0, 0);
		if (p.stage == Stage::Seated && p.worldPed >= 0 && v && !isCarDead(car) &&
		    (v->type == vehdata::VEH_CAR || v->type == vehdata::VEH_MTRUCK))
			p.stage = Stage::GetOut;
		else detach(p);
	}

	void releasePassengers(const ScriptPed& driver) {
		driverDisplaced(s_cars[driver.car-1]);
	}

	void updatePassenger(ScriptPed& p, int actor, int dt, int ms) {
		if (p.waitingCar) {
			const int car = p.waitingCar;
			p.waitingCar = 0;
			if (p.waitMs < 0 || p.waitMs > ms)
				requestSeat(actor, car, p.waitMs < 0 ? -1 : p.waitMs - ms, p.requestedSeat, p.instant, false, p.takeover);
			return;
		}
		if (!p.car) return;
		if (isCarDead(p.car)) { detach(p); return; }
		if (p.stage==Stage::Seated && !p.held() && !isCharDead(actor) &&
		    !(p.rules.flags & scm::EntityRules::NeverLeave)) {
			const auto* v=veh::get(s_cars[p.car-1]);
			if (v && v->inWater && veh::cabinSubmerged(*v)) {
				p.trip=Trip::None;
				p.declinedCar=p.car;
				detach(p);
				peds::escapeWater(p.worldPed);
				return;
			}
			if (veh::onFire(s_cars[p.car-1])) {
				taskLeaveCar(actor,p.car);
				return;
			}
		}
		if (isCharDead(actor)) {
			if (p.stage!=Stage::Seated || !p.state.combat.dieInCar ||
			    (p.seat==peds::DRIVER_SEAT && isPlayerInCar(p.car))) detach(p);
			else if (p.seat==peds::DRIVER_SEAT) carIdle(p.car);
			return;
		}
		if ((p.stage == Stage::Walk || p.stage == Stage::Open) &&
		    !veh::get(s_cars[p.car - 1])->access.canEnter(false)) {
			detach(p);
			return;
		}
		if (p.seat == peds::DRIVER_SEAT && isPlayerInCar(p.car)) {
			// CJ owns the wheel. Preserve a willing occupant only if a real
			// passenger seat is available, never share the driver's slot.
			const int car = p.car;
			if (p.stage == Stage::Seated) {
				releasePassengers(p);
			}
			if (p.stage == Stage::Seated && (p.rules.flags & scm::EntityRules::StayWhenJacked))
				warpPassenger(actor, car, -1);
			if (p.seat == peds::DRIVER_SEAT) detach(p);
			return;
		}
		// One transaction per scripted passenger visit, after a stationary interval.
		if (p.pedType==peddata::PT_PROSTITUTE && !p.groupRide && p.stage==Stage::Seated &&
		    p.seat!=peds::DRIVER_SEAT && isPlayerInCar(p.car) && p.companionMs<5000) {
			p.companionMs=carStopped(p.car) ? p.companionMs+ms : 0;
			if (p.companionMs>=5000) addMoney(scm_host::rules().passengerPayment(getMoney()));
		}
		if (p.stage == Stage::Seated && isCarUpsideDown(p.car) &&
		    (!(p.rules.flags & scm::EntityRules::StayOverturned) || getCarHealth(p.car) < 250)) {
			taskLeaveCar(actor, p.car);
			return;
		}
		if (p.stage >= Stage::Walk && p.stage <= Stage::CloseIn && p.waitMs >= 0) {
			p.waitMs -= ms;
			if (p.waitMs <= 0) { detach(p); return; }
		}
		const int vehicle = s_cars[p.car - 1];
		if (p.worldPed < 0) {
			p.worldPed = peds::spawnReadyScriptPed(p.modelId, p.x, p.y, p.z);
			if (p.worldPed < 0) return;
			restoreActor(p);
			if (p.stage == Stage::Seated) peds::setScriptPassenger(p.worldPed, vehicle, p.seat);
		}
		if (p.stage == Stage::Seated || !dt) return;
		const bool taking=p.takeover && p.seat==peds::DRIVER_SEAT &&
		                  (p.stage==Stage::Walk || p.stage==Stage::Open) &&
		                  (veh::get(vehicle)->npcDriver || driverOf(p.car)>1);
		if (taking) {
			if (fabsf(veh::get(vehicle)->speedFwd)>.09f || !canDrive(actor,p.car,true,true,true)) {
				detach(p);
				return;
			}
			if (p.stage==Stage::Open) veh::holdPosition(vehicle);
		}
		const Stage next = peds::stepPassenger(p.worldPed, vehicle, p.seat, p.stage, dt, p.approachMode);
		if (next == Stage::None) { detach(p); return; }
		if (taking && next==Stage::GetIn) {
			const auto* v=veh::get(vehicle);
			if (v->npcDriver) veh::ejectDriver(vehicle,false);
			else if (!pullDriver(vehicle,vehmdl::get(v->model)->info.modelFlags & 4)) { detach(p); return; }
		}
		if (next==Stage::Seated && p.stage==Stage::Shuffle) {
			if (p.seat==peds::DRIVER_SEAT) veh::setDriver(vehicle,false);
			p.seat=p.requestedSeat;
		}
		if (next==Stage::Seated && p.seat==peds::DRIVER_SEAT && !veh::get(vehicle)->scriptOwned)
			claimCar(p.car);
		p.stage = next;
		if (next == Stage::Seated) peds::setScriptPassenger(p.worldPed, vehicle, p.seat);
	}

	int nearbyDriverCar(int actor,float x,float y,float z,float radius,int model=-1,bool escape=false) {
		float best=radius*radius;
		int car=0;
		for (int i=1;i<=MAX_SCRIPT_CARS;++i) {
			if (!canDrive(actor,i)) continue;
			const auto* v=veh::get(s_cars[i-1]);
			if (escape && (v->scriptDriver || v->held() || v->inWater || v->health<=250 ||
			               v->mods.engineBroken || v->up[2]<.5f || fabsf(v->speedFwd)>.06f)) continue;
			const float dx=v->pos[0]-x, dy=v->pos[1]-y, d=dx*dx+dy*dy;
			if ((model<=0 || v->modelId==model) && !v->playerOwned && v->access.canEnter(false) && !v->hidden && fabsf(v->pos[2]-z)<4.f && d<best) {
				best=d;
				car=i;
			}
		}
		return car;
	}
	// CTaskComplexGoToPointAnyMeans uses the same driver reservation as
	// TASK_ENTER_CAR_AS_DRIVER, including while a model is still loading.
	void taskAnyMeans(int actor, float x, float y, float z, int mode, int car) override {
		if (actor==1) { taskWalk(1,x,y,z,mode,0x0603,-1); return; }
		if (actor < 100 || !doesCharExist(actor) || isCharDead(actor)) return;
		float px, py, pz;
		if (!getCharPos(actor, px, py, pz)) return;
		auto& p = s_peds[actor - 100];
		if (p.car && p.stage==Stage::Seated) {
			// Finish the exit animation before continuing on foot.
			if (p.seat!=peds::DRIVER_SEAT || !canDrive(actor,p.car)) {
				p.gx=x; p.gy=y; p.gz=z; p.walkMode=mode;
				p.hasGoal=false; p.goalCommand=0x0603; p.trip=Trip::Exit;
				taskLeaveCar(actor,p.car);
				return;
			}
			car=p.car;
		}
		if (car <= 0 && (x-px)*(x-px) + (y-py)*(y-py) > 18.f*18.f)
			car=nearbyDriverCar(actor,px,py,pz,15.f);
		if (!beginTrip(actor, car, x, y, z, 8.f, mode, 0x0603))
			taskWalk(actor, x, y, z, mode, 0x0603, -1);
	}
	scm::CarMods* carMods(int h) override {
		return doesCarExist(h) ? &veh::get(s_cars[h-1])->mods : nullptr;
	}
	bool upgradeReady(int part) override { return vehmdl::upgrade(part)!=nullptr; }
	void snapshotPaint(int h,bool restore) override {
		if (!doesCarExist(h)) return;
		auto& v=*veh::get(s_cars[h-1]);
		auto& m=v.mods;
		if (restore) {
			v.colPrim=m.savedPrimary;
			v.colSec=m.savedSecondary;
			veh::setPaint(s_cars[h-1],int(m.savedPaint)-1);
		} else {
			m.savedPrimary=v.colPrim;
			m.savedSecondary=v.colSec;
			m.savedPaint=v.paintApplied ? v.paintIndex+1 : 0;
		}
	}
	void wakeCar(int h) override {
		if (doesCarExist(h)) veh::get(s_cars[h-1])->asleep=false;
	}
	void convoy(int car,bool on) override {
		if (doesCarExist(car)) veh::get(s_cars[car-1])->convoy=on;
	}
	void stayOnBike(int actor,bool on) override {
		if (actor>=100 && doesCharExist(actor)) s_peds[actor-100].stayOnBike=on;
	}
	// Defer rider changes until the physics step has finished iterating pairs.
	void bikeImpacts() {
		for (int id=0; id<veh::MAX; ++id) {
			auto* v=veh::get(id);
			if (!v || !v->bikeImpact) continue;
			if (v->npcDriver) veh::ejectDriver(id,false);
			v->bikeImpact=false;
			if (player::driving() && player::vehicleId()==id && !rules().stayOnBike)
				player::scriptBailout(true);
			for (auto& p:s_peds) {
				if (!p.used || p.stayOnBike || !p.car || p.stage!=Stage::Seated || s_cars[p.car-1]!=id) continue;
				p.declinedCar=p.car;
				p.trip=Trip::None;
				const bool driver=p.seat==peds::DRIVER_SEAT;
				detach(p);
				peds::rollFromCar(p.worldPed,*v,driver);
			}
		}
	}
	// Reuse the existing flight controller, including its target lifetime
	// checks. Neither mission opcode carries destination coordinates.
	bool flightMission(int car,int target,int mission) {
		const int id=s_cars[car-1];
		auto* v=veh::get(id);
		const bool plane=scm::planeMission(mission);
		if (v->linked || v->mods.engineBroken || v->cls!=(plane ? veh::CLS_PLANE : veh::CLS_HELI)) return false;
		const auto& old=s_flights[car-1];
		Flight g{v->pos[0],v->pos[1],v->pos[2],0,0,0};
		if (plane) g.plane=scm::PlaneOrder::Point;
		if (target<=0 && v->scriptFlight) target=old.car;
		switch (mission) {
		case 20: case 22: case 47: case 48:
			if (target>0) {
				if (target==car || isCarDead(target) || !getCarPos(target,g.x,g.y,g.z)) return false;
			} else if (v->scriptFlight && !old.actor && !old.car) {
				g.x=old.x; g.y=old.y; g.z=old.z;
			} else if (mission==20 || mission==22) return false;
			if (mission==47 || mission==48) {
				g.land=true;
				if (mission==48) { g.x=v->pos[0]; g.y=v->pos[1]; }
				col::Hit floor{};
				if (col::available() && col::groundAt(g.x,g.y,g.z+3,g.z-150,floor)) g.z=floor.z;
				else if (target<=0 && !v->scriptFlight) g.z=0;
			}
			break;
		case 36: case 38:
			if (plane) { g.plane=scm::PlaneOrder::Heading; g.x=getCarHeading(car); }
			else { g.x+=v->fwd[0]*500; g.y+=v->fwd[1]*500; }
			break;
		case 37: case 39: case 51: case 62:
			if (target>0 && target!=car && !isCarDead(target)) g.car=target;
			else if (target<=0 && old.actor>0 && doesCharExist(old.actor)) g.actor=old.actor;
			else return false;
			if (plane) g.plane=scm::PlaneOrder::Follow;
			g.view=mission==51;
			g.low=mission==62 ? 0.f : 10.f; g.high=20; g.radius=mission==62 ? 0.f : 12.f;
			break;
		case 40: case 41:
			g.actor=1; g.chase=mission==40; g.view=mission==41;
			g.radius=g.chase ? 10.f : 22.f; g.low=16; g.high=26;
			break;
		case 42: case 56: {
			const float dx=g.x-player::g.x,dy=g.y-player::g.y;
			const float d=sqrtf(dx*dx+dy*dy);
			g.x+=200*(d>.1f ? dx/d : v->fwd[0]);
			g.y+=200*(d>.1f ? dy/d : v->fwd[1]);
			g.z+=25; g.chase=true;
			break;
		}
		case 57: case 58: g.crash=true; break;
		case 23: case 35: case 59: case 63:
			if (isPlayerDead() || scm_host::rules().playerRemoved) return false;
			g.actor=1;
			if (plane) g.plane=scm::PlaneOrder::Follow;
			g.chase=!plane; g.low=mission==63 ? 0 : 12;
			g.radius=mission==63 ? 0 : 12;
			g.attack=plane ? 0x08A2 : 0x0724; g.wait=1000;
			break;
		default: return false;
		}
		v->engineOn=true;
		startFlight(car,g);
		return v->scriptFlight;
	}

	// CCarCtrl::SetCarMission and CTaskComplexCarDriveMission.
	void carMission(int actor,int car,int target,int mission,float speed,int style) override {
		const bool direct=style==-1 && !actor;
		if (mission<0 || mission>68 || !isfinite(speed)) return;
		if (!direct && (actor<100 || !doesCharExist(actor) || isCharDead(actor))) return;
		if (!direct && car<=0) car=passengerCar(actor);
		if (isCarDead(car) || isPlayerInCar(car)) return;
		if (direct) actor=driverOf(car);
		if (mission==0 || mission==6 || mission==7 || mission==10 || mission==11 || mission==19 ||
		    (!direct && speed<=0)) {
			if (!direct && driverOf(car)!=actor) return;
			carIdle(car);
			if (mission!=0) {
				veh::setForwardSpeed(s_cars[car-1],0);
				veh::get(s_cars[car-1])->handbrake=true;
			}
			return;
		}
		const bool air=scm::planeMission(mission) || scm::heliMission(mission);
		const bool boat=mission==21 || mission==64;
		if (actor<100) {
			if (direct && air) flightMission(car,target,mission);
			else if (direct && mission==34 && playingRecording(car)) pausePlayback(car,false);
			return;
		}
		if (!doesCharExist(actor) || isCharDead(actor)) return;
		auto& p=s_peds[actor-100];
		const bool wasTracking=p.trip==Trip::Escort || (p.trip!=Trip::None && p.goalCommand==0x06E1);
		if (direct && wasTracking && (scm::formationMission(mission) || (mission>=15 && mission<=18) ||
		                             mission==60 || mission==61)) target=p.escortCar;
		if (target==car || (target>0 && (isCarDead(target) || !world::shareArea(vehicleArea(car),vehicleArea(target))))) return;
		if (direct) speed=8.f;
		if (air || boat || mission==34) {
			if (!canDrive(actor,car,true)) return;
			if (mission==34 && !playingRecording(car)) return;
			if (boat && boatId(car)<0) return;
			if (air && veh::get(s_cars[car-1])->cls!=(scm::planeMission(mission) ? veh::CLS_PLANE : veh::CLS_HELI)) return;
			if (driverOf(car)!=actor) {
				if (mission==34) return;
				taskEnterDriver(actor,car,-1,true);
				if (driverOf(car)!=actor) return;
			}
			if (air && !flightMission(car,target,mission)) return;
			if (boat) { stopPlayback(car,false); boatAnchor(car,false); }
			if (mission==34) pausePlayback(car,false);
			p.trip=air ? Trip::Flight : boat ? Trip::Drive : Trip::Playback;
			p.hasGoal=false; p.goalCommand=0x06E1; p.mission=mission;
			p.escortCar=0; p.driveSpeed=speed;
			setDrivingStyle(car,style);
			return;
		}
		if (scm::coordinateMission(mission)) {
			float x=p.gx,y=p.gy,z=p.gz;
			if (target>0) {
				if (!getCarPos(target,x,y,z)) return;
			} else if (p.trip==Trip::None || (p.goalCommand!=0x05D1 && p.goalCommand!=0x0704 &&
			           !(p.goalCommand==0x06E1 && scm::coordinateMission(p.mission)))) return;
			if (!beginTrip(actor,car,x,y,z,speed,0,0x06E1)) return;
			p.mission=mission; p.escortCar=0;
			if (scm::parkingMission(mission)) {
				p.lookHeading=getCarHeading(car)+(mission==45 || mission==49 ? 90.f : 0.f);
				p.driveSpeed=fminf(3.f,speed);
			}
			if (mission==12 || mission==13 || scm::parkingMission(mission)) p.driveMode=scm::DriveMode::Accurate;
			else if (mission==9 || mission==14) p.driveMode=scm::DriveMode::Straightline;
			else if (mission==33) p.driveMode=scm::DriveMode::Racing;
			setDrivingStyle(car,style);
			return;
		}
		const bool carTarget=(mission>=15 && mission<=18) || scm::formationMission(mission);
		if (carTarget && target<=0) return;
		const bool pedTarget=mission==54 || mission==55;
		const int person=pedTarget ? (target>0 ? driverOf(target) : p.driveBy && p.aim.actor>0 ? p.aim.actor : 1) : 0;
		if (pedTarget && (!person || person==actor || isCharDead(person))) return;
		if (!beginTrip(actor,car,0,0,0,speed,0,0x06E1)) return;
		setDrivingStyle(car,style);
		p.mission=mission;
		p.roadLeg=false;
		p.threat=person;
		p.escortCar=(carTarget || mission==60 || mission==61) && target>0 ? target : 0;
	}
	// CCarCtrl::SteerAICarWithPhysics. Reuse the driver's waypoint and
	// timer only after boarding. Tracking the live slot needs no road scan.
	void trackVehicle(ScriptPed& p,int id,int target,scm::EscortGoal goal,int ms) {
		const auto* v=veh::get(id);
		const float dx=goal.x-v->pos[0], dy=goal.y-v->pos[1];
		const float cutoff=v->directSet ? v->directDistance : 24.f;
		const bool distant=dx*dx+dy*dy>cutoff*cutoff;
		if (v->avoidTransitions && zones::cityAt(v->pos[0],v->pos[1],v->pos[2])!=zones::cityAt(goal.x,goal.y,v->pos[2])) {
			p.roadLeg=false;
			veh::scriptDrive(id,0,0,0);
			return;
		}
		if (p.goalTimeout>0) p.goalTimeout-=ms;
		if (p.roadLeg) {
			const float x=p.gx-v->pos[0], y=p.gy-v->pos[1];
			if (goal.speed<=0 || p.goalTimeout<=0 || x*x+y*y<=6.25f ||
			    x*dx+y*dy<=0 || (!distant && !p.bypass)) p.roadLeg=false;
		}
		if (goal.speed>0 && p.goalTimeout<=0) {
			p.goalTimeout=500;
			const int obstacle=veh::blockingCar(id);
			if (obstacle>=0 && obstacle!=target && veh::passingPoint(id,obstacle,p.gx,p.gy)) {
				p.roadLeg=true;
				p.bypass=true;
				p.goalTimeout=2200;
			} else if (distant && veh::approachRoad(id,goal.x,goal.y,p.gx,p.gy,cutoff)) {
				p.roadLeg=true;
				p.bypass=false;
				p.goalTimeout=1000;
			}
		}
		if (p.roadLeg) veh::scriptDrive(id,p.gx,p.gy,p.bypass ? fminf(5.f,goal.speed) : goal.speed,
		                               p.bypass ? scm::DriveMode::Passing : scm::DriveMode::Normal);
		else veh::scriptDrive(id,goal.x,goal.y,goal.speed);
	}
	void updateCarMission(ScriptPed& p,int id,int ms) {
		const auto* v=veh::get(id);
		const bool escort=p.trip==Trip::Escort;
		if (p.escortCar && isCarDead(p.escortCar)) { endEscort(p); return; }
		const bool person=!escort && (p.mission==54 || p.mission==55);
		const int actor=person ? p.threat : 1;
		if (!p.escortCar && (!actor || isCharDead(actor))) { endEscort(p); return; }
		const int ride=person && actor!=1 ? passengerCar(actor) : 0;
		const int target=p.escortCar ? s_cars[p.escortCar-1] : actor==1 ? player::vehicleId() : ride ? s_cars[ride-1] : -1;
		const auto* lead=veh::get(target);
		if (target==id || (lead && (!world::shareArea(v->area,lead->area) || lead->hidden)) ||
		    (!lead && (p.escortCar || !world::shareArea(v->area,charArea(actor))))) {
			endEscort(p);
			return;
		}
		if (v->held() || (v->cruiseSet && !v->cruiseLimit)) return;
		if (!escort && (p.mission==21 || p.mission==64)) {
			const float pos[]={player::g.x,player::g.y};
			const auto g=scm::boatGoal(v->pos,lead ? lead->pos : pos,p.mission==64,p.driveSpeed);
			veh::scriptDrive(id,g.x,g.y,g.speed);
			return;
		}
		if (!escort && (p.mission==60 || p.mission==61) && !p.driveBy) {
			scm::AimOrder order{};
			if (p.escortCar) order.car=p.escortCar;
			else order.actor=1;
			order.fire=true; order.ms=-1;
			taskAimOrder(100+int(&p-s_peds),0x0713,order);
		}
		if (lead && (escort || scm::formationMission(p.mission))) {
			const auto side=escort ? p.escortSide : scm::formationSide(p.mission);
			const float gap=p.goalCommand==0x07F8 ? p.fleeRadius : 10.f;
			const float spacing=side==scm::Escort::Rear ? fmaxf(gap,5.f+fmaxf(0.f,v->speedFwd)*35.f) : gap;
			auto g=scm::escortGoal(side,v->pos,lead->pos,lead->right,lead->fwd,lead->speedFwd,spacing);
			if (!escort) g.speed=fminf(g.speed,p.driveSpeed);
			trackVehicle(p,id,target,g,ms);
			return;
		}
		float pos[2],forward[2],velocity[2]={};
		if (!lead) {
			float z;
			if (!getCharPos(actor,pos[0],pos[1],z)) { endEscort(p); return; }
			const float heading=actor==1 ? player::g.heading : getCharHeading(actor)*DEG_TO_RAD;
			forward[0]=-sinf(heading); forward[1]=cosf(heading);
		}
		const int pursuit=p.mission==54 || p.mission==61 ? 15 : p.mission==55 || p.mission==60 ? 16 : p.mission;
		auto g=scm::pursuitGoal(pursuit,v->pos,lead ? lead->pos : pos,
		                        lead ? lead->fwd : forward,lead ? lead->moveSpeed : velocity,p.driveSpeed);
		if (p.mission==60 || p.mission==61) {
			const float* axis=lead ? lead->fwd : forward;
			const float side=(v->pos[0]-g.x)*axis[1]-(v->pos[1]-g.y)*axis[0]>=0 ? 5.f : -5.f;
			g.x+=side*axis[1]; g.y-=side*axis[0];
		}
		trackVehicle(p,id,target,g,ms);
	}
	void taskDriveWander(int actor, int car, float speed, int mode) override {
		if (actor < 100 || !doesCharExist(actor) || isCharDead(actor) || !isfinite(speed)) return;
		if (car <= 0) car = passengerCar(actor);
		if (speed <= 0.f) { if (driverOf(car) == actor) carIdle(car); return; }
		if (beginTrip(actor, car, 0, 0, 0, speed, 0, 0x05D2)) setDrivingStyle(car, mode);
	}
	bool straightRoad(float x,float y,float z,float lo,float hi,float* out) override {
		return veh::straightRoad(x,y,z,lo,hi,out);
	}
	bool spawnEmergency(int model,float x,float y,float z) override {
		return veh::spawnEmergency(model,x,y,z);
	}
	bool underCar(float x,float y,float z) override { return veh::underCar(x,y,z); }
	bool closestRoad(float x,float y,float z,int rank,float* out) override {
		return veh::closestRoad(x,y,z,rank,out);
	}
	void taskDrive(int actor, int car, float x, float y, float z, float speed) override {
		driveTo(actor,car,x,y,z,speed,scm::DriveMode::Normal,-1,-1);
	}
	int driveVehicle(int actor,int car,int model) override {
		if (car>0) return car;
		car=passengerCar(actor);
		if (car>0 || model<=0 || actor<100) return car;
		float x,y,z;
		return getCharPos(actor,x,y,z) ? nearbyDriverCar(actor,x,y,z,15.f,model) : 0;
	}
	void driveTo(int actor,int car,float x,float y,float z,float speed,scm::DriveMode mode,int model,int style) override {
		if (actor<100 || !doesCharExist(actor) || isCharDead(actor) || !isfinite(speed)) return;
		car=driveVehicle(actor,car,model);
		if (speed<=0.f) { if (car>0 && driverOf(car)==actor) carIdle(car); return; }
		if (!beginTrip(actor,car,x,y,z,speed,0,0x05D1)) return;
		s_peds[actor-100].driveMode=mode;
		if (style>=0) setDrivingStyle(car,style);
	}
	bool beginTrip(int actor, int car, float x, float y, float z, float speed, int mode, int command, bool takeover=false) {
		if (!canDrive(actor, car, false, false, takeover)) return false;
		auto& p = s_peds[actor - 100];
		requestSeat(actor,car,10000,peds::DRIVER_SEAT,false,false,takeover);
		if (p.waitingCar != car && (p.car != car || p.seat != peds::DRIVER_SEAT)) return false;
		if (p.goalCommand==0x06E1 && (p.mission==60 || p.mission==61)) p.driveBy=false;
		p.hasGoal = false;
		p.gx = x; p.gy = y; p.gz = z;
		p.walkMode = mode;
		stopPlayback(car,false);
		p.driveMode=scm::DriveMode::Normal;
		p.driveSpeed = speed;
		p.goalCommand = command;
		p.goalTimeout = 0;
		p.trip = Trip::Board;
		return true;
	}
	void followCar(int car,int target,float gap) override {
		const int actor=driverOf(car);
		if (actor<100 || car==target || isCarDead(target) || !canDrive(actor,car)) return;
		auto& p=s_peds[actor-100];
		if (p.stage!=Stage::Seated || p.car!=car) return;
		if (!world::shareArea(vehicleArea(car),vehicleArea(target))) return;
		carEscort(car,target,scm::Escort::Rear);
		p.goalCommand=0x07F8;
		p.fleeRadius=fmaxf(3.f,fminf(120.f,gap));
	}
	void raceCar(int car,float x,float y,float z) override {
		const int actor=driverOf(car);
		if (actor>=100 && beginTrip(actor,car,x,y,z,10.f,2,0x0704)) {
			s_peds[actor-100].driveMode=scm::DriveMode::Racing;
			setDrivingStyle(car,2);
		}
	}
	void carEscort(int car, int target, scm::Escort side) override {
		if (car == target || isCarDead(target) || !world::shareArea(vehicleArea(car),vehicleArea(target))) return;
		const int actor = driverOf(car);
		if (actor < 100 || !canDrive(actor, car)) return;
		auto& p = s_peds[actor - 100];
		if (p.stage != Stage::Seated || p.car != car) return;
		stopPlayback(car, false);
		p.hasGoal = false;
		if (p.goalCommand==0x06E1 && (p.mission==60 || p.mission==61)) p.driveBy=false;
		p.goalCommand = 0x05F1 + int(side);
		p.escortCar = target;
		p.escortSide = side;
		p.trip = Trip::Escort;
		p.roadLeg=false;
		p.goalTimeout=0;
	}
	void endEscort(ScriptPed& p) {
		if (p.goalCommand==0x06E1 && (p.mission==60 || p.mission==61)) p.driveBy=false;
		p.trip = Trip::None;
		p.escortCar = 0;
		if (p.car && p.seat == peds::DRIVER_SEAT && !isCarDead(p.car))
			veh::scriptDrive(s_cars[p.car - 1], 0, 0, 0);
	}
	void updateTrip(ScriptPed& p, int actor, int ms) {
		if (p.waitingCar) return;
		if (p.trip==Trip::Exit && (p.goalCommand==0x05CF || p.goalCommand==0x0603)) {
			if (p.car) return;
			p.trip=Trip::None;
			if (!isCharDead(actor)) taskWalk(actor,p.gx,p.gy,p.gz,p.walkMode,p.goalCommand,-1);
			return;
		}
		if (!p.car || p.seat != peds::DRIVER_SEAT) {
			if (!p.car && p.trip==Trip::Board && p.goalCommand==0x0751 && !isCharDead(actor)) {
				p.hasGoal=true; // Failed reservation or interrupted entry. Resume on foot.
				p.escapeRetry=1500;
			}
			const bool walk = !p.car && p.trip != Trip::None && p.goalCommand == 0x0603;
			p.trip = Trip::None;
			if (walk && !isCharDead(actor)) taskWalk(actor, p.gx, p.gy, p.gz, p.walkMode, 0x0603, -1);
			return;
		}
		if (p.stage != Stage::Seated) return;
		const int id = s_cars[p.car - 1];
		const auto* v = veh::get(id);
		if (!v || v->temporary.ticks) return;
		if (p.trip==Trip::Flight || p.trip==Trip::Playback) {
			if (p.trip==Trip::Flight ? !v->scriptFlight : !playingRecording(p.car)) p.trip=Trip::None;
			return;
		}
		if (v->scriptFlight || playingRecording(p.car)) return;
		if (p.trip==Trip::Escort || (p.trip!=Trip::None && p.goalCommand==0x06E1 &&
		                            p.mission!=1 && !scm::coordinateMission(p.mission))) {
			updateCarMission(p,id,ms);
			return;
		}
		if (v->held() || (v->cruiseSet && !v->cruiseLimit)) return;
		if (p.trip == Trip::None) {
			if (!v->scriptDriver) veh::scriptDrive(id, 0, 0, 0);
			return;
		}
		if (p.goalCommand==0x0751) {
			float x,y,z;
			if (isCharDead(p.threat) || !world::shareArea(p.area,charArea(p.threat)) ||
			    !getCharPos(p.threat,x,y,z)) { carIdle(p.car); return; }
			const float dx=v->pos[0]-x, dy=v->pos[1]-y;
			const float dist=sqrtf(dx*dx+dy*dy);
			if (dist>=p.fleeRadius) { carIdle(p.car); return; }
			const float ux=dist>.01f ? dx/dist : v->fwd[0], uy=dist>.01f ? dy/dist : v->fwd[1];
			veh::scriptDrive(id,v->pos[0]+ux*25.f,v->pos[1]+uy*25.f,p.driveSpeed);
			p.trip=Trip::Drive;
			return;
		}
		const bool wander=p.goalCommand==0x05D2 || (p.goalCommand==0x06E1 && p.mission==1);
		if (wander && p.trip==Trip::Drive && !veh::wanderLinkOpen(id)) {
			veh::scriptDrive(id,0,0,0);
			p.trip=Trip::Board;
			p.goalTimeout=0;
		}
		if (wander && (p.trip == Trip::Board || !veh::scriptMoving(id))) {
			// Road cells load asynchronously. Retry at most twice a second.
			if (p.goalTimeout > 0 && (p.goalTimeout -= ms) > 0) return;
			if (!veh::wanderTarget(id, p.trip == Trip::Board, p.gx, p.gy)) {
				veh::scriptDrive(id, 0, 0, 0);
				p.goalTimeout = 500;
				return;
			}
			p.trip = Trip::Board;
		}
		const float dx = p.gx - v->pos[0], dy = p.gy - v->pos[1];
		const float distance = sqrtf(dx * dx + dy * dy);
		const bool coords=p.goalCommand==0x06E1 && scm::coordinateMission(p.mission);
		const bool destination=p.goalCommand==0x05D1 || p.goalCommand==0x0704 || coords;
		const float cutoff=v->directSet ? v->directDistance : 18.f;
		if (p.trip == Trip::Board) {
			float rx,ry;
			p.roadLeg = !wander && (destination || v->directSet) &&
			            p.driveMode!=scm::DriveMode::Straightline && !(coords && p.mission==13) && veh::approachRoad(id,p.gx,p.gy,rx,ry,cutoff);
			if (p.roadLeg) {
				veh::scriptDrive(id,rx,ry,p.driveSpeed,p.driveMode==scm::DriveMode::Racing ? p.driveMode : scm::DriveMode::Normal);
				p.trip = Trip::Drive;
				p.bestDistance = distance;
				p.waitMs = 6000;
				return;
			}
			// An unavailable link must not turn into a forbidden direct leg.
			if (v->avoidTransitions && !wander &&
			    zones::cityAt(v->pos[0],v->pos[1],v->pos[2])!=zones::cityAt(p.gx,p.gy,p.gz)) {
				veh::scriptDrive(id,0,0,0);
				p.trip=Trip::None;
				return;
			}
			// Leave room beyond the bonnet for the final walk from the door.
			const float offset = p.goalCommand == 0x0603 ? 3.f / fmaxf(distance, 3.f) : 0.f;
			veh::scriptDrive(id, p.gx - dx * offset, p.gy - dy * offset, p.driveSpeed,p.driveMode);
			p.trip = Trip::Drive;
			p.bestDistance = distance;
			p.waitMs = 6000;
		} else if (p.trip == Trip::Drive) {
			if (p.roadLeg && (!veh::scriptMoving(id) || distance <= cutoff)) {
				p.trip = Trip::Board;
				return;
			}
			if (distance < p.bestDistance - 0.5f) {
				p.bestDistance = distance;
				p.waitMs = 6000;
			}
			if (veh::scriptMoving(id) && (p.waitMs -= ms) > 0) return;
			if (p.waitMs <= 0) {
				veh::scriptDrive(id, 0, 0, 0);
				if (wander) {
					p.trip=Trip::Board;
					p.goalTimeout=500;
					return;
				}
			}
			if (coords && scm::parkingMission(p.mission) && distance<=1.f) {
				setCarHeading(p.car,p.lookHeading);
				veh::holdPosition(id);
				veh::get(id)->handbrake=true;
			}
			if (p.goalCommand == 0x0603) {
				p.trip = Trip::Exit;
				taskLeaveCar(actor, p.car);
			} else p.trip = Trip::None;
		}
	}

	void clearPassengers(int car) {
		if (doesCarExist(car)) {
			auto& v=*veh::get(s_cars[car-1]);
			v.temporary={}; v.scriptDisabled=false;
			v.scriptAlpha=255;
			v.scriptThrottle=-1;
		}
		for (int i=0; i<MAX_SCRIPT_CARS; ++i)
			if (i+1 == car || s_flights[i].car == car) cancelFlight(i);
		for (ScriptPed& p : s_peds) {
			if (!p.used) continue;
			// Deletion, release and pool eviction can all recycle the handle.
			if ((p.trip == Trip::Escort || (p.trip!=Trip::None && p.goalCommand==0x06E1)) &&
			    p.escortCar == car) endEscort(p);
			if ((p.driveBy || (p.hasGoal && scm::AimOrder::handles(p.goalCommand))) && p.aim.car==car) p.aim.car=-1;
			if (p.hasGoal && p.goalCommand==0x0772 && p.threat==car) p.threat=0;
			if (p.waitingCar == car) p.waitingCar = 0;
			if (p.car==car && p.trafficPassenger) deleteChar(100+int(&p-s_peds));
			else if (p.car == car) detach(p);
		}
	}
	void forgetThreat(int handle) {
		if (s_playerGoal.op==0x0639 && s_playerGoal.target==handle) s_playerGoal.op=0;
		for (int i=0; i<MAX_SCRIPT_CARS; ++i)
			if (s_flights[i].actor == handle) cancelFlight(i);
		for (auto& p:s_peds)
			if (p.used && (p.driveBy || (p.hasGoal && scm::AimOrder::handles(p.goalCommand))) && p.aim.actor==handle)
				p.aim.actor=-1;
		for (auto& p : s_peds)
			if (p.used && (p.hasGoal || p.trip!=Trip::None) && p.threat == handle &&
			    (p.goalCommand == 0x0639 || p.goalCommand == 0x0635 || p.goalCommand == 0x05DD || p.goalCommand == 0x06A8 ||
			     (p.goalCommand==0x06E1 && (p.mission==54 || p.mission==55)) ||
			     p.goalCommand==0x05D9 || p.goalCommand==0x05DB || p.goalCommand==0x0751 ||
			     p.goalCommand==0x0850 || p.goalCommand==0x0859 || p.goalCommand==0x06E4))
				p.threat = 0; // never follow a new actor reusing this slot
	}
	void deleteChar(int handle) override {
		radar::script().detach(Radar::Char, handle);
		forgetThreat(handle);
		vm().entityRemoved(scm::Parent::Char, handle);
		objects.detachChildren(scm::Parent::Char, handle);
		vm().groups().detach(handle);
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS) {
			ScriptPed& p = s_peds[handle - 100];
			if (p.used) detach(p);
			if (p.used && p.worldPed >= 0) peds::removeScriptPed(p.worldPed, false);
			p.used = false;
			p.worldPed = -1;
		}
	}
	void releaseChar(int handle) override {
		radar::script().detach(Radar::Char, handle);
		forgetThreat(handle);
		vm().entityRemoved(scm::Parent::Char, handle);
		objects.detachChildren(scm::Parent::Char, handle);
		vm().groups().detach(handle);
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS) {
			ScriptPed& p = s_peds[handle - 100];
			if (p.used) detach(p);
			if (p.used && p.worldPed >= 0) peds::removeScriptPed(p.worldPed, true);
			p.used = false;
			p.worldPed = -1;
		}
	}
	bool doesCharExist(int handle) override {
		if (handle == 1) return !rules().playerRemoved;
		return handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used;
	}
	bool isCharDead(int handle) override {
		if (handle == 1) return isPlayerDead();
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS) {
			ScriptPed& p = s_peds[handle - 100];
			if (!p.used) return true;
			float wx, wy, wz, wh, whp;
			if (p.worldPed >= 0 && peds::getScriptPed(p.worldPed, wx, wy, wz, wh, whp)) {
				p.health = (int)whp;
				return whp <= 0.0f;
			}
			return p.health <= 0;
		}
		return true;
	}
	bool getCharPos(int handle, float& x, float& y, float& z) override {
		if (handle == 1) { getPlayerPos(x, y, z); return true; }
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used) {
			ScriptPed& p = s_peds[handle - 100];
			if (p.stage == Stage::Seated) return getCarPos(p.car, x, y, z);
			float wh, whp;
			if (p.worldPed >= 0 && peds::getScriptPed(p.worldPed, p.x, p.y, p.z, wh, whp)) {
				p.heading = wh * RAD_TO_DEG;
				p.health = (int)whp;
			}
			x = p.x; y = p.y; z = p.z;
			return true;
		}
		x = y = z = 0.0f;
		return false;
	}
	void setCharPos(int handle, float x, float y, float z) override {
		if (handle == 1) { setPlayerPos(x, y, z); return; }
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used) {
			ScriptPed& p = s_peds[handle - 100];
			p.waitingCar = 0;
			detach(p);
			p.x = x; p.y = y; p.z = z;
			if (p.worldPed >= 0) peds::setScriptPedPos(p.worldPed, x, y, z);
			if (p.collisionLoad.mode == scm::CollisionLoad::Request) {
				p.collisionLoad = {};
				loadCharCollision(handle, true);
			}
		}
	}
	float getCharHeading(int handle) override {
		if (handle == 1) return getPlayerHeading();
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used) {
			ScriptPed& p = s_peds[handle - 100];
			float wx, wy, wz, wh, whp;
			if (p.worldPed >= 0 && peds::getScriptPed(p.worldPed, wx, wy, wz, wh, whp))
				p.heading = wh * RAD_TO_DEG;
			return p.heading;
		}
		return 0.0f;
	}
	void setCharHeading(int handle, float deg) override {
		if (handle == 1) { setPlayerHeading(deg); return; }
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used) {
			ScriptPed& p = s_peds[handle - 100];
			p.heading = deg;
			if (p.worldPed >= 0) peds::setScriptPedHeading(p.worldPed, deg * DEG_TO_RAD);
		}
	}
	int getCharHealth(int handle) override {
		if (handle == 1) return getPlayerHealth();
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used) {
			ScriptPed& p = s_peds[handle - 100];
			float wx, wy, wz, wh, whp;
			if (p.worldPed >= 0 && peds::getScriptPed(p.worldPed, wx, wy, wz, wh, whp))
				p.health = (int)whp;
			return p.health;
		}
		return 0;
	}
	void changeAttitude(int actor, int value, int to, bool clear) override {
		if (actor < 100 || !doesCharExist(actor)) return;
		auto& p = s_peds[actor - 100];
		if (vm().relationships().changeActor(p.attitudes, p.pedType, to, value, clear) && p.worldPed >= 0)
			peds::refreshAcquaintances(p.worldPed);
	}
	void setCharRules(int handle, uint16_t mask, uint16_t bits) override {
		if (handle < 100 || !doesCharExist(handle)) return;
		auto& p = s_peds[handle - 100];
		p.rules.set(mask, bits);
		if (!p.rules.canDrown()) p.air={};
		if (p.worldPed >= 0) peds::setScriptRules(p.worldPed, p.rules);
	}
	void setCarRules(int handle, uint16_t mask, uint16_t bits) override {
		if (!doesCarExist(handle)) return;
		auto* v=veh::get(s_cars[handle - 1]);
		const auto old=v->rules.flags;
		v->rules.set(mask, bits);
		if (old & ~v->rules.flags & scm::EntityRules::NoRolloverDamage) wakeCar(handle);
		if (mask & bits & scm::EntityRules::Watertight)
			for (auto& p:s_peds) if (p.used && p.car==handle) p.air={};
	}
	void setMaxHealth(int handle, int hp) override {
		if (hp <= 0 || !doesCharExist(handle)) return;
		if (handle == 1) {
			player::g.maxHealth = float(hp);
			player::g.health = fminf(player::g.health,player::g.maxHealth);
			return;
		}
		auto& p = s_peds[handle-100];
		p.state.maxHealth = hp;
		float x,y,z,heading,health;
		if (p.worldPed >= 0 && peds::getScriptPed(p.worldPed,x,y,z,heading,health)) {
			if (health > hp) peds::setScriptPedHealth(p.worldPed,float(hp));
			p.health = int(p.state.cappedHealth(health));
		} else if (p.health > hp) p.health = hp;
	}
	void setCharHealth(int handle, int hp) override {
		if (handle == 1) { setPlayerHealth(hp > player::g.maxHealth ? (int)player::g.maxHealth : hp); return; }
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used) {
			ScriptPed& p = s_peds[handle - 100];
			if (p.state.maxHealth && hp > p.state.maxHealth) hp = p.state.maxHealth;
			p.health = hp;
			if (p.worldPed >= 0) peds::setScriptPedHealth(p.worldPed, (float)hp);
		}
	}
	ScriptPed* inventoryActor(int h) {
		return h>=100 && doesCharExist(h) ? &s_peds[h-100] : nullptr;
	}
	void giveCharWeapon(int h,int type,int amount) override {
		if (h==1) { giveWeapon(type,amount); return; }
		if (auto* p=inventoryActor(h)) {
			auto& inv=p->state.inventory;
			inv.give(type,amount);
			if (p->worldPed>=0) peds::setScriptPedWeapon(p->worldPed,inv.selected);
		}
	}
	void setCharWeapon(int h,int type) override {
		if (h==1) { player::selectWeapon(type); return; }
		auto* p=inventoryActor(h);
		if (!p || !p->state.inventory.has(type)) return;
		p->state.inventory.selected=type;
		if (p->worldPed>=0) peds::setScriptPedWeapon(p->worldPed,type);
	}
	int getCharWeapon(int h) override {
		if (h==1) return player::g.weaponType;
		const auto* p=inventoryActor(h);
		return p ? p->state.inventory.selected : 0;
	}
	bool hasItem(int h,int type) override {
		if (h==1) return player::ownsWeapon(type);
		const auto* p=inventoryActor(h);
		return p && p->state.inventory.has(type);
	}
	int weaponInSlot(int h,int slot) override {
		if (h==1) return player::weaponInSlot(slot);
		const auto* p=inventoryActor(h);
		return p ? p->state.inventory.at(slot) : 0;
	}
	void setCharAmmo(int h,int type,int value) override {
		if (h==1) player::setAmmo(type,value);
		else if (auto* p=inventoryActor(h)) p->state.inventory.setAmmo(type,value);
	}
	void removeCharWeapon(int h,int type) override {
		if (h==1) { player::removeWeapon(type); return; }
		if (auto* p=inventoryActor(h)) {
			p->state.inventory.remove(type);
			if (p->worldPed>=0) peds::setScriptPedWeapon(p->worldPed,p->state.inventory.selected);
		}
	}
	int language() override { return FrontEndMenuManager.m_nPrefsLanguage == eLanguage::SPANISH ? 4 : 0; }
	int cityAt(float x,float y,float z) override { return zones::cityAt(x,y,z); }
	bool inZone(const char* label,float x,float y,float z,bool info) override {
		return zones::contains(label,x,y,z,info);
	}
	void zoneName(float x,float y,float z,bool info,char out[8]) override {
		zones::scriptName(x,y,z,info,out);
	}
	int gangZoneIndex(const char* label) override {
		int16_t bounds[4];
		return zones::findInfo(label,bounds);
	}
	peddata::Zone* gangZones(int& count) override { return peddata::zoneTable(count); }
	int populationZone(float x,float y) override {
		const auto* zone = peddata::zoneAt(x,y);
		return zone ? zone->popType : 5;
	}
	void refreshPopulation(bool reset) override {
		if (reset) peddata::resetScriptZones();
		peds::refreshPopulation();
	}
	void attachModelAnimation(int id,const char* block) override { pedmodel::attachAnimation(id,block); }
	void eatShopMeal(int health, bool calories) override {
		player::eatMeal(float(health));
		if (calories) setFloatStat(21, player::g.fat + health);
	}
	bool grantShopItem(int id, int quantity) override {
		player::giveWeapon(id,quantity);
		return player::ownsWeapon(id);
	}
	bool highFade() override { return player::g.highFade; }
	void buildClothes(const scm::Clothes& clothes) override {
		const auto face = clothes.parts[1].texture;
		if (face == scm::Clothes::key("highfade")) player::g.highFade = true;
		if (face == scm::Clothes::key("player_face")) player::g.highFade = false;
		cj::applyClothes(clothes);
	}
	int getCharWeaponAmmo(int h,int type) override {
		if (h==1) return player::weaponAmmo(type);
		const auto* p=inventoryActor(h);
		return p ? p->state.inventory.ammo(type) : 0;
	}
	bool passengerBusy(int handle) override {
		if (handle == 1) return player::vehicleTransition();
		if (handle < 100 || !doesCharExist(handle)) return false;
		const auto& p = s_peds[handle - 100];
		return p.waitingCar || (p.car && p.stage != Stage::Seated);
	}
	bool walkingToGoal(int handle) override {
		if (handle==1) return s_playerGoal.op!=0;
		return handle >= 100 && doesCharExist(handle) && (s_peds[handle - 100].hasGoal || s_peds[handle - 100].trip != Trip::None);
	}
	bool hookActor(int actor) override {
		if (actor<100 || !doesCharExist(actor)) return false;
		const auto& p=s_peds[actor-100];
		return !p.held() && !p.car && !p.waitingCar && p.trip==Trip::None && !isCharDead(actor) && actorVisible(actor);
	}
	void mountChanged(int actor, bool attached) override {
		if (actor == 1) {
			if (attached) player::beginScriptMount();
			return;
		}
		if (!doesCharExist(actor)) return;
		auto& p = s_peds[actor - 100];
		if (attached) {
			detach(p);
			p.waitingCar = 0;
			p.trip = Trip::None;
			p.hasGoal = false;
			ensureActor(p);
		}
		if (p.worldPed >= 0) {
			peds::mountScriptPed(p.worldPed, attached);
			peds::freezeScriptPed(p.worldPed, attached || p.held());
		}
	}
	void placeMounted(int actor, float x, float y, float z, float heading) override {
		if (actor == 1) {
			player::g.x = x; player::g.y = y; player::g.z = z;
			player::g.heading = heading * DEG_TO_RAD;
			return;
		}
		auto& p = s_peds[actor - 100];
		p.x = x; p.y = y; p.z = z; p.heading = heading;
		if (p.worldPed < 0) {
			ensureActor(p);
			if (p.worldPed >= 0) {
				peds::mountScriptPed(p.worldPed, true);
				peds::freezeScriptPed(p.worldPed, true);
			}
		}
		if (p.worldPed >= 0) {
			peds::setScriptPedPos(p.worldPed, x, y, z);
			peds::setScriptPedHeading(p.worldPed, heading * DEG_TO_RAD);
		}
	}
	void freezeChar(int handle, bool frozen) override {
		if (handle < 100 || !doesCharExist(handle)) return;
		auto& p = s_peds[handle - 100];
		p.frozen = frozen;
		if (p.worldPed >= 0) peds::freezeScriptPed(p.worldPed, p.held() || mountFor(handle));
	}
	void loadCharCollision(int handle, bool enabled) override {
		if (handle == 1) { player::loadCollision(enabled); return; }
		if (!doesCharExist(handle)) return;
		auto& p = s_peds[handle - 100];
		float x, y, z;
		if (enabled && p.collisionLoad.frames) return;
		p.collisionLoad.begin(enabled, enabled);
		if (enabled && (p.car || p.hidden || !p.activeArea() ||
		    !getCharPos(handle,x,y,z) || !col::entityPending(x,y,z,p.collisionLoad.ticket)))
			p.collisionLoad.tick(false);
		freezeChar(handle, p.frozen);
	}
	bool charWaitingCollision(int handle) override {
		if (!doesCharExist(handle)) return false;
		if (handle == 1) return player::waitingCollision();
		const auto& p = s_peds[handle - 100];
		return !p.car && !p.hidden && p.activeArea() && p.collisionLoad.frames;
	}
	void loadCarCollision(int car, bool enabled) override {
		if (!doesCarExist(car)) return;
		veh::loadCollision(s_cars[car - 1], enabled);
	}
	bool carWaitingCollision(int car) override {
		return doesCarExist(car) && veh::waitingForCollision(s_cars[car - 1]);
	}
	void lookDirection(int actor, float dx, float dy, float dz) override {
		if (!doesCharExist(actor)) return;
		int yaw = 0;
		if ((dx || dy) && fabsf(dx) < 524288.f && fabsf(dy) < 524288.f) {
			const float heading = getCharHeading(actor);
			if (!isfinite(heading) || fabsf(heading) > 1000000.f) return;
			const float angle = trig::atan2(-dx, dy) - heading * DEG_TO_RAD;
			yaw = ((int)(angle * 5215.19f) + 16384) & 32767;
			yaw -= 16384;
			if (yaw > 6372) yaw = 6372; // 70 degrees
			if (yaw < -6372) yaw = -6372;
		}
		int pitch = 0;
		if (dz && fabsf(dz)<524288.f && fabsf(dx)<524288.f && fabsf(dy)<524288.f) {
			pitch = int(trig::atan2(dz, sqrtf(dx*dx + dy*dy)) * 5215.19f);
			if (pitch > 3186) pitch = 3186; // 35 degrees
			if (pitch < -3186) pitch = -3186;
		}
		if (actor == 1) {
			cj::scriptTrack().headYaw = yaw;
			cj::scriptTrack().headPitch = pitch;
		} else {
			const int idx = s_peds[actor - 100].worldPed;
			if (idx >= 0) peds::setHeadAngles(idx, yaw, pitch);
		}
	}
	void taskRecover(int actor, int op, bool front, float dx, float dy, int ms) override {
		if (isCharDead(actor) || charInAnyCar(actor) || jumping(actor) ||
		    !(fabsf(dx) < 524288.f && fabsf(dy) < 524288.f)) return;
		const int ticks = ms < 0 ? -1 : (int)(((int64_t)ms * 60 + 999) / 1000);
		if (actor == 1) {
			player::scriptRecover(op, front, dx, dy, ticks);
			return;
		}
		if (actor<100 || !doesCharExist(actor)) return;
		auto& p = s_peds[actor - 100];
		if (p.held()) return;
		taskClear(actor);
		if (dx || dy) setCharHeading(actor, trig::atan2(-dx, dy) * RAD_TO_DEG);
		ensureActor(p);
		if (p.worldPed>=0) peds::scriptRecover(p.worldPed, op, front, ticks);
		else if (p.restoring && !p.hidden && p.activeArea()) {
			// Let a recorded sequence wait for the model, without hanging on a bad asset.
			p.pendingRecovery=op;
			p.recoveryFront=front;
			p.recoveryHold=ticks;
			p.recoveryWait=240;
		}
	}
	int recoveryTask(int actor) override {
		if (actor == 1) return player::rollingFromCar() ? 0x0622 : player::recoveryTask();
		if (!doesCharExist(actor)) return 0;
		if (actor<100) return 0;
		const auto& p=s_peds[actor-100];
		return p.worldPed>=0 ? peds::recoveryTask(p.worldPed) : p.pendingRecovery;
	}
	void taskJump(int actor, bool) override {
		if (isCharDead(actor) || charInAnyCar(actor) || jumping(actor)) return;
		if (actor == 1) {
			cj::scriptTrack().stop();
			player::scriptJump();
		} else {
			auto& p = s_peds[actor - 100];
			if (p.held()) return;
			ensureActor(p);
			if (p.worldPed < 0) return;
			taskClear(actor);
			peds::scriptJump(p.worldPed);
		}
	}
	bool jumping(int actor) override {
		if (actor == 1) return player::jumping();
		if (!doesCharExist(actor)) return false;
		const int idx = s_peds[actor - 100].worldPed;
		return idx >= 0 && peds::jumping(idx);
	}
	bool inAir(int actor) override {
		if (actor == 1) return player::inAir();
		if (!doesCharExist(actor)) return false;
		const int idx = s_peds[actor - 100].worldPed;
		return idx >= 0 && peds::inAir(idx);
	}
	void taskDie(int actor, bool immediate) override {
		if (!doesCharExist(actor)) return;
		if (actor == 1) {
			cj::scriptTrack().stop();
			setPlayerHealth(0);
			return;
		}
		auto& p = s_peds[actor - 100];
		if (p.stage==Stage::Seated && p.state.combat.dieInCar && !isCarDead(p.car)) {
			p.trip=Trip::None;
			p.hasGoal=false;
			setCharHealth(actor,0);
			return;
		}
		detach(p);
		ensureActor(p);
		p.hasGoal = false;
		p.waitingCar = 0;
		p.trip = Trip::None;
		p.health = 0;
		if (p.worldPed >= 0) peds::scriptDie(p.worldPed, immediate);
	}
	void toggleDuck(int actor, bool on) override {
		if (!doesCharExist(actor) || (on && (isCharDead(actor) || charInAnyCar(actor)))) return;
		if (actor == 1) player::scriptCrouch(on);
		else {
			auto& p = s_peds[actor - 100];
			if (on && (p.car || p.waitingCar || p.state.combat.noDuck)) return;
			p.state.duckRequested = on;
		}
		if (!on) {
			if (auto* t = track(actor)) t->stopDuck();
		}
	}
	bool ducking(int actor) override {
		if (isCharDead(actor) || charInAnyCar(actor)) return false;
		return walkActive(actor,0x0634) || scm::Host::ducking(actor);
	}
	scm::Combat* actorCombat(int actor) override {
		return actor>=100 && doesCharExist(actor) ? &s_peds[actor-100].state.combat : nullptr;
	}
	bool projectileIn(const scm::FireRegion& box) override { return weaponmodel::projectileIn(box); }
	bool shooting(int actor) override {
		if (isCharDead(actor)) return false;
		return actor==1 ? player::g.fired : peds::shooting(s_peds[actor-100].worldPed);
	}
	ScriptPed* beginAim(int actor, int command, int ms) {
		if (actor<100 || isCharDead(actor) || charInAnyCar(actor)) return nullptr;
		taskClear(actor);
		taskStand(actor,-1);
		auto& p=s_peds[actor-100];
		p.hasGoal=true;
		p.goalCommand=command;
		p.goalTimeout=ms;
		// Queue samples while the actor turns, before the first fire event.
		const auto& inv=p.state.inventory;
		if (inv.ammo(inv.selected)>0) aeweapon::prepare(inv.selected);
		return &p;
	}
	void taskAimOrder(int actor,int op,const scm::AimOrder& q) override {
		if (actor<100 || isCharDead(actor) || q.actor==actor ||
		    (q.actor && isCharDead(q.actor)) || (q.car && isCarDead(q.car))) return;
		auto& p=s_peds[actor-100];
		if (op==0x0713) {
			if (!p.car || p.stage!=Stage::Seated || p.car==q.car) return;
			p.driveBy=true;
		} else if (!beginAim(actor,op,q.ms)) return;
		p.aim=q;
		if (!p.driveBy) p.lookPhase=0;
	}
	void updateAimOrder(ScriptPed& p,int actor,int ms) {
		auto& q=p.aim;
		const bool seated=p.driveBy;
		const int op=seated ? 0x0713 : p.goalCommand;
		float x,y,z,tx=q.point[0],ty=q.point[1],tz=q.point[2];
		if ((!seated && p.goalTimeout>=0 && (p.goalTimeout-=ms)<=0) || isCharDead(actor) ||
		    (seated && (!p.car || p.stage!=Stage::Seated || isCarDead(p.car))) ||
		    !getCharPos(actor,x,y,z) ||
		    (q.actor && (isCharDead(q.actor) || charArea(actor)!=charArea(q.actor) || !getCharPos(q.actor,tx,ty,tz))) ||
		    (q.car && (isCarDead(q.car) || !getCarPos(q.car,tx,ty,tz)))) {
			if (seated) p.driveBy=false;
			else taskStand(actor,0);
			return;
		}
		if (p.worldPed<0 && !seated) {
			ensureActor(p);
			if (p.worldPed>=0) peds::clearScriptPedTasks(p.worldPed,INT32_MAX);
		}
		const float dx=tx-x,dy=ty-y,d2=dx*dx+dy*dy;
		const bool pursue=op==0x07A3 || op==0x07A5 || op==0x0672 || op==0x0634;
		bool walking=false;
		if (q.moving || pursue) {
			const float gx=pursue ? tx : q.point[0],gy=pursue ? ty : q.point[1],gz=pursue ? tz : q.point[2];
			const float radius=q.moving ? fmaxf(.5f,q.radius) : 12.f;
			const float distance=(gx-x)*(gx-x)+(gy-y)*(gy-y);
			walking=distance>radius*radius;
			if (walking) {
				const int mode=q.moving && op!=0x07A3 ? q.mode : 6;
				if (p.worldPed<0) {
					const float step=fminf(1.f,ms*(mode>=6 ? .005f : .003f)/sqrtf(distance));
					p.x+=(gx-x)*step; p.y+=(gy-y)*step;
				} else if (!p.lookPhase || !peds::scriptWalking(p.worldPed) ||
				           fabsf(gx-p.gx)+fabsf(gy-p.gy)>.5f) {
					peds::setScriptPedGoal(p.worldPed,gx,gy,gz,mode,false);
					p.gx=gx; p.gy=gy; p.lookPhase=1;
				}
			} else if (!pursue) { taskStand(actor,0); return; }
			else if (p.lookPhase) {
				if (p.worldPed>=0) peds::clearScriptPedTasks(p.worldPed,INT32_MAX);
				p.lookPhase=0;
			}
		}
		tx+=q.offset[0]; ty+=q.offset[1]; tz+=q.offset[2];
		if (!walking && !seated && (tx!=x || ty!=y)) setCharHeading(actor,atan2f(x-tx,ty-y)*RAD_TO_DEG);
		if (p.worldPed<0) return;
		auto& inv=p.state.inventory;
		if (q.fire && q.ms<0 && !q.moving && inv.ammo(inv.selected)<=0) {
			if (seated) p.driveBy=false;
			else taskStand(actor,0);
			return;
		}
		const int count=inv.ammo(inv.selected);
		const int target=q.actor==1 ? -2 : q.actor ? s_peds[q.actor-100].worldPed : -1;
		const bool range=p.state.combat.ignoreRange || !seated || q.radius<=0 || d2<=q.radius*q.radius;
		const int delay=seated && q.mode>0 ? 65-(q.mode>100 ? 100 : q.mode)*3/5 : 0;
		bool hit=false;
		if (!peds::scriptAim(p.worldPed,tx,ty,tz,q.fire && count>0 && range && ms>0,
		                     target,&hit,delay,op==0x0634)) return;
		inv.setAmmo(inv.selected,count-1);
		if (hit && q.car) {
			auto* v=veh::get(s_cars[q.car-1]);
			if (!v || v->status==veh::STATUS_WRECKED || v->health<=0.f ||
			    !scm_host::rules().allowsCar(v->rules,scm::EntityRules::proofFor(inv.selected))) return;
			v->playerCausePlusOne=0;
			auto& history=scm_host::vm().damage;
			history.record(scm::Parent::Car,q.car,scm::Parent::Char,actor);
			history.setCause(scm::Parent::Car,q.car,inv.selected);
			if (v->health<=40) veh::blowUp(s_cars[q.car-1]);
			else setCarHealth(q.car,int(v->health)-40);
		}
	}
	void taskAim(int actor,int target,int ms) override {
		if (actor==target || isCharDead(target)) return;
		if (auto* p=beginAim(actor,0x0635,ms)) p->threat=target;
	}
	void taskShootPoint(int actor,float x,float y,float z,int ms) override {
		if (auto* p=beginAim(actor,0x0668,ms)) {
			p->gx=x; p->gy=y; p->gz=z;
		}
	}
	void taskLook(int actor, int ms) override {
		if (actor < 100 || actor >= 100 + MAX_SCRIPT_PEDS || isCharDead(actor) || charInAnyCar(actor)) return;
		taskClear(actor);
		taskStand(actor, -1);
		auto& p = s_peds[actor - 100];
		p.goalCommand = 0x05C9;
		p.hasGoal = true;
		p.goalTimeout = ms;
		p.lookHeading = getCharHeading(actor);
		p.lookPhase = 0;
	}
	void taskOffset(int actor, int target, int ms, float radius, float angle) override {
		if (actor < 100 || actor == target || isCharDead(actor) || isCharDead(target) ||
		    charInAnyCar(actor) || !isfinite(radius) || !isfinite(angle)) return;
		taskClear(actor);
		auto& p = s_peds[actor-100];
		p.hasGoal = true;
		p.follow = {};
		p.goalCommand = 0x06A8;
		p.goalTimeout = ms;
		p.threat = target;
		p.fleeRadius = radius;
		p.lookHeading = angle;
		p.lookPhase = 0;
	}
	void taskApproach(int actor,int op,int target,int ms,float radius) override {
		if (actor<100 || isCharDead(actor) || charInAnyCar(actor) ||
		    (op==0x0772 ? isCarDead(target) : actor==target || isCharDead(target))) return;
		taskClear(actor);
		auto& p=s_peds[actor-100];
		p.follow={};
		p.goalCommand=op;
		p.hasGoal=true;
		p.goalTimeout=ms;
		p.threat=target;
		p.fleeRadius=radius;
		p.lookPhase=0;
	}
	// CTaskComplexFleeAnyMeans. Reserve a temporary ride for unclaimed
	// traffic. The original driver stays in the car until the door opens.
	bool escapeRide(ScriptPed& p,int actor,float x,float y,float z) {
		if (p.car && p.seat!=peds::DRIVER_SEAT) return false;
		int car=p.car, candidate=-1, slot=-1;
		if (!car && p.escapeRange>0 && !p.area && p.activeArea()) {
			car=nearbyDriverCar(actor,x,y,z,p.escapeRange,-1,true);
			if (!car && p.worldPed>=0) {
				float best=p.escapeRange*p.escapeRange;
				for (int i=0;i<MAX_SCRIPT_CARS;++i) if (s_cars[i]<0) slot=i;
				for (int id=0;slot>=0 && id<veh::MAX;++id) {
					const auto* v=veh::get(id);
					if (!v || v->scriptOwned || v->scriptDriver || v->playerOwned || player::vehicleId()==id ||
					    v->type!=vehdata::VEH_CAR || v->status!=veh::STATUS_PHYSICS || !v->inArea(p.area) ||
					    v->hidden || v->held() || v->inWater || v->health<=250 || v->up[2]<.5f ||
					    v->policePursuit || veh::isPatrolCar(v->modelId) || v->mods.engineBroken ||
					    !v->access.canEnter(false) || !vehmdl::ready(v->model) || fabsf(v->speedFwd)>.06f ||
					    fabsf(v->pos[2]-z)>2.5f || (v->npcDriver && !veh::roadTraffic(id))) continue;
					const float dx=v->pos[0]-x,dy=v->pos[1]-y,d=dx*dx+dy*dy;
					if (d>=best) continue;
					bool reserved=false;
					for (int ref:s_cars) if (ref==id) { reserved=true; break; }
					if (!reserved) { best=d; candidate=id; }
				}
				if (candidate>=0) {
					s_cars[slot]=candidate;
					s_refs[slot]=CarRef::Ride;
					veh::get(candidate)->scriptOwned=true;
					car=slot+1;
				}
			}
		}
		if (!car) return false;
		const int remaining=p.goalTimeout;
		if (!beginTrip(actor,car,x,y,z,10.f,0,0x0751,candidate>=0)) {
			if (candidate>=0) {
				veh::get(candidate)->scriptOwned=false;
				s_refs[slot]=CarRef::Mission;
				s_cars[slot]=-1;
			}
			return false;
		}
		p.goalTimeout=remaining;
		p.approachMode=6;
		return true;
	}
	void taskEscape(int actor,int op,int threat,float x,float y,float z,float radius,int ms,float carRange,
	                bool shoot=false,int burst=0,int cooldown=0) override {
		const bool point=op==0x05DA || op==0x05DC;
		if (actor<100 || isCharDead(actor) || !isfinite(radius) ||
		    (!point && (actor==threat || isCharDead(threat) ||
		     !world::shareArea(charArea(actor),charArea(threat)) || !getCharPos(threat,x,y,z)))) return;
		auto& p=s_peds[actor-100];
		if (charInAnyCar(actor) && (op!=0x0751 || p.seat!=peds::DRIVER_SEAT)) return;
		float px,py,pz;
		if (!getCharPos(actor,px,py,pz)) return;
		taskClear(actor);
		const float dx=px-x, dy=py-y;
		if (radius<=0 || !ms || dx*dx+dy*dy>=radius*radius) return;
		p.goalCommand=op;
		p.goalTimeout=ms;
		p.threat=threat;
		p.gx=x; p.gy=y; p.gz=z;
		p.fleeRadius=radius;
		if (op==0x0751) {
			p.escapeRange=fmaxf(0.f,carRange);
			p.escapeRetry=500;
			p.escapePhase=0;
			p.burstMs=shoot && burst>0 ? (burst>65535 ? 65535 : burst) : 0;
			p.cooldownMs=cooldown>0 ? (cooldown>65535 ? 65535 : cooldown) : 0;
			if (escapeRide(p,actor,px,py,pz) || p.car) return;
		}
		p.hasGoal=true;
	}
	void taskFlee(int actor, int threat, float radius, int ms) override {
		taskEscape(actor,0x05DD,threat,0,0,0,radius,ms,0);
	}
	// CTaskComplexGoToChar / GoToCharOffset / WalkAlongsidePed.
	void approachStep(ScriptPed& p,int actor,int ms,float x,float y,float z,float tx,float ty,float tz) {
		const int op=p.goalCommand;
		const bool car=op==0x0772, alongside=op==0x0859, trail=op==0x0850;
		const bool flat=p.state.ignoreNodeHeight;
		auto& follow=p.follow;
		float radius=op==0x05D9 ? fmaxf(.75f,p.fleeRadius) : p.fleeRadius;
		if (car) {
			const auto& v=*veh::get(s_cars[p.threat-1]);
			if (!world::shareArea(p.area,v.area)) { taskStand(actor,0); return; }
			const float dx=x-tx,dy=y-ty;
			if (dx*dx+dy*dy>radius*radius && vehmdl::ready(v.model)) {
				const auto* m=vehmdl::get(v.model);
				const float from[]={x,y,tz};
				float local[3],dest[3];
				veh::toLocal(v,from,local);
				scm::carApproach(local[0],local[1],m->bmin,m->bmax);
				local[2]=0;
				veh::toWorld(v,local,dest);
				tx=dest[0]; ty=dest[1]; tz=dest[2];
				radius=.42f;
			}
		} else if (!world::shareArea(p.area,charArea(p.threat))) {
			taskStand(actor,0);
			return;
		} else if (trail) {
			follow.next(x,y,z,flat,tx,ty,tz);
			if (follow.count>1) radius=.45f;
		} else if (op==0x06A8) {
			const float a=(getCharHeading(p.threat)+p.lookHeading)*DEG_TO_RAD;
			tx-=sinf(a)*p.fleeRadius;
			ty+=cosf(a)*p.fleeRadius;
			radius=fabsf(p.fleeRadius)<.75f ? .75f : .35f;
		} else if (alongside) {
			const float a=getCharHeading(p.threat)*DEG_TO_RAD;
			const float rx=cosf(a)*1.1f,ry=sinf(a)*1.1f;
			if (follow.sideMs<=ms) {
				const float origin[]={tx,ty,tz+1.f};
				auto open=[&](int side) {
					const float end[]={tx+rx*side,ty+ry*side,tz+1.f};
					return clearActorSight(actor,p.threat,origin,end);
				};
				const int first=follow.side ? follow.side : ((x-tx)*rx+(y-ty)*ry<0 ? -1 : 1);
				follow.side=open(first) ? first : open(-first) ? -first : 0;
				follow.sideMs=350;
			} else follow.sideMs-=ms;
			// Fall in behind the leader through narrow passages.
			tx+=follow.side ? rx*follow.side : ry;
			ty+=follow.side ? ry*follow.side : -rx;
			radius=p.lookPhase==2 ? .55f : .34f;
		}
		const float dx=tx-x,dy=ty-y,d2=dx*dx+dy*dy;
		const bool level=flat || fabsf(tz-z)<(car ? 2.5f : 1.5f);
		if (level && d2<=radius*radius) {
			const float from[]={x,y,z+1.f},to[]={tx,ty,tz+1.f};
			if (clearSight(from,to,scm::Sight::Buildings|scm::Sight::Objects)) {
				if (!trail && !alongside) taskStand(actor,-1);
				else if (p.lookPhase!=2 && p.worldPed>=0) {
					peds::clearScriptPedTasks(p.worldPed,INT32_MAX);
					p.lookPhase=2; // wait indefinitely, including when already close at task start
					follow.pace=0;
				}
				return;
			}
			radius=.05f;
		}
		const int mode=car ? 6 : follow.speed(d2,alongside ? charSpeed(p.threat) : 0.f,alongside);
		if (p.worldPed<0) {
			if (d2>.0001f && level) {
				const float d=sqrtf(d2);
				const float speed=mode==7 ? .0055f : mode==6 ? .0035f : .0015f;
				const float step=fminf(d,ms*speed)/d;
				p.x+=dx*step; p.y+=dy*step;
				p.heading=atan2f(-dx,dy)*RAD_TO_DEG;
			}
		} else {
			// A moving target should not restart the graph search every frame.
			follow.replanMs=follow.replanMs>ms ? follow.replanMs-ms : 0;
			const bool moving=p.lookPhase==1 && peds::scriptWalking(p.worldPed);
			const float shift=fabsf(tx-p.gx)+fabsf(ty-p.gy)+fabsf(tz-p.gz);
			if (!moving || (!follow.replanMs && shift>.5f)) {
				peds::setScriptPedGoal(p.worldPed,tx,ty,tz,mode,true,radius);
				p.gx=tx; p.gy=ty; p.gz=tz;
				follow.replanMs=500;
			} else peds::retargetScriptPed(p.worldPed,tx,ty,tz,mode,radius);
		}
		follow.pace=mode;
		p.lookPhase=1;
	}

	void updateFootTask(ScriptPed& p, int actor, int ms) {
		const bool look = p.goalCommand == 0x05C9;
		bool done = p.goalTimeout >= 0 && (p.goalTimeout -= ms) <= 0;
		if (p.goalCommand==0x0635 || p.goalCommand==0x0668) {
			const bool fire=p.goalCommand==0x0668;
			if (p.worldPed<0) {
				ensureActor(p);
				if (p.worldPed>=0) peds::clearScriptPedTasks(p.worldPed,INT32_MAX);
			}
			if (!fire && !done) done=isCharDead(p.threat) || !getCharPos(p.threat,p.gx,p.gy,p.gz);
			if (done || isCharDead(actor)) { taskStand(actor,0); return; }
			float x,y,z;
			if (getCharPos(actor,x,y,z) && (x!=p.gx || y!=p.gy))
				setCharHeading(actor,atan2f(x-p.gx,p.gy-y)*RAD_TO_DEG);
			auto& inv=p.state.inventory;
			const int count=inv.ammo(inv.selected);
			if (p.worldPed>=0 && peds::scriptAim(p.worldPed,p.gx,p.gy,p.gz,fire && count>0 && ms>0))
				inv.setAmmo(inv.selected,count-1);
			return;
		}
		if (look) {
			p.lookPhase = (p.lookPhase + ms) % 3200;
			setCharHeading(actor, p.lookHeading + (done ? 0.f : 30.f * sinf(p.lookPhase * (6.2831853f / 3200.f))));
		} else if (!done) {
			const int op=p.goalCommand;
			float x,y,z,tx,ty,tz;
			if (op==0x05DA || op==0x05DC) {
				tx=p.gx; ty=p.gy; tz=p.gz;
			} else if (op==0x0772) {
				done=isCarDead(p.threat) || !getCarPos(p.threat,tx,ty,tz);
			} else done=isCharDead(p.threat) || !getCharPos(p.threat,tx,ty,tz);
			if (!done) done=!getCharPos(actor,x,y,z);
			if (!done && op==0x06E4)
				done=charArea(actor)!=charArea(p.threat) || charInAnyCar(p.threat) || arrested(p.threat) ||
				     (p.threat==1 && rules().ignoresPlayer(p.pedType==peddata::PT_COP));
			if (!done && (op==0x06A8 || op==0x05D9 || op==0x0772 || op==0x0850 || op==0x0859)) {
				approachStep(p,actor,ms,x,y,z,tx,ty,tz);
				return;
			}
			if (!done && op==0x06E4) {
				const float radius=p.fleeRadius;
				const float dx=tx-x,dy=ty-y,d2=dx*dx+dy*dy;
				if (d2<=radius*radius) {
					// CTaskSimpleArrestPed requires continuous contact with this suspect.
					const float from[]={x,y,z+1.f},to[]={tx,ty,tz+1.f};
					if (p.lookPhase && p.worldPed>=0) peds::clearScriptPedTasks(p.worldPed,INT32_MAX);
					p.lookPhase=0;
					if (fabsf(tz-z)>=1.25f || !clearActorSight(actor,p.threat,from,to)) {
						p.arrestMs=0;
						// Don't strand a task sequence on opposite sides of a wall.
						if (p.goalTimeout<0) p.goalTimeout=2000;
						return;
					}
					p.goalTimeout=-1;
					if (d2>.001f) setCharHeading(actor,atan2f(-dx,dy)*RAD_TO_DEG);
					if (p.arrestMs+ms<750) { p.arrestMs+=ms; return; }
					if (p.threat==1) player::bust();
					else detain(p.threat);
					taskStand(actor,0);
					return;
				}
				p.arrestMs=0;
				p.goalTimeout=-1;
				const bool run=d2>25.f;
				if (p.worldPed<0) {
					const float d=sqrtf(d2), step=fminf(d-radius*.95f,(run ? .005f : .003f)*ms)/d;
					p.x+=dx*step; p.y+=dy*step;
					p.gx=tx; p.gy=ty; p.gz=tz; p.lookPhase=1;
				} else if (!p.lookPhase || !peds::scriptWalking(p.worldPed) ||
				           fabsf(tx-p.gx)+fabsf(ty-p.gy)>.5f) {
					p.gx=tx; p.gy=ty; p.gz=tz; p.lookPhase=1;
					peds::setScriptPedGoal(p.worldPed,tx,ty,tz,run ? 6 : 4,false);
				}
				return;
			}
			if (!done) {
				const float dx = x - tx, dy = y - ty, dist = sqrtf(dx*dx + dy*dy);
				done = dist >= p.fleeRadius;
				if (!done && p.threat && !world::shareArea(p.area,charArea(p.threat))) done=true;
				if (!done && op==0x0751 && p.escapeRange>0) {
					if (p.escapeRetry<=ms) {
						p.escapeRetry=500;
						if (escapeRide(p,actor,x,y,z)) return;
					} else p.escapeRetry-=ms;
				}
				if (!done && op==0x0751 && p.worldPed>=0 && p.burstMs && ms>0) {
					auto& inv=p.state.inventory;
					const int count=inv.ammo(inv.selected);
					const bool active=p.escapePhase<p.burstMs;
					p.escapePhase=(p.escapePhase+ms)%(p.burstMs+p.cooldownMs);
					if (active && count>0 && inv.selected>=player::WEAPON_PISTOL && inv.selected<=player::WEAPON_MINIGUN) {
						const int target=p.threat==1 ? -2 : s_peds[p.threat-100].worldPed;
						if (target!=-1) {
							if (!peds::prepareEscapeAim(p.worldPed)) return;
							setCharHeading(actor,atan2f(dx,-dy)*RAD_TO_DEG);
							if (peds::scriptAim(p.worldPed,tx,ty,tz,true,target)) inv.setAmmo(inv.selected,count-1);
							return;
						}
					}
				}
				if (!done && p.worldPed >= 0) peds::scriptFlee(p.worldPed,tx,ty,op!=0x05DA && op!=0x05DB);
				else if (!done) {
					const float step = fminf(p.fleeRadius - dist, .005f * ms);
					p.x += dist > .001f ? dx / dist * step : step;
					if (dist > .001f) p.y += dy / dist * step;
				}
			}
		}
		if (done) taskStand(actor, 0);
	}
	void taskStandStill(int actor, int) override {
		if (!doesCharExist(actor) || isCharDead(actor) || charInAnyCar(actor)) return;
		if (actor >= 100 && passengerBusy(actor)) taskClear(actor);
		taskStand(actor, 0); // The VM owns the timer, including sequence steps.
	}
	void taskStand(int handle, int ms) override {
		if (handle==1) s_playerGoal.op=0;
		if (handle < 100 || !doesCharExist(handle)) return;
		auto& p = s_peds[handle - 100];
		p.hasGoal = false;
		if (auto* t = track(handle)) t->stopBody();
		if (p.worldPed >= 0 && !p.car) {
			const int ticks = ms < 0 ? INT32_MAX : (int)(((int64_t)ms * 60 + 999) / 1000);
			peds::clearScriptPedTasks(p.worldPed, ticks);
		}
	}
	void retainActor(int actor) override {
		if (actor >= 100 && doesCharExist(actor)) s_peds[actor-100].state.retained = true;
	}
	void retireActor(int actor) override {
		if (actor < 100 || !doesCharExist(actor)) return;
		auto& p = s_peds[actor-100];
		// RemoveCharElegantly releases a vehicle seat synchronously. Only
		// a visible on-foot actor needs to survive for the fade.
		float x,y,z;
		if (passengerCar(actor) || !actorVisible(actor) || !getCharPos(actor,x,y,z) ||
		    !peds::visible(x,y,z+1.f,1.2f)) {
			deleteChar(actor);
			return;
		}
		if (p.car) detach(p);
		p.waitingCar=0;
		p.groupRide=false;
		p.state.retained=true; // the fade now owns cleanup
		p.state.retiring=true;
		radar::script().detach(Radar::Char,actor);
		forgetThreat(actor);
		vm().entityRemoved(scm::Parent::Char,actor);
		objects.detachChildren(scm::Parent::Char,actor);
	}
	int charArmour(int actor) override {
		const float value=actor==1 ? player::g.armour :
			actor>=100 && doesCharExist(actor) ? s_peds[actor-100].state.armour : 0.f;
		return value>=float(INT32_MAX) ? INT32_MAX : int(value);
	}
	void damageChar(int actor,int amount,bool armour) override {
		if (amount<=0 || !doesCharExist(actor) || isCharDead(actor)) return;
		const auto& protection = actor == 1 ? rules().player : s_peds[actor-100].rules;
		if (!protection.allows(0)) return;
		if (actor==1) {
			auto& g=player::g;
			const float used=armour ? fminf(g.armour,amount) : 0.f;
			g.armour-=used;
			g.health=fmaxf(0.f,g.health-(amount-used));
			return;
		}
		auto& p=s_peds[actor-100];
		const float loss=armour ? p.state.absorb(amount) : float(amount);
		float x,y,z,h,hp;
		if (p.worldPed<0 || !peds::getScriptPed(p.worldPed,x,y,z,h,hp)) hp=p.health;
		if (loss>=hp) { taskDie(actor,false); return; }
		p.health=int(hp-loss);
		if (p.worldPed>=0) peds::setScriptPedHealth(p.worldPed,hp-loss);
	}
	void addArmour(int actor, int amount) override {
		if (actor == 1) player::g.armour = fmaxf(0.f,fminf(player::g.maxArmour,player::g.armour+amount));
		else if (actor >= 100 && doesCharExist(actor)) s_peds[actor-100].state.addArmour(amount);
	}
	void senseRange(int actor, float range) override {
		if (!isfinite(range)) return;
		for (int i=0; i<MAX_SCRIPT_PEDS; ++i) {
			auto& p = s_peds[i];
			if (!p.used || (actor != -1 && actor != 100+i)) continue;
			p.state.customRange = range >= 0;
			p.state.range = range;
		}
	}
	void clearPedArea(const float* lo, const float* hi) override {
		peds::clearAmbientArea(lo,hi);
	}
	void followRange(int actor,float range) override {
		if (actor<100 || !doesCharExist(actor)) return;
		auto& state=s_peds[actor-100].state;
		state.useFollowRange=range>=0;
		state.followRange=range;
	}
	void actorPolicy(int handle, int op, bool enabled) override {
		if (handle < 100 || !doesCharExist(handle)) return;
		auto& p = s_peds[handle-100];
		if (op == 0x0337) p.state.invisible = !enabled;
		else if (op == 0x0961) p.keepTask = enabled;
		else if (op == 0x09F4) p.state.ignoreNodeHeight=enabled;
		else {
			p.holdPosition = enabled;
			if (p.worldPed >= 0) peds::holdScriptPosition(p.worldPed,enabled);
		}
	}
	void taskStay(int handle, bool stay) override {
		if (handle < 100 || !doesCharExist(handle)) return;
		auto& p = s_peds[handle - 100];
		p.state.stay = stay;
		if (stay && p.worldPed < 0 && p.modelId > 0 && !p.car) p.restoring = true;
		if (stay && coordinateTask(p.goalCommand)) p.hasGoal = false;
		if (p.worldPed >= 0) peds::setScriptStay(p.worldPed, stay);
	}
	void taskWander(int handle) override {
		if (handle<100 || isCharDead(handle) || charInAnyCar(handle)) return;
		taskClear(handle);
		auto& p = s_peds[handle - 100];
		p.state.stay = false;
		p.goalCommand=0x05DE;
		ensureActor(p);
		if (p.worldPed>=0) peds::scriptWander(p.worldPed);
		else p.hasGoal=p.restoring;
	}
	bool walkActive(int handle, int command) override {
		if (handle==1 && (coordinateTask(command) || facing(command))) return s_playerGoal.op==command;
		if (command==0x05DE) {
			if (handle<100 || !doesCharExist(handle)) return false;
			const auto& p=s_peds[handle-100];
			return p.goalCommand==command && (p.hasGoal || peds::scriptWandering(p.worldPed));
		}
		if (command==0x05E2) return handle>=100 && doesCharExist(handle) &&
		    peds::scriptAttacking(s_peds[handle-100].worldPed);
		if (command==0x0713) return handle>=100 && doesCharExist(handle) && s_peds[handle-100].driveBy;
		if (command==0x06C7) {
			const int car=passengerCar(handle);
			return car && driverOf(car)==handle && veh::get(s_cars[car-1])->temporary.ticks;
		}
		return handle>=100 && walkingToGoal(handle) && s_peds[handle - 100].goalCommand == command;
	}
	// CTaskComplexTurnToFaceEntityOrCoord. Track the target until aligned.
	void taskFace(int actor,int target,float x,float y) override {
		if (isCharDead(actor) || charInAnyCar(actor) || actor==target) return;
		if (target && (!doesCharExist(target) || !world::shareArea(charArea(actor),charArea(target)))) return;
		if (mountFor(actor)) { scm::Host::taskFace(actor,target,x,y); return; }
		const int op=target ? 0x0639 : 0x06BA;
		if (actor==1) {
			s_playerGoal.op=op;
			s_playerGoal.x=x; s_playerGoal.y=y;
			s_playerGoal.target=target;
			return;
		}
		taskClear(actor);
		auto& p=s_peds[actor-100];
		if (p.worldPed<0 && p.modelId>=0) p.restoring=true;
		p.hasGoal=true;
		p.goalCommand=op;
		p.threat=target;
		p.gx=x; p.gy=y;
	}

	bool turnStep(int actor,int op,int target,float x,float y,int ms) {
		float px,py,z;
		if (!getCharPos(actor,px,py,z)) return false;
		if (op==0x0639 && (!target || !doesCharExist(target) ||
		    !world::shareArea(charArea(actor),charArea(target)) || !getCharPos(target,x,y,z))) return false;
		if (x==px && y==py) return false;
		float heading=getCharHeading(actor)*DEG_TO_RAD;
		const float want=trig::atan2(px-x,y-py);
		pedmove::turn(heading,want,ms*.001f,false);
		setCharHeading(actor,heading*RAD_TO_DEG);
		return fabsf(remainderf(want-heading,6.2831853f))>.001f;
	}

	void taskPathRadius(int actor,float x,float y,float z,int mode,int ms,float radius) override {
		startWalk(actor,x,y,z,mode,0x0A2E,ms,radius);
	}
	void taskGoToCoord(int handle, float x, float y, float z, int mode) override {
		taskWalk(handle, x, y, z, mode, 0x05D3, -1);
	}
	void taskWalk(int handle, float x, float y, float z, int mode, int command, int timeout) override {
		startWalk(handle,x,y,z,mode,command,timeout,.4f);
	}
	void startWalk(int handle,float x,float y,float z,int mode,int command,int timeout,float radius) {
		if (isCharDead(handle)) return;
		const bool path=command==0x074C || command==0x06E2 || command==0x0823 || command==0x05CF || command==0x05F5 || command==0x0A2E || command==0x0603;
		mode=mode>=7 ? 7 : mode>=6 ? 6 : 4;
		if (handle==1) {
			if (!coordinateTask(command) || (command!=0x05CF && charInAnyCar(1))) return;
			auto& g=s_playerGoal;
			g.op=command; g.x=x; g.y=y; g.mode=mode; g.timeout=timeout;
			g.lastX=player::g.x; g.lastY=player::g.y; g.stalledMs=0;
			g.route.begin(path,z,radius);
			return;
		}
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used) {
			if (auto* t = track(handle)) t->stopBody();
			ScriptPed& p = s_peds[handle - 100];
			p.waitingCar = 0;
			detach(p);
			p.trip = Trip::None;
			p.hasGoal = true;
			p.goalCommand = command;
			p.goalTimeout = timeout;
			p.state.stay = false;
			p.walkMode = mode;
			p.fleeRadius = radius;
			if (p.worldPed<0 && p.modelId>=0 && coordinateTask(command)) p.restoring=true;
			p.gx = x; p.gy = y; p.gz = z;
			if (p.worldPed >= 0) peds::setScriptPedGoal(p.worldPed, x, y, z, mode, path, radius);
		}
	}
	void taskKillChar(int handle, int targetHandle) override {
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS && s_peds[handle - 100].used && targetHandle == 1) {
			ScriptPed& p = s_peds[handle - 100];
			p.waitingCar = 0;
			p.trip = Trip::None;
			p.hasGoal = false;
			if (p.stage != Stage::Seated) detach(p);
			else if (p.car && p.seat == peds::DRIVER_SEAT) veh::scriptDrive(s_cars[p.car - 1], 0, 0, 0);
			if (auto* t = track(handle)) t->stop();
			if (p.worldPed >= 0) peds::setScriptPedAttackPlayer(p.worldPed);
		}
	}
	void taskClear(int handle) override {
		toggleDuck(handle, false);
		if (handle == 1) { s_playerGoal.op=0; player::cancelScriptExit(); player::clearRecovery(); }
		if (auto* t = track(handle)) t->stop();
		if (handle >= 100 && handle < 100 + MAX_SCRIPT_PEDS) {
			ScriptPed& p = s_peds[handle - 100];
			p.pendingRecovery=0;
			p.state.combat.detained=false;
			p.arrestMs=0;
			p.driveBy=false;
			p.waitingCar = 0;
			stopShuffle(p);
			if (p.stage != Stage::Seated) detach(p);
			else if (p.car && p.seat == peds::DRIVER_SEAT) carIdle(p.car);
			p.trip = Trip::None;
			p.hasGoal = false;
			if (p.worldPed >= 0) peds::clearScriptPedTasks(p.worldPed);
		}
	}

	// Vehicles
	void requestRecording(int id) override { s_recordings.request(id); }
	void removeRecording(int id) override {
		for (auto& t : s_tracks) if (id > 0 && t.pending == id) t.stop();
		s_recordings.remove(*this, id);
	}
	bool recordingLoaded(int id) override { return s_recordings.loaded(id); }
	bool playingRecording(int car) override {
		return !isCarDead(car) && s_tracks[car - 1].clip;
	}
	void carWander(int car) override {
		const int driver = driverOf(car);
		if (driver <= 1) return;
		stopPlayback(car, false);
		const auto* v = veh::get(s_cars[car - 1]);
		taskDriveWander(driver, car, v->cruiseSet ? scm::maxCruise : 10.f, v->drivingStyle);
	}
	void setCarForwardSpeed(int car, float speed) override {
		if (doesCarExist(car)) veh::setForwardSpeed(s_cars[car - 1], speed);
	}
	void setCarTraction(int car, float factor) override {
		if (doesCarExist(car)) veh::setAITraction(s_cars[car - 1], factor);
	}
	void setCarRouteSeed(int car, int seed) override {
		if (doesCarExist(car)) veh::setRouteSeed(s_cars[car - 1], seed);
	}
	void tempDrive(int actor,int car,int action,int ms) override {
		if (actor && car<=0) car=passengerCar(actor);
		if (isCarDead(car) || isPlayerInCar(car) || (actor && driverOf(car)!=actor)) return;
		const int id=s_cars[car-1];
		auto* v=veh::get(id);
		if (!action || !ms) { v->temporary={}; return; }
		if (v->playback || v->linked || v->held()) return;
		if (v->scriptFlight) {
			if (v->cls==veh::CLS_PLANE && action>=15 && action<=18 && !s_flights[car-1].crash)
				v->temporary.set(action,ms);
			return;
		}
		if (!v->npcDriver && !v->scriptDriver && driverOf(car)>1) veh::scriptDrive(id,0,0,0);
		if (v->npcDriver || v->scriptDriver) v->temporary.set(action,ms);
	}
	void leaveAtSeat(int actor,int car) override {
		if (!doesCharExist(actor) || !doesCarExist(car) || !charInCar(actor,car)) return;
		if (actor==1) {
			auto& g=player::g;
			const float x=g.x,y=g.y,z=g.z;
			player::leaveVehicleNow();
			g.x=x; g.y=y; g.z=z;
			return;
		}
		auto& p=s_peds[actor-100];
		p.waitingCar=0;
		p.trip=Trip::None;
		p.declinedCar=car;
		const auto* v=veh::get(s_cars[car-1]);
		const auto* m=vehmdl::get(v->model);
		float local[3], pos[3];
		bool seated=m && m->state==vehmdl::STATE_READY && p.stage==Stage::Seated;
		if (seated) {
			if (p.seat==peds::DRIVER_SEAT) memcpy(local,m->seat,sizeof local);
			else seated=vehmdl::passengerPosition(*m,p.seat,local);
			if (seated) veh::toWorld(*v,local,pos);
		}
		detach(p,true);
		if (seated) {
			p.x=pos[0]; p.y=pos[1]; p.z=pos[2];
			if (p.worldPed>=0) peds::setScriptPedPos(p.worldPed,p.x,p.y,p.z);
		}
	}
	void setCarStatus(int car,int status) override {
		if (!doesCarExist(car) || (unsigned)status>11) return;
		const int id=s_cars[car-1];
		auto& v=*veh::get(id);
		// The player task owns STATUS_PLAYER. Never assign a phantom driver.
		if (player::vehicleId()==id) {
			v.scriptDisabled=status==11;
			if (status!=4 && status!=5) return;
			player::leaveVehicleNow();
		}
		if (status==4 || status==5) {
			carIdle(car);
			const int actor=driverOf(car);
			if (actor>=100) detach(s_peds[actor-100]);
			veh::setDriver(id,false);
			if (status==5) {
				v.status=veh::STATUS_WRECKED;
				v.health=0;
			}
		} else if (status==6 || status==7) {
			if (v.cls==veh::CLS_TRAIN) veh::setTrainSpeed(id,status==7 ? 0.f : 10.f,true);
		} else if (status==2 || status==3 || status==8 || status==9) {
			if (v.status==veh::STATUS_WRECKED && v.health<=0) return;
			v.status=veh::STATUS_PHYSICS;
			veh::syncScriptPose(id);
		}
	}
	void clearAmbient(const scm::FireRegion& region) override {
		peds::clearAmbientSphere(region);
		clearTraffic(region);
	}
	void clearCars(const float* lo,const float* hi) override {
		clearTraffic({lo[0],lo[1],lo[2],hi[0],hi[1],hi[2],false});
	}
	void clearTraffic(const scm::FireRegion& region) {
		for (int i=0;i<veh::MAX;++i) {
			const auto* v=veh::get(i);
			if (!v || i==player::vehicleId() || !v->inArea(world::area()) || v->scriptOwned ||
			    v->playerOwned || v->linked || v->playback || v->cls==veh::CLS_TRAIN) continue;
			const auto* p=v->pos;
			if (region.contains(p[0],p[1],p[2])) veh::remove(i);
		}
	}
	int blockingCar(int car) override {
		if (!doesCarExist(car)) return -1;
		return referenceCar(veh::blockingCar(s_cars[car-1]),false);
	}
	bool carsTouching(int a,int b) override {
		return contactEnabled(scm::Parent::Car,a) && contactEnabled(scm::Parent::Car,b) && veh::carsTouching(s_cars[a-1],s_cars[b-1]);
	}
	void forceCar(int car,const float* force,const float* offset) override {
		if (doesCarExist(car)) veh::applyScriptForce(s_cars[car-1],force,offset);
	}
	void carIdle(int car) override {
		if (doesCarExist(car)) {
			auto* v=veh::get(s_cars[car-1]);
			v->temporary={};
			if (v->scriptFlight && !isPlayerInCar(car)) veh::holdPosition(s_cars[car-1]);
			cancelFlight(car-1);
		}
		if (isCarDead(car) || isPlayerInCar(car)) return;
		stopPlayback(car, false);
		for (auto& p : s_peds) {
			if (!p.used || p.trip == Trip::None) continue;
			if (p.car == car || p.waitingCar == car) {
				if (p.goalCommand==0x06E1 && (p.mission==60 || p.mission==61)) p.driveBy=false;
				p.trip = Trip::None;
			}
		}
		const int id = s_cars[car - 1];
		if (veh::get(id)->scriptDriver || driverOf(car) > 1) veh::scriptDrive(id, 0, 0, 0);
	}
	void setCarLock(int car, int mode) override {
		if (!doesCarExist(car) || (unsigned)mode > scm::CarAccess::DamageableLock) return;
		const int id = s_cars[car - 1];
		veh::get(id)->access.lock = mode;
		if (mode == scm::CarAccess::ForceShut)
			for (int d = veh::DOOR_LF; d <= veh::DOOR_RR; ++d) veh::setDoor(id, d, 0.f);
	}
	int carLock(int car) override {
		return doesCarExist(car) ? veh::get(s_cars[car - 1])->access.lock : 0;
	}
	void forceCarLights(int car, int mode) override {
		if (doesCarExist(car) && (unsigned)mode <= scm::CarLights::On)
			veh::get(s_cars[car - 1])->lightControl.forced = mode;
	}
	void setCarLights(int car, bool on) override {
		if (doesCarExist(car))
			veh::get(s_cars[car - 1])->lightControl.manual = on ? scm::CarLights::On : scm::CarLights::Off;
	}
	static constexpr veh::Door doors[] = {veh::DOOR_BONNET, veh::DOOR_BOOT, veh::DOOR_LF,
	                                      veh::DOOR_RF, veh::DOOR_LR, veh::DOOR_RR};
	void setDoorRatio(int car, int door, float ratio) override {
		if (doesCarExist(car) && (unsigned)door < 6 && isfinite(ratio))
			veh::setDoor(s_cars[car - 1], doors[door], ratio);
	}
	void controlDoor(int car,int door,int state,float ratio) override {
		if (doesCarExist(car) && unsigned(door)<6)
			veh::controlDoor(s_cars[car-1],doors[door],state,ratio);
	}
	scm::DoorInfo carDoorInfo(int car, int door) override {
		if (!doesCarExist(car) || (unsigned)door >= 6) return {};
		const auto* v = veh::get(s_cars[car - 1]);
		const auto d = doors[door];
		const auto state = v->dmg[vehmdl::COMP_DOOR_LF + d];
		return {v->door[d], state != veh::DMG_OK, state == veh::DMG_MISSING};
	}
	void changeCarPart(int car, bool panel, int part, scm::PartAction action, bool debris) override {
		using namespace vehmdl;
		static constexpr Comp panels[] = {COMP_WING_LF, COMP_WING_RF, COMP_WING_LR, COMP_WING_RR,
		                                  COMP_WINDSCREEN, COMP_BUMP_FRONT, COMP_BUMP_REAR};
		if (!doesCarExist(car) || (unsigned)part >= (panel ? 7u : 6u)) return;
		const int comp = panel ? int(panels[part]) : COMP_DOOR_LF + doors[part];
		const auto state = action == scm::PartAction::Repair ? veh::DMG_OK :
		                   action == scm::PartAction::Remove ? veh::DMG_MISSING : veh::DMG_DAMAGED;
		veh::changePart(s_cars[car - 1], comp, state, debris);
	}
	bool carVisiblyDamaged(int car) override {
		if (!doesCarExist(car)) return false;
		const auto* v = veh::get(s_cars[car - 1]);
		for (int i = vehmdl::COMP_DOOR_LF; i < vehmdl::COMP_COUNT; ++i)
			if (v->dmg[i] != veh::DMG_OK) return true;
		return false;
	}
	static uint8_t tyreMask(int tyre) {
		// Bike front/rear each span two suspension contacts.
		static constexpr uint8_t masks[] = {1, 2, 4, 8, 5, 10, 15};
		return (unsigned)tyre < 7 ? masks[tyre] : 0;
	}
	void setTyreBurst(int car, int tyre, bool burst) override {
		if (doesCarExist(car)) veh::setTyresBurst(s_cars[car - 1], tyreMask(tyre), burst);
	}
	bool tyreBurst(int car, int tyre) override {
		return doesCarExist(car) && (veh::get(s_cars[car - 1])->burst & tyreMask(tyre));
	}
	void freezeCar(int car, bool state) override {
		if (!doesCarExist(car)) return;
		veh::freezePosition(s_cars[car - 1], state);
	}
	void applyRecording(int car, bool snap) {
		const auto& t = s_tracks[car - 1];
		const int id = s_cars[car - 1];
		auto* v = veh::get(id);
		float pos[3], right[3], forward[3], velocity[3];
		t.sample(pos, right, forward, velocity);
		v->playback = !t.ai || t.paused || !t.speed;
		if (!t.ai || snap) veh::playbackPose(id, pos, right, forward, velocity);
		if (!t.ai || t.paused || !t.speed) t.controls(*v);
		if (t.paused || v->held() || !t.speed) { veh::holdPosition(id); return; }
		if (!t.ai) return;
		// Feed a short look-ahead point into the existing script driver.
		const auto* frames = t.clip->frames;
		const int dir = t.speed > 0 ? 1 : -1;
		int next = t.index + (dir > 0);
		for (int n = 0; n < 12 && next + dir >= 0 && next + dir < t.clip->count; ++n) {
			const float dx = frames[next].pos[0] - pos[0], dy = frames[next].pos[1] - pos[1];
			if (dx*dx + dy*dy >= 16) break;
			next += dir;
		}
		const float dx = frames[next].pos[0] - v->pos[0], dy = frames[next].pos[1] - v->pos[1];
		veh::scriptDrive(id, frames[next].pos[0], frames[next].pos[1], sqrtf(dx*dx + dy*dy));
	}
	void stopPlayback(int car, bool finish) override {
		if (car < 1 || car > MAX_SCRIPT_CARS) return;
		auto& t = s_tracks[car - 1];
		if (!t.clip) { t.stop(); return; }
		const int id = s_cars[car - 1];
		if (auto* v = veh::get(id)) {
			if (finish && !isCarDead(car)) {
				t.time = t.duration();
				t.index = t.clip->count - 2;
				t.paused = true;
				applyRecording(car, true);
			}
			if (v->playback) {
				v->steer = v->gas = v->brake = 0;
				v->handbrake = false;
			}
			v->playback = false;
			if (t.ai) v->scriptDriver = false;
			v->asleep = false;
			veh::holdPosition(id);
		}
		t.stop();
	}
	bool canPlay(int car, bool ai) {
		if (isCarDead(car)) return false;
		const auto* v = veh::get(s_cars[car - 1]);
		return !v->linked && (!ai || (v->scriptOwned && !v->npcDriver && v->status == veh::STATUS_PHYSICS));
	}
	void beginRecording(int car) {
		auto* v = veh::get(s_cars[car - 1]);
		for (auto& p : s_peds)
			if (p.used && p.car == car && (p.trip == Trip::Escort ||
			    (p.trip!=Trip::None && p.goalCommand==0x06E1))) endEscort(p);
		v->engineOn = !v->mods.engineBroken;
		applyRecording(car, true);
	}
	void startPlayback(int car, int path, bool loop, bool ai) override {
		auto* clip = s_recordings.find(path);
		if (!clip || clip->released || !canPlay(car, ai)) return;
		stopPlayback(car, false);
		auto& t = s_tracks[car - 1];
		t.start(*clip, loop, ai);
		if (t.clip) beginRecording(car);
	}
	void pausePlayback(int car, bool pause) override {
		if (isCarDead(car)) return;
		auto& t = s_tracks[car - 1];
		if (!t.clip && !t.pending) return;
		t.paused = pause;
		if (t.clip) applyRecording(car, false);
	}
	void playbackSpeed(int car, float speed) override {
		if (isCarDead(car) || !isfinite(speed)) return;
		auto& t = s_tracks[car - 1];
		if (!t.clip && !t.pending) return;
		t.speed = fmaxf(-16.f, fminf(16.f, speed));
		if (t.clip) applyRecording(car, false);
	}
	void skipPlayback(int car, float distance) override {
		if (!playingRecording(car)) return;
		s_tracks[car - 1].skip(distance);
		applyRecording(car, true);
	}
	void playbackAI(int car) override {
		if (!playingRecording(car)) return;
		const auto* v = veh::get(s_cars[car - 1]);
		if (!v->scriptOwned || v->npcDriver || v->status != veh::STATUS_PHYSICS) return;
		s_tracks[car - 1].ai = true;
		applyRecording(car, false);
	}
	void updateRecordings(unsigned ms) {
		s_recordings.service(*this, "game:/data/paths/carrec.img");
		for (int i = 0; i < MAX_SCRIPT_CARS; ++i) {
			auto& t = s_tracks[i];
			if (t.pending) {
				if (!canPlay(i + 1, t.ai)) t.stop();
				else if (t.attach(s_recordings.find(t.pending))) beginRecording(i + 1);
				continue;
			}
			if (!t.clip) continue;
			if (isCarDead(i + 1)) { stopPlayback(i + 1, false); continue; }
			if (veh::get(s_cars[i])->held() || t.paused) continue;
			const bool done = t.advance(ms);
			applyRecording(i + 1, false);
			if (done) stopPlayback(i + 1, false);
		}
	}
	int createCar(int modelId, float x, float y, float z) override {
		const int idx = vehdata::findModel(modelId);
		if (idx < 0) return 0;
		for (int i = 0; i < MAX_SCRIPT_CARS; i++) {
			if (s_cars[i] >= 0) continue;
			const int vid = veh::spawn(idx, x, y, z, 0.0f);
			if (vid < 0) return 0;
			s_cars[i] = vid;
			veh::get(vid)->scriptOwned = true;
			veh::setArea(vid,world::area());
			return i + 1;
		}
		return 0;
	}
	void deleteCar(int handle) override {
		forgetRemote(handle);
		radar::script().detach(Radar::Car, handle);
		vm().entityRemoved(scm::Parent::Car, handle);
		objects.detachChildren(scm::Parent::Car, handle);
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return;
		stopPlayback(handle, false);
		if (auto* v = veh::get(s_cars[handle - 1])) {
			if (v->frozen) freezeCar(handle,false);
			v->collisionLoad = {};
			v->heavy=v->noCollision=v->exactPlacement=false;
		}
		clearPassengers(handle);
		if (s_refs[handle - 1]==CarRef::Mission && s_cars[handle - 1] >= 0) veh::remove(s_cars[handle - 1]);
		s_refs[handle - 1] = CarRef::Mission;
		s_cars[handle - 1] = -1;
	}
	void releaseCar(int handle) override {
		// No-save searches borrow a handle. Drop it without resetting traffic AI.
		if (handle>=1 && handle<=MAX_SCRIPT_CARS && s_refs[handle-1]==CarRef::Search) {
			deleteCar(handle);
			return;
		}
		forgetRemote(handle);
		radar::script().detach(Radar::Car, handle);
		vm().entityRemoved(scm::Parent::Car, handle);
		objects.detachChildren(scm::Parent::Car, handle);
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return;
		stopPlayback(handle, false);
		freezeCar(handle, false);
		if (auto* v = veh::get(s_cars[handle - 1])) {
			v->collisionLoad = {};
			v->heavy=v->noCollision=v->exactPlacement=false;
		}
		clearPassengers(handle);
		if (auto* v = veh::get(s_cars[handle - 1])) {
			v->heliStable=v->heliFacing=false;
			v->heliBoost=0;
			v->improvedHandling = false;
			// Releasing a script handle neither consumes nor restores a patrol car bonus.
			if (!veh::isPatrolCar(v->modelId)) v->freebies = false;
			v->targeting={};
			if (player::aimLock().vehicle==s_cars[handle-1]) player::clearAimLock();
			v->arrivalRadius=0;
			v->convoy=false;
			v->scriptOwned = v->cruiseSet = false;
			v->drivingStyle = 0;
			if (v->cls == veh::CLS_BOAT) {
				veh::anchorBoat(s_cars[handle-1],false);
				v->scriptDriver=false;
			}
			if (v->cls == veh::CLS_TRAIN) veh::setTrainSpeed(s_cars[handle-1],0,false);
			v->directSet = false;
			v->lane = {};
			v->muteHeli = false;
			v->keepColour = v->resprayed = false;
			v->rules = {};
		}
		s_refs[handle - 1] = CarRef::Mission;
		s_cars[handle - 1] = -1;
	}
	bool doesCarExist(int handle) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return false;
		const veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		return v && v->status != veh::STATUS_FREE;
	}
	bool isCarDead(int handle) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return true;
		const veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		return !v || v->status == veh::STATUS_FREE || v->status == veh::STATUS_WRECKED;
	}
	bool getCarPos(int handle, float& x, float& y, float& z) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return false;
		const veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		if (!v) return false;
		x = v->pos[0]; y = v->pos[1]; z = v->pos[2];
		return true;
	}
	void setCarPos(int handle, float x, float y, float z) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return;
		veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		if (v) {
			contacts::recent.forget(contacts::car(s_cars[handle-1]));
			v->pos[0] = x; v->pos[1] = y; v->pos[2] = z;
			veh::syncScriptPose(s_cars[handle-1]);
			if (v->collisionLoad.mode == scm::CollisionLoad::Request) {
				v->collisionLoad = {};
				loadCarCollision(handle, true);
			}
		}
	}
	void setCarExact(int h,float x,float y,float z) override {
		if (!doesCarExist(h)) return;
		veh::teleportExact(s_cars[h-1],x,y,z);
	}
	void setCarOrientation(int h,const scm::ObjectPose& p) override {
		if (!doesCarExist(h)) return;
		const int id=s_cars[h-1];
		auto& v=*veh::get(id);
		memcpy(v.right,p.basis[0],sizeof v.right);
		memcpy(v.fwd,p.basis[1],sizeof v.fwd);
		memcpy(v.up,p.basis[2],sizeof v.up);
		veh::syncOrientation(id);
	}
	void setCarTurn(int h,const float* world,bool add) override {
		if (doesCarExist(h)) veh::setTurnSpeed(s_cars[h-1],world,add);
	}
	float carMass(int h) override {
		return doesCarExist(h) ? veh::handlingMass(s_cars[h-1]) : 0.f;
	}
	void setCarHeavy(int h,bool on) override {
		if (doesCarExist(h)) veh::get(s_cars[h-1])->heavy=on;
	}
	void setCarCollision(int h,bool on) override {
		if (!doesCarExist(h)) return;
		auto& v=*veh::get(s_cars[h-1]);
		if (!on) contacts::recent.forget(contacts::car(s_cars[h-1]));
		v.noCollision=!on;
		v.asleep=false;
	}
	float getCarHeading(int handle) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return 0.0f;
		const veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		return v ? veh::heading(*v) * RAD_TO_DEG : 0.0f;
	}
	void setCarHeading(int handle, float deg) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return;
		veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		if (!v) return;
		const float rad = deg * DEG_TO_RAD;
		const float c = cosf(rad), s = sinf(rad);
		const float r[3] = { c, s, 0.0f }, f[3] = { -s, c, 0.0f }, u[3] = { 0.0f, 0.0f, 1.0f };
		veh::positionCutscene(s_cars[handle - 1], v->pos[0], v->pos[1], v->pos[2], r, f, u);
	}
	int getCarHealth(int handle) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return 0;
		const veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		return v ? (int)v->health : 0;
	}
	scm::Garages* garages() override { return &s_garages; }
	void changeCarColour(int handle, int prim, int sec) override {
		if (!doesCarExist(handle)) return;
		auto& v = *veh::get(s_cars[handle - 1]);
		if ((unsigned)prim < 256) v.colPrim = (uint8_t)prim;
		if ((unsigned)sec < 256) v.colSec = (uint8_t)sec;
	}
	void setCanRespray(int handle, bool change) override {
		if (doesCarExist(handle)) veh::get(s_cars[handle - 1])->keepColour = !change;
	}
	void fixCar(int handle) override {
		if (doesCarExist(handle)) veh::repair(s_cars[handle - 1]);
	}
	bool takeRespray(int handle) override {
		if (!doesCarExist(handle)) return false;
		auto& v = *veh::get(s_cars[handle - 1]);
		const bool result = v.resprayed;
		v.resprayed = false;
		return result;
	}
	int carColourCount(int handle) override {
		return doesCarExist(handle) ? veh::get(s_cars[handle - 1])->colourCount : 0;
	}
	void setCarHealth(int handle, int hp) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return;
		if (s_cars[handle - 1] >= 0) veh::setHealth(s_cars[handle - 1], (float)hp);
	}
	static bool stoppedVehicle(const veh::Vehicle* v) {
		if (!v) return false;
		// Vehicle velocity is in metres per 50 Hz step. Include side slip.
		const auto& s = v->moveSpeed;
		constexpr float limit = .2f / 50.f;
		return s[0]*s[0] + s[1]*s[1] + s[2]*s[2] < limit*limit && fabsf(v->speedFwd) < limit;
	}
	bool carStopped(int car) override {
		return doesCarExist(car) && stoppedVehicle(veh::get(s_cars[car-1]));
	}
	bool charStopped(int actor) override {
		if (actor == 1) return player::driving() ? stoppedVehicle(veh::get(player::vehicleId())) : player::stoppedOnFoot();
		if (!doesCharExist(actor)) return false;
		if (const int car = passengerCar(actor)) return carStopped(car);
		const auto& p = s_peds[actor-100];
		if (p.held()) return true;
		if (passengerBusy(actor)) return false;
		return p.worldPed >= 0 ? peds::scriptStopped(p.worldPed) : !p.hasGoal || p.goalCommand == 0x05C9;
	}
	void carVelocity(int handle,float (&out)[3]) override {
		if (!doesCarExist(handle)) return;
		const auto& v=veh::get(s_cars[handle-1])->moveSpeed;
		for (int i=0; i<3; ++i) out[i]=50.f*v[i];
	}
	float charLift(int h) override {
		if (h==1) return cj::lift()>0 ? cj::lift() : .9f;
		return doesCharExist(h) ? peds::scriptLift(s_peds[h-100].worldPed) : .9f;
	}
	void setCharCentre(int h,float x,float y,float z) override {
		if (h!=1) {
			if (charInAnyCar(h)) { Host::setCharCentre(h,x,y,z); return; }
			setCharPos(h,x,y,z-charLift(h));
			peds::resetScriptMotion(s_peds[h-100].worldPed);
			return;
		}
		if (player::driving()) {
			// Ambient cars need not have a script handle.
			veh::teleportExact(player::vehicleId(),x,y,z);
			return;
		}
		player::teleport(x,y,z-charLift(h),player::g.heading,true);
		if (scm_host::rules().skipPlayerCollisionLoad) player::loadCollision(false);
	}
	bool canWarpFollower(int h, bool waiting) override {
		const auto& p=s_peds[h-100];
		if (waiting && vm().groups().shouldWait(p.rules.flags & scm::EntityRules::IgnoreOrders)) return false;
		return !p.hidden && !p.frozen && !p.car && !mountFor(h);
	}
	bool bodyPosition(int h,float& x,float& y,float& z) override {
		// A traffic car driven by CJ may not have a script handle.
		if (h==1 && player::driving()) {
			const auto* car=veh::get(player::vehicleId());
			if (!car) return false;
			x=car->pos[0]; y=car->pos[1]; z=car->pos[2];
			return true;
		}
		return Host::bodyPosition(h,x,y,z);
	}
	bool charsNear(int h,float radius) override {
		float x,y,z;
		if (!world::visibleInArea(charArea(h),world::area()) || !getCharPos(h,x,y,z)) return false;
		auto near=[&](float a,float b,float c) {
			const float dx=x-a,dy=y-b,dz=z-c;
			return dx*dx+dy*dy+dz*dz<=radius*radius;
		};
		const auto& g=player::g;
		if (h!=1 && near(g.x,g.y,g.z)) return true;
		const int self=h==1 ? -1 : s_peds[h-100].worldPed;
		for (int i=0;i<peds::MAX;++i) {
			peds::Info p;
			if (i!=self && peds::info(i,p) && near(p.x,p.y,p.z)) return true;
		}
		return false;
	}
	int swimState(int h) override {
		if (h==1) return player::swimState();
		if (!charSwimming(h)) return 0;
		const int task=vm().scriptedSwim(h);
		if (task>=0) return task;
		float depth;
		if (waterDepth(h,depth) && depth>1.6f) return 4;
		if (peds::swimming(s_peds[h-100].worldPed)) return 1;
		const float speed=charSpeed(h);
		return speed>3.f ? 2 : speed>.1f ? 1 : 0;
	}
	void setCharRotation(int h,float x,float y,float yaw) override {
		if (h!=1 && doesCharExist(h)) {
			auto& state=s_peds[h-100].state;
			state.tiltX=x; state.tiltY=y;
		}
		turnChar(h,yaw);
	}
	void setCharVelocity(int h,const float* v) override {
		if (h==1) player::setScriptVelocity(v);
		else if (doesCharExist(h) && !s_peds[h-100].held())
			peds::setScriptVelocity(s_peds[h-100].worldPed,v);
	}
	void charVelocity(int h,float (&v)[3]) override {
		if (h==1) {
			if (!player::driving()) { player::scriptVelocity(v); return; }
			if (const auto* car=veh::get(player::vehicleId()))
				for (int k=0;k<3;++k) v[k]=car->moveSpeed[k]*50.f;
		} else if (const int car=passengerCar(h)) carVelocity(car,v);
		else if (doesCharExist(h) && !s_peds[h-100].held()) peds::scriptVelocity(s_peds[h-100].worldPed,v);
	}
	float charSpeed(int actor) override {
		if (!doesCharExist(actor)) return 0;
		const veh::Vehicle* vehicle=nullptr;
		if (actor==1) {
			if (!player::driving()) return player::speedOnFoot();
			vehicle=veh::get(player::vehicleId());
		} else {
			const auto& p=s_peds[actor-100];
			const int car=passengerCar(actor);
			if (!car) return p.held() || p.worldPed<0 ? 0.f : peds::scriptSpeed(p.worldPed);
			if (doesCarExist(car)) vehicle=veh::get(s_cars[car-1]);
		}
		if (!vehicle) return 0;
		const auto& v=vehicle->moveSpeed;
		return 50.f*sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
	}
	float getCarSpeed(int handle) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return 0.0f;
		const veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		return v ? fabsf(v->speedFwd) * 50.0f : 0.0f;
	}
	void debugString(const char* text) override { hud::log("SCM %.80s", text); }
	peddata::Zone* scriptZone(const char* label) override { return peddata::scriptZone(label); }
	bool allWheelsDown(int handle) override {
		if (isCarDead(handle)) return false;
		const auto* v = veh::get(s_cars[handle - 1]);
		return v->cls != veh::CLS_BOAT && v->cls != veh::CLS_TRAIN && v->numContact == 4;
	}
	void setCruiseSpeed(int handle, float speed) override {
		if (!doesCarExist(handle) || !isfinite(speed)) return;
		auto* v = veh::get(s_cars[handle-1]);
		v->cruiseSet = true;
		v->cruiseLimit = scm::cruiseSpeed(speed);
	}
	void moveActorArea(ScriptPed& p, int area) {
		p.area = area;
		if (p.worldPed < 0) p.restoring = true;
		p.entryPlusOne = 0;
		if (p.worldPed >= 0 && !p.hidden) peds::setScriptArea(p.worldPed, area);
		if (p.collisionLoad.mode == scm::CollisionLoad::Request) {
			p.collisionLoad.tick(false);
			loadCharCollision(100 + int(&p - s_peds),true);
		}
	}
	void moveVehicleArea(int id, int area) {
		auto* v = veh::get(id);
		if (!v || !world::validArea(area)) return;
		if (player::driving() && !player::hiddenInVehicle() && player::vehicleId()==id &&
		    !world::visibleInArea(area,world::area())) setArea(area);
		if (v->area == area) return;
		veh::setArea(id,area);
		// Occupied seats travel with the vehicle. Cancel an approach if the
		// destination is no longer reachable from the actor's area.
		for (auto& p : s_peds) {
			if (!p.used) continue;
			if (p.waitingCar && s_cars[p.waitingCar-1]==id && !world::shareArea(p.area,area))
				p.waitingCar = 0;
			if (!p.car || s_cars[p.car-1]!=id) continue;
			if (p.stage==Stage::Seated) moveActorArea(p,area);
			else if (!world::shareArea(p.area,area)) {
				p.trip=Trip::None;
				detach(p,true);
			}
		}
	}
	void carArea(int car, int area) override {
		if (doesCarExist(car)) moveVehicleArea(s_cars[car-1],area);
	}
	void spinRotor(int car) override {
		if (doesCarExist(car)) veh::fullRotor(s_cars[car-1]);
	}
	void paintjob(int car, int paint) override {
		if (doesCarExist(car)) veh::setPaint(s_cars[car-1],paint);
	}
	int currentPaint(int h) override {
		const auto* v=doesCarExist(h) ? veh::get(s_cars[h-1]) : nullptr;
		return v && v->paintApplied ? v->paintIndex : -1;
	}
	void vehicleAlpha(int h,int alpha) override {
		if (doesCarExist(h)) veh::get(s_cars[h-1])->scriptAlpha=(uint8_t)alpha;
	}
	void moveComponent(int h,float offset) override {
		if (!doesCarExist(h)) return;
		veh::get(s_cars[h-1])->componentOffset=offset;
		if (s_gear.owner==h && s_gear.fork) {
			auto* o=objects.get(s_gear.fork);
			if (o && o->parent==scm::Parent::Car && o->parentHandle==h) o->local.pos[2]=2*offset;
		}
	}
	float componentOffset(int h) override {
		return doesCarExist(h) ? veh::get(s_cars[h-1])->componentOffset : 0.f;
	}
	// Re-evaluate the next road link after a policy change or recovery.
	// Leave passenger boarding, recorded movement and timed escapes alone.
	void refreshRoute(int car) {
		for (auto& p:s_peds) {
			if (!p.used || p.car!=car || p.seat!=peds::DRIVER_SEAT || p.stage!=Stage::Seated) continue;
			if (p.trip!=Trip::Drive && p.trip!=Trip::Escort) continue;
			if (p.goalCommand==0x0751) continue;
			p.roadLeg=false;
			p.goalTimeout=0;
			if (p.trip==Trip::Drive) p.trip=Trip::Board;
		}
	}
	void directDistance(int car, int distance) override {
		if (!doesCarExist(car)) return;
		auto* v = veh::get(s_cars[car-1]);
		v->directSet = distance >= 0;
		v->directDistance = distance < 0 ? 0 : distance > 65535 ? 65535 : distance;
		refreshRoute(car);
	}
	void modelBounds(int id, float* box) override {
		if (id < 0) { world::scriptBounds(id,box); return; }
		if (id < 300) {
			box[0]=box[1]=-.35f; box[2]=-1.f;
			box[3]=box[4]=.35f; box[5]=1.f;
		}
		for (int i=0; i<vehmdl::MAX_MODELS; ++i) {
			const auto* m=vehmdl::get(i);
			if (!m || m->state!=vehmdl::STATE_READY || m->info.modelId!=id) continue;
			for (int j=0; j<3; ++j) { box[j]=m->bmin[j]; box[j+3]=m->bmax[j]; }
			return;
		}
	}
	bool missionObstruction(const float* p,const float* r) override {
		auto overlaps=[&](float x,float y,float z,float w,float h) {
			return fabsf(x-p[0])<=r[0]+w && fabsf(y-p[1])<=r[1]+w && fabsf(z-p[2])<=r[2]+h;
		};
		for (int id : s_cars) {
			const auto* v=veh::get(id);
			if (!v || !v->scriptOwned || !v->inArea(world::area())) continue;
			const auto* m=vehmdl::get(v->model);
			if (!m || m->state!=vehmdl::STATE_READY) {
				if (overlaps(v->pos[0],v->pos[1],v->pos[2],2,1)) return true;
				continue;
			}
			const float* axes[]={v->right,v->fwd,v->up};
			bool hit=true;
			for (int i=0; i<3; ++i) {
				float lo=v->pos[i], hi=lo;
				for (int j=0; j<3; ++j) {
					const float a=axes[j][i]*m->bmin[j], b=axes[j][i]*m->bmax[j];
					lo+=a<b?a:b; hi+=a>b?a:b;
				}
				if (lo>p[i]+r[i] || hi<p[i]-r[i]) { hit=false; break; }
			}
			if (hit) return true;
		}
		for (int i=0; i<MAX_SCRIPT_PEDS; ++i) {
			const auto& ped=s_peds[i];
			float x,y,z;
			if (ped.used && !ped.hidden && ped.activeArea() && getCharPos(100+i,x,y,z) &&
			    overlaps(x,y,z+.9f,.35f,.9f)) return true;
		}
		for (const auto& o:objects.slots)
			if (o.used && o.mission && o.area==world::area() &&
			    overlaps(o.pos[0],o.pos[1],o.pos[2],.5f,.5f)) return true;
		return false;
	}
	veh::Vehicle* plane(int h) {
		auto* v=isCarDead(h) ? nullptr : veh::get(s_cars[h-1]);
		return v && v->cls==veh::CLS_PLANE ? v : nullptr;
	}
	float gearPosition(int h) override {
		const auto* v=plane(h);
		return v ? v->retraction() : 0.f;
	}
	void planeThrottle(int h,float amount) override {
		if (auto* v=plane(h)) v->scriptThrottle=amount;
	}
	void planeStart(int h) override {
		if (plane(h)) veh::startAirborne(s_cars[h-1]);
	}
	void landingGear(int h,bool up) override {
		if (!doesCarExist(h)) return;
		auto* v=veh::get(s_cars[h-1]);
		if (v->cls==veh::CLS_PLANE) v->gearUp=up;
	}
	int carriage(int h,int number) override {
		const int engine=trainId(h);
		if (engine<0 || isCarDead(h) || (unsigned)number>=veh::MAX) return -1;
		const int model=veh::carriageModel(engine,number);
		if (model<0) return -1;
		const int old=number ? veh::findCarriage(engine,number) : engine;
		if (old>=0) {
			for (int i=0;i<MAX_SCRIPT_CARS;++i) if (s_cars[i]==old) return i+1;
			for (int i=0;i<MAX_SCRIPT_CARS;++i) if (s_cars[i]<0) {
				s_cars[i]=old;
				s_refs[i]=CarRef::Mission;
				veh::get(old)->scriptOwned=true;
				return i+1;
			}
			return -1;
		}
		if (veh::trainDerailed(engine)) return -1;
		const auto* v=veh::get(engine);
		const int car=createCar(model,v->pos[0],v->pos[1],v->pos[2]);
		if (!car) return -1;
		veh::linkCarriage(s_cars[car-1],engine,number);
		return car;
	}
	int vehicleArea(int h) override {
		return doesCarExist(h) ? veh::get(s_cars[h-1])->area : -1;
	}
	bool carAirborne(int h) override {
		return doesCarExist(h) && veh::airborne(s_cars[h-1]);
	}
	float beamHit(scm::Searchlights::Point a,scm::Searchlights::Point b,scm::Searchlights::Point& normal) override {
		const float from[]={a.x,a.y,a.z},to[]={b.x,b.y,b.z};
		col::Hit hit{};
		const auto axis=b-a;
		if (axis.dot(axis)>320.f*320.f || !col::available() || !col::castSegment(from,to,hit)) return 1.f;
		normal={hit.nx,hit.ny,hit.nz};
		return hit.t;
	}
	void heliControl(int h,int op,float value) override {
		if (isCarDead(h) || !isfinite(value)) return;
		auto* v=veh::get(s_cars[h-1]);
		if (v->cls!=veh::CLS_HELI) return;
		if (op==0x07BB) v->heliBoost=uint8_t(fminf(100,fmaxf(0,value)));
		else if (op==0x0564) {
			Flight fall{v->pos[0],v->pos[1],v->pos[2],0,0,0};
			fall.crash=true;
			startFlight(h,fall);
		}
		else if (op==0x04DF) v->heliStable=value!=0;
		else if (op==0x0853) v->arrivalRadius=fminf(32767,fmaxf(0,value));
		else if (op==0x04D1) v->heliFacing=false;
		else {
			value=remainderf(value,360.f);
			v->heliFacing=true;
			v->heliX=-sinf(value*DEG_TO_RAD);
			v->heliY=cosf(value*DEG_TO_RAD);
			if (!v->linked && !v->playback) setCarHeading(h,value);
		}
	}
	void heliLand(int h,float x,float y,float z,float low,float high) override {
		if (!isfinite(x) || !isfinite(y) || !isfinite(z) || !isfinite(low) || !isfinite(high)) return;
		startFlight(h,{x,y,z,0,0,0,low,high,true,false});
	}
	void heliView(int h,int actor,int car,float low,float high) override {
		if (!isfinite(low) || !isfinite(high)) return;
		if (doesCharExist(actor)) car=0;
		else if (doesCarExist(car) && h!=car) actor=0;
		else return;
		startFlight(h,{0,0,0,8,actor,car,low,high,false,true});
	}
	void cancelFlight(int i) {
		s_flights[i]={};
		if (auto* v=veh::get(s_cars[i])) {
			if (v->scriptFlight) v->temporary={};
			v->scriptFlight=false;
		}
	}
	void attackPlayer(int h,int op,float value) override {
		if (isPlayerDead() || scm_host::rules().playerRemoved) return;
		Flight g{0,0,0,op==0x08A2 ? 0.f : value,1,0};
		g.attack=op;
		g.wait=1000;
		if (op==0x0724) g.chase=true;
		else {
			g.plane=scm::PlaneOrder::Follow;
			g.low=op==0x08A2 ? 0.f : 12.f;
			g.high=op==0x08A2 ? value : 0.f;
		}
		startFlight(h,g);
	}
	void planeOrder(int h,const scm::PlaneOrder& order) override {
		Flight g{order.x,order.y,order.z,0,order.actor,order.car,order.low,order.high};
		g.plane=order.mode;
		if (g.plane==scm::PlaneOrder::Follow) {
			if (doesCharExist(g.actor)) g.car=0;
			else if (doesCarExist(g.car) && g.car!=h) g.actor=0;
			else return;
		}
		startFlight(h,g);
	}
	void startFlight(int h,Flight goal) {
		if (isCarDead(h) || isPlayerInCar(h)) return;
		auto* v=veh::get(s_cars[h-1]);
		const bool fixedWing=goal.plane!=scm::PlaneOrder::None;
		if (v->cls!=(fixedWing ? veh::CLS_PLANE : veh::CLS_HELI) || v->linked ||
		    (!goal.crash && v->mods.engineBroken)) return;
		stopPlayback(h,false);
		if (s_cars[h-1]==s_air.id) { s_air={}; s_air.retry=5000; }
		s_flights[h-1]=goal;
		v->scriptFlight=true;
		v->handbrake=false;
		veh::fullRotor(s_cars[h-1]);
	}
	void heliGoto(int h,float x,float y,float z,float low,float high) override {
		if (!isfinite(x) || !isfinite(y) || !isfinite(z) || !isfinite(low) || !isfinite(high)) return;
		if (low>0 && z<low) z=low;
		if (high>0 && high>=low && z>high) z=high;
		startFlight(h,{x,y,z,0,0,0});
	}
	void heliFollow(int h,int actor,int car,float radius) override {
		followTarget(h,actor,car,radius,false);
	}
	void heliChase(int h,int actor,int car,float radius) override {
		followTarget(h,actor,car,radius,true);
	}
	void followTarget(int h,int actor,int car,float radius,bool chase) {
		if (!isfinite(radius)) return;
		if (doesCharExist(actor)) car=0;
		else if (doesCarExist(car) && h!=car) actor=0;
		else return;
		Flight goal{0,0,0,radius>0 ? radius : 0,actor,car};
		goal.chase=chase;
		startFlight(h,goal);
	}
	void updatePlane(int i,const Flight& g,veh::Vehicle& v,float dt) {
		// Keep the last terrain sample while the next collision sector streams.
		auto& ground=s_flights[i].ground;
		col::Hit hit{};
		if (col::available() && col::groundAt(v.pos[0],v.pos[1],v.pos[2]+5,v.pos[2]-180,hit))
			ground=hit.z;
		else {
			float waterZ;
			if (water::levelAt(v.pos[0],v.pos[1],waterZ)) ground=waterZ;
		}
		const float altitude=g.attack==0x08A2 ? fmaxf(g.z,ground+g.high) : g.z;
		scm::PlaneOrder order{g.plane,g.x,g.y,altitude,g.low,g.high,g.actor,g.car};
		// CAutoPilot plane overrides retain the underlying flight destination.
		if (v.temporary.ticks && v.temporary.action>=15 && v.temporary.action<=18) {
			const int action=v.temporary.action;
			const float heading=veh::heading(v)*RAD_TO_DEG;
			order={scm::PlaneOrder::Heading,heading+(action==17 ? 90.f : action==18 ? -90.f : 0.f),
			       0,0,0,0,0,0};
			if (action==15) order.low=fmaxf(1.f,v.pos[2]-ground+10.f);
		}
		float throttle=v.scriptThrottle>=0 ? v.scriptThrottle : .6f;
		if (order.mode==scm::PlaneOrder::Follow && !g.attack) {
			float motion[3]={};
			if (g.actor) charVelocity(g.actor,motion);
			else carVelocity(g.car,motion);
			throttle=order.followCourse(v.pos,v.fwd,motion,throttle);
		}
		// CPlane::ProcessControl. Preserve momentum across changes of order.
		// Vertical speed must not feed back into the throttle on a climb.
		const float current=fminf(50.f,50.f*sqrtf(v.moveSpeed[0]*v.moveSpeed[0]+v.moveSpeed[1]*v.moveSpeed[1]));
		const float requested=10+25*throttle;
		const float speed=planeSlew(fmaxf(current,10),requested,dt*(current<requested ? 6.f : 9.f));
		throttle=(speed-10.f)/25.f;
		float velocity[3];
		if (!v.engineOn || v.mods.engineBroken || v.linked ||
		    !order.velocity(v.pos,v.fwd,ground,throttle,dt,velocity)) {
			cancelFlight(i);
			return;
		}
		const float nx=velocity[0]/speed,ny=velocity[1]/speed;
		const float yaw=(v.fwd[0]*ny-v.fwd[1]*nx)/dt;
		const float bank=planeSlew(v.right[2],fmaxf(-.6f,fminf(.6f,yaw*.7f)),dt*1.15f);
		// Bank the model independently of the travel vector. Probe resident
		// collision only. A late wall hit limits advance until the nose clears.
		float advance=speed;
		if (col::available()) {
			const float look=6+speed*.85f;
			const float ahead[]={v.pos[0]+nx*look,v.pos[1]+ny*look,v.pos[2]+velocity[2]*.85f};
			if (col::groundAt(ahead[0],ahead[1],v.pos[2]+35,v.pos[2]-8,hit))
				velocity[2]=fmaxf(velocity[2],fminf(speed*.35f,hit.z+5-v.pos[2]));
			if (col::castSegment(v.pos,ahead,hit)) {
				velocity[2]=speed*.4f;
				advance=fminf(speed,fmaxf(0,look*hit.t-3)/dt);
			}
		}
		const float forward[]={nx,ny,velocity[2]/speed};
		const float right[]={ny,-nx,bank/sqrtf(1-bank*bank)};
		velocity[0]=advance*nx;
		velocity[1]=advance*ny;
		float pos[3];
		for (int k=0;k<3;++k) {
			pos[k]=v.pos[k]+velocity[k]*dt;
			velocity[k]*=.02f;
		}
		veh::playbackPose(s_cars[i],pos,right,forward,velocity);
	}
	// Fixed mission damage events share vehicle proofs and damage history.
	void airHit(int source,bool secondary) {
		const int id=player::g.inVehicle ? player::vehicleId() : -1;
		const auto kind=secondary ? scm::EntityRules::Explosion : scm::EntityRules::Bullet;
		const int cause=secondary ? scm::Blast : scm::UnknownDamage;
		const auto& policy=scm_host::rules();
		if (auto* v=veh::get(id)) {
			if (id==source || v->status==veh::STATUS_WRECKED || !policy.allowsCar(v->rules,kind)) return;
			scm_host::carDamaged(id,source,false,cause);
			v->health-=secondary ? 60.f : 25.f;
			if (v->health<=0) veh::blowUp(id);
		} else if (policy.player.allows(kind)) player::takeDamage(secondary ? 10.f : 5.f,-1,cause);
	}
	void updateSite() {
		const auto& policy=scm_host::rules();
		if ((!policy.desertSite && !policy.carrierSite) || world::area() || cutscene::active() ||
		    policy.playerRemoved || isPlayerDead() || !player::driving()) return;
		const auto* v=veh::get(player::vehicleId());
		if (!v || (v->cls!=veh::CLS_HELI && v->cls!=veh::CLS_PLANE) || v->numContact ||
		    v->status==veh::STATUS_WRECKED) return;
		if (scm_host::vm().sitePulse(v->pos[0],v->pos[1],v->pos[2])) airHit(-1,true);
	}
	// CAutoPilot helicopter flight. Use the same controller for mission and
	// ambient helicopters. Keep script altitude limits separate from clearance.
	bool flyHeli(int id,veh::Vehicle& v,Flight g,float dt) {
		if (!(fabsf(g.x)<32768 && fabsf(g.y)<32768 && fabsf(g.z)<32768 &&
		      fabsf(v.pos[0])<32768 && fabsf(v.pos[1])<32768 && fabsf(v.pos[2])<32768)) return false;
		const float dx=g.x-v.pos[0],dy=g.y-v.pos[1];
		int32_t delta[]={int32_t(dx*4096),int32_t(dy*4096),0};
		const int distance=int(sqrt64(vehHeliRange2(delta[0],delta[1])));
		const float d=distance*(1.f/4096);
		const float radius=fminf(32767,fmaxf(v.arrivalRadius,g.radius));
		const bool landing=g.land && d<=fmaxf(.5f,radius);
		const float nx=distance ? delta[0]/float(distance) : v.fwd[0];
		const float ny=distance ? delta[1]/float(distance) : v.fwd[1];
		float climb=g.chase ? 7.f : 4.f;
		float speed=(g.chase ? 22.f : 12.f)*(1+v.heliBoost*.01f);
		col::Hit hit{};
		if (landing) {
			if (!vehmdl::ready(v.model)) return false;
			const auto* model=vehmdl::get(v.model);
			if (col::available() && col::groundAt(v.pos[0],v.pos[1],g.z+3,g.z-6,hit)) g.z=hit.z;
			g.z+=fmaxf(.5f,-model->bmin[2]);
			climb=fminf(3.f,.5f+fabsf(v.pos[2]-g.z));
			speed=0;
		} else {
			if (g.view || g.land) {
				const float low=fmaxf(1,g.low), high=g.high>=low ? g.high : fmaxf(low,10);
				g.z+=g.view ? (low+high)*.5f : fminf(high,fmaxf(low,v.pos[2]-g.z));
			} else if (g.actor || g.car) g.z+=g.chase ? 16.f : 10.f;
			// Probe ahead for roofs, then stop horizontal travel at a wall
			// until the fuselage clears it. Only resident COL is queried.
			if (col::available()) {
				const float look=fminf(d,8.f+speed*.35f);
				const float ahead[]={v.pos[0]+nx*look,v.pos[1]+ny*look,v.pos[2]};
				if (g.z<v.pos[2]+34 && col::groundAt(ahead[0],ahead[1],v.pos[2]+30,g.z-4,hit))
					g.z=fmaxf(g.z,hit.z+4);
				if (look>.1f && col::castSegment(v.pos,ahead,hit)) {
					g.z=fmaxf(g.z,v.pos[2]+5);
					speed=fminf(speed,fmaxf(0,look*hit.t-4)*2);
				}
			}
		}
		if (!isfinite(g.z)) return false;
		const int remaining=distance-int(radius*4096);
		const int budget=int(speed*dt*4096);
		const int step=remaining<=0 ? 0 : remaining<budget ? remaining : budget;
		const unsigned gain=step ? unsigned(div64(int64_t(step)<<16,distance)) : 0;
		delta[2]=int32_t(fmaxf(-1000,fminf(1000,g.z-v.pos[2]))*4096);
		vehHeliAdvance(delta,gain,int(climb*dt*4096));
		float pos[3],vel[3];
		for (int k=0;k<3;++k) {
			pos[k]=v.pos[k]+delta[k]*(1.f/4096);
			vel[k]=(pos[k]-v.pos[k])*(.02f/dt);
		}
		float x=v.fwd[0],y=v.fwd[1];
		const float turn=y*nx-x*ny;
		if (v.heliFacing) { x=v.heliX; y=v.heliY; }
		else if (d>.1f) {
			// Turn progressively even when the target crosses behind the tail.
			const float limit=dt*(g.chase ? 2.6f : 1.8f);
			const float yaw=x*nx+y*ny<0 ? copysignf(limit,turn) : fmaxf(-limit,fminf(turn,limit));
			x+=yaw*v.fwd[1];
			y-=yaw*v.fwd[0];
		}
		const float bank=landing || v.heliStable || v.heliFacing || !step ? 0.f : -.15f*turn;
		const float right[]={y,-x,bank},forward[]={x,y,0};
		veh::playbackPose(id,pos,right,forward,vel);
		return landing && fabsf(pos[2]-g.z)<.025f;
	}
	void updatePoliceHeli(unsigned ms,float dt) {
		auto& p=s_air;
		const auto& r=scm_host::rules();
		const auto& cj=player::g;
		p.beam.handle=0;
		const bool valid=!world::area() && !cutscene::active() && !r.playerRemoved && !isPlayerDead();
		const bool chase=valid && r.pursuitHeli(cj.wantedLevel);
		auto* v=veh::get(p.id);
		if (!v) {
			if (p.retry>ms) { p.retry-=ms; return; }
			p.retry=0;
			if (!chase || !r.streaming || !veh::helicopterReady()) return;
			p.retry=1500;
			// Leave mission cars and existing emergency units untouched.
			const int model=vehdata::findModel(497);
			if (model<0 || veh::count()>=veh::MAX) return;
			const float x=cj.x+28,y=cj.y+32;
			float z=cj.z+25;
			col::Hit roof{};
			if (col::available() && col::groundAt(x,y,z+50,z-4,roof)) z=roof.z+6;
			p.id=veh::spawn(model,x,y,z,2.42f);
			v=veh::get(p.id);
			if (!v) return;
			v->scriptFlight=true;
			v->handbrake=false;
			veh::fullRotor(p.id);
		}
		if (player::vehicleId()==p.id || v->scriptOwned || v->playerOwned || v->playback || v->linked) {
			v->scriptFlight=false;
			p={};
			p.retry=5000;
			return;
		}
		if (!valid || v->status==veh::STATUS_WRECKED || v->mods.engineBroken ||
		    fabsf(v->pos[0]-cj.x)>150 || fabsf(v->pos[1]-cj.y)>150) {
			veh::remove(p.id);
			return;
		}
		if (v->held()) return;
		if (!chase) {
			p.depart+=ms;
			if (p.depart>=4000) { veh::remove(p.id); return; }
			flyHeli(p.id,*v,{v->pos[0]+30*v->fwd[0],v->pos[1]+30*v->fwd[1],v->pos[2]+10,0,0,0},dt);
			return;
		}
		p.depart=0;
		Flight goal{cj.x,cj.y,cj.z,13,1,0};
		goal.chase=true;
		if (const auto* ride=veh::get(player::vehicleId())) {
			goal.x=ride->pos[0]; goal.y=ride->pos[1]; goal.z=ride->pos[2];
		}
		flyHeli(p.id,*v,goal,dt);
		if ((player::g_clockH>=20 || player::g_clockH<7) && vehmdl::ready(v->model)) {
			auto& l=p.beam;
			l.handle=1;
			l.clip=l.ground=true;
			l.origin={v->pos[0],v->pos[1],v->pos[2]-1};
			l.aim={goal.x,goal.y,goal.z-2};
			l.nearRadius=.35f;
			l.farRadius=3.5f;
			l.resolve(*this);
		}
	}
	void updateFlights(unsigned ms,unsigned ticks) {
		if (!ms) return;
		updateSite();
		const float dt=(ms>100 ? 100 : ms)*.001f;
		updatePoliceHeli(ms,dt);
		for (int i=0; i<MAX_SCRIPT_CARS; ++i) {
			const int id=s_cars[i];
			auto* v=veh::get(id);
			if (!v || !v->scriptFlight || id==s_air.id) continue;
			if (isCarDead(i+1) || player::vehicleId()==id || s_tracks[i].clip) { cancelFlight(i); continue; }
			if (v->held() || !v->inArea(world::area())) continue;
			auto g=s_flights[i];
			if (g.crash) {
				// CHeli scripted crash. Keep horizontal momentum and spin
				// during the fall. Only use a fallback drop outside loaded COL.
				const float drop=g.z-v->pos[2];
				const float speed=fminf(32,5+drop*1.4f);
				const float velocity[]={v->moveSpeed[0]*.98f,v->moveSpeed[1]*.98f,-speed*.02f};
				float pos[3];
				for (int k=0;k<3;++k) pos[k]=v->pos[k]+velocity[k]*50.f*dt;
				col::Hit hit{};
				float waterZ;
				const float probe[]={pos[0],pos[1],pos[2]-1};
				const bool loaded=col::available() && col::inWindow(pos[0],pos[1]);
				if ((loaded && col::castSegment(v->pos,probe,hit)) || (drop>=25 && !loaded) ||
				    pos[2]<-100 || drop>=800 || (water::levelAt(pos[0],pos[1],waterZ) && pos[2]<=waterZ)) {
					cancelFlight(i);
					veh::blowUp(id);
					continue;
				}
				const float x=v->fwd[0]+dt*2*v->fwd[1],y=v->fwd[1]-dt*2*v->fwd[0];
				const float right[]={y,-x,.38f},forward[]={x,y,-.22f};
				veh::playbackPose(id,pos,right,forward,velocity);
				continue;
			}
			if ((g.actor && !getCharPos(g.actor,g.x,g.y,g.z)) ||
			    (g.car && !getCarPos(g.car,g.x,g.y,g.z))) { cancelFlight(i); continue; }
			if (g.attack) {
				if (isPlayerDead() || scm_host::rules().playerRemoved) { cancelFlight(i); continue; }
				if (cutscene::active() || world::area()) continue;
				auto& wait=s_flights[i].wait;
				wait=wait>ms ? wait-ms : 0;
				const float dx=g.x-v->pos[0],dy=g.y-v->pos[1],dz=g.z-v->pos[2];
				const float range=fmaxf(40,(g.attack==0x08A2 ? g.high : g.radius)+10);
				if (!wait && dx*dx+dy*dy+dz*dz<=range*range) {
					const bool secondary=v->targeting.selection!=0;
					wait=secondary ? 2500 : 1500;
					const float end[]={g.x,g.y,g.z+1};
					if (clearSight(v->pos,end,scm::Sight::Buildings|scm::Sight::Objects)) {
						weaponmodel::addTracer(v->pos,end,true);
						airHit(id,secondary);
					}
				}
			}
			if (g.plane!=scm::PlaneOrder::None) {
				updatePlane(i,g,*v,dt);
				// Flight poses can advance before the road physics slot is placed.
				for (unsigned n=0;n<ticks && v->temporary.ticks;++n) v->temporary.tick();
				continue;
			}
			if (flyHeli(id,*v,g,dt)) {
				cancelFlight(i);
				veh::holdPosition(id);
				v->handbrake=true;
				v->engineOn=false;
			}
		}
	}
	int createTrain(int type, float x, float y, float z, bool forward) override {
		if ((unsigned)type > 15 || !isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
		const int h=createCar(scm::trainModel(type,0),x,y,z);
		if (!h) return 0;
		veh::missionTrain(s_cars[h-1],forward,type);
		// Keep two slots for other mission vehicles. Scripts can still
		// request a specific missing carriage if capacity permits.
		for (int n=1;veh::count()<veh::MAX-2 && scm::trainModel(type,n)>0;++n)
			if (carriage(h,n)<0) break;
		veh::setTrainPos(s_cars[h-1],x,y,z);
		return h;
	}
	void setTrainPos(int car,float x,float y,float z) override {
		veh::setTrainPos(trainId(car),x,y,z);
	}
	void trainSpeed(int car, float speed, bool cruise) override {
		if (isfinite(speed)) veh::setTrainSpeed(trainId(car),speed,cruise);
	}
	bool nearestPedNode(float& x, float& y, float& z) override {
		const int i = peddata::nearestNode(x,y,z,100.f);
		const auto* n = i >= 0 ? peddata::node(i) : nullptr;
		if (!n) return false;
		x = peddata::nodeX(n); y = peddata::nodeY(n); z = peddata::nodeZ(n);
		return true;
	}
	void appropriateWeather() override {
		weather::setToAppropriateTypeNow(player::g.x,player::g.y);
	}
	const char* messageText(const char* key) override {
		const auto* s=(const char*)TheText.get(key);
		return s && strcmp(s,"MISSING") ? s : nullptr;
	}
	int formattedWidth(const char* text,const scm::TextStyle& style) override {
		return hudfont::scriptWidth(style,text);
	}
	int stringWidth(const char* key, const scm::TextStyle& style) override {
		const auto* text = (const char*)TheText.get(key);
		return text && strcmp(text,"MISSING") ? hudfont::scriptWidth(style,text) : 0;
	}
	int trainId(int h) {
		return doesCarExist(h) ? veh::trainHead(s_cars[h-1]) : -1;
	}
	void finishTrains(int h,bool destroy) override {
		const int selected=h ? trainId(h) : -1;
		if (h && selected<0) return;
		for (int i=0; i<MAX_SCRIPT_CARS; ++i) {
			const int id=s_cars[i];
			if (id<0 || (h && id!=selected) || s_refs[i]!=CarRef::Mission || veh::trainHead(id)!=id ||
			    !veh::get(id)->scriptOwned) continue;
			// Release coach handles before dropping the engine's ownership.
			for (int j=0; j<MAX_SCRIPT_CARS; ++j)
				if (j!=i && trainId(j+1)==id) {
					if (destroy) deleteCar(j+1);
					else releaseCar(j+1);
				}
			if (destroy) deleteCar(i+1);
			else releaseCar(i+1);
		}
	}
	int caboose(int h) override {
		const int id=trainId(h);
		if (id<0) return -1;
		const int last=veh::lastCoach(id);
		return carriage(h,last);
	}
	bool trainClockwise(int h) override { return veh::trainClockwise(trainId(h)); }
	bool trainDerailed(int h) override { return veh::trainDerailed(trainId(h)); }
	bool trainStation(int h,bool skip) override {
		return veh::trainStation(trainId(h),getIntStat(181),skip);
	}
	void trainStops(int h,bool on) override { veh::trainStops(trainId(h),on); }

	int boatId(int h) {
		if (isCarDead(h)) return -1;
		const int id=s_cars[h-1];
		return veh::get(id)->cls==veh::CLS_BOAT ? id : -1;
	}
	void boatGoto(int h,float x,float y,float) override {
		const int id=boatId(h);
		if (id>=0 && isfinite(x) && isfinite(y) && fabsf(x)<=32768 && fabsf(y)<=32768)
			veh::scriptDrive(id,x,y,10.f);
	}
	void boatStop(int h) override {
		const int id=boatId(h);
		if (id<0) return;
		veh::scriptDrive(id,0,0,0);
		veh::get(id)->engineOn=false;
	}
	void boatCruise(int h,float speed) override {
		if (boatId(h)>=0) setCruiseSpeed(h,speed);
	}
	void boatAnchor(int h,bool on) override { veh::anchorBoat(boatId(h),on); }
	void removeTrains() override {
		for (int id=0; id<veh::MAX; ++id)
			if (auto* v=veh::get(id); v && v->cls == veh::CLS_TRAIN) veh::remove(id);
	}
	void carDirt(int handle,uint8_t dirt) override {
		if (doesCarExist(handle)) veh::get(s_cars[handle-1])->dirt=dirt;
	}
	void selectCarWeapon(int handle,int selection) override {
		if (doesCarExist(handle)) veh::get(s_cars[handle-1])->targeting.selection=selection;
	}
	void carPolicy(int handle, int op, bool enabled) override {
		if (!doesCarExist(handle)) return;
		auto* v = veh::get(s_cars[handle-1]);
		if (op == 0x0428) veh::avoidTransitions(s_cars[handle-1],enabled);
		else if (op == 0x09B0) v->ignoreEntry = !enabled;
		else if (op == 0x0A1C) v->muteHeli = enabled;
		else if (op==0x084E || op==0x08F2) {
			v->targeting.set(op,enabled);
			if (player::aimLock().vehicle==s_cars[handle-1] &&
			    !v->targeting.eligible(player::g.weaponType==player::WEAPON_RLAUNCHER_HS))
				player::clearAimLock();
		}
		else if (op == 0x08F3) v->freebies=enabled;
		else if (op == 0x0A21) v->improvedHandling=enabled;
		else v->lane.set(op,enabled);
		if (op==0x0428 || op==0x0466 || op==0x0714) refreshRoute(handle);
	}
	void setDrivingStyle(int handle, int style) override {
		if (doesCarExist(handle) && style >= 0 && style <= 6)
			veh::get(s_cars[handle-1])->drivingStyle = style;
	}
	bool emergencyVehicle(int handle) override {
		if (!doesCarExist(handle)) return false;
		const auto* v = veh::get(s_cars[handle-1]);
		return v->policePursuit || scm::TrafficRules::emergencyModel(v->modelId);
	}
	int contactSlot(scm::Parent kind, int h) override {
		if (kind==scm::Parent::Car)
			return doesCarExist(h) ? contacts::car(s_cars[h-1]) : -1;
		if (!doesCharExist(h)) return -1;
		return h==1 ? contacts::Player : contacts::ped(s_peds[h-100].worldPed);
	}
	bool contactEnabled(scm::Parent kind, int h) override {
		if (kind==scm::Parent::Car) {
			if (!doesCarExist(h)) return false;
			const auto* v=veh::get(s_cars[h-1]);
			return !v->noCollision && v->inArea(world::area());
		}
		if (!doesCharExist(h)) return false;
		if (h==1) return !scm_host::rules().playerCombat.noCollision;
		const auto& p=s_peds[h-100];
		return p.activeArea() && !p.hidden && !p.state.combat.noCollision;
	}
	bool prone(int h) override {
		if (h==1) return player::isDown();
		if (isCharDead(h)) return true;
		peds::Info info{};
		return peds::info(s_peds[h-100].worldPed,info) &&
		       (info.task==peds::TASK_FALL || info.task==peds::TASK_GETUP || info.task==peds::TASK_DIVE);
	}
	bool charTouchingCar(int actor, int car) override {
		if (!contactEnabled(scm::Parent::Char,actor) || !contactEnabled(scm::Parent::Car,car) ||
		    charInAnyCar(actor)) return false;
		if (contacts::recent.hit(contactSlot(scm::Parent::Char,actor),contacts::car(s_cars[car-1]))) return true;
		float x, y, z;
		if (!getCharPos(actor, x, y, z)) return false;
		return veh::touchesPed(s_cars[car - 1], x, y, z, prone(actor));
	}
	bool carInWater(int car) override {
		return doesCarExist(car) && veh::waterContact(*veh::get(s_cars[car-1]));
	}
	void tryUnstick(int car) override {
		if (!isCarDead(car) && !playingRecording(car)) veh::tryUnstick(s_cars[car-1]);
	}
	bool recoverCar(int car, int nodes) override {
		if (isCarDead(car) || playingRecording(car) || !veh::recoverOnRoad(s_cars[car-1],nodes)) return false;
		refreshRoute(car);
		return true;
	}
	bool isCarUpsideDown(int handle) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return false;
		const veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		return v && v->up[2] < -0.5f;
	}
	void setCarEngineOn(int handle, bool on) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return;
		veh::Vehicle* v = veh::get(s_cars[handle - 1]);
		if (v) v->engineOn = on && !v->mods.engineBroken && v->status!=veh::STATUS_WRECKED;
	}
	void explodeCar(int handle) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARS) return;
		if (s_cars[handle - 1] >= 0) veh::blowUp(s_cars[handle - 1]);
	}

	// Objects, Pickups & Mission Spheres
	void placeLinked(int h,const scm::ObjectPose& pose,int parent) override {
		if (!doesCarExist(h)) return;
		const int id=s_cars[h-1];
		auto* v=veh::get(id);
		if (!v->linked) {
			stopPlayback(h,false);
			cancelFlight(h-1);
			v->linked=true;
		}
		const auto* lead=doesCarExist(parent) ? veh::get(s_cars[parent-1]) : nullptr;
		const float zero[3]={};
		veh::playbackPose(id,pose.pos,pose.basis[0],pose.basis[1],lead ? lead->moveSpeed : zero);
	}
	void releaseLinked(int h,const float* impulse,bool spin) override {
		if (doesCarExist(h)) veh::releaseLink(s_cars[h-1],impulse,spin);
	}
	bool carPose(int h, scm::ObjectPose& pose) override {
		if (!doesCarExist(h)) return false;
		const auto* v = veh::get(s_cars[h-1]);
		memcpy(pose.pos, v->pos, sizeof pose.pos);
		memcpy(pose.basis[0], v->right, sizeof v->right);
		memcpy(pose.basis[1], v->fwd, sizeof v->fwd);
		memcpy(pose.basis[2], v->up, sizeof v->up);
		pose.heading = veh::heading(*v) * RAD_TO_DEG;
		return true;
	}
	bool objectInWater(const scm::Object& o) override {
		float level;
		return !world::area() && (!o.area || o.area == 13) &&
		       water::levelAt(o.pos[0],o.pos[1],level) && o.pos[2] < level;
	}
	void objectBounds(const scm::Object& o, float* box) override {
		const int model = world::scriptModel(o.model);
		const auto* colModel = model >= 0 ? col::residentModel(model) : nullptr;
		if (!colModel) return;
		for (int i=0; i<3; ++i) {
			box[i] = colModel->bmin[i]/128.f;
			box[i+3] = colModel->bmax[i]/128.f;
		}
	}
	bool objectBlocked(int h, const scm::ObjectPose& next) override {
		const auto* o = objects.get(h);
		if (!o || !o->collision || o->removal || (o->area != 13 && o->area != world::area())) return false;
		const int model = world::scriptModel(o->model);
		const auto* bounds = model >= 0 ? col::residentModel(model) : nullptr;
		// Test the proposed pose against actors, never against the door's own
		// previous COL. Use a small box while its COL is still streaming.
		auto inside = [&](float x, float y, float z, float radius) {
			for (int k = 0; k < 3; ++k) {
				const auto* axis = next.basis[k];
				const float d = (x-next.pos[0])*axis[0] + (y-next.pos[1])*axis[1] + (z-next.pos[2])*axis[2];
				const float lo = bounds ? bounds->bmin[k] / 128.f : -0.5f;
				const float hi = bounds ? bounds->bmax[k] / 128.f : 0.5f;
				if (d < lo-radius || d > hi+radius) return false;
			}
			return true;
		};
		if (!player::driving() && inside(player::g.x, player::g.y, player::g.z + 1, col::PED_RADIUS)) return true;
		for (int i = 0; i < peds::MAX; ++i) {
			peds::Info p;
			if (peds::info(i, p) && p.used && inside(p.x, p.y, p.z + 1, col::PED_RADIUS)) return true;
		}
		for (int i = 0; i < veh::MAX; ++i) {
			const auto* v = veh::get(i);
			if (v && v->inArea(world::area()) && !objectIgnoresVehicle(h, i) && inside(v->pos[0], v->pos[1], v->pos[2], 1.f)) return true;
		}
		return false;
	}
	bool garageCamera() const override {
		if (world::area() || !scm_host::rules().presentation.fixedCollision) return false;
		const auto& p=player::g;
		const int x=int(p.x*8), y=int(p.y*8), z=int(p.z*8);
		for (int i=0;i<s_garages.count;++i)
			if (s_garages.entries[i].contains(x,y,z)) return true;
		return false;
	}
	void clipCamera(scm::CameraView& view) const override {
		col::Hit hit;
		if (col::available() && col::castSegment(view.target,view.eye,hit)) view.shorten(hit.t);
	}
	scm::CameraView gameCamera() override {
		scm::CameraView view;
		float sy, cy, sp, cp;
		trig::sincos(garageCamera() ? player::g.heading : player::camYaw(), sy, cy);
		trig::sincos(player::camPitch(), sp, cp);
		const float dist = player::camDist();
		view.target[0] = player::g.x;
		view.target[1] = player::g.y;
		view.target[2] = player::viewZ() + player::camLookH();
		view.eye[0] = view.target[0] + sy*cp*dist;
		view.eye[1] = view.target[1] - cy*cp*dist;
		view.eye[2] = view.target[2] + sp*dist;
		return view;
	}
	void faceCamera(bool front) override {
		player::positionEntryCamera(player::g.heading + (front ? 3.14159265f : 0.f));
	}
	void setIpl(const char* name, bool enabled, bool discreet) override {
		world::setIpl(name,enabled,discreet);
	}
	int objectArea() const override { return world::area(); }
	int mapObjectState(int model,float x,float y,float z,float best,bool smashedOnly,int state) override {
		return world::mapObjectState(model,x,y,z,best,smashedOnly,state);
	}
	bool editBuilding(float x,float y,float z,float r,int from,int value,bool swap) override {
		return world::editBuilding(x,y,z,r,from,value,swap);
	}
	bool worldOccupied(const scm::AreaBox& b,int mask) override {
		using S=scm::Sight;
		if ((mask&S::Buildings) && col::buildingInBox(b.lo,b.hi)) return true;
		if (mask&S::Chars) {
			const auto& g=player::g;
			if (b.overlaps(g.x,g.y,g.z+.9f,.35f,.9f)) return true;
			for (int i=0;i<peds::MAX;++i) {
				peds::Info p;
				if (peds::info(i,p) && b.overlaps(p.x,p.y,p.z+.9f,.35f,.9f)) return true;
			}
		}
		if (mask&S::Cars) for (int i=0;i<veh::MAX;++i) {
			const auto* v=veh::get(i);
			if (!v || !v->inArea(world::area())) continue;
			const auto* m=vehmdl::get(v->model);
			if (!m || m->state!=vehmdl::STATE_READY) {
				if (b.overlaps(v->pos[0],v->pos[1],v->pos[2],2,1)) return true;
				continue;
			}
			const float* axes[]={v->right,v->fwd,v->up};
			scm::AreaBox bounds{};
			for (int k=0;k<3;++k) {
				bounds.lo[k]=bounds.hi[k]=v->pos[k];
				for (int j=0;j<3;++j) {
					const float a=axes[j][k]*m->bmin[j],c=axes[j][k]*m->bmax[j];
					bounds.lo[k]+=a<c ? a : c;
					bounds.hi[k]+=a<c ? c : a;
				}
			}
			if (bounds.intersects(b)) return true;
		}
		return false;
	}
	int bindObjectClip(int h, const char* name, const char* block) override {
		if (!objects.get(h)) return 0;
		auto* clip = animstore::acquire(animstore::scriptBlock(block), name);
		if (!clip) return 0;
		const int length = anim::objectDuration(animstore::entry(clip));
		if (!length) { animstore::release(clip); return 0; }
		releaseObjectClip(h);
		s_objectClips[h-1] = clip;
		return length;
	}
	void releaseObjectClip(int h) override {
		if (h < 1 || h > scm::ObjectPool::Capacity) return;
		animstore::release(s_objectClips[h-1]);
		s_objectClips[h-1] = nullptr;
	}
	void deleteObject(int h) override {
		if (!objects.get(h)) return;
		if (player::aimLock().object==h) player::clearAimLock();
		radar::script().detach(Radar::Object, h);
		Host::deleteObject(h);
	}
	void clearParkedLot() override {
		for (auto& cg:s_carGens) {
			if (!cg.used || !cg.oneShot || !cg.spec.parkingLot) continue;
			const int id=cg.spawnedVeh;
			const auto spec=cg.spec;
			cg={};
			if (id<0 || id==player::vehicleId()) continue;
			bool reserved=false;
			for (const auto& p:s_peds) if (p.used && p.car && s_cars[p.car-1]==id) reserved=true;
			if (reserved) continue;
			const auto* v=veh::get(id);
			if (!v || !v->generatedUnowned || v->playerOwned || v->scriptOwned || v->npcDriver ||
			    v->scriptDriver || v->linked || v->playback || v->status!=veh::STATUS_PHYSICS) continue;
			const float dx=v->pos[0]-spec.x,dy=v->pos[1]-spec.y;
			if (dx*dx+dy*dy<9 && fabsf(v->pos[2]-spec.z)<3) veh::remove(id);
		}
	}
	void parkRandomCar(const scm::CarGenerator& spec) override {
		// Deduplicate repeated requests while the player approaches the lot.
		for (const auto& g:s_carGens) if (g.used && g.oneShot && g.spec.x==spec.x &&
		    g.spec.y==spec.y && g.spec.z==spec.z) return;
		const int h=createCarGenerator(spec);
		if (!h) return;
		auto& g=s_carGens[h-1];
		g.oneShot=true;
		g.remaining=1;
	}
	void parkingNode(scm::ParkingSearch& box) override {
		if (world::area()) return;
		for (const auto& g:s_carGens) if (g.used)
			box.consider(g.spec.x,g.spec.y,g.spec.z);
		// DS road cells lack the original parking bit. Prefer known generators.
		if (box.best>=0 || fabsf(box.center[0])>4096 || fabsf(box.center[1])>4096) return;
		const float radius=fminf(160.f,fmaxf(box.hi[0]-box.center[0],box.hi[1]-box.center[1]));
		peddata::forRoadNodesNear(box.center[0],box.center[1],radius,[&](int i) {
			const auto* n=peddata::roadNode(i);
			if (n && n->numLinks && !(n->flags & (peddata::ROAD_SWITCHED_OFF|peddata::ROAD_BLOCK|peddata::ROAD_WATER)))
				box.consider(peddata::nodeX(n),peddata::nodeY(n),peddata::nodeZ(n));
			return true;
		});
	}
	int createCarGenerator(const scm::CarGenerator& spec) override {
		for (int i = 0; i < MAX_SCRIPT_CARGENS; i++) {
			if (s_carGens[i].used) continue;
			s_carGens[i] = { spec, timing::vblanks(), true, 0, -1 };
			return i + 1;
		}
		return 0;
	}
	void setGeneratorOwned(int handle, bool owned) override {
		if (handle < 1 || handle > MAX_SCRIPT_CARGENS) return;
		auto& cg = s_carGens[handle - 1];
		if (!cg.used) return;
		cg.spec.owned = owned;
		if (auto* v = veh::get(cg.spawnedVeh)) v->generatedUnowned = !owned;
	}
	void switchCarSiren(int handle, bool on) override {
		if (doesCarExist(handle)) veh::switchSiren(s_cars[handle - 1], on);
	}
	void setCarVisible(int handle, bool on) override {
		if (doesCarExist(handle)) veh::get(s_cars[handle - 1])->hidden = !on;
	}
	bool actorVisible(int h) override {
		if (h==1) return !rules().playerRemoved && !rules().hidePlayer && !player::hiddenInVehicle();
		if (h<100 || !doesCharExist(h)) return false;
		const auto& p=s_peds[h-100];
		return p.activeArea() && !p.hidden && !p.state.invisible && p.worldPed>=0;
	}
	float sightRange(int h) override {
		if (h==1) return 30;
		const auto& p=s_peds[h-100];
		return p.state.customRange ? p.state.range : p.pedType==6 ? 30 :
		       p.pedType>=7 && p.pedType<=16 ? 26 : 10;
	}
	bool seesDead(int actor,int type) override {
		for (int i=0;i<peds::MAX;++i) {
			peds::Info p;
			if (!peds::info(i,p) || p.health>0 || p.pedType!=type) continue;
			const float target[]={p.x,p.y,p.z+.25f};
			if (sees(actor,target,true)) return true;
		}
		return false;
	}
	bool socialReady(int h) override {
		if (!actorVisible(h) || passengerBusy(h) || animationBlocked(h)) return false;
		if (h==1) return !player::isDown() && !player::jumping() && !shooting(1);
		const auto& p=s_peds[h-100];
		peds::Info info{};
		return !p.held() && peds::info(p.worldPed,info) && info.task<=peds::TASK_FOLLOW;
	}
	void stopSocialClip(int actor,int op) override {
		auto* t=track(actor);
		if (t && t->command(0x062E,nullptr,op)==1) t->stopBody();
	}
	bool clearActorSight(int actor,int subject,const float* a,const float* b) override {
		if (!clearSight(a,b,scm::Sight::Buildings|scm::Sight::Objects)) return false;
		float limit=1.f;
		return firstVehicle(a,b,limit,occupiedVehicleSlot(actor),
		                    subject ? occupiedVehicleSlot(subject) : -1,true)<0;
	}
	static int firstVehicle(const float* a,const float* b,float& limit,int skip,int other=-1,bool vision=false) {
		int found=-1;
		for (int i=0;i<veh::MAX;++i) {
			const auto* v=veh::get(i);
			if (i==skip || i==other || !v || !v->inArea(world::area()) ||
			    (vision ? (v->hidden || !v->scriptAlpha) : v->noCollision)) continue;
			const auto* m=vehmdl::get(v->model);
			if (!m) continue;
			// Clip against the three slabs of the rotated body box.
			float lo=0,hi=1;
			const float* axes[]={v->right,v->fwd,v->up};
			for (int j=0;j<3 && lo<=hi;++j) {
				float start=0,d=0;
				for (int k=0;k<3;++k) {
					start+=(a[k]-v->pos[k])*axes[j][k];
					d+=(b[k]-a[k])*axes[j][k];
				}
				if (fabsf(d)<.00001f) {
					if (start<m->bmin[j] || start>m->bmax[j]) hi=-1;
					continue;
				}
				float t0=(m->bmin[j]-start)/d,t1=(m->bmax[j]-start)/d;
				if (lo<(d>0?t0:t1)) lo=d>0?t0:t1;
				if (hi>(d>0?t1:t0)) hi=d>0?t1:t0;
			}
			if (lo<=hi && lo<limit) { limit=lo; found=i; }
		}
		return found;
	}
	void triggerCharge(const scm::WorldEffects::Charge& event) override {
		if (event.vehicle<0) {
			weaponmodel::spawnExplosion(event.x,event.y,event.z);
			return;
		}
		const auto* v=veh::get(event.vehicle);
		if (!v || !v->inArea(world::area()) || v->status==veh::STATUS_WRECKED ||
		    !rules().allowsCar(v->rules,scm::EntityRules::Explosion,true)) return;
		carDamaged(event.vehicle,-1,true,scm::Blast);
		veh::blowUp(event.vehicle);
	}
	void scriptTrace(const float* a,const float* b,int amount,int source) override {
		const int skip=source && doesCarExist(source) ? s_cars[source-1] : -1;
		if (source && (skip<0 || !veh::get(skip)->inArea(world::area()))) return;
		float delta[3],length=0;
		for (int i=0;i<3;++i) {
			if (!(fabsf(a[i])<=16000 && fabsf(b[i])<=16000)) return;
			delta[i]=b[i]-a[i];
			length+=delta[i]*delta[i];
		}
		if (length<.0001f) return;
		col::Hit wall{};
		const bool blocked=col::available() && col::castSegment(a,b,wall);
		float limit=blocked ? wall.t : 1.001f;
		const int car=firstVehicle(a,b,limit,skip);
		// Same three body spheres as clearSight. Resolve only the first contact.
		int actor=-1;
		auto body=[&](int id,float x,float y,float z) {
			for (int i=0;i<3;++i) {
				const float dx=x-a[0],dy=y-a[1],dz=z+.4f+.55f*i-a[2];
				const float t=(dx*delta[0]+dy*delta[1]+dz*delta[2])/length;
				if (t<0 || t>1) continue;
				const float r=i==2 ? .35f : .43f;
				const float gap=r*r-(dx*dx+dy*dy+dz*dz-t*t*length);
				if (gap<0) continue;
				const float near=fmaxf(0,t-sqrtf(gap/length));
				if (near<limit) { limit=near; actor=id; }
			}
		};
		if (actorVisible(1) && !isPlayerDead()) body(peds::MAX,player::g.x,player::g.y,player::g.z);
		for (int i=0;i<peds::MAX;++i) {
			peds::Info p{};
			if (peds::info(i,p) && p.health>0 && (skip<0 || !peds::inVehicle(i,skip))) body(i,p.x,p.y,p.z);
		}
		float end[3];
		for (int i=0;i<3;++i) end[i]=a[i]+delta[i]*fminf(1,limit);
		if (particles::enabled) weaponmodel::addTracer(a,end,limit<=1);
		if (amount<=0) return;
		if (actor==peds::MAX) {
			if (rules().player.allows(scm::EntityRules::Bullet)) player::takeDamage(amount);
		} else if (actor>=0) peds::scriptImpact(actor,amount,a);
		else if (car>=0) {
			auto* v=veh::get(car);
			if (!v || v->status==veh::STATUS_WRECKED || !rules().allowsCar(v->rules,scm::EntityRules::Bullet)) return;
			carDamaged(car,skip,false,scm::UnknownDamage);
			v->health-=amount;
			if (v->health<=0) veh::blowUp(car);
		} else if (blocked && wall.object) {
			if (auto* o=objects.get(wall.object)) o->hit(amount,scm::EntityRules::Bullet,scm::UnknownDamage,false);
		}
	}
	bool clearSight(const float* a,const float* b,int mask) override {
		using S=scm::Sight;
		for (int k=0;k<3;++k)
			if (!(fabsf(a[k])<=16000 && fabsf(b[k])<=16000)) return false;
		col::Hit hit;
		if ((mask&(S::Buildings|S::Objects)) &&
		    col::castSegment(a,b,hit,mask&S::Buildings,mask&S::Objects)) return false;
		if (mask&S::Cars) {
			float limit=1.001f;
			if (firstVehicle(a,b,limit,-1)>=0) return false;
		}
		auto sphere=[&](float x,float y,float z,float r) {
			const float dx=b[0]-a[0],dy=b[1]-a[1],dz=b[2]-a[2];
			x-=a[0]; y-=a[1]; z-=a[2];
			const float dot=x*dx+y*dy+z*dz, len=dx*dx+dy*dy+dz*dz;
			const float t=dot<=0 ? 0 : dot>=len ? 1 : dot/len;
			x-=t*dx; y-=t*dy; z-=t*dz;
			return x*x+y*y+z*z<=r*r;
		};
		if (mask&S::Chars) {
			auto body=[&](float x,float y,float z,bool dead) {
				return sphere(x,y,z+.4f,.43f) || (!dead &&
				       (sphere(x,y,z+.95f,.43f) || sphere(x,y,z+1.5f,.35f)));
			};
			const auto& cj=player::g;
			if (actorVisible(1) && body(cj.x,cj.y,cj.z,cj.health<=0)) return false;
			for (int i=0;i<peds::MAX;++i) {
				peds::Info p;
				if (peds::info(i,p) && body(p.x,p.y,p.z,p.health<=0)) return false;
			}
		}
		if (mask&S::Particles) for (const auto& s:vm().effects.slots)
			if (s.area==world::area() && (s.playing || s.remaining) &&
			    sphere(s.x,s.y,s.z,.5f)) return false;
		return true;
	}
	void requestPhoto(bool) override { video::requestPhoto(); }
	bool carOnScreen(int handle) override {
		return doesCarExist(handle) && veh::onScreen(s_cars[handle - 1]);
	}
	void switchCarGenerator(int handle, int amount) override {
		if (handle >= 1 && handle <= MAX_SCRIPT_CARGENS && s_carGens[handle - 1].used)
			s_carGens[handle - 1].remaining = amount <= 0 ? 0 : amount >= 101 ? 101 : amount;
	}
	void onMissionCleanup() override {
		s_playerGoal.op=0;
		for (auto& g:s_carGens) if (g.used && g.oneShot) g={};
		endRemote();
		player::clearRecovery();
		entryexits::resetScriptFlags();
		cj::scriptTrack().stop();
		animstore::clearScriptBlocks();
		pedmodel::clearSpecialNames();
		clearMissionUi();
		for (int i = 0; i < MAX_SCRIPT_PEDS; i++) if (s_peds[i].used) {
			if (s_peds[i].state.retained) continue;
			if (s_peds[i].keepTask && s_peds[i].health > 0) {
				s_peds[i].keepTask = false;
				continue;
			}
			if (s_peds[i].recruited) releaseChar(100 + i);
			else deleteChar(100 + i);
		}
		for (int i = 0; i < MAX_SCRIPT_CARS; i++) {
			if (s_cars[i] >= 0) releaseCar(i + 1);
		}
		s_recordings.reset(*this);
	}
	uint32_t pickupMinutes() override { return player::gameMinutesPassed(); }
	void removePickup(int handle) override {
		radar::script().detach(Radar::Pickup, handle);
		Host::removePickup(handle);
	}
	// Share the ring renderer while keeping checkpoint and sphere handles distinct.
	static ScriptSphere* checkpoint(int h) {
		if (h<1 || h>MAX_SCRIPT_SPHERES) return nullptr;
		auto& sp=s_spheres[h-1];
		return sp.used && sp.checkpoint ? &sp : nullptr;
	}
	int createCheckpoint(int, float x, float y, float z, float nx, float ny, float, float radius) override {
		const int h=addRing(x,y,z,radius,true);
		const float dx=nx-x,dy=ny-y;
		const float d2=dx*dx+dy*dy;
		if ((nx!=0 || ny!=0) && isfinite(d2) && d2>.0001f) {
			if (auto* sp=checkpoint(h)) {
				const float scale=1.f/sqrtf(d2);
				sp->dirX=dx*scale;
				sp->dirZ=-dy*scale;
			}
		}
		return h;
	}
	void moveCheckpoint(int h,float x,float y,float z) override {
		if (auto* sp=checkpoint(h)) { sp->x=x; sp->y=y; sp->z=z; }
	}
	void setCheckpointHeading(int h,float degrees) override {
		if (auto* sp=checkpoint(h)) {
			const float angle=degrees*(3.14159265f/180.f);
			sp->dirX=-sinf(angle);
			sp->dirZ=-cosf(angle);
		}
	}
	void deleteCheckpoint(int handle) override {
		if (auto* sp=checkpoint(handle)) sp->used=false;
	}
	void drawAreaCorner(float x,float y) override {
		if (s_locationCount>=sizeof s_locations/sizeof *s_locations) return;
		const float dx=x-player::g.x, dy=y-player::g.y;
		if (dx*dx+dy*dy<=60.f*60.f) drawLocation(x,y,getGroundZ(x,y,player::g.z),.2f);
	}
	void drawLocation(float x, float y, float z, float radius) override {
		if (s_locationCount >= sizeof s_locations / sizeof *s_locations) return;
		const float dx = x - player::g.x, dy = y - player::g.y;
		if (dx*dx + dy*dy > 60.f*60.f || !isfinite(x+y+z+radius)) return;
		s_locations[s_locationCount++] = { true, false, x, y, z, radius };
	}
	int addSphere(float x, float y, float z, float radius) override {
		return addRing(x, y, z, radius, false);
	}
	int addRing(float x, float y, float z, float radius, bool checkpoint) {
		for (int i = 0; i < MAX_SCRIPT_SPHERES; i++) {
			if (s_spheres[i].used) continue;
			s_spheres[i] = { true, checkpoint, x, y, z, radius > 0.3f ? radius : 1.5f };
			return i + 1;
		}
		return 0;
	}
	void removeSphere(int handle) override {
		if (handle >= 1 && handle <= MAX_SCRIPT_SPHERES && !s_spheres[handle - 1].checkpoint) s_spheres[handle - 1].used = false;
	}

	// World, Time, Weather, Area, Ground-Z, Stats & Entry-Exits
	void advanceDay() override { player::advanceDay(); }
	void readClock(scm::ClockSnapshot& c) override {
		getTimeOfDay(c.hour, c.minute);
		c.second = player::clockSeconds();
		c.day = player::g_clockDay;
		c.month = player::g_clockMonth;
		c.weekday = player::g_weekday;
	}
	void restoreClock(const scm::ClockSnapshot& c) override {
		player::setClock(c.hour, c.minute, c.second);
		player::g_clockDay = c.day;
		player::g_clockMonth = c.month;
		player::g_weekday = c.weekday;
	}
	void setTimeOfDay(int h, int m) override { player::setClock((unsigned)(h % 24), (unsigned)(m % 60)); }
	void getTimeOfDay(int& h, int& m) override { h = (int)player::g_clockH; m = (int)player::g_clockM; }
	void forceWeather(int w, bool now) override {
		if (w < 0 || w > 22) return;
		if (now) weather::forceWeatherNow((weather::Type)w);
		else weather::forceWeather((weather::Type)w);
	}
	void releaseWeather() override { weather::releaseWeather(); }
	void setArea(int area) override {
		if (area == world::area() || area < 0 || area > 18) return;
		world::setArea(area);
		col::resetScene();
		if (entryexits::destinationArea(entryexits::playerEntry()) != area)
			entryexits::setPlayerEntry(-1);
	}
	int charArea(int actor) override {
		if (actor == 1) return world::area();
		return doesCharExist(actor) ? s_peds[actor - 100].area : 0;
	}
	void setCharArea(int actor, int area) override {
		if (area < 0 || area > 18 || !doesCharExist(actor)) return;
		if (actor == 1) {
			setArea(area);
			if (player::driving() && !player::hiddenInVehicle()) {
				auto* v = veh::get(player::vehicleId());
				if (v && !v->inArea(area)) moveVehicleArea(player::vehicleId(),area);
			}
			return;
		}
		auto& p = s_peds[actor - 100];
		if (p.area == area) return;
		p.waitingCar = 0;
		if (!p.car || !world::shareArea(vehicleArea(p.car),area)) {
			p.trip = Trip::None;
			detach(p,true);
		}
		moveActorArea(p,area);
	}
	int nearestEntry(float x,float y,float radius) override { return entryexits::nearest(x,y,radius); }
	void useEntry(int actor, float x, float y, float radius) override {
		if (!doesCharExist(actor)) return;
		const int index = entryexits::nearest(x, y, radius);
		const int area = entryexits::destinationArea(index);
		if (!world::validArea(area)) return;
		setCharArea(actor, area);
		if (actor == 1) entryexits::setPlayerEntry(index);
		else s_peds[actor - 100].entryPlusOne = index + 1;
	}
	void usedEntry(int actor, char* name, float* pos) override {
		const int index = !doesCharExist(actor) ? -1 :
			actor == 1 ? entryexits::playerEntry() : s_peds[actor - 100].entryPlusOne - 1;
		entryexits::describe(index, name, pos);
	}
	void disableEntries(bool disabled) override { entryexits::disableAll(disabled); }
	void namedEntryFlag(const char* name, int mask, bool state) override {
		entryexits::setNamedFlag(name, mask, state);
	}
	void closestEntryFlag(float x, float y, float radius, int mask, bool state) override {
		entryexits::setFlag(entryexits::nearest(x, y, radius), mask, state);
	}
	int getArea() override { return world::area(); }
	float getGroundZ(float x, float y, float z) override {
		col::Hit h{};
		if (col::available() && col::groundAt(x, y, z + 5.0f, z - 80.0f, h)) return h.z;
		return z;
	}
	float totalRespect() override {
		// Native story milestones are percentage points, stat 64 uses 0..1000.
		return fmaxf(player::g.missionRespect * 10.f, getFloatStat(64));
	}
	bool canDismiss(int actor) override {
		if (actor < 100 || !doesCharExist(actor)) return false;
		const auto& p = s_peds[actor - 100];
		return p.recruited && !(p.rules.flags & scm::EntityRules::NeverLeave);
	}
	void setGroupWarp(float x, float y, float radius, bool enable) override {
		entryexits::setGroupWarp(x, y, radius, enable);
	}
	static void placeFollower(ScriptPed& p, int slot) {
		const auto& g = player::g;
		const float side = (slot & 1) ? -0.8f : 0.8f;
		const float back = 0.8f * (1 + slot / 2);
		const float c = cosf(g.heading), s = sinf(g.heading);
		p.x = g.x + c * side + s * back;
		p.y = g.y + s * side - c * back;
		p.z = g.z;
		p.area = world::area();
		p.entryPlusOne = p.area ? entryexits::playerEntry() + 1 : 0;
		p.heading = g.heading * RAD_TO_DEG;
		if (p.worldPed < 0) {
			p.restoring = true;
			return;
		}
		peds::setGroupArea(p.worldPed, p.area, p.x, p.y, p.z);
		peds::setScriptPedHeading(p.worldPed, g.heading);
	}
	void hideGang(bool hide) override {
		auto& group = vm().groups().entries[0];
		for (int i = 0; i < scm::Groups::Capacity; ++i) {
			const int actor = group.members[i];
			if (actor < 100 || !doesCharExist(actor)) continue;
			auto& p = s_peds[actor - 100];
			if (p.hidden == hide || isCharDead(actor)) continue;
			p.hidden = hide;
			if (hide) {
				detach(p);
				p.waitingCar = 0;
				getCharPos(actor, p.x, p.y, p.z);
				if (p.worldPed >= 0) peds::setGroupArea(p.worldPed, -1, p.x, p.y, p.z);
			} else placeFollower(p, i);
		}
	}
	void switchEntryExit(const char* name, bool enable) override {
		entryexits::setScriptEnabled(name, enable);
	}
	void setIntStat(int statId, int value) override {
		if (statId==326 && unsigned(value)>=11) value=0;
		if (statId >= 0 && statId < MAX_INT_STATS) s_intStats[statId] = value;
	}
	int getIntStat(int statId) override {
		return statId >= 0 && statId < MAX_INT_STATS ? s_intStats[statId] : 0;
	}
	void setFloatStat(int statId, float value) override {
		auto& g = player::g;
		if (statId == 21) player::setBodyStats(value, g.muscle);
		else if (statId == 22) g.fitness.stamina = fminf(1000.f, fmaxf(0.f, value));
		else if (statId == 23) player::setBodyStats(g.fat, value);
		else if (statId == 24) g.fitness.setHealthStat(int(fminf(1000.f, fmaxf(569.f, value))), g.maxHealth, g.health);
		else if (statId >= 0 && statId < MAX_STATS) s_floatStats[statId] = value;
	}
	float getFloatStat(int statId) override {
		const auto& g = player::g;
		if (statId == 21) return g.fat;
		if (statId == 22) return g.fitness.stamina;
		if (statId == 23) return g.muscle;
		if (statId == 24) return g.fitness.healthStat;
		return statId >= 0 && statId < MAX_STATS ? s_floatStats[statId] : 0.0f;
	}

	// Cutscenes, Text, Audio & Blips
	// Stage the SCM label here. START schedules the normal loading jobs, so
	// scripts polling 06B9 can also progress when a scene was not converted.
	bool explodeSceneCar(int handle, bool effect, bool sound) override {
		if (!doesCarExist(handle)) return false;
		const int id = s_cars[handle - 1];
		if (veh::get(id)->status == veh::STATUS_WRECKED) return false;
		veh::blowUpCutscene(id, effect, sound);
		return true;
	}
	void appendSceneModel(const char* model, const char* anim) override {
		cutscene::appendModel(model, anim);
	}
	void sceneOffset(float* xyz) override {
		if (s_sceneState == SceneState::Staged) memcpy(xyz, s_stagedOffset, sizeof s_stagedOffset);
		else cutscene::getOffset(xyz);
	}
	void preloadBeat(int id) override { audio::preloadBeat(id); }
	void beatProximity(int offset, int& time, int& type, int& index) override {
		audio::beatProximity(offset, time, type, index);
	}
	int beatStatus() override { return audio::beatStatus(); }
	void playBeat() override { audio::playBeat(); }
	void stopBeat() override { audio::stopBeat(); }
	void pauseBeat(bool pause) override { audio::pauseBeat(pause); }

	void loadCutscene(const char* name) override {
		cutscene::clearSkip();
		s_sceneState = SceneState::Missing;
		memset(s_stagedOffset, 0, sizeof s_stagedOffset);
		if (!name || !*name || strlen(name) >= sizeof s_sceneName) return;
		char label[sizeof s_sceneName] = {};
		for (int i = 0; name[i]; ++i) {
			char c = name[i];
			if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
			if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9')) return;
			label[i] = c;
		}
		char path[64];
		snprintf(path, sizeof path, "game:/anim/cuts/%s.cut", label);
		if (cutscene::enabled()) {
			FILE* f = fopen(path, "rb");
			if (!f) {
				hud::log("scm: skipping missing scene %s", label);
				return;
			}
			// GET_CUTSCENE_OFFSET may run before START schedules the full scene.
			char line[128];
			for (int i = 0; i < 16 && fgets(line, sizeof line, f); ++i) {
				float x, y, z;
				if (sscanf(line, "offset %f %f %f", &x, &y, &z) == 3) {
					s_stagedOffset[0] = x;
					s_stagedOffset[1] = y;
					s_stagedOffset[2] = z;
					break;
				}
			}
			fclose(f);
		}
		memcpy(s_sceneName, label, sizeof label);
		s_sceneState = SceneState::Staged;
	}
	bool hasCutsceneLoaded() override {
		return s_sceneState == SceneState::Staged || s_sceneState == SceneState::Missing;
	}
	void startCutscene() override {
		if (s_sceneState == SceneState::Missing) cutscene::clearAppends();
		if (s_sceneState != SceneState::Staged) return;
		// Only a queued transition will call sceneTransitionDone().
		s_sceneState = cutscene::triggerChain(s_sceneName) ? SceneState::Queued : SceneState::Idle;
	}
	bool hasCutsceneFinished() override { return s_sceneState != SceneState::Queued && !cutscene::active(); }
	void clearCutscene() override { s_sceneState = SceneState::Idle; cutscene::clearAppends(); cutscene::stop(); }

	void loadMissionText(const char* table) override {
		TheText.loadMission("game:/text/american.gxt", table);
	}
	void printText(const char* key, int durationMs, int style) override {
		const char* txt = (const char*)TheText.get(key);
		if (style == 0 && (!txt || !strcmp(txt, "MISSING"))) return;
		const char* show = txt && txt[0] && strcmp(txt, "MISSING") ? txt : key;
		if (style == 1 && (!strcmp(key, "M_PASS") || !strcmp(key, "M_PASSD") || !strcmp(key, "M_PASSR"))) {
			chud::showBanner(chud::BANNER_MISSION_PASSED, "MISSION PASSED!", nullptr, 0, 1,
			                 (uint32_t)(durationMs > 0 ? durationMs * 60 / 1000 : 240));
			return;
		}
		snprintf(s_printKey, sizeof s_printKey, "%s", key);
		snprintf(s_text, sizeof s_text, "%s", show);
		s_textUntil = timing::vblanks() + (uint32_t)(durationMs > 0 ? durationMs * 60 / 1000 : 120);
	}
	void printBigNumber(const char*, int number, int durationMs, int) override {
		chud::showScriptReward(number, (uint32_t)((uint64_t)durationMs * 60 / 1000));
	}
	void clearScriptBanner() override { chud::clearScriptReward(); }
	bool subtitlesOn() override { return FrontEndMenuManager.m_bShowSubtitles; }
	int conversationAnswer() override {
#ifdef GTASADS_SCMCHATTEST
		static int frames;
		if (++frames == 40) return scm::Conversation::hit(64, 125);
#endif
		const auto& in = input::get();
		return hud::screen() == hud::Screen::GAME && in.tapped ? scm::Conversation::hit(in.touchX, in.touchY) : 0;
	}

	aesound::Sound* voices[7]{};
	int speechModel(int actor) override {
		return actor >= 100 && doesCharExist(actor) ? s_peds[actor - 100].modelId : -1;
	}
	// Hold one cache reference per loaded slot, independent of the mixer.
	// Two slots may legitimately own the same sample.
	int missionSamples[4]{-1,-1,-1,-1};
	// The largest stock event bank is pool (11 samples). Cache indices
	// are stored plus one so a partial load can be unwound at any time.
	struct BankRefs { uint8_t handles[11], count, size; } missionBanks[4]{};
	bool retainMissionBank(int slot,int bank) override {
		static_assert(mem::budget::AUDIO_CACHE_ENTRIES<=255);
		auto& r=missionBanks[slot-1];
		if (!r.size) {
			// The queued read of sample zero brings in the offset table.
			if (aebank::find(bank,0)<0) return false;
			const int size=aebank::numSounds(bank);
			if (size<=0 || size>int(sizeof r.handles)) return false;
			r.size=size;
		}
		while (r.count<r.size) {
			const int h=aebank::find(bank,r.count);
			if (h<0) return false;
			aebank::addRef(h);
			r.handles[r.count++]=h+1;
		}
		return true;
	}
	void releaseMissionBank(int slot) override {
		auto& r=missionBanks[slot-1];
		while (r.count) aebank::release(r.handles[--r.count]-1);
		r={};
	}
	bool retainMissionSample(int slot,int bank,int id) override {
		const int h=aebank::find(bank,id);
		if (h<0) return false;
		if (missionSamples[slot-1]==h) return true;
		if (missionSamples[slot-1]>=0) releaseMissionSample(slot);
		aebank::addRef(h);
		missionSamples[slot-1]=h;
		return true;
	}
	void releaseMissionSample(int slot) override {
		int& h=missionSamples[slot-1];
		aebank::release(h);
		h=-1;
	}
	void missionAmbience(int command) override { aeambience::missionTrack(command); }
	void configureEvent(int slot, int event) override {
		if (!voicePlaying(slot)) return;
		auto* s=voices[slot];
		if (event) s->setSpeed(scm::ScriptEvent::speed(event));
		if (!scm::ScriptEvent::loop(event)) s->loop=false;
	}
	bool scriptAudioAvailable() override { return audio::enabled() && aebank::available(); }
	bool sampleReady(int bank, int id) override { return aebank::find(bank, id) >= 0; }
	bool playVoice(int slot, int bank, int id, const float* pos) override {
		aesound::Params p{};
		p.bank = bank;
		p.id = id;
		if (pos) { p.x = pos[0]; p.y = pos[1]; p.z = pos[2]; }
		else p.flags = aesound::SOUND_FRONT_END;
		// The retained CJ bank has one variant per context. Modulate only
		// his ambient replies, preserving the duration of mission audio.
		if (bank==700 && slot>=5 && rules().playerMood)
			p.speed=(rules().playerMood&1) ? 1.04f : .96f;
		p.owner = aesound::OWNER_SPEECH;
		p.client = &voices[slot];
		auto* s = voices[slot] = aesound::play(p);
		// Event slots apply loop and pitch policy in configureEvent.
		if (s && slot<5) s->loop = false;
		return s != nullptr;
	}
	bool voicePlaying(int slot) override {
		const auto* s = voices[slot];
		return s && s->active && s->p.client == &voices[slot];
	}
	void positionVoice(int slot, const float* pos) override {
		if (!voicePlaying(slot)) return;
		auto* s = voices[slot];
		s->p.flags &= ~aesound::SOUND_FRONT_END;
		s->setPosition(pos[0],pos[1],pos[2]);
	}
	void stopVoice(int slot) override {
		if (voicePlaying(slot)) voices[slot]->stop();
		voices[slot] = nullptr;
	}
	void timerBeep() override { sfx::select_(); }
	void playMissionPassedTune(int tuneId) override {
		const uint32_t track = tuneId == 2 ? 2u : 1u;
		if (!aestream::play(track, 0.0f, false, false)) sfx::select_();
	}
	void clearPrint(const char* key) override {
		if (s_text[0] && !strcasecmp(key, s_printKey)) clearPrints();
	}
	void clearPrints() override { s_printKey[0] = s_text[0] = '\0'; s_textUntil = 0; }

	Radar* scriptRadar() override { return &radar::script(); }
	int addBlipForCoord(float x, float y, float z, int) override {
		return radar::script().add(Radar::Coord, 0, x, y, z, world::area());
	}
	int addBlipForCar(int h) override {
		float x, y, z;
		if (!getCarPos(h, x, y, z)) return 0;
		return radar::script().add(Radar::Car, h, x, y, z, veh::get(s_cars[h-1])->area);
	}
	int addBlipForChar(int h) override {
		float x, y, z;
		if (!getCharPos(h, x, y, z)) return 0;
		return radar::script().add(Radar::Char, h, x, y, z, h == 1 ? world::area() : s_peds[h-100].area);
	}
	int addBlipForObject(int h) override {
		const auto* o = objects.get(h);
		return o ? radar::script().add(Radar::Object, h, o->pos[0], o->pos[1], o->pos[2], o->area) : 0;
	}
	int addBlipForPickup(int h) override {
		const auto* p = pickups.get(h);
		if (!p || !p->live()) return 0;
		return radar::script().add(Radar::Pickup, h, p->x, p->y, p->z, p->area);
	}
	bool doesBlipExist(int h) override { return radar::script().get(h) != nullptr; }
	void removeBlip(int h) override { radar::script().remove(h); }
	int radioChannel() override {
		int station=12;
		if (player::driving()) {
			const auto* v=veh::get(player::vehicleId());
			if (v && v->radioStation) station=v->radioStation;
		}
		return station>=1 && station<12 ? station-1 : 12;
	}
	void switchAudioZone(const char* name,bool on) override {
		audiozones::switchZone(name,on);
		audiozones::update(true,player::g.x,player::g.y,player::g.z);
	}
	float soundLevel(int actor,float x,float y,float z) override {
		float ax,ay,az;
		if (!getCharPos(actor,ax,ay,az) || !world::visibleInArea(charArea(actor),world::area())) return 0;
		return aesound::levelAt(ax,ay,az,x,y,z);
	}
	void setRadioChannel(int channel) override {
		// Keep SCM station readback per vehicle without starting an audio stream.
		if (!player::driving() || unsigned(channel)>12) return;
		if (auto* v=veh::get(player::vehicleId())) v->radioStation=channel<11 ? channel+1 : 12;
	}
	void requestCollision(float x, float y) override { world::requestCollision(x,y); }
	void loadScene(float x, float y, float z) override { world::loadScene(x,y,z); }
	uint32_t loadingScene() const override { return world::loadingScene(); }
	void cancelScene(uint32_t ticket) override { world::cancelScene(ticket); }
	void loadSceneInDirection(float x, float y, float z, float heading) override {
		world::loadScene(x,y,z,heading,true);
	}
};

static DsHost s_host;
static scm::Vm s_vm;

bool controlOn() { return !veh::workshop().active() && !s_playerGoal.op && (player::vehicleId() >= 0 || !s_vm.standingStill(1)) && !s_vm.rules().playerRemoved && !s_vm.tripBusy() && !s_host.inCrane() && !s_vm.activePanel() && s_host.playerControlOn(); }

void clearMissionUi() {
	audio::stopBeat();
	cutscene::clearAppends();
	scriptsprites::commands.clear();
	radar::script().reset();
	s_locationCount = 0;
	for (auto& sp : s_spheres) sp.used = false;
	s_host.clearPrints();
	s_host.setPlayerControl(true);
}

bool equipmentChord(int model,uint32_t held) {
	if (!(held&input::WALK)) return false;
	const bool toggle=(held&input::JUMP)!=0;
	switch (model) {
	case 403: case 514: case 515: return toggle;
	case 525: case 530: case 417: return toggle || (held&(input::UP|input::DOWN));
	case 406: case 443: case 486: case 592: return held&(input::UP|input::DOWN);
	default: return false;
	}
}

static void releaseEquipment(bool exit) {
	const auto g=s_gear;
	if (!g.owner) return;
	s_gear={};
	auto* r=s_host.hoist(scm::Parent::Car,g.owner);
	if (r && r->manual) {
		s_host.drop(*r);
		if (exit) *r={};
	}
	if (g.cargo) {
		if (s_host.towing(g.cargo,g.owner)) s_host.unlinkCar(g.cargo);
		if (g.borrowed && s_refs[g.cargo-1]==CarRef::Search) s_host.deleteCar(g.cargo);
	}
	if (auto* o=s_host.objects.get(g.fork)) {
		if (o->parent==scm::Parent::Car && o->parentHandle==g.owner) {
			o->detach();
			o->dynamic=true;
			if (const auto* v=veh::get(s_cars[g.owner-1]))
				for (int j=0;j<3;++j) o->velocity[j]=v->moveSpeed[j]*50.f;
		}
	}
	if (!exit) s_gear.owner=g.owner;
}

static void updateEquipment(unsigned ms) {
	using scm::Parent;
	const int id=player::driving() ? player::vehicleId() : -1;
	auto* v=veh::get(id);
	if (s_gear.owner && (!v || s_cars[s_gear.owner-1]!=id || v->status==veh::STATUS_WRECKED))
		releaseEquipment(true);
	if (!v || !ms || v->status==veh::STATUS_WRECKED || v->held() || !controlOn()) return;
	const auto& in=input::get();
	const int model=v->modelId;
	if (v->cls==veh::CLS_PLANE && (in.held&input::WALK) && (in.held&input::JUMP)) {
		if (in.frameDown&(input::WALK|input::JUMP)) v->gearUp=!v->gearUp;
		return;
	}
	if (!equipmentChord(model,in.held)) return;
	const int handle=s_host.carUsing(1);
	if (handle<=0) return;
	s_gear.owner=handle;
	const bool toggle=(in.held&input::JUMP) && (in.frameDown&(input::JUMP|input::WALK));
	const int dir=!!(in.held&input::UP)-!!(in.held&input::DOWN);
	auto& gear=s_gear;
	scm::Host::Hoist* hook=nullptr;
	if (model==417) {
		hook=s_host.hoist(Parent::Car,handle);
		if (!hook) {
			hook=s_host.hoist(Parent::Car,handle,true);
			if (!hook) return;
			hook->manual=true;
		}
		if ((s_host.craneControls & (dir>0 ? 1 : 2)) && dir)
			hook->length=fmaxf(.5f,fminf(32,hook->length-dir*ms*.005f));
		if (!toggle || !(s_host.craneControls&4)) return;
		if (!hook->manual) { if (s_host.hasLoad(*hook)) s_host.drop(*hook); return; }
		if (s_host.hasLoad(*hook)) { releaseEquipment(false); return; }
		if (hook->cooldown) return;
	} else {
		if (dir && model!=403 && model!=514 && model!=515) {
			s_host.moveComponent(handle,fmaxf(0,fminf(1,v->componentOffset+dir*ms*.0007f)));
		}
		if (!toggle) return;
		if (gear.cargo || gear.fork) { releaseEquipment(false); return; }
	}
	if (model==530) {
		// Only lift loose props, never scenery or a mission's fixed doors.
		scm::ObjectPose local{};
		local.rotate(0,0,0);
		local.pos[1]=2.f;
		local.pos[2]=2*v->componentOffset;
		float tip[3];
		veh::toWorld(*v,local.pos,tip);
		float best=1.6f*1.6f;
		int candidate=0;
		for (int h=1;h<=scm::ObjectPool::Capacity;++h) {
			const auto* o=s_host.objects.get(h);
			if (!o || !o->visible || !o->health || o->door || o->frozen || o->parent!=Parent::None ||
			    o->area!=v->area || !(o->dynamic || o->uprooted || (s_host.liftObjects&(1u<<(h-1))))) continue;
			const float x=o->pos[0]-tip[0],y=o->pos[1]-tip[1],z=o->pos[2]-tip[2];
			const float d=x*x+y*y+z*z;
			if (d<best) { best=d; candidate=h; }
		}
		if (candidate && s_host.attachObject(candidate,Parent::Car,handle,local)) gear.fork=candidate;
		return;
	}
	const bool trailer=model==403 || model==514 || model==515;
	int best=10240*10240,selected=-1;
	for (int i=0;i<veh::MAX;++i) {
		const auto* car=veh::get(i);
		if (!car || i==id || car->status!=veh::STATUS_PHYSICS || car->npcDriver || car->scriptDriver ||
		    car->scriptOwned || car->linked || car->held() || car->playback || car->hidden || car->inWater ||
		    !car->inArea(v->area) || !vehmdl::ready(car->model) || fabsf(car->speedFwd)>.03f) continue;
		if (trailer ? car->type!=vehdata::VEH_TRAILER : car->type!=vehdata::VEH_CAR) continue;
		int d;
		if (hook) d=hook->distance2(car->pos[0],car->pos[1],car->pos[2]);
		else {
			if (!vehmdl::ready(v->model) || fabsf(v->speedFwd)>.04f) continue;
			const float front[]={0,vehmdl::get(car->model)->bmax[1],0};
			float p[3],local[3];
			veh::toWorld(*car,front,p);
			veh::toLocal(*v,p,local);
			local[1]-=vehmdl::get(v->model)->bmin[1];
			if (fabsf(local[0])>1.25f || fabsf(local[1])>2.4f || fabsf(local[2])>1.5f) continue;
			d=int((local[0]*local[0]+local[1]*local[1]+local[2]*local[2])*16777216);
		}
		if (d<best) { best=d; selected=i; }
	}
	if (selected<0) return;
	bool borrowed=true;
	for (int old:s_cars) if (old==selected) borrowed=false;
	const int cargo=s_host.referenceCar(selected,false);
	if (cargo<1) return;
	scm::ObjectPose local{};
	local.rotate(0,0,s_host.getCarHeading(cargo));
	local.pos[2]=-.7f;
	const int parent=hook ? int(hook-s_host.hoists)+1 : handle;
	if (!s_host.linkCar(cargo,hook ? Parent::Hook : Parent::Car,parent,local,!hook)) {
		if (borrowed) s_host.deleteCar(cargo);
		return;
	}
	gear.cargo=cargo;
	gear.borrowed=borrowed;
	if (hook) { hook->load=Parent::Car; hook->handle=cargo; }
}

static void clearRuntime() {
	releaseEquipment(true);
	if (s_air.id>=0) veh::remove(s_air.id);
	s_air={};
	for (auto& flight:s_flights) flight={};
	s_playerGoal={};
	contacts::recent = {};
	world::resetRequests();
	s_host.rumbleStrength=0;
	cj::syncPlayerModel(0);
	audio::stopBeat();
	cutscene::clearAppends();
	world::resetIpls();
	pedmodel::resetAnimations();
	// A slot switch can happen while the previous hideout is still visible.
	for (auto live:s_garages.live) if (live) veh::remove(live-1);
	veh::closeWorkshop();
	s_garages.reset();
	cutscene::clearSkip();
	s_host.releaseMounts();
	player::clearRecovery();
	scriptsprites::commands.clear();
	for (int i = 0; i < MAX_SCRIPT_CARS; ++i) s_host.stopPlayback(i + 1, false);
	s_recordings.reset(s_host);
	entryexits::resetScriptFlags();
	cj::scriptTrack().stop();
	for (int i = 0; i < MAX_SCRIPT_PEDS; ++i)
		if (auto* t = s_host.track(100 + i)) t->stop();
	animstore::clearScriptBlocks();
	peddata::resetScriptZones();
	pedmodel::clearSpecialNames();
	radar::script().reset();
	s_host.endRemote();
	for (int& c : s_cars) c = -1;
	for (auto& ref : s_refs) ref=CarRef::Mission;
	memset(s_peds, 0, sizeof s_peds);
	for (int i=1; i<=scm::ObjectPool::Capacity; ++i) s_host.releaseObjectClip(i);
	memset(&s_host.objects, 0, sizeof s_host.objects);
	world::syncObjects();
	s_host.pickups.reset();
	s_nearCount = 0;
	s_promptUntil = 0;
	s_prompt[0] = 0;
	s_locationCount = 0;
	for (auto& sp:s_spheres) sp={};
	s_generatorCheck = timing::vblanks();
	for (auto& g:s_carGens) g={};
	audiozones::reset();
	memset(s_intStats, 0, sizeof s_intStats);
	memset(s_floatStats, 0, sizeof s_floatStats);
	s_text[0] = '\0';
	s_textUntil = 0;
	s_lastVbl = timing::vblanks();
	s_host.setPlayerControl(true);
	s_sceneState = SceneState::Idle;
}

bool resetForLoad(bool hasGlobals) {
	if (!s_vm.ready()) return !hasGlobals;
	if (!s_vm.resetForLoad(hasGlobals)) return false;
	for (int i = 0; i < MAX_SCRIPT_PEDS; ++i)
		if (s_peds[i].used) s_host.deleteChar(100 + i);
	for (int i = 0; i < MAX_SCRIPT_CARS; ++i)
		if (s_cars[i] >= 0) s_host.deleteCar(i + 1);
	clearRuntime();
	return true;
}

bool init() {
	shutdown();
	if (!isDSiMode()) {
		if (!peripheralSlot2IsDetected()) peripheralSlot2Init(SLOT2_PERIPHERAL_RUMBLE_PAK);
		s_host.rumblePak=isRumbleInserted() && rumbleIsEdgeActivated();
	}
	s_vm.setHost(&s_host);
	const bool ok = s_vm.openFile("game:/data/script/main.scm");
	if (ok) {
		s_vm.openScriptImg("game:/data/script/script.img");
		const scm::Header& h = s_vm.header();
		hud::log("scm: main.scm %u missions, %u streamed, %uK globals",
		         h.numMissions, h.scriptImgEntries, (unsigned)(h.globalBytes >> 10));
	} else {
		hud::log("scm: main.scm unavailable");
	}
	return ok;
}

bool startCampaign() {
	if (!s_vm.ready()) return false;
	s_vm.stopAllThreads();
	const int tid = s_vm.startThread(s_vm.header().mainEntry, 0, "main", false);
	if (tid >= 0) hud::log("scm: MAIN campaign started");
	return tid >= 0;
}

void sceneTransitionDone() { s_sceneState = SceneState::Idle; }

void shutdown() {
	s_host.pickups.indexed = false;
	clearRuntime();
	s_vm.shutdown();
}

#if defined(GTASADS_DEBUG) && defined(GTASADS_SCMEVENTTEST)
unsigned debugDetention() {
	const auto& g=player::g;
	const int c=s_host.createChar(6,-1,g.x,g.y+1,g.z);
	const int s=s_host.createChar(4,-1,g.x,g.y+2,g.z);
	unsigned result=0;
	if (c && s) {
		s_host.setCharPos(c,g.x,g.y+1,g.z);
		s_host.setCharPos(s,g.x,g.y+2,g.z);
		s_host.actorCombat(s)->wanted=true;
		s_host.taskApproach(c,0x06E4,s,-1,1.8f);
		auto& officer=s_peds[c-100];
		s_host.updateFootTask(officer,c,700);
		if (officer.arrestMs==700 && !s_host.arrested(s)) result|=1;
		s_host.setCharPos(s,g.x,g.y+2,g.z+2);
		s_host.updateFootTask(officer,c,100);
		if (!officer.arrestMs && !s_host.arrested(s)) result|=2;
		s_host.setCharPos(s,g.x,g.y+2,g.z);
		s_host.updateFootTask(officer,c,749);
		if (!s_host.arrested(s)) result|=4;
		s_host.updateFootTask(officer,c,1);
		if (s_host.arrested(s) && !s_host.actorCombat(s)->wanted) result|=8;
		s_host.taskClear(s);
		if (!s_host.arrested(s) && !s_host.arrested(-1)) result|=16;
	}
	if (c) s_host.deleteChar(c);
	if (s) s_host.deleteChar(s);
	return result;
}
#endif

bool detainPed(int worldPed) {
	if (worldPed<0) return false;
	for (int i=0;i<MAX_SCRIPT_PEDS;++i)
		if (s_peds[i].used && s_peds[i].worldPed==worldPed) return s_host.detain(100+i);
	return false;
}

// Cutscenes and population resets can recycle a world slot outside DELETE_CHAR.
void actorRemoved(int worldPed) {
	for (int i = 0; i < MAX_SCRIPT_PEDS; ++i) {
		auto& p = s_peds[i];
		if (!p.used || p.worldPed != worldPed) continue;
		const int slot = s_vm.groups().entries[0].slot(100 + i);
		if (slot >= 0) {
			float heading, hp;
			if (peds::getScriptPed(worldPed, p.x, p.y, p.z, heading, hp)) p.health = (int)hp;
			p.restoring = p.health > 0;
			p.car = p.waitingCar = 0;
			p.stage = Stage::None;
			p.groupRide = false;
		}
		p.worldPed = -1;
		if (p.recruited && !p.restoring) {
			s_host.forgetThreat(100 + i);
			vm().entityRemoved(scm::Parent::Char, 100 + i);
			s_host.objects.detachChildren(scm::Parent::Char, 100 + i);
			s_vm.groups().detach(100 + i);
			p.used = false;
		}
	}
}

// R + Y on foot toggles a nearby Grove member without spawning a duplicate.
void toggleRecruit() {
	const int idx = peds::nearbyRecruit();
	if (idx < 0) return;
	int freeSlot = -1;
	for (int i = 0; i < MAX_SCRIPT_PEDS; ++i) {
		const auto& p = s_peds[i];
		if (p.used && p.recruited && p.worldPed == idx) {
			if (!s_host.canDismiss(100 + i) || p.car || p.waitingCar) return;
			s_host.releaseChar(100 + i);
			sfx::select_();
			return;
		}
		if (!p.used) freeSlot = i;
	}
	auto& groups = s_vm.groups();
	peds::Info info{};
	if (!groups.recruitment || groups.entries[0].size() >= groups.recruitLimit(s_host.totalRespect()) || freeSlot < 0 ||
	    !peds::info(idx, info) || !groups.assign(0, 100 + freeSlot, false)) return;
	auto& p = s_peds[freeSlot];
	p = {};
	p.used = p.recruited = true;
	p.worldPed = idx;
	p.modelId = info.modelId;
	p.pedType = info.pedType;
	p.x = info.x; p.y = info.y; p.z = info.z;
	p.health = (int)info.health;
	p.animGroup = -1;
	peds::bindScriptActor(idx, p.pedType, &p.attitudes, &p.state);
	sfx::select_();
}

bool objectContact(int h,int body,float speed,int vx,int vy) {
	auto* o=s_host.objects.get(h);
	if (!o || !o->health || unsigned(body)>=contacts::Bodies) return false;
	contacts::recent.object(body,h);
	const bool driven=body>contacts::Peds && player::driving() && body==contacts::car(player::vehicleId());
	o->impact(speed,driven,scm::Rammed);
	if (o->health) {
		// A settled 0392 object remains movable. Launch it out of the static
		// near list on the first approaching vehicle contact.
		if (!o->uprooted || o->locked || o->frozen || speed<1.f) return false;
		const float transfer=750.f/(1000.f+fmaxf(1.f,o->mass));
		const float x=vx*(50.f/4096.f)*transfer,y=vy*(50.f/4096.f)*transfer;
		o->setMotion(false,false,x,y,fminf(speed*.18f,4.f));
		o->setMotion(true,false,-y*36.f,x*36.f,0);
		col::invalidateObjects();
		return true;
	}
	if (particles::enabled) s_vm.effects.fragments(o->pos,world::area(),int(speed/10));
	col::invalidateObjects();
	return true;
}

bool objectSolid(int h) {
	const auto* o=s_host.objects.get(h);
	return o && o->collision && o->health && !o->removal && !o->detail &&
	       o->parent==scm::Parent::None && (!o->dynamic || o->frozen) &&
	       world::visibleInArea(o->area,world::area());
}

bool objectIgnoresVehicle(int object, int vehicle) {
	const auto* o = s_host.objects.get(object);
	return o && o->ignoredCar > 0 && o->ignoredCar <= MAX_SCRIPT_CARS && s_cars[o->ignoredCar-1] == vehicle;
}

static int scriptCar(int id) {
	if (id >= 0)
		for (int i = 0; i < MAX_SCRIPT_CARS; ++i)
			if (s_cars[i] == id) return i + 1;
	return 0;
}

static int scriptActor(int ped) {
	if (ped >= 0)
		for (int i = 0; i < MAX_SCRIPT_PEDS; ++i)
			if (s_peds[i].used && s_peds[i].worldPed == ped) return 100 + i;
	return 0;
}

bool ambientSpeechMuted(int ped) {
	return s_vm.ambientSpeechMuted(ped < 0 ? 1 : scriptActor(ped));
}

void carDamaged(int vehicle, int sourceCar, bool byPlayer, int cause) {
	if (auto* v=veh::get(vehicle))
		v->playerCausePlusOne=byPlayer && unsigned(cause)<=scm::Fall ? cause+1 : 0;
	const int victim = scriptCar(vehicle);
	if (!victim) return;
	s_vm.damage.setCause(scm::Parent::Car, victim, cause);
	const int car=scriptCar(sourceCar);
	if (sourceCar>=0) {
		const int actor=byPlayer ? 1 : car && cause==scm::Rammed ? s_host.driverOf(car) : 0;
		s_vm.damage.vehicleImpact(victim,car,actor,sourceCar);
	} else s_vm.damage.record(scm::Parent::Car,victim,scm::Parent::Char,byPlayer ? 1 : 0);
}

void pedDamaged(int ped, int sourcePed, int sourceCar, bool byPlayer, int cause) {
	if (ped < 0 && sourcePed >= 0 && !byPlayer && sourceCar < 0)
		peds::defendPlayer(sourcePed);
	const int victim = ped < 0 ? 1 : scriptActor(ped);
	if (!victim) return;
	// A driver can be responsible for a crime, but the contact entity is the car.
	s_vm.damage.setCause(scm::Parent::Char, victim, cause);
	if (sourceCar >= 0) {
		if (const int car = scriptCar(sourceCar))
			s_vm.damage.record(scm::Parent::Char,victim,scm::Parent::Car,car);
		else s_vm.damage.recordAmbient(victim,sourceCar);
	} else s_vm.damage.record(scm::Parent::Char,victim,scm::Parent::Char,byPlayer ? 1 : scriptActor(sourcePed));
}

// CPopulation::AddPedInCar. Borrow resident civilians only. Never evict
// a walker or consume the last two slots needed for an exit or responder.
void addTrafficPassenger(int id,unsigned roll) {
	const auto* v=veh::get(id);
	if (!ready() || !v || !v->npcDriver || v->scriptOwned || v->playerOwned ||
	    v->cls!=veh::CLS_AUTOMOBILE || v->type!=vehdata::VEH_CAR || world::area() ||
	    scm::TrafficRules::emergencyModel(v->modelId) || !peds::trafficSeatAvailable()) return;
	int free=0,extra=0;
	for (const auto& p:s_peds) {
		if (!p.used) ++free;
		else if (p.trafficPassenger) ++extra;
	}
	if (free<3 || extra>=2) return;
	const int car=s_host.referenceCar(id,false);
	if (car<=0 || !s_host.seatFree(car,0)) return;
	const int actor=s_host.randomPed(v->pos[0],v->pos[1],v->pos[2],roll);
	if (!actor) return;
	s_host.warpPassenger(actor,car,0);
	if (s_host.passengerCar(actor)!=car) { s_host.deleteChar(actor); return; }
	auto& p=s_peds[actor-100];
	p.trafficPassenger=p.releaseAfterExit=true;
	p.gx=v->pos[0]; p.gy=v->pos[1];
}

#ifdef GTASADS_SCMSEATTEST
void seatTest(unsigned frame) {
	static int car,bike,checks,a,b,driver,cap,state,seats,started,guest,guestPed=-1;
	if (frame==30) {
		const auto& g=player::g;
		car=s_host.createCar(492,g.x+3,g.y,g.z+1);
		bike=s_host.createCar(481,g.x-3,g.y,g.z+1);
	}
	if (frame>=100 && !started && car>0 && s_host.doesCarExist(car)) {
		cap=s_host.passengerCapacity(car);
		state=vehmdl::get(veh::get(s_cars[car-1])->model)->state;
		if (cap<2 && frame<210) return;
		started=frame;
		const int id=s_cars[car-1];
		auto& v=*veh::get(id);
		s_host.controlDoor(car,2,3,.6f);
		if (v.freeDoors&1 && v.door[0]==.6f && s_host.carDoorInfo(car,2).damaged) checks|=1;
		s_host.controlDoor(car,2,4,0);
		if (!(v.freeDoors&1) && s_host.carDoorInfo(car,2).missing) checks|=2;
		s_host.controlDoor(car,2,0,.4f);
		if (v.door[0]==.4f && !s_host.carDoorInfo(car,2).damaged) checks|=4;
		driver=s_host.createDriver(car,4,-1,22,true);
		if (driver && s_host.driverOf(car)==driver && !s_host.canCreateDriver(car)) checks|=8;
		a=s_host.createChar(4,-1,v.pos[0],v.pos[1],v.pos[2]);
		b=s_host.createChar(4,-1,v.pos[0],v.pos[1],v.pos[2]);
		s_host.warpPassenger(a,car,0);
		s_host.warpPassenger(b,car,-1);
		s_host.warpPassenger(a,car,1);
		seats=s_host.seatOccupant(car,0)*1000+s_host.seatOccupant(car,1);
		if (a && b && s_host.seatOccupant(car,0)==a && s_host.seatOccupant(car,1)==b) checks|=16;
		const int last=s_host.createChar(4,-1,v.pos[0],v.pos[1],v.pos[2]);
		s_host.warpPassenger(last,car,-1);
		if (last && s_host.passengerCount(car)==3 && !s_host.seatFree(car,-1)) checks|=1024;
		if (last) s_host.deleteChar(last);
		const auto stay=scm::EntityRules::StayWhenJacked;
		s_host.setCharRules(a,stay,stay);
		driverDisplaced(id);
		if (a && b && !s_host.passengerBusy(a) && s_host.passengerBusy(b)) checks|=32;
		float local[3],pos[3],x,y,z;
		if (vehmdl::passengerPosition(*vehmdl::get(v.model),0,local)) {
			veh::toWorld(v,local,pos);
			s_host.leaveAtSeat(a,car);
			if (s_host.getCharPos(a,x,y,z) && !s_host.passengerCar(a) &&
			    fabsf(x-pos[0])+fabsf(y-pos[1])+fabsf(z-pos[2])<.01f) checks|=64;
		}
		if (a && bike>0 && s_host.doesCarExist(bike)) {
			auto* cycle=veh::get(s_cars[bike-1]);
			s_host.taskEnterDriver(a,bike,-1,true);
			s_host.stayOnBike(a,true);
			cycle->bikeImpact=true;
			s_host.bikeImpacts();
			if (s_host.driverOf(bike)==a) checks|=128;
			s_host.stayOnBike(a,false);
			cycle->bikeImpact=true;
			s_host.bikeImpacts();
			if (!s_host.driverOf(bike)) checks|=256;
		}
	}
	if (frame==340 && car>0 && s_host.doesCarExist(car)) {
		if (b && !s_host.passengerCar(b)) checks|=512;
		const int actors[]={a,b,driver};
		for (int h:actors) if (h) s_host.deleteChar(h);
		const int id=s_cars[car-1];
		auto& v=*veh::get(id);
		v.scriptOwned=false;
		v.npcDriver=true;
		addTrafficPassenger(id,13);
		guest=s_host.seatOccupant(car,0);
		if (guest>=100) {
			guestPed=s_peds[guest-100].worldPed;
			if (guestPed>=0) checks|=2048;
		}
		veh::ejectDriver(id,false);
	}
	if (frame>340 && guestPed>=0 && !s_host.doesCharExist(guest)) {
		peds::Info info{};
		if (peds::info(guestPed,info) && info.task==peds::TASK_FLEE) checks|=4096;
	}
	if (frame==500) {
		if (auto* f=fopen("fat:/seats.txt","w")) {
			fprintf(f,"rideMask=%d heap=%d car=%d bike=%d driver=%d a=%d b=%d cap=%d state=%d seats=%d started=%d\n",checks,mem::check(),car,bike,driver,a,b,cap,state,seats,started);
			fclose(f);
		}
	}
}
#endif

void driverDisplaced(int id) {
	const int car=scriptCar(id);
	if (!car) return;
	for (auto& p:s_peds) {
		if (!p.used || p.car!=car || p.seat==peds::DRIVER_SEAT || p.stage!=Stage::Seated ||
		    p.groupRide || p.held() || (p.rules.flags & (scm::EntityRules::StayWhenJacked | scm::EntityRules::NeverLeave))) continue;
		if (p.trafficPassenger) { p.gx=veh::get(id)->pos[0]; p.gy=veh::get(id)->pos[1]; }
		s_host.taskLeaveCar(100+int(&p-s_peds),car);
	}
}

void vehicleRemoved(int id) {
	if (s_gear.owner && s_cars[s_gear.owner-1]==id) releaseEquipment(true);
	if (s_gear.cargo && s_cars[s_gear.cargo-1]==id) { s_gear.cargo=0; s_gear.borrowed=false; }
	if (id==s_air.id) { s_air={}; s_air.retry=5000; }
	s_vm.effects.forgetVehicle(id);
	s_vm.damage.forgetAmbient(id);
	if (player::aimLock().vehicle==id) player::clearAimLock();
	for (auto& cg : s_carGens) {
		if (!cg.used || cg.spawnedVeh != id) continue;
		if (cg.oneShot) { cg={}; break; }
		cg.spawnedVeh = -1;
		const auto& g = cg.spec;
		uint32_t delay = g.minDelay;
		if (g.maxDelay > g.minDelay) delay += rand() % (g.maxDelay - g.minDelay + 1);
		cg.readyAt = timing::vblanks() + (delay * 60 + 999) / 1000;
		break;
	}
	s_garages.removed(id);
	for (int i = 0; i < MAX_SCRIPT_CARS; ++i) {
		if (s_cars[i] != id) continue;
		s_host.forgetRemote(i+1);
		radar::script().detach(Radar::Car, i+1);
		vm().entityRemoved(scm::Parent::Car, i + 1);
		s_host.objects.detachChildren(scm::Parent::Car, i + 1);
		s_tracks[i].stop();
		s_host.clearPassengers(i + 1);
		s_cars[i] = -1;
		s_refs[i] = CarRef::Mission;
	}
}

static int playerRide() {
	if (!player::driving()) return 0;
	const int id = player::vehicleId();
	const auto* v = veh::get(id);
	if (!v || veh::isRemote(v->modelId) ||
	    (v->type != vehdata::VEH_CAR && v->type != vehdata::VEH_MTRUCK)) return 0;
	return s_host.carUsing(1);
}

static void groupRide(ScriptPed& p, int actor, int car, int ms) {
	if (p.declinedCar != car) p.declinedCar = 0;
	if (p.groupRide && p.car) {
		const auto* v = veh::get(s_cars[p.car - 1]);
		if (!v) { s_host.detach(p); return; }
		// Don't keep chasing a departing car or get out of a moving one.
		if (p.stage == Stage::Walk && fabsf(v->speedFwd) >= 0.04f) {
			s_host.detach(p);
			p.retryMs = 500;
		} else if (p.car != car && (p.stage != Stage::Seated || fabsf(v->speedFwd) < 0.04f)) {
			s_host.taskLeaveCar(actor, p.car);
			p.declinedCar = 0;
		}
		return;
	}
	if (p.retryMs > 0) { p.retryMs -= ms; return; }
	if (!car || p.declinedCar == car || p.car || p.waitingCar || p.hasGoal || p.trip != Trip::None ||
	    p.worldPed < 0 || world::area() || s_host.isCarDead(car)) return;
	const auto* v = veh::get(s_cars[car - 1]);
	if (veh::onFire(s_cars[car-1]) || !vehmdl::ready(v->model) || fabsf(v->speedFwd) >= 0.04f || v->up[2] < 0.5f ||
	    (v->type != vehdata::VEH_CAR && v->type != vehdata::VEH_MTRUCK) ||
	    !peds::canBoardWithGroup(p.worldPed, v->pos)) return;
	p.approachMode = 0;
	p.retryMs = 1000;
	s_host.requestSeat(actor, car, 10000, -1, false, true);
}

static bool restoreActorModel(ScriptPed& p, int slot, int ms) {
	if (!p.restoring || p.worldPed >= 0) return true;
	if (p.retryMs > 0) { p.retryMs -= ms; return false; }
	const int index = peddata::findModel(p.modelId);
	if (index < 0) return false;
	const int model = pedmodel::find(index);
	if (model < 0) {
		int h = pedmodel::request(index);
		if (h < 0 && peds::freePopulationModel()) h = pedmodel::request(index);
		if (h >= 0) pedmodel::release(h);
		p.retryMs = 250;
		return false;
	}
	if (!pedmodel::ready(model)) return false;
	if (slot >= 0) DsHost::placeFollower(p, slot);
	p.worldPed = peds::spawnReadyScriptPed(p.modelId, p.x, p.y, p.z);
	if (p.worldPed < 0) { p.retryMs = 250; return false; }
	p.restoring = false;
	DsHost::restoreActor(p);
	peds::setScriptPedHeading(p.worldPed, p.heading * DEG_TO_RAD);
	return true;
}

// The ordinary VM tick is paused during the fade. Move the retained actors
// when the destination has a floor, before its first visible frame.
void warpGroup(int fromArea) {
	const auto& groups = s_vm.groups();
	for (int slot = 0; slot < scm::Groups::Capacity; ++slot) {
		const int actor = groups.entries[0].members[slot];
		if (actor < 100 || !s_host.doesCharExist(actor)) continue;
		auto& p = s_peds[actor - 100];
		if (p.area != fromArea || p.hidden || p.car || p.health <= 0) continue;
		if (world::area() && groups.shouldWait(p.rules.flags & scm::EntityRules::IgnoreOrders)) continue;
		DsHost::placeFollower(p, slot);
	}
}

static bool syncGroup(ScriptPed& p, int actor, int ms) {
	auto& groups = s_vm.groups();
	int leader = -1, slot = -1, car = 0;
	bool wait = false, singleFile = false;
	for (const auto& group : groups.entries) {
		if (!group.used || !group.leader) continue;
		slot = group.slot(actor);
		if (slot < 0) continue;
		singleFile = group.allocator == 1;
		if (group.leader == 1) {
			leader = -2;
			wait = groups.shouldWait(p.rules.flags & scm::EntityRules::IgnoreOrders);
			if (p.hidden) return false;
			if (!p.activeArea() || !restoreActorModel(p, slot, ms)) return false;
			if (!wait && !group.noBoarding) car = playerRide();
		} else if (group.leader >= 100 && s_host.doesCharExist(group.leader)) {
			const auto& driver = s_peds[group.leader - 100];
			leader = driver.worldPed;
			if (!group.noBoarding && driver.stage == Stage::Seated && driver.seat == peds::DRIVER_SEAT)
				car = driver.car;
		}
		// A dead script actor keeps its SCM handle but frees the member slot.
		if (s_host.isCharDead(actor)) {
			groups.detach(actor);
			slot = leader = -1;
			car = 0;
		} else if (group.separation > 0 && !(p.rules.flags & scm::EntityRules::NeverLeave)) {
			float x, y, z, lx, ly, lz;
			if (s_host.getCharPos(actor, x, y, z) && s_host.getCharPos(group.leader, lx, ly, lz)) {
				const float dx = x - lx, dy = y - ly, dz = z - lz;
				if (dx * dx + dy * dy + dz * dz > group.separation * group.separation) {
					groups.detach(actor);
					slot = leader = -1;
					car = 0;
				}
			}
		}
		break;
	}
	if (p.recruited && slot < 0) {
		s_host.releaseChar(actor);
		return false;
	}
	if (p.hidden && slot < 0) {
		p.hidden = false;
		if (p.worldPed >= 0) peds::setGroupArea(p.worldPed, p.area, p.x, p.y, p.z);
	}
	if (p.worldPed >= 0) {
		// Keep the actor's individual policy intact when entering or leaving a group.
		int decision = p.decision;
		auto reaction = p.reaction;
		for (const auto& group : groups.entries) {
			if (!group.used || !group.decision || (group.leader != actor && group.slot(actor) < 0)) continue;
			if (s_vm.groupReaction(group.decision,reaction)) decision = group.decision;
			break;
		}
		peds::setScriptReaction(p.worldPed,decision,reaction);
	}
	if (p.worldPed >= 0) peds::setGroupLeader(p.worldPed, leader, leader == -1 ? -1 : slot, wait, singleFile);
	if (slot >= 0 || p.groupRide) groupRide(p, actor, car, ms);
	return true;
}

static bool inViewfinder(const Pool::Point& p) {
	const auto view = s_host.gameCamera();
	const float d[] = {p.x-view.eye[0], p.y-view.eye[1], p.z-view.eye[2]};
	float dot = 0, length = 0, distance = 0;
	for (int k = 0; k < 3; ++k) {
		const float axis = view.target[k]-view.eye[k];
		length += axis*axis;
		distance += d[k]*d[k];
		dot += axis*d[k];
	}
	return dot > 0 && distance < 150*150 && dot*dot >= .96f*length*distance;
}

static void updatePickups(uint32_t vb) {
	auto& pool = s_host.pickups;
	auto& cj = player::g;
	static uint32_t last, revision;
	static int area = -1;
	const auto now = player::gameMinutesPassed();
	if ((int32_t)(vb-s_promptUntil) >= 0) s_prompt[0] = 0;
	// CPickups::Update. Share a local list between collection and rendering.
	if (vb-last >= 12 || area != world::area() || revision != pool.revision) {
		last = vb;
		area = world::area();
		revision = pool.revision;
		s_nearCount = 0;
		for (int i = 0; i < Pool::Capacity; ++i) {
			const auto& p = pool.points[i];
			if (!p.live()) continue;
			if (i >= Pool::Stock && pool.extra[i-Pool::Stock].expired(vb)) {
				s_host.removePickup(i+1);
				continue;
			}
			if (p.kind == Pool::Cash) {
				const auto& e = pool.extra[i-Pool::Stock];
				if (!e.type && now-e.minute >= 30) { s_host.removePickup(i+1); continue; }
			}
			if (p.kind == Pool::Income && (p.area != area || !p.near(cj.x,cj.y,cj.z,1.6f)))
				pool.extra[i-Pool::Stock].inside = false;
			const float range = p.kind == Pool::Snapshot ? 170 : 65;
			if (p.area == area && fabsf(p.x-cj.x) < range && fabsf(p.y-cj.y) < range)
				s_nearby[s_nearCount++] = i;
		}
	}
	if (cj.health <= 0 || !controlOn()) return;
	bool photo = cj.weaponType == player::WEAPON_CAMERA && cj.aiming && (input::get().frameDown & input::PRIMARY);
	if (photo) s_vm.takePhoto();
	bool buy = player::vehicleId() < 0 && (input::get().frameDown & input::INTERACT);
	for (int j = 0; j < s_nearCount; ++j) {
		const int i = s_nearby[j];
		auto& p = pool.points[i];
		if (!p.live()) continue;
		auto* e = i >= Pool::Stock ? &pool.extra[i-Pool::Stock] : nullptr;
		if (e && e->deathDrop == Pool::Temporary &&
		    (cj.inVehicle || !e->available(vb) || !p.near(cj.x,cj.y,cj.z,1.f))) continue;
		if (p.kind == Pool::Income) pool.accrue(i, now);
		if (p.kind == Pool::Snapshot) {
			if (!photo || !inViewfinder(p)) continue;
			photo = false;
		} else if (!p.near(cj.x,cj.y,cj.z,1.6f)) {
			if (p.kind == Pool::Income) e->inside = false;
			continue;
		}
		int reward = 0;
		if (p.kind == Pool::Locked) {
			const char* text = e && e->key[0] ? (const char*)TheText.get(e->key) : nullptr;
			snprintf(s_prompt, sizeof s_prompt, "%s", text && strcmp(text, "MISSING") ? text : "NOT FOR SALE");
			continue;
		} else if (p.kind == Pool::Sale) {
			if (player::vehicleId() >= 0) continue;
			if (!buy || !pool.buy(i, cj.money)) {
				snprintf(s_prompt, sizeof s_prompt, cj.money < pool.price(i) ? "NEED $%d" : "Y BUY $%d", pool.price(i));
				continue;
			}
			snprintf(s_prompt, sizeof s_prompt, "PROPERTY PURCHASED");
			s_promptUntil = vb+120;
			buy = false;
		} else if (p.kind == Pool::Income) {
			if (!e->amount || e->inside) continue;
			reward = e->amount;
			e->amount = 0;
			e->inside = e->notified = true;
		} else if (p.kind == Pool::Cash) reward = e->amount;
		else if (p.kind >= Pool::Horseshoe) reward = 100;
		else if (e->model == 1240) cj.health = cj.maxHealth;
		else if (e->model == 1242) cj.armour = cj.maxArmour;
		else if (e->model == 1212) reward = e->amount > 0 ? e->amount : 100;
		else {
			const int wep = scm::Inventory::fromModel(e->model);
			if (wep > 0) player::giveWeapon(wep, e->amount > 0 ? e->amount : 30);
		}
		if (reward > 0) cj.money = reward > 99999999-cj.money ? 99999999 : cj.money+reward;
		if (p.kind != Pool::Income) {
			p.collected = true;
			if (e && e->deathDrop) p.removed=true;
			if (p.kind >= Pool::Horseshoe && i < Pool::Stock) {
				const int start = (p.kind-Pool::Horseshoe)*Pool::PerSet;
				int count = 0;
				for (int k = 0; k < Pool::PerSet; ++k) count += pool.points[start+k].collected;
				const char* name = p.kind == Pool::Horseshoe ? "HORSESHOES" : p.kind == Pool::Snapshot ? "SNAPSHOTS" : "OYSTERS";
				snprintf(s_prompt, sizeof s_prompt, "%s %d/%d", name, count, Pool::PerSet);
				s_promptUntil = vb+120;
			}
			radar::script().detach(Radar::Pickup, i+1);
		}
		sfx::select_();
	}
}

// Sweep the lower support point. The extra vertical margin spans several
// COL quantisation units even at the end of a tiny bounce.
static bool propContact(const scm::Object& o,const float dest[3],col::Hit& hit) {
	const int handle=int(&o-s_host.objects.slots)+1;
	if (o.velocity[2]>0) return col::castSegment(o.pos,dest,hit,true,true,handle);
	float bounds[]={0,0,-.25f,0,0,0};
	s_host.objectBounds(o,bounds);
	const float foot=fminf(1.f,fmaxf(0.f,-bounds[2]*o.scale));
	const float a[]={o.pos[0],o.pos[1],o.pos[2]-foot+.08f};
	const float b[]={dest[0],dest[1],dest[2]-foot-.02f};
	if (!col::castSegment(a,b,hit,true,true,handle)) return false;
	hit.z+=foot;
	if (hit.nz>.65f && o.velocity[2]>-1.25f) {
		hit.x=dest[0]; hit.y=dest[1];
	}
	return true;
}

void update() {
	if (!s_vm.ready() || s_sceneState == SceneState::Queued) { contacts::recent = {}; return; }
	const uint32_t vb = timing::vblanks();
	uint32_t dv = vb - s_lastVbl;
	if (dv > 6) dv = 6;
	s_lastVbl = vb;
	dv=s_vm.presentation().scaled(scm::Presentation::Scripts,dv);
	const uint32_t dtMs = dv * 1000 / 60;
	s_host.updateRemote();
	s_host.bikeImpacts();
	s_host.updateRecordings(dtMs);
	s_host.updateFlights(dtMs,dv);
	if (s_text[0] && (int32_t)(vb - s_textUntil) >= 0) s_text[0] = '\0';

	auto& goal=s_playerGoal;
	if (goal.op) {
		if (goal.op==0x05CF && player::vehicleTransition() && player::g.health>0)
			goal.stalledMs=0;
		else if (player::g.health<=0 || player::g.inVehicle || s_vm.rules().playerRemoved || s_host.mountFor(1))
			goal.op=0;
		else if (!s_vm.rules().playerFrozen && !player::waitingCollision()) {
			if (facing(goal.op)) {
				if (!s_host.turnStep(1,goal.op,goal.target,goal.x,goal.y,dtMs)) goal.op=0;
			} else if (goal.timeout>=0) {
				if ((goal.timeout-=int(dtMs))<=0) goal.op=0;
			} else {
				// Release scripted input if an untimed walk is pinned against a wall.
				const float dx=player::g.x-goal.lastX, dy=player::g.y-goal.lastY;
				if (dx*dx+dy*dy>.25f) {
					goal.lastX=player::g.x; goal.lastY=player::g.y; goal.stalledMs=0;
				} else if ((goal.stalledMs+=int(dtMs))>=4000) goal.op=0;
			}
		}
	}

	// Advance script NPC walk goals
	const float dtSec = (float)dv / 60.0f;
	for (ScriptPed& p : s_peds) {
		if (!p.used) continue;
		const int actor = 100 + (int)(&p - s_peds);
		if (p.releaseAfterExit && !p.car) {
			const int wp=p.worldPed;
			const bool flee=p.trafficPassenger;
			const float x=p.gx,y=p.gy;
			s_host.releaseChar(actor);
			if (flee && wp>=0) peds::fleeTrafficCar(wp,x,y);
			continue;
		}
		if (p.state.retiring) {
			float x,y,z;
			if (dtMs >= 500u-p.state.fadeMs || !p.activeArea() || p.worldPed < 0 || p.state.invisible ||
			    !s_host.getCharPos(actor,x,y,z) || !peds::visible(x,y,z+1.f,1.2f)) {
				s_host.deleteChar(actor);
				continue;
			}
			p.state.fadeMs += dtMs;
			continue;
		}
		if (p.collisionLoad.frames) {
			p.collisionLoad.tick(!p.car && !p.hidden && p.activeArea() &&
			                     col::entityPending(p.x,p.y,p.z,p.collisionLoad.ticket));
			if (!p.collisionLoad.frames) s_host.freezeChar(actor, p.frozen);
		}
		if (p.pendingRecovery) {
			if (p.health<=0 || p.hasGoal || p.car || p.hidden || !p.activeArea() || dv>=p.recoveryWait)
				p.pendingRecovery=0;
			else p.recoveryWait-=dv;
		}
		if (s_host.mountFor(actor)) continue;
		if (!syncGroup(p, actor, dtMs) || !p.activeArea() || p.hidden) continue;
		if (s_host.updateDrowning(p, actor, dv)) continue;
		if ((p.area || p.restoring) && p.worldPed < 0 && p.health > 0) {
			p.restoring = true;
			if (restoreActorModel(p,-1,dtMs)) {
				if (p.car && p.stage==Stage::Seated) peds::setScriptPassenger(p.worldPed,s_cars[p.car-1],p.seat);
				else if (p.hasGoal && facing(p.goalCommand)) peds::clearScriptPedTasks(p.worldPed);
				else if (p.hasGoal && coordinateTask(p.goalCommand))
					peds::setScriptPedGoal(p.worldPed,p.gx,p.gy,p.gz,p.walkMode,p.goalCommand!=0x05D3,p.fleeRadius);
			}
		}
		if (p.held() && p.stage!=Stage::Seated) continue;
		if (p.waitingCar || p.car || p.trip != Trip::None) {
			const bool escaping=p.trip!=Trip::None && p.goalCommand==0x0751;
			if (escaping && ((p.goalTimeout>=0 && (p.goalTimeout-=int(dtMs))<=0) || s_host.isCharDead(p.threat) ||
			     !world::shareArea(p.area,s_host.charArea(p.threat)))) {
				s_host.taskClear(actor);
				continue;
			}
			s_host.updatePassenger(p, actor, dv, dtMs);
			s_host.updateTrip(p, actor, dtMs);
			if (p.driveBy) s_host.updateAimOrder(p,actor,dtMs);
			// Resume foot escape next frame. This frame already consumed its time budget.
			if (escaping || p.car || p.waitingCar) continue;
		}
		if (p.health<=0) p.hasGoal=false;
		if (!p.hasGoal) continue;
		if (p.goalCommand==0x05DE) {
			if (p.worldPed>=0) { peds::scriptWander(p.worldPed); p.hasGoal=false; }
			continue;
		}
		if (facing(p.goalCommand)) {
			p.hasGoal=s_host.turnStep(actor,p.goalCommand,p.threat,p.gx,p.gy,dtMs);
			continue;
		}
		if (scm::AimOrder::handles(p.goalCommand)) {
			s_host.updateAimOrder(p,actor,dtMs);
			continue;
		}
		if (p.goalCommand == 0x0635 || p.goalCommand == 0x0668 ||
		    p.goalCommand == 0x05C9 || (p.goalCommand>=0x05D9 && p.goalCommand<=0x05DD) ||
		    p.goalCommand==0x06E4 || p.goalCommand==0x0772 || p.goalCommand==0x0850 || p.goalCommand==0x0859 ||
		    p.goalCommand==0x0751 || p.goalCommand == 0x06A8) {
			s_host.updateFootTask(p, actor, dtMs);
			continue;
		}
		if (p.goalCommand==0x0A2E) {
			float x,y,z;
			if (!s_host.getCharPos(actor,x,y,z) ||
			    (x-p.gx)*(x-p.gx)+(y-p.gy)*(y-p.gy)<=p.fleeRadius*p.fleeRadius) {
				s_host.taskStand(actor,0);
				continue;
			}
		}
		if (p.goalTimeout >= 0) {
			p.goalTimeout -= (int)dtMs;
			if (p.goalTimeout <= 0) {
				p.hasGoal = false;
				if (p.worldPed >= 0 && peds::scriptWalking(p.worldPed)) peds::clearScriptPedTasks(p.worldPed);
				continue;
			}
		}
		if (p.worldPed >= 0) {
			// Resident actors move through peds::taskStep and collision. Never
			// finish a blocked walk using the off-world position estimate.
			float heading, health;
			if (peds::getScriptPed(p.worldPed, p.x, p.y, p.z, heading, health)) {
				p.heading = heading * RAD_TO_DEG; p.health = (int)health;
				p.hasGoal = peds::scriptWalking(p.worldPed);
			} else p.hasGoal = false;
			continue;
		}
		const float dx = p.gx - p.x, dy = p.gy - p.y;
		const float d = sqrtf(dx * dx + dy * dy);
		if (d <= .4f && p.goalCommand!=0x0A2E) { p.hasGoal = false; continue; }
		const float speed=p.walkMode>=7 ? 5.5f : p.walkMode>=6 ? 3.5f : 1.5f;
		const float step = fminf(d, speed * dtSec);
		p.x += dx / d * step;
		p.y += dy / d * step;
		p.heading = atan2f(-dx, dy) * RAD_TO_DEG;
	}

	updateEquipment(dtMs);
	for (int i = 0; i < MAX_SCRIPT_CARS; ++i) {
		if (s_refs[i]!=CarRef::Ride || s_cars[i] == player::vehicleId()) continue;
		bool occupied = false;
		for (const auto& p : s_peds)
			if (p.used && (p.car == i + 1 || p.waitingCar == i + 1)) { occupied = true; break; }
		if (!occupied && s_host.mounted)
			for (const auto& m : s_host.mounts)
				if (m.kind == scm::Parent::Car && m.handle == i + 1) { occupied = true; break; }
		if (!occupied) s_host.releaseCar(i + 1);
	}

	updatePickups(vb);

	// CTheCarGenerators::Process. A frame can cross a 32-vblank boundary.
	if (!world::area() && vb - s_generatorCheck >= 32) {
		s_generatorCheck = vb;
		const int count = veh::count();
		for (auto& cg : s_carGens) {
			if (!cg.used || !cg.remaining || cg.spawnedVeh >= 0 || (int32_t)(vb - cg.readyAt) < 0) continue;
			const auto& g = cg.spec;
			if (count >= veh::MAX - (g.forceSpawn ? 1 : 2)) continue;
			const float dx = player::g.x - g.x, dy = player::g.y - g.y;
			const float d2 = dx * dx + dy * dy;
			if (d2 > 38.f * 38.f || d2 < 6.f * 6.f) continue;
			if (g.parkingLot && fabsf(player::g.z-g.z)>3.2f) continue;
			const int vid = veh::spawnGenerated(g);
			if (vid < 0) continue;
			cg.spawnedVeh = (int8_t)vid;
			if (cg.remaining < 101) --cg.remaining;
			break;
		}
	}

	// CPhysical::ProcessCollision. Keep scripted props independent of the
	// cosmetic street debris budget and ignore their own stale near record.
	world::stepProps(dv);
	for (auto& o : s_host.objects.slots) {
		if (!o.used || !o.health || o.frozen || o.locked || o.parent != scm::Parent::None || !dv ||
		    (o.area != world::area() && o.area != 13)) continue;
		if (o.door) {
			if (o.collision && s_host.objectBlocked(int(&o-s_host.objects.slots)+1,o)) {
				o.rotate(0,0,o.heading+90.f);
				o.door=false;
			}
			continue;
		}
		if (!o.dynamic) continue;
		o.turn(dtSec);
		o.velocity[2] -= 9.81f * dtSec;
		float dest[3];
		for (int i = 0; i < 3; ++i) dest[i] = o.pos[i] + dtSec * o.velocity[i];
		col::Hit hit;
		if (o.collision && s_vm.rules().table.roll(o.model,world::area(),o.pos,dest,o.velocity,dtSec)) {
			if (fabsf(o.velocity[0])+fabsf(o.velocity[1])<.01f) {
				memset(o.velocity,0,sizeof o.velocity);
				o.dynamic=false;
				o.stopTurning();
			}
		} else if (o.collision && col::available() && propContact(o,dest,hit)) {
			const float speed=fabsf(hit.nx*o.velocity[0]+hit.ny*o.velocity[1]+hit.nz*o.velocity[2]);
			o.impact(speed);
			if (auto* other=s_host.objects.get(hit.object)) {
				other->impact(speed);
				if (!other->health && particles::enabled) s_vm.effects.fragments(other->pos,world::area(),int(speed/10));
			}
			dest[0] = hit.x + hit.nx * 0.01f;
			dest[1] = hit.y + hit.ny * 0.01f;
			dest[2] = hit.z + hit.nz * 0.01f;
			if (!o.health && particles::enabled) s_vm.effects.fragments(dest,world::area(),int(speed/10));
			const int32_t normal[]={int(hit.nx*4096),int(hit.ny*4096),int(hit.nz*4096)};
			int32_t v[3];
			for (int i=0;i<3;++i) v[i]=int(fmaxf(-120.f,fminf(120.f,o.velocity[i]))*256);
			const bool floor=hit.nz>.65f;
			propBounce(v,normal,floor ? 3328 : 3776);
			if (!o.health || (floor && abs(v[0])+abs(v[1])+abs(v[2])<64)) o.rest();
			else {
				for (int i=0;i<3;++i) {
					o.velocity[i]=v[i]/256.f;
					o.angular[i]*=.65f;
				}
				if (floor) {
					o.angular[0]-=o.velocity[1]*28.f;
					o.angular[1]+=o.velocity[0]*28.f;
				}
			}
		}
		memcpy(o.pos, dest, sizeof dest);
		o.dirty = true;
	}

	animstore::serviceScriptBlocks();
	s_locationCount = 0;
	if (!world::area()) s_vm.wanderMarks.resolve(player::g.x,player::g.y,[](float x,float y,float z) {
		// A temporary path closure must not redirect a permanent wander mark.
		int best=-1;
		float score=40.f*40.f;
		peddata::forNodesNear(x,y,40.f,[&](int i) {
			const auto* n=peddata::node(i);
			if (!n) return true;
			const float dx=peddata::nodeX(n)-x, dy=peddata::nodeY(n)-y;
			const float dz=z<=-100.f ? 0.f : (peddata::nodeZ(n)-z)*3.f;
			const float d=dx*dx+dy*dy+dz*dz;
			if (d<score) { best=i; score=d; }
			return true;
		});
		return best;
	});
	// Sample the actual driven vehicle, including ambient cars without SCM handles.
	const int driven=player::driving() && !world::area() ? player::vehicleId() : -1;
	const auto* vehicle=driven>=0 ? veh::get(driven) : nullptr;
	if (vehicle && (vehicle->cls==veh::CLS_BIKE || vehicle->cls==veh::CLS_AUTOMOBILE) &&
	    vehicle->health>0 && vehicle->up[2]>.25f && !vehicle->inWater && !vehicle->noCollision &&
	    !vehicle->linked && !vehicle->playback && !vehicle->frozen) {
		unsigned contacts=0;
		for (int i=0;i<4;++i) if (vehicle->susp[i]<1.f) contacts|=1u<<i;
		s_vm.stunts.sample(driven,vehicle->cls==veh::CLS_BIKE,contacts,vehicle->fwd[2],
		                   vehicle->right[2],vehicle->speedFwd,dtMs,vehicle->pos[0],vehicle->pos[1]);
	} else s_vm.stunts.sample(-1,false,0,0,0,0,dtMs,0,0);
	s_vm.update(dtMs, 128);
	for (int i=0; i<MAX_SCRIPT_PEDS; ++i)
		if (s_peds[i].used) s_peds[i].state.timedStand = s_vm.standingStill(100+i);
	contacts::recent = {};
	cj::syncPlayerModel(s_vm.rules().playerModel);
	s_host.pulsePad(vb);
	world::syncObjects();

	// Only integer position or area changes invalidate the cached radar.
	auto& markers = radar::script();
	markers.area = world::area();
	for (auto& b : markers.slots) {
		float x, y, z;
		int level = 0;
		const int h = b.handle;
		if (b.target == Radar::Car) {
			if (!s_host.getCarPos(h, x, y, z)) continue;
			level = veh::get(s_cars[h-1])->area;
		} else if (b.target == Radar::Char) {
			if (!s_host.getCharPos(h, x, y, z)) continue;
			level = h == 1 ? markers.area : s_peds[h-100].area;
		} else if (b.target == Radar::Object) {
			if (!s_host.getObjectPos(h, x, y, z)) continue;
			level = s_host.objects.get(h)->area;
		} else continue;
		if ((int)b.x != (int)x || (int)b.y != (int)y || b.area != level) ++markers.version;
		b.x = x; b.y = y; b.z = z; b.area = level;
	}
}

void drawOverlay() {
	if (!cutscene::active()) scriptsprites::draw(s_vm.fade(),s_vm.rules(),s_vm.visibility().crosshair);
}

static void drawRing(float cx, float cy, float cz, float r, float h, u16 col, int alpha, int id,
                     float dirX=0, float dirZ=0) {
	glPushMatrix();
	glTranslatef(cx, cy, cz);
	glDisable(GL_TEXTURE_2D);
	glPolyFmt(POLY_ALPHA(alpha) | POLY_CULL_NONE | POLY_ID(id & 63));
	glColor(col);
	static constexpr int SEGS = 8;
	glBegin(GL_QUADS);
	for (int i = 0; i < SEGS; i++) {
		const float a0 = (float)i * (6.2831853f / SEGS);
		const float a1 = (float)(i + 1) * (6.2831853f / SEGS);
		const float x0 = cosf(a0) * r, z0 = sinf(a0) * r;
		const float x1 = cosf(a1) * r, z1 = sinf(a1) * r;
		glVertex3v16(floattov16(x0), 0, floattov16(z0));
		glVertex3v16(floattov16(x1), 0, floattov16(z1));
		glVertex3v16(floattov16(x1), floattov16(h), floattov16(z1));
		glVertex3v16(floattov16(x0), floattov16(h), floattov16(z0));
	}
	glEnd();
	if (dirX!=0 || dirZ!=0) {
		const float x=dirX*r*.85f, z=dirZ*r*.85f;
		const v16 y=floattov16(h*.6f);
		glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(id & 63));
		glColor(RGB15(31,27,4));
		glBegin(GL_TRIANGLES);
		glVertex3v16(floattov16(x),y,floattov16(z));
		glVertex3v16(floattov16(-.5f*x+.45f*z),y,floattov16(-.5f*z-.45f*x));
		glVertex3v16(floattov16(-.5f*x-.45f*z),y,floattov16(-.5f*z+.45f*x));
		glEnd();
	}
	glEnable(GL_TEXTURE_2D);
	glPopMatrix(1);
}

// Eight-sided tapered beam. Scale relative coordinates into GX v16 range.
static void drawSearchlights(float ox,float oy,float oz) {
	using Point=scm::Searchlights::Point;
	static constexpr float ring[8][2]={
		{1,0},{.7071f,.7071f},{0,1},{-.7071f,.7071f},
		{-1,0},{-.7071f,-.7071f},{0,-1},{.7071f,-.7071f}
	};
	int id=37;
	constexpr unsigned count=sizeof s_vm.searchlights.slots/sizeof s_vm.searchlights.slots[0];
	for (unsigned slot=0;slot<=count;++slot) {
		const auto& l=slot==count ? s_air.beam : s_vm.searchlights.slots[slot];
		if (!l.handle || (l.area!=13 && l.area!=world::area())) continue;
		const Point axis=l.end()-l.origin, offset=l.origin-Point{ox,oy,oz};
		const float len2=axis.dot(axis);
		if (len2<.0001f || len2>320.f*320.f || offset.dot(offset)>360.f*360.f) continue;
		int polys,verts;
		glGetInt(GL_GET_POLYGON_RAM_COUNT,&polys);
		glGetInt(GL_GET_VERTEX_RAM_COUNT,&verts);
		if (polys>2016 || verts>6000) break;
		const Point n=axis*(1.f/sqrtf(len2));
		Point u=fabsf(n.z)<.95f ? Point{-n.y,n.x,0} : Point{0,-n.z,n.y};
		u=u*(1.f/sqrtf(u.dot(u)));
		const Point v{n.y*u.z-n.z*u.y,n.z*u.x-n.x*u.z,n.x*u.y-n.y*u.x};
		Point start[8],end[8];
		for (int i=0; i<8; ++i) {
			const Point radial=u*ring[i][0]+v*ring[i][1];
			start[i]=radial*l.nearRadius;
			end[i]=axis+radial*l.endRadius();
		}
		auto vertex=[](Point p) {
			glVertex3v16(floattov16(p.x/64.f),floattov16(p.z/64.f),floattov16(-p.y/64.f));
		};
		glPushMatrix();
		video::setBlend(true);
		glTranslatef(offset.x,offset.z,-offset.y);
		glScalef(64,64,64);
		glDisable(GL_TEXTURE_2D);
		glColor(RGB15(31,31,25));
		glPolyFmt(POLY_ALPHA(6)|POLY_CULL_NONE|POLY_ID(id++));
		glBegin(GL_QUADS);
		for (int i=0; i<8; ++i) {
			const int j=(i+1)&7;
			vertex(start[i]); vertex(start[j]); vertex(end[j]); vertex(end[i]);
		}
		glEnd();
		if (l.surface) {
			const Point centre=l.spot-l.origin+l.normal*.06f;
			const float length=(l.aim-l.origin).dot(l.aim-l.origin);
			const Point groundAxis=l.spot-l.origin;
			const float radius=l.nearRadius+(l.farRadius-l.nearRadius)*sqrtf(groundAxis.dot(groundAxis)/length);
			const float r=fminf(radius,12.f);
			glPolyFmt(POLY_ALPHA(12)|POLY_CULL_NONE|POLY_ID(slot==count ? 32 : 33+slot));
			glBegin(GL_TRIANGLES);
			for (int i=0;i<8;++i) {
				vertex(centre);
				for (int j=i;j<=i+1;++j) {
					const float x=r*ring[j&7][0],y=r*ring[j&7][1];
					const float z=-(l.normal.x*x+l.normal.y*y)/l.normal.z;
					vertex(centre+Point{x,y,z});
				}
			}
			glEnd();
		}
		glEnable(GL_TEXTURE_2D);
		glPopMatrix(1);
	}
}

// Small, camera-facing pickup icons. Reuse the pickup's item ID and avoid
// streaming a separate model/texture for every weapon lying on the street.
static void drawDrop(float x, float y, float z, float yaw, int model, int id) {
	glPushMatrix();
	glTranslatef(x, y, z);
	glRotatef(yaw * 57.29578f, 0.f, 1.f, 0.f);
	glDisable(GL_TEXTURE_2D);
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(id & 63));
	glBegin(GL_QUADS);
	auto rect = [](int l, int b, int r, int t, u16 colour) {
		glColor(colour);
		glVertex3v16(l*128, b*128, 0);
		glVertex3v16(r*128, b*128, 0);
		glVertex3v16(r*128, t*128, 0);
		glVertex3v16(l*128, t*128, 0);
	};
	if (model == 1212) {
		rect(-8,-4,8,-2,RGB15(3,12,5));
		rect(-8,-2,-2,4,RGB15(7,28,10));
		rect(-2,-2,2,4,RGB15(31,31,22));
		rect(2,-2,8,4,RGB15(7,28,10));
	} else {
		const int slot = scm::Inventory::slot(scm::Inventory::fromModel(model));
		if (slot >= 2 && slot <= 7) {
			const int end = slot == 2 ? 6 : 11;
			rect(-7,1,end,4,RGB15(31,25,7));
			rect(-7,-5,-3,1,RGB15(20,15,7));
			if (slot != 2) rect(0,-3,3,1,RGB15(31,25,7));
		} else {
			rect(-2,-7,2,-3,RGB15(20,15,7));
			rect(-3,-3,3,7,RGB15(31,25,7));
		}
	}
	glEnd();
	glEnable(GL_TEXTURE_2D);
	glPopMatrix(1);
}

void drawWorldEffects(float ox, float oy, float oz, float yaw) {
	auto rope=[&](float wx,float wy,float top,float length,bool hook,float sx=0,float sy=0) {
		const float x=wx-ox, z=oy-wy;
		if (length<=0 || x*x+z*z > 60*60) return;
		glPushMatrix();
		glTranslatef(x,top-length-oz,z);
		glScalef(16,16,16);
		glDisable(GL_TEXTURE_2D);
		glPolyFmt(POLY_ALPHA(31)|POLY_CULL_NONE);
		glBegin(GL_QUADS);
		auto cross = [](int w, int h,int dx=0,int dz=0) {
			glVertex3v16(-w,0,0); glVertex3v16(w,0,0);
			glVertex3v16(dx+w,h,dz); glVertex3v16(dx-w,h,dz);
			glVertex3v16(0,0,-w); glVertex3v16(0,0,w);
			glVertex3v16(dx,h,dz+w); glVertex3v16(dx,h,dz-w);
		};
		glColor(RGB15(6,6,7));
		cross(10,int(length*256),int(sx*256),int(-sy*256));
		glColor(RGB15(30,19,2));
		if (hook) cross(85,64);
		glEnd();
		glEnable(GL_TEXTURE_2D);
		glPopMatrix(1);
	};
	for (const auto& r:s_host.hoists) if (r.kind!=scm::Parent::None) rope(r.tipX(),r.tipY(),r.z,r.z-r.tipZ(),true,r.x-r.tipX(),r.y-r.tipY());
	for (const auto& d:s_vm.descents) if (d.actor && d.area==world::area())
		rope(d.x,d.y,d.top,d.top-d.z,false);
	drawSearchlights(ox,oy,oz);
	int id = 42;
	// Red glowing GTA SA mission spheres/cylinders
	for (unsigned i = 0; i < MAX_SCRIPT_SPHERES + s_locationCount; ++i) {
		const auto& sp = i < MAX_SCRIPT_SPHERES ? s_spheres[i] : s_locations[i - MAX_SCRIPT_SPHERES];
		if (!sp.used) continue;
		const float dx = sp.x - ox, dy = sp.z - oz, dz = -(sp.y - oy);
		if (dx * dx + dz * dz > 60.0f * 60.0f) continue;
		const float r = sp.radius > 3.5f ? 3.5f : sp.radius;
		// Keep the service marker below CJ's knees in tight shop cameras.
		const float height = entryexits::insideMissionEntrance() ? 0.18f : 1.6f;
		drawRing(dx, dy, dz, r, height, RGB15(31, 4, 4), 16, id++,sp.dirX,sp.dirZ);
	}
	// Display modes 1 and 3 also request a world marker.
	const float range=s_vm.visibility().distantMarkers ? 120.f : 45.f;
	for (const auto& m:s_vm.userMarkers.slots) {
		if (!m.handle || (m.area!=world::area() && m.area!=13)) continue;
		const float dx=m.x-ox,dz=oy-m.y;
		const float pos[]={m.x,m.y,m.z+.6f};
		if (dx*dx+dz*dz>range*range || !s_host.sight.contains(pos,1.5f)) continue;
		const auto c=scm::hudColour(m.colour);
		drawRing(dx,m.z-oz,dz,.5f,1.2f,RGB15(c.r>>3,c.g>>3,c.b>>3),15,id++);
	}
	for (const auto& b : radar::script().slots) {
		if (!radar::script().worldMarker(b, world::area())) continue;
		const float dx = b.x - ox, dz = oy - b.y;
		if (dx*dx + dz*dz > range*range) continue;
		const auto c = b.tint();
		drawRing(dx, b.z - oz, dz, 0.8f, 1.2f, RGB15(c.r >> 3, c.g >> 3, c.b >> 3), 17, id++);
	}
	// Glowing pickup beacons (gold/green spinning diamond ring)
	for (int j = 0; j < s_nearCount; ++j) {
		const int i = s_nearby[j];
		const auto& pk = s_host.pickups.points[i];
		if (!pk.live() || pk.area != world::area()) continue;
		const bool photo = pk.kind == Pool::Snapshot;
		if (photo && player::g.weaponType != player::WEAPON_CAMERA) continue;
		const float dx = pk.x - ox, dy = pk.z - oz + 0.5f, dz = -(pk.y - oy);
		if (dx*dx + dz*dz > (photo ? 150*150 : 45*45)) continue;
		const auto* e = i >= Pool::Stock ? &s_host.pickups.extra[i-Pool::Stock] : nullptr;
		if (pk.kind == Pool::Income && !e->amount) continue;
		const int model = e ? e->model : 0;
		if (e && e->deathDrop) {
			drawDrop(dx, dy, dz, yaw, model, id++);
			continue;
		}
		const u16 col = pk.kind == Pool::Locked || model == 1240 ? RGB15(31,6,6) :
		                pk.kind == Pool::Oyster || model == 1242 ? RGB15(8,22,31) :
		                pk.kind == Pool::Horseshoe ? RGB15(31,25,4) :
		                photo ? RGB15(30,8,30) : RGB15(10,31,10);
		drawRing(dx, dy, dz, 0.35f, 0.45f, col, 22, id++);
	}
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK);
}

bool ready() { return s_vm.ready(); }
scm::Vm& vm() { return s_vm; }
const scm::WorldRules& rules() { return s_vm.rules(); }

// CTaskComplexCarSlowBeDraggedOut. Keep the original script actor and
// release its seat before CJ starts CAR_getin. StayWhenJacked is handled
// by updatePassenger when CJ takes control.
bool pullDriver(int vehicle, bool low) {
	const auto* v = veh::get(vehicle);
	if (!v) return false;
	for (auto& p : s_peds) {
		if (!p.used || !p.car || s_cars[p.car - 1] != vehicle || p.seat != peds::DRIVER_SEAT ||
		    p.stage != Stage::Seated || (p.rules.flags & (scm::EntityRules::StayWhenJacked | scm::EntityRules::NoDrag)))
			continue;
		s_host.releasePassengers(p);
		s_host.detach(p);
		peds::pullFromSeat(p.worldPed, *v, low);
		return true;
	}
	return false;
}

bool driverProtected(int vehicle) {
	for (const auto& p : s_peds)
		if (p.used && p.car && s_cars[p.car - 1] == vehicle && p.seat == peds::DRIVER_SEAT &&
		    p.stage == Stage::Seated && (p.rules.flags & scm::EntityRules::NoDrag)) return true;
	return false;
}
int taxiCustomer() {
	float best = 55.f * 55.f;
	int nearest = -1;
	for (int i = 0; i < peds::MAX; ++i) {
		peds::Info p{};
		if (!peds::canRunBrain(i) || !peds::info(i, p) ||
		    (p.pedType != peddata::PT_CIVMALE && p.pedType != peddata::PT_CIVFEMALE)) continue;
		const float x = p.x - player::g.x, y = p.y - player::g.y, z = p.z - player::g.z;
		const float d = x*x + y*y + z*z;
		if (d >= 12.f*12.f && d < best && z*z < 36.f) { nearest = i; best = d; }
	}
	return nearest < 0 ? 0 : s_host.adoptPed(nearest);
}

scm::Host& host() { return s_host; }
#ifdef GTASADS_SCMCHATTEST
int activeSpeechBank() {
	if (!s_host.voicePlaying(0)) return 0;
	const auto* s = s_host.voices[0];
	return s->started && s->channel >= 0 ? s->p.bank : 0;
}
#endif
#ifdef GTASADS_RYDERTEST
void passengerTrace(int handle, char* buf, int n) {
	buf[0] = 0;
	if (handle < 100 || !s_host.doesCharExist(handle)) return;
	const ScriptPed& p = s_peds[handle - 100];
	// Inspect the Picador even after a timeout released the reservation.
	const int car = s_vm.globalInt(0x224);
	const veh::Vehicle* v = s_host.doesCarExist(car) ? veh::get(s_cars[car - 1]) : nullptr;
	float x = 0, y = 0, z = 0;
	s_host.getCharPos(handle, x, y, z);
	snprintf(buf, n, "stage=%d world=%d pos=%.2f,%.2f,%.2f door=%.2f wait=%d ",
	         (int)p.stage, p.worldPed, x, y, z, v ? v->door[veh::DOOR_RF] : 0.f, p.waitMs);
}
#endif
const char* activeText() {
	if (s_text[0]) return s_text;
	if (s_prompt[0]) return s_prompt;
	return s_vm.tripOffered() ? "L + RIGHT  SKIP TRIP" : nullptr;
}

void statsLine(char* buf, int n) {
	const scm::Stats& st = s_vm.stats();
	const scm::Header& h = s_vm.header();
	snprintf(buf, (size_t)n, "scm: rdy=%d msn=%u img=%u thr=%u ops=%lu stub=%lu pg=%lu/%lu unk=%lu(0x%04X)",
	         s_vm.ready() ? 1 : 0, h.numMissions, h.scriptImgEntries, st.activeThreads,
	         (unsigned long)st.commandsExecuted, (unsigned long)st.stubbedOpcodes,
	         (unsigned long)st.pageHits, (unsigned long)st.pageMisses,
	         (unsigned long)st.unknownOpcodes, st.lastUnknownOp);
}

} // namespace scm_host
