#pragma once
#include "game/entity_limits.h"

#include "game/contact_log.h"
#include "game/vehicle_types.h"
#include "game/scm_rules.h"
#include "game/scm_restart.h"
#include "game/scm_garages.h"
#include "game/scm_camera.h"
#include "game/scm_dialogue.h"
#include "game/scm_objects.h"
#include "game/scm_groups.h"
#include "game/scm_menu.h"
#include "game/scm_text.h"
#include "game/scm_clothes.h"
#include "game/scm_searchlights.h"
#include "game/scm_effects.h"
#include "game/scm_events.h"
#include "game/scm_pickups.h"
#include "game/scm_hud.h"
#include "game/scm_sprites.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace peddata { struct Zone; }

// Compact GTA San Andreas SCM bytecode virtual machine (CTheScripts +
// CRunningScript + CStreamedScripts, third_party/gta-reversed/source/game_sa/Scripts/).
// Supports main.scm (paged LRU cache) + script.img (VER2 streamed scripts),
// 32 threads, 44 KB globals, all 20 SA parameter/array/string encodings,
// explicit gameplay handlers, and a 5.2 KB ROM parameter-metadata
// table for the stock SA range (0x0000..0x0A4E). Metadata fallback consumes
// arguments without implementing the command. Zero per-opcode dynamic allocation.
namespace scm {

constexpr int MAX_THREADS = 32;
constexpr int MAX_STACK_DEPTH = 8;
constexpr int MAX_LOCAL_VARS = 32;
constexpr int MAX_TIMERS = 2;
constexpr int MAX_MISSION_LOCALS = 1024; // upper bound per active mission
constexpr int MAX_MISSIONS = 200;
constexpr int MAX_STREAMED_ENTRIES = 96;
constexpr int MAX_STREAM_SLOTS = 4;
constexpr int PAGE_SIZE = 4096;
#ifdef SANOPENDREAS_DSI
constexpr int PAGE_COUNT = 8;        // 32 KB paged bytecode cache on DSi
#else
constexpr int PAGE_COUNT = 4;        // 16 KB paged bytecode cache on DS / host
#endif
constexpr int MAX_PARAMS = 16;

// GTA SA eScriptParameterType (RunningScript.h)
enum ParamType : uint8_t {
	PARAM_END = 0,
	PARAM_INT32 = 1,
	PARAM_GLOBAL_VAR = 2,
	PARAM_LOCAL_VAR = 3,
	PARAM_INT8 = 4,
	PARAM_INT16 = 5,
	PARAM_FLOAT = 6,
	PARAM_GLOBAL_ARR = 7,
	PARAM_LOCAL_ARR = 8,
	PARAM_SHORT_STR = 9,
	PARAM_GLOBAL_SHORT_STR = 10,
	PARAM_LOCAL_SHORT_STR = 11,
	PARAM_GLOBAL_SHORT_STR_ARR = 12,
	PARAM_LOCAL_SHORT_STR_ARR = 13,
	PARAM_PASCAL_STR = 14,
	PARAM_LONG_STR = 15,
	PARAM_GLOBAL_LONG_STR = 16,
	PARAM_LOCAL_LONG_STR = 17,
	PARAM_GLOBAL_LONG_STR_ARR = 18,
	PARAM_LOCAL_LONG_STR_ARR = 19,
};

union Param {
	int32_t i;
	uint32_t u;
	float f;
};

// Decoded once, including when a sequence records actor -1.
struct AimOrder {
	int actor,car,ms,mode;
	float point[3],offset[3],radius;
	bool moving,fire;
	uint8_t driveStyle;
	bool rightSeat;
	static bool handles(int op) {
		switch (op) {
		case 0x0634: case 0x0637: case 0x0667: case 0x0672: case 0x06C2:
		case 0x0713: case 0x074D: case 0x07A3: case 0x07A5: return true;
		default: return false;
		}
	}
};

struct Header {
	bool valid;
	uint32_t fileSize;
	uint32_t globalBytes;
	uint32_t seg1UsedObjects;
	uint32_t numUsedObjects;
	uint32_t seg2Info;
	uint32_t mainSize;
	uint32_t largestMission;
	uint16_t numMissions;
	uint16_t numExclusiveMissions;
	uint32_t missionLocals;
	uint32_t seg3Streamed;
	uint32_t numStreamed;
	uint32_t mainEntry;
	uint16_t scriptImgEntries;
};

struct Thread {
	char name[12];
	uint32_t baseIp;          // file offset for relative (negative) jumps
	uint32_t ip;              // current absolute file/buffer offset
	uint32_t stack[MAX_STACK_DEPTH];
	uint16_t recording;
	uint8_t nextMove;
	uint8_t stackDepth;
	uint8_t mainReturns;      // one bit per GOSUB frame for calls into main.scm
	bool inMain;
	int8_t codeSlot() const { return inMain ? -1 : streamSlot; }
	int32_t switchVal, switchRemaining, switchDefault;
	enum MapScript : uint8_t { None, Vending=8, FoodVendor=9, Gates=10, CarPark=70, Barber=62, Embedded=254, Gym=255 } mapScript;
	int8_t streamSlot;        // -1 = main.scm / memBuf, 0..3 = loaded script.img slot
	Param inlineLocals[MAX_LOCAL_VARS + MAX_TIMERS];
	Param* locals; // inline or mission bank, timers at slots 32 and 33
	uint32_t localCount;
	int32_t skipLabel;
	uint8_t skipDepth;
	bool skipArmed, skipInMain;
	uint32_t wakeTimeMs, sceneTicket;
	uint8_t andOrState;       // 0 = none, 1..8 = AND, 21..28 = OR
	bool active;
	bool condResult;
	bool notFlag;
	bool isMission;
	bool localsFromHost;
	bool usesCleanup;
	bool deathArrestCheck;
	bool doneDeathArrest;
	bool debugEnabled;
	bool faulted;
	int32_t sceneSkipIp;
};

struct Stats {
	uint32_t commandsExecuted;
	uint32_t stubbedOpcodes;
	uint32_t debugCounter;
	uint32_t ticks;
	uint32_t pageHits;
	uint32_t pageMisses;
	uint32_t unknownOpcodes;
	uint16_t lastUnknownOp;
	uint32_t lastUnknownIp;
	char lastUnknownThread[12];
	uint8_t activeThreads;
};

// CDecisionMakerTypes: reduced reaction policies for script-owned actors.
enum class Reaction : uint8_t { Normal, Passive, Tough, Weak };

struct Animation {
	char name[32], block[32];
	int task, ms;
	float blend;
	bool loop, lockX, lockY, hold;
	bool disableForce, disableLockZ;
};

struct Fade {
	uint8_t r{}, g{}, b{}, alpha{}, start{}, target{};
	uint32_t elapsed{}, duration{};
	bool active() const { return elapsed < duration; }
	void begin(uint32_t ms,uint8_t to) {
		start=alpha;
		target=to;
		elapsed=0;
		duration=ms;
		if (!ms) alpha=to;
	}
};

struct TripSkip {
	enum Phase : uint8_t { Idle, Offered, Darkening, Loading, Restoring, Waiting, Revealing };
	Phase phase=Idle;
	bool afterMission=false, scripted=false, eligible=false;
	int car=0;
	float x=0,y=0,z=0,heading=0;
	uint32_t timer=0;
};

struct ClockSnapshot {
	int hour = 0, minute = 0, second = 0, day = 0, month = 0, weekday = 0;
};
struct CarSearch {
	int model;
	float x,y,z,last;
	bool sphere;
	const AngledArea* angled;
	bool matches(int id,const float* pos) const {
		if (model!=-1 && id!=model) return false;
		if (angled) return angled->contains(pos[0],pos[1],pos[2]);
		if (sphere) {
			const float dx=pos[0]-x,dy=pos[1]-y,dz=pos[2]-z;
			return last>=0 && dx*dx+dy*dy+dz*dz<=last*last;
		}
		return pos[0]>=x && pos[0]<=z && pos[1]>=y && pos[1]<=last;
	}
};

struct ParkingSearch {
	float lo[3],hi[3],center[3],result[3]{};
	float best=-1;
	void consider(float x,float y,float z) {
		const float p[]={x,y,z};
		float d=0;
		for (int i=0;i<3;++i) {
			if (!(p[i]>=lo[i] && p[i]<=hi[i])) return;
			const float delta=p[i]-center[i];
			d+=delta*delta;
		}
		if (best>=0 && best<=d) return;
		best=d;
		for (int i=0;i<3;++i) result[i]=p[i];
	}
};

struct VehicleInfo {
	enum Kind { Other, Bike, Boat, Heli, Plane, Train } kind = Other;
	int model = -1, primary = 0, secondary = 0;
	float forwardX = 0, forwardY = 0, upZ = 0;
	bool burning = false;
	int carClass = -1;
	uint32_t modelFlags = 0, handlingFlags = 0;
};

// Host bridge implemented by the game runtime (DS / PC / unit-test mock).
enum class PartAction { Damage, Remove, Repair };
struct DoorInfo {
	float ratio = 0;
	bool damaged = false, missing = false;
};

// CCamera::IsSphereVisible using the last submitted DS view.
struct Sight {
	float eye[3], sy, cy, sp, cp, tanX, nearZ, farZ;
	float sr=0, cr=1;
	enum Mask { Buildings=1, Cars=2, Chars=4, Objects=8, Particles=16 };
	// Horizontal 120 degree cone. Avoid acos and normalization on ARM9.
	static bool inFront(float dot,float length2) { return dot>0 && 4.f*dot*dot>=length2; }
	bool contains(const float* p, float radius) const {
		if (!(tanX>0 && radius>=0 && isfinite(radius))) return false;
		const float x=p[0]-eye[0], y=p[1]-eye[1], z=p[2]-eye[2];
		const float ahead=cy*y-sy*x, depth=cp*ahead-sp*z;
		if (!(depth+radius>=nearZ && depth-radius<=farZ)) return false;
		auto inside=[&](float side,float slope) {
			const float gap=fabsf(side)-depth*slope;
			return gap<=0 || gap*gap<=radius*radius*(1+slope*slope);
		};
		const float right=cy*x+sy*y, up=sp*ahead+cp*z;
		return inside(cr*right-sr*up,tanX) && inside(sr*right+cr*up,tanX*.75f);
	}
};

struct PlaneOrder {
	enum Mode : uint8_t { None, Point, Heading, Follow } mode;
	float x,y,z,low,high;
	int actor,car;
	// Predict a moving target and blend into a holding turn inside the spacing radius.
	float followCourse(const float* pos,const float* forward,const float* motion,float throttle);
	// Return a velocity in metres/second. The caller supplies resolved targets.
	bool velocity(const float* pos,const float* forward,float ground,float throttle,float dt,float* out) const;
};

struct Host {
	Sight sight{};
	virtual bool clearSight(const float*,const float*,int) { return true; }
	virtual bool actorVisible(int h) { return doesCharExist(h); }
	virtual float sightRange(int) { return 30; }
	virtual bool seesDead(int,int) { return false; }
	virtual void requestPhoto(bool) {}
	virtual bool clearActorSight(int,int,const float* a,const float* b) {
		return clearSight(a,b,Sight::Buildings|Sight::Objects|Sight::Cars);
	}
	bool sees(int actor,const float* target,bool front,int subject=0);
	bool spots(int actor,int subject,bool front);
	virtual bool socialReady(int) { return true; }
	virtual void stopSocialClip(int,int) {}
	bool onScreen(bool object,int h,bool photo=false);

	virtual ~Host() = default;
	virtual SpriteCommands* sprites() { return nullptr; }

	// Player & characters (player index 0, character handle 1, script peds 100+)
	virtual void removePlayer() {}
	virtual void setPlayerPos(float x, float y, float z) { (void)x; (void)y; (void)z; }
	virtual void getPlayerPos(float& x, float& y, float& z) { x = y = z = 0.0f; }
	virtual void setPlayerHeading(float deg) { (void)deg; }
	virtual float getPlayerHeading() { return 0.0f; }
	virtual void resetUponResurrection() {}
	virtual void setPlayerHealth(int hp) { (void)hp; }
	virtual int getPlayerHealth() { return 100; }
	virtual bool isPlayerDead() { return false; }
	bool controlEnabled = true;
	virtual void setPlayerControl(bool on) { controlEnabled = on; }
	virtual bool playerControlOn() const { return controlEnabled; }
	virtual bool canStartMission() { return !isPlayerDead(); }
	virtual bool playerHorn() { return false; }
	virtual int remoteCar() { return playerRemote() ? getPlayerCarHandle() : 0; }
	virtual void takeRemote(int, bool) {}
	virtual void endRemote() {}
	virtual void fireDamage(int) {}
	virtual void extinguishFires(const FireRegion&) {}
	virtual void playerFireExposure(WorldEffects&) {}
	virtual bool stepFire(WorldEffects::Slot&, uint32_t) { return false; }
	virtual bool advanceGroundFires(WorldEffects&,uint32_t) { return false; }
	virtual bool carFirePoint(int h,float& x,float& y,float& z) { return getCarPos(h,x,y,z); }
	virtual int extraFires(const FireRegion&, WorldEffects&) { return 0; }
	virtual bool playerRemote() { return false; }
	virtual bool playerClimbing() { return false; }
	virtual bool charEnteringCar(int) { return false; }
	virtual bool charInWater(int) { return false; }
	virtual bool charSwimming(int) { return false; }
	virtual bool skipPressed() { return false; }
	virtual bool tripPressed() { return false; }
	virtual bool tripEligible(const TripSkip& trip) {
		return trip.car ? isPlayerInCar(trip.car) : isPlayerInAnyCar();
	}
	virtual bool prepareTrip(const TripSkip&) { return false; }
	virtual void finishTrip(const TripSkip&) {}
	virtual bool cutsceneSkipped() { return false; }
	virtual void addMoney(int delta) { (void)delta; }
#ifndef ARM9
	virtual const char* serverInfo(bool,int& port) { port=0; return ""; }
	virtual void clickTextDraw(unsigned) {}
	virtual int networkUI(unsigned,int) { return -1; }
	virtual void networkChat(const char*) {}
	virtual void setNetworkAction(unsigned) {}
	virtual int networkAction(unsigned) { return -1; }
	virtual void networkTuning(const Param*) {}
	virtual void networkEdit(bool,const Param*) {}
	virtual int networkStat(int, bool) { return 0; }
	virtual bool scoreboardVisible() { return false; }
	virtual void showScoreboard(bool) {}
#endif
	virtual int getMoney() { return 0; }
	virtual void setWanted(int level, bool noDrop) { (void)level; (void)noDrop; }
	virtual int wantedLevel() { return 0; }
	virtual bool arrested(int) { return false; }
	virtual bool policeVehicleInBox(const float*, const float*) { return false; }
	virtual void giveWeapon(int weaponId, int ammo) { (void)weaponId; (void)ammo; }
	virtual void setWeapon(int weaponId) { (void)weaponId; }
	virtual bool isPlayerInAnyCar() { return false; }
	virtual bool isPlayerInCar(int carHandle) { (void)carHandle; return false; }
	virtual VehicleInfo carInfo(int) { return {}; }
	virtual int randomCar(const CarSearch&,uint32_t,bool) { return -1; }
	virtual void claimCar(int) {}
	virtual int modelValue(int) { return 0; }
	virtual void parkingNode(ParkingSearch&) {}
	virtual void clearParkedLot() {}
	virtual void parkRandomCar(const CarGenerator&) {}
	virtual VehicleInfo occupiedVehicle(int actor) {
		return carInfo(actor == 1 ? getPlayerCarHandle() : passengerCar(actor));
	}
	virtual bool charMale(int h) {
		const int type=actorType(h);
		return h==1 || (type>=0 && type!=5 && type!=22);
	}
	virtual void setCharMoney(int,int) {}
	virtual bool climbTarget(int,float&,float&,float&) { return false; }
	virtual void climbPlayer() {}
	virtual void moveScripted(int h,float x,float y,float z) { setCharPos(h,x,y,z); }
	virtual bool swimSurface(float,float,float&) { return false; }
	virtual int actorType(int) { return -1; }
	virtual bool ambientEvents() { return false; }
	virtual bool allowMapBrains() { return false; }
	virtual int streetFurniture(int,int,float,float,float,float,ObjectPose&) { return 0; }
	virtual int nearbyMapShop(ObjectPose&) { return 0; }
	virtual bool nearbyGates(ObjectPose (&)[2]) { return false; }
	virtual bool prepareVendor(int model) { return hasModelLoaded(model); }
	virtual int createVendor(int type,int model,float x,float y,float z) { return createChar(type,model,x,y,z); }
	virtual void scriptExplosion(float,float,float,bool) {}
	virtual void typedExplosion(float x,float y,float z,int,bool sound) { scriptExplosion(x,y,z,sound); }
	virtual void scriptTrace(const float*,const float*,int,int) {}
	virtual void detonateProjectiles() {}
	virtual void triggerCharge(const WorldEffects::Charge&) {}
	virtual int firstPed(const FireRegion&,bool) { return 0; }
	virtual int randomPed(float x,float y,float z,uint32_t) {
		return createChar(4,-1,x,y,z);
	}
	virtual int nearestIdlePed(float,float,float,float) { return 0; }
	virtual bool gangDefense() { return ambientEvents(); }
	virtual bool gangMission() { return false; }
	virtual void gangNotice(const char*) {}
	virtual bool gangOpposition(int,float,float) { return false; }
	virtual int findPed(const char*,float,float,float,float,unsigned,uint32_t) { return 0; }
	virtual int borrowPed(int, float) { return 0; }
	virtual int stuntVehicle(bool&) { return -1; }
	virtual bool setPiece(const WorldEvents::Piece&) { return false; }
	virtual int charModel(int actor) { return actor == 1 ? 0 : speechModel(actor); }
	virtual void readSticks(int, int32_t&, int32_t&, int32_t&, int32_t&) {}
	virtual int getPlayerCarHandle() { return 0; }
	virtual void warpPlayerIntoCar(int carHandle) { (void)carHandle; }
	virtual int padState(int pad, int button) { return isButtonPressed(pad,button) ? 255 : 0; }
	virtual bool widescreenOption() { return false; }
	virtual bool usingJoypad() { return false; }
	virtual bool debugCamera(CameraView&) { return false; }
	virtual bool isButtonPressed(int pad, int buttonId) { (void)pad; (void)buttonId; return false; }

	// Script NPCs / Characters
	virtual void loadSpecialCharacter(int, const char*) {}
	virtual bool specialLoaded(int) { return false; }
	virtual void unloadSpecialCharacter(int) {}
	virtual void setAnimGroup(int, const char*) {}
	virtual int radioChannel() { return 12; }
	virtual void switchAudioZone(const char*,bool) {}
	virtual float soundLevel(int,float,float,float) { return 0; }
	virtual void setRadioChannel(int) {}
	virtual void setFriendlyBlip(int h, bool on) { if (auto* r = scriptRadar()) r->setFriendly(h, on); }
	virtual void increasePlayerLimit(bool, int) {}
	virtual int playerMaxArmour() { return 0; }
	virtual int buildingIndex(int) { return -1; }
	virtual void attackPlayer(int,int,float) {}
	virtual void selectCarWeapon(int,int) {}
	virtual bool playerJetpack(bool scripted) { return scripted; }
	virtual bool playerTarget(Parent, int) { return false; }
	virtual float charSpeed(int) { return 0; }
	virtual void charVelocity(int h,float (&v)[3]) {
		if (charInAnyCar(h)) carVelocity(carUsing(h),v);
	}
	virtual void setCharVelocity(int,const float*) {}
	virtual void setCharRotation(int h,float,float,float yaw) { turnChar(h,yaw); }
	virtual float charLift(int) { return .9f; }
	virtual void setCharCentre(int h,float x,float y,float z) {
		if (charInAnyCar(h)) setCarExact(carUsing(h),x,y,z);
		else setCharPos(h,x,y,z-charLift(h));
	}
	virtual bool canWarpFollower(int, bool waiting) { return !waiting; }
	virtual int swimState(int) { return 0; }
	virtual bool charsNear(int,float) { return false; }
	virtual bool bodyPosition(int h,float& x,float& y,float& z) {
		if (charInAnyCar(h)) return getCarPos(carUsing(h),x,y,z);
		if (!getCharPos(h,x,y,z)) return false;
		z+=charLift(h);
		return true;
	}
	virtual void carVelocity(int, float (&)[3]) {}
	virtual float waterHeight(float, float, bool) { return 0; }
	virtual void setMaxHealth(int, int) {}
	virtual void requestCollision(float, float) {}
	virtual void loadScene(float, float, float) {}
	virtual uint32_t loadingScene() const { return 0; }
	virtual void cancelScene(uint32_t) {}
	virtual void loadSceneInDirection(float, float, float, float) {}
	virtual void boardCar(int actor, int car, int timeout, int seat, int) {
		if (seat == -2) taskEnterDriver(actor, car, timeout, false);
		else taskEnterPassenger(actor, car, timeout, seat);
	}
	virtual void taskEnterDriver(int actor, int car, int, bool) {
		if (actor == 1) warpPlayerIntoCar(car);
	}
	virtual bool canWarpDriver(int actor,int car) {
		if (!doesCharExist(actor) || isCharDead(actor) || isCarDead(car)) return false;
		const int driver = driverOf(car);
		return !driver || driver == actor;
	}
	virtual int driverOf(int car) { return isPlayerInCar(car) ? 1 : 0; }
	virtual bool canCreateDriver(int car) { return !driverOf(car); }
	int createDriver(int car, int type, int model, uint32_t roll=0, bool random=false) {
		float x, y, z;
		if (car <= 0 || !canCreateDriver(car) || !getCarPos(car, x, y, z)) return 0;
		const int actor = random ? randomPed(x,y,z,roll) : createChar(type, model, x, y, z);
		if (actor <= 0) return 0;
		const int area = vehicleArea(car);
		if (charArea(actor) != area) setCharArea(actor, area);
		taskEnterDriver(actor, car, -1, true);
		if (driverOf(car) == actor) return actor;
		deleteChar(actor);
		return 0;
	}
	virtual void carEscort(int, int, Escort) {}
	virtual void carWander(int) {}
	virtual void setCarForwardSpeed(int, float) {}
	virtual void setCarTraction(int, float) {}
	virtual void setCarRouteSeed(int, int) {}
	void faceCar(int car, float tx, float ty);
	virtual void carMission(int, int, int, int, float, int) {}
	virtual void convoy(int, bool) {}
	virtual void stayOnBike(int, bool) {}
	virtual CarMods* carMods(int) { return nullptr; }
	virtual bool upgradeReady(int) { return false; }
	virtual bool panelTap(int&,int&) { return false; }
	virtual void snapshotPaint(int, bool) {}
	virtual void wakeCar(int) {}
	virtual void carIdle(int) {}
	virtual void tempDrive(int,int,int,int) {}
	virtual void setCarStatus(int,int) {}
	virtual void clearAmbient(const FireRegion&) {}
	virtual void clearCars(const float*,const float*) {}
	virtual void forceCar(int,const float*,const float*) {}
	virtual void followCar(int,int,float) {}
	virtual int blockingCar(int) { return -1; }
	virtual bool carsTouching(int,int) { return false; }
	virtual void leaveAtSeat(int,int) {}
	virtual void raceCar(int car,float x,float y,float z) {
		const int actor=driverOf(car);
		if (actor>1) taskDrive(actor,car,x,y,z,10.f);
	}
	virtual void setCarLock(int, int) {}
	virtual int carLock(int) { return 0; }
	virtual void forceCarLights(int, int) {}
	virtual void setCarLights(int, bool) {}
	virtual void setDoorRatio(int, int, float) {}
	virtual void controlDoor(int car,int door,int,float ratio) { setDoorRatio(car,door,ratio); }
	virtual void openCarDoor(int car, int door) { setDoorRatio(car, door, 1.f); }
	virtual DoorInfo carDoorInfo(int, int) { return {}; }
	virtual void changeCarPart(int, bool, int, PartAction, bool) {}
	virtual bool carVisiblyDamaged(int) { return false; }
	virtual void setTyreBurst(int, int, bool) {}
	virtual bool tyreBurst(int, int) { return false; }
	virtual void freezeChar(int, bool) {}
	virtual void loadCharCollision(int, bool) {}
	virtual void loadCarCollision(int, bool) {}
	virtual bool charWaitingCollision(int) { return false; }
	virtual bool carWaitingCollision(int) { return false; }
	virtual void taskDriveWander(int, int, float, int) {}
	virtual void taskLeaveNow(int, int) {}
	virtual void taskBailout(int actor,int car) { taskLeaveNow(actor,car); }
	virtual bool shuffling(int) { return false; }
	virtual void dismissCompanions() {}
	virtual void taskFlee(int, int, float, int) {}
	virtual void taskApproach(int,int,int,int,float) {}
	virtual void taskEscape(int,int,int,float,float,float,float,int,float,bool=false,int=0,int=0) {}
	virtual void taskPathRadius(int actor,float x,float y,float z,int mode,int ms,float) {
		taskWalk(actor,x,y,z,mode,0x0A2E,ms);
	}
	virtual void followRange(int,float) {}
	virtual void taskRecover(int, int, bool, float, float, int) {}
	virtual int recoveryTask(int) { return 0; }
	virtual void taskJump(int, bool) {}
	virtual bool jumping(int) { return false; }
	virtual bool inAir(int) { return false; }
	virtual void taskDie(int actor, bool) { setCharHealth(actor, 0); }
	virtual void toggleDuck(int, bool) {}
	virtual bool ducking(int actor) {
		return animationCommand(actor, 0x062E, nullptr, 0x05C5) == 1 ||
		       animationCommand(actor, 0x062E, nullptr, 0x04EB) == 1;
	}
	virtual Combat* actorCombat(int) { return nullptr; }
	virtual bool projectileIn(const FireRegion&) { return false; }
	virtual bool shooting(int) { return false; }
	virtual void taskAim(int, int, int) {}
	virtual void taskAimOrder(int,int,const AimOrder&) {}
	virtual void taskShootPoint(int, float, float, float, int) {}
	virtual void taskLook(int, int) {}
	virtual void lookDirection(int, float, float, float) {}
	virtual void taskDrive(int, int, float, float, float, float) {}
	virtual int driveVehicle(int actor,int car,int) { return car>0 ? car : carUsing(actor); }
	virtual void driveTo(int actor,int car,float x,float y,float z,float speed,DriveMode,int,int style) {
		if (style>=0) setDrivingStyle(car,style);
		taskDrive(actor,car,x,y,z,speed);
	}
	virtual bool closestRoad(float,float,float,int,float*) { return false; }
	virtual bool straightRoad(float,float,float,float,float,float*) { return false; }
	virtual bool spawnEmergency(int,float,float,float) { return false; }
	virtual bool underCar(float,float,float) { return false; }
	virtual void carDirt(int,uint8_t) {}
	virtual void taskAnyMeans(int actor, float x, float y, float z, int mode, int) {
		taskWalk(actor, x, y, z, mode, 0x0603, -1);
	}
	virtual void taskEnterPassenger(int, int, int, int) {}
	virtual void warpPassenger(int actor, int car, int seat) { taskEnterPassenger(actor, car, -1, seat); }
	virtual void taskLeaveCar(int, int) {}
	virtual void taskLeaveAny(int actor) {
		if (const int car=carUsing(actor); car>0) taskLeaveCar(actor,car);
	}
	virtual int passengerCapacity(int) { return 0; }
	virtual int seatOccupant(int, int) { return 0; }
	virtual bool seatFree(int car, int seat) {
		return seat>=0 && seat<passengerCapacity(car) && !seatOccupant(car,seat);
	}
	virtual int passengerCount(int car) {
		int count=0;
		const int seats=passengerCapacity(car);
		for (int i=0; i<seats; ++i) if (seatOccupant(car,i)) ++count;
		return count;
	}
	virtual int carUsing(int actor) { return actor==1 ? getPlayerCarHandle() : passengerCar(actor); }
	virtual void shuffleSeat(int, int) {}
	virtual void leaveAndFlee(int, int, float, float, float) {}
	virtual void everyoneLeave(int) {}
	virtual int passengerCar(int) { return 0; }
	// Physical slot for an ambient vehicle which has no SCM handle.
	virtual int occupiedVehicleSlot(int) { return -1; }
	bool charInCar(int actor, int car) {
		return car > 0 && (actor == 1 ? isPlayerInCar(car) : passengerCar(actor) == car);
	}
	bool charInAnyCar(int actor) { return actor == 1 ? isPlayerInAnyCar() : passengerCar(actor) != 0; }
	virtual int createChar(int pedType, int modelId, float x, float y, float z) { (void)pedType; (void)modelId; (void)x; (void)y; (void)z; return 0; }
	virtual void deleteChar(int handle) { (void)handle; }
	virtual void releaseChar(int handle) { (void)handle; }
	virtual bool doesCharExist(int handle) { return handle == 1; }
	virtual bool isCharDead(int handle) { return handle == 1 ? isPlayerDead() : true; }
	virtual bool getCharPos(int handle, float& x, float& y, float& z) {
		if (handle == 1) { getPlayerPos(x, y, z); return true; }
		x = y = z = 0.0f; return false;
	}
	virtual void setCharPos(int handle, float x, float y, float z) { if (handle == 1) setPlayerPos(x, y, z); }
	virtual float getCharHeading(int handle) { return handle == 1 ? getPlayerHeading() : 0.0f; }
	virtual void setCharHeading(int handle, float deg) { if (handle == 1) setPlayerHeading(deg); }
	virtual int getCharHealth(int handle) { return handle == 1 ? getPlayerHealth() : 0; }
	virtual void changeAttitude(int, int, int, bool) {}
	virtual void setCharRules(int, uint16_t, uint16_t) {}
	virtual void setCarRules(int, uint16_t, uint16_t) {}
	virtual void setCharHealth(int handle, int hp) { if (handle == 1) setPlayerHealth(hp); }
	virtual void giveCharWeapon(int handle, int wep, int ammo) { if (handle == 1) giveWeapon(wep, ammo); }
	virtual void setCharWeapon(int handle, int wep) { if (handle == 1) setWeapon(wep); }
	virtual int getCharWeapon(int handle) { (void)handle; return 0; }
	virtual bool hasItem(int actor, int type) { return getCharWeapon(actor) == type; }
	virtual int language() { return 0; }
	virtual int cityAt(float,float,float) { return 0; }
	virtual void zoneName(float,float,float,bool,char[8]) {}
	virtual int gangZoneIndex(const char*) { return -1; }
	virtual peddata::Zone* gangZones(int& count) { count=0; return nullptr; }
	virtual int populationZone(float,float) { return 0; }
	virtual bool inZone(const char*,float,float,float,bool) { return false; }
	virtual void refreshPopulation(bool) {}
	virtual void eatShopMeal(int health, bool calories) {
		setCharHealth(1,getPlayerHealth()+health);
		if (calories) setFloatStat(21,getFloatStat(21)+health);
	}
	virtual bool grantShopItem(int, int) { return false; }
	virtual bool highFade() { return false; }
	virtual void buildClothes(const Clothes&) {}
	virtual void attachModelAnimation(int,const char*) {}
	virtual int weaponInSlot(int h,int slot) {
		const int type=getCharWeapon(h);
		return Inventory::slot(type)==slot ? type : 0;
	}
	virtual void setCharAmmo(int,int,int) {}
	virtual void removeCharWeapon(int,int) {}
	virtual int getCharWeaponAmmo(int handle, int wep) { (void)handle; (void)wep; return 0; }
	virtual void taskStand(int, int) {}
	virtual void taskStandStill(int actor,int ms) { taskStand(actor,ms); }
	virtual void retainActor(int) {}
	virtual void retireActor(int actor) { deleteChar(actor); }
	virtual int charArmour(int) { return 0; }
	virtual void addArmour(int, int) {}
	virtual void damageChar(int actor,int amount,bool armour) {
		if (amount<=0 || isCharDead(actor)) return;
		if (armour) {
			const int points=charArmour(actor);
			const int used=points<amount ? points : amount;
			addArmour(actor,-used);
			amount-=used;
		}
		const int hp=getCharHealth(actor);
		if (amount>=hp) taskDie(actor,false);
		else if (amount) setCharHealth(actor,hp-amount);
	}
	virtual void senseRange(int, float) {}
	virtual void clearPedArea(const float*, const float*) {}
	virtual void taskOffset(int, int, int, float, float) {}
	virtual void carArea(int, int) {}
	virtual void directDistance(int, int) {}
	virtual void spinRotor(int) {}
	virtual void paintjob(int, int) {}
	virtual int currentPaint(int) { return -1; }
	virtual void vehicleAlpha(int,int) {}
	virtual void moveComponent(int,float) {}
	virtual float componentOffset(int) { return 0; }
	virtual float gearPosition(int) { return 0; }
	virtual void planeOrder(int,const PlaneOrder&) {}
	virtual void planeThrottle(int,float) {}
	virtual void planeStart(int) {}
	virtual void modelBounds(int, float*) {}
	virtual bool missionObstruction(const float*,const float*) { return false; }
	virtual int carriage(int,int) { return -1; }
	virtual bool carAirborne(int) { return false; }
	virtual int vehicleArea(int) { return getArea(); }
	virtual void heliControl(int,int,float) {}
	virtual void heliLand(int,float,float,float,float,float) {}
	virtual void heliView(int,int,int,float,float) {}
	virtual float beamHit(Searchlights::Point,Searchlights::Point,Searchlights::Point&) { return 1.f; }
	virtual void heliGoto(int,float,float,float,float,float) {}
	virtual void heliFollow(int,int,int,float) {}
	virtual void heliChase(int,int,int,float) {}
	virtual void landingGear(int,bool) {}
	virtual int createTrain(int, float, float, float, bool) { return 0; }
	virtual void setTrainPos(int, float, float, float) {}
	virtual void trainSpeed(int, float, bool) {}
	virtual void appropriateWeather() {}
	virtual const char* messageText(const char* key) { return key; }
	virtual int formattedWidth(const char*,const TextStyle&) { return 0; }
	virtual int stringWidth(const char*,const TextStyle&) { return 0; }
	virtual bool nearestPedNode(float&,float&,float&) { return false; }
	virtual void finishTrains(int, bool) {} // zero selects all mission consists
	virtual int caboose(int) { return -1; }
	virtual bool trainDerailed(int) { return false; }
	virtual bool trainClockwise(int) { return false; }
	virtual void trainStops(int, bool) {}
	virtual bool trainStation(int, bool) { return false; }
	virtual void boatGoto(int, float, float, float) {}
	virtual void boatStop(int) {}
	virtual void boatCruise(int, float) {}
	virtual void boatAnchor(int, bool) {}
	virtual void removeTrains() {}
	virtual void actorPolicy(int, int, bool) {}
	virtual void carPolicy(int, int, bool) {}
	virtual void taskStay(int, bool) {}
	virtual void taskWander(int) {}
	virtual void taskWalk(int actor, float x, float y, float z, int mode, int command, int timeout) {
		(void)command;
		(void)timeout;
		taskGoToCoord(actor, x, y, z, mode);
	}
	virtual bool walkActive(int actor, int) { return walkingToGoal(actor); }
	virtual bool passengerBusy(int) { return false; }
	virtual bool walkingToGoal(int) { return false; }
	virtual void taskGoToCoord(int handle, float x, float y, float z, int mode) { (void)handle; (void)x; (void)y; (void)z; (void)mode; }
	virtual void taskKillChar(int handle, int targetHandle) { (void)handle; (void)targetHandle; }
	virtual void taskClear(int handle) { (void)handle; }
	virtual int firstScriptPed() const { return 100; }
	virtual void taskClearSmooth(int handle) { taskClear(handle); }
	virtual int addBlipForChar(int charHandle) { (void)charHandle; return 0; }
	virtual int addBlipForObject(int objHandle) { (void)objHandle; return 0; }

	// Vehicles (returns script handle >= 1, or 0 on failure)
	virtual void requestRecording(int) {}
	virtual void removeRecording(int) {}
	virtual bool recordingLoaded(int) { return false; }
	virtual void startPlayback(int, int, bool, bool) {}
	virtual bool playingRecording(int) { return false; }
	virtual void stopPlayback(int, bool) {}
	virtual void pausePlayback(int, bool) {}
	virtual void playbackSpeed(int, float) {}
	virtual void skipPlayback(int, float) {}
	virtual void playbackAI(int) {}
	virtual void freezeCar(int, bool) {}
	virtual int createCar(int modelId, float x, float y, float z) { (void)modelId; (void)x; (void)y; (void)z; return 0; }
	virtual void deleteCar(int handle) { (void)handle; }
	virtual void releaseCar(int handle) { (void)handle; }
	virtual bool doesCarExist(int handle) { return !isCarDead(handle); }
	virtual bool isCarDead(int handle) { (void)handle; return true; }
	virtual bool getCarPos(int handle, float& x, float& y, float& z) { (void)handle; x = y = z = 0.0f; return false; }
	virtual void setCarPos(int handle, float x, float y, float z) { (void)handle; (void)x; (void)y; (void)z; }
	virtual float getCarHeading(int handle) { (void)handle; return 0.0f; }
	virtual void setCarHeading(int handle, float deg) { (void)handle; (void)deg; }
	virtual int getCarHealth(int handle) { (void)handle; return 0; }
	virtual void setCarHealth(int handle, int hp) { (void)handle; (void)hp; }
	virtual void drawAreaCorner(float, float) {}
	virtual void drawLocation(float, float, float, float) {}
	virtual bool carStopped(int car) {
		float x, y, z;
		return getCarPos(car, x, y, z) && fabsf(getCarSpeed(car)) < .2f;
	}
	virtual bool charStopped(int actor) {
		if (!doesCharExist(actor)) return false;
		if (charInAnyCar(actor)) return carStopped(actor == 1 ? getPlayerCarHandle() : passengerCar(actor));
		return !passengerBusy(actor) && !walkingToGoal(actor);
	}
	virtual float getCarSpeed(int handle) { (void)handle; return 0.0f; }
	virtual peddata::Zone* scriptZone(const char*) { return nullptr; }
	virtual bool allWheelsDown(int) { return false; }
	Pickups pickups{};
	virtual uint32_t pickupMinutes() { return 0; }
	virtual bool doesPickupExist(int h) { return pickups.get(h) != nullptr; }
	virtual void setCruiseSpeed(int, float) {}
	virtual void setDrivingStyle(int, int) {}
	virtual bool emergencyVehicle(int) { return false; }
	virtual bool charTouchingCar(int, int) { return false; }
	virtual int contactSlot(Parent, int) { return -1; }
	virtual bool contactEnabled(Parent, int) { return true; }
	virtual bool prone(int h) { return isCharDead(h); }
	virtual bool carInWater(int) { return false; }
	virtual void tryUnstick(int) {}
	virtual bool recoverCar(int, int) { return false; }
	virtual bool isCarUpsideDown(int handle) { (void)handle; return false; }
	virtual void setCarEngineOn(int handle, bool on) { (void)handle; (void)on; }
	virtual Garages* garages() { return nullptr; }
	virtual void setCanRespray(int, bool) {}
	virtual void fixCar(int) {}
	virtual bool takeRespray(int) { return false; }
	virtual int carColourCount(int) { return 0; }
	virtual void changeCarColour(int handle, int prim, int sec) { (void)handle; (void)prim; (void)sec; }
	virtual void explodeCar(int handle) { (void)handle; }

	// Objects, Pickups & Mission Spheres/Checkpoints
	ObjectPool objects{};
	struct Mount {
		int actor, handle;
		Parent kind;
		float offset[3], facing, range, turn;
		float targetTurn;
		bool turning;
	};
	// CRopes subset. Slot zero belongs to the player-operated crane.
	struct Hoist {
		Parent kind, load;
		int source, handle;
		float x, y, z, length;
		uint32_t cooldown;
		int32_t swing[4]{};
		float last[3]{},velocity[3]{},vertical=0;
		bool ready=false,manual=false;
		float tipX() const { return x+swing[0]/4096.f; }
		float tipY() const { return y+swing[1]/4096.f; }
		float tipZ() const { return z-(ready ? vertical : length); }
		int distance2(float px,float py,float pz) const;
		void advance(unsigned ms);
	};
	Hoist hoists[4]{};
#if defined(ARM9)
	uint16_t liftCars{}, liftObjects{};
#else
	entity_limits::VehicleMask liftCars{}, liftObjects{};
#endif
	static_assert(entity_limits::Vehicles <= sizeof(liftCars) * 8);
	uint8_t craneControls = 7;
	bool inCrane() const { return hoists[0].kind == Parent::Hook; }
	Hoist* hoist(Parent kind, int source, bool create = false);
	void setLiftable(Parent kind, int handle, bool enabled);
	bool hasLoad(const Hoist& r);
	void drop(Hoist& r);
	void enterCrane(int op);
	void tickHoists(uint32_t ms);
	virtual bool hookActor(int actor) {
		return doesCharExist(actor) && !isCharDead(actor) && !carUsing(actor) && actorVisible(actor);
	}
	static constexpr int CarSlots=entity_limits::Vehicles;
	struct CarLink {
		ObjectPose local;
		Parent kind;
		int parent;
		float hitch, drawbar;
		bool trailer;
	};
	CarLink links[CarSlots]{};
	entity_limits::VehicleMask linked=0;
	bool linkCar(int h,Parent kind,int parent,const ObjectPose& local,bool trailer);
	void unlinkCar(int h,float pitch=0,float heading=0,float strength=0,bool spin=false);
	bool towing(int h,int cab) const {
		return h>0 && h<=CarSlots && links[h-1].trailer && links[h-1].parent==cab;
	}
	virtual void placeLinked(int h,const ObjectPose& pose,int) {
		setCarPos(h,pose.pos[0],pose.pos[1],pose.pos[2]);
		setCarHeading(h,pose.heading);
	}
	virtual void releaseLinked(int,const float*,bool) {}
	Mount mounts[17]{}; // CJ and script actors
	uint32_t mounted = 0;
	Mount* mountFor(int actor);
	bool attachChar(int actor, Parent kind, int handle, const float* offset, int facing, float range);
	bool detachChar(int actor);
	void releaseMounts(Parent kind = Parent::None, int handle = 0);
	bool wouldCycle(Parent child, int id, Parent kind, int handle);
	void tickMountedHeading(unsigned ms);
	void turnChar(int actor, float heading);
	virtual void taskFace(int actor, int target, float x, float y);
	virtual void mountChanged(int, bool) {}
	virtual void armMount(int, int, float) {}
	virtual void placeMounted(int actor, float x, float y, float z, float heading) {
		setCharPos(actor, x, y, z);
		setCharHeading(actor, heading);
	}
	virtual void setIpl(const char*, bool, bool) {}
	virtual int objectArea() const { return 0; }
	enum ObjectState { Smashed=1, Damaged=2 };
	virtual int mapObjectState(int, float, float, float, float, bool, int state) { return state; }
	int objectState(int model,float x,float y,float z,float radius,bool smashedOnly) {
		if (!(radius>=0) || !isfinite(radius) || !isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
		float best=radius*radius;
		int state=0;
		if (const auto* o=objects.closest(model,x,y,z,radius,objectArea(),smashedOnly)) {
			if (smashedOnly) return Smashed;
			const float dx=x-o->pos[0],dy=y-o->pos[1],dz=z-o->pos[2];
			best=dx*dx+dy*dy+dz*dz;
			state=(!o->health ? Smashed : 0) | (o->damaged ? Damaged : 0);
		}
		return mapObjectState(model,x,y,z,best,smashedOnly,state);
	}
	int createObject(int model, float x, float y, float z) {
		static_assert(ObjectPool::Capacity <= 16);
		const int h = objects.available();
		if (!h) return 0;
		if (objects.get(h)) deleteObject(h);
		contacts::recent.forgetObject(h);
		auto& o = objects.slots[h-1];
		o = {};
		o.scale = o.mass = o.turnMass = 1.f;
		o.model = model;
		o.used = o.visible = o.collision = o.breakable = true;
		o.area = objectArea();
		o.health = 1000;
		o.spawn[0]=x; o.spawn[1]=y; o.spawn[2]=z;
		o.pos[0] = x; o.pos[1] = y; o.pos[2] = z;
		o.rotate(0, 0, 0);
		initObjectPhysics(o);
		return h;
	}
	virtual void initObjectPhysics(Object&) {}
	virtual int bindObjectClip(int, const char*, const char*) { return 0; }
	virtual void releaseObjectClip(int) {}
	void setObjectCollision(int h,bool enabled) {
		if (auto* o=objects.get(h)) {
			o->collision = enabled && !o->removal;
			if (!o->collision) contacts::recent.forgetObject(h);
			o->dirty = true;
		}
	}
	virtual void deleteObject(int h) {
		if (auto* o = objects.get(h)) {
			contacts::recent.forgetObject(h);
			releaseMounts(Parent::Object, h);
			releaseObjectClip(h);
			objects.unlinkLods(h);
			objects.detachChildren(Parent::Object, h);
			o->used = false;
		}
	}
	virtual bool carPose(int h, ObjectPose& pose);
	virtual void setCarOrientation(int, const ObjectPose&) {}
	virtual void setCarTurn(int, const float*, bool) {}
	virtual float carMass(int) { return 0; }
	virtual void setCarHeavy(int, bool) {}
	virtual void setCarCollision(int, bool) {}
	virtual void setCarExact(int h,float x,float y,float z) { setCarPos(h,x,y,z); }
	virtual bool objectInWater(const Object&) { return false; }
	virtual void objectBounds(const Object&, float*) {}
	AreaBox objectBox(const Object& o);
	virtual bool worldOccupied(const AreaBox&,int) { return false; }
	bool areaOccupied(const AreaBox& box,int mask,const Object* skip=nullptr);
	virtual bool editBuilding(float,float,float,float,int,int,bool) { return false; }
	bool touchesObject(Parent kind, int h, const Object& o, int object=0);
	virtual bool heldBone(int, int, ObjectPose&) { return false; }
	void composeHeld(Object& object,const ObjectPose& actor);
	void dropHeld(int actor, int hand, bool throwing);
	virtual bool objectBlocked(int, const ObjectPose&) { return false; }
	bool parentPose(Parent kind, int h, ObjectPose& pose);
	bool attachObject(int h, Parent kind, int parent, const ObjectPose& local);
	void updateAttachments();
	bool doesObjectExist(int h) { return objects.get(h) != nullptr; }
	bool getObjectPos(int h, float& x, float& y, float& z) {
		auto* o = objects.get(h);
		if (!o) { x = y = z = 0; return false; }
		x = o->pos[0]; y = o->pos[1]; z = o->pos[2];
		return true;
	}
	void setObjectPos(int h, float x, float y, float z) {
		contacts::recent.forgetObject(h);
		if (auto* o = objects.get(h)) {
			o->pos[0] = x; o->pos[1] = y; o->pos[2] = z;
			o->dirty = true;
		}
	}
	float getObjectHeading(int h) {
		auto* o = objects.get(h);
		return o ? o->heading : 0;
	}
	void setObjectHeading(int h, float deg) {
		if (auto* o = objects.get(h)) o->rotate(0, 0, deg);
	}
	virtual int createCarGenerator(const CarGenerator&) { return 0; }
	virtual void setGeneratorOwned(int, bool) {}
	virtual void switchCarSiren(int, bool) {}
	virtual void setCarVisible(int, bool) {}
	virtual bool carOnScreen(int) { return false; }
	virtual void suspendWanted() { setWanted(0, false); }
	virtual void switchCarGenerator(int handle, int amount) { (void)handle; (void)amount; }
	virtual void onMissionCleanup() {}
	virtual int createPickup(int modelId, int type, float x, float y, float z, int ammo) {
		const int h = pickups.create(Pickups::Item, x, y, z, objectArea(), ammo);
		if (h) {
			auto& e = pickups.extra[h-1-Pickups::Stock];
			e.model = modelId; e.type = type;
		}
		return h;
	}
	virtual bool hasPickupCollected(int h) {
		const auto* p = pickups.get(h);
		if (!p) return false;
		if (p->kind != Pickups::Income) return p->collected;
		auto& e = pickups.extra[h-1-Pickups::Stock];
		const bool result = e.notified;
		e.notified = false;
		return result;
	}
	virtual void removePickup(int h) {
		if (auto* p = pickups.get(h)) p->removed = true;
	}
	virtual int createCheckpoint(int, float, float, float, float, float, float, float) { return 0; }
	virtual void moveCheckpoint(int,float,float,float) {}
	virtual void setCheckpointHeading(int,float) {}
	virtual void deleteCheckpoint(int) {}
	virtual int addSphere(float x, float y, float z, float radius) { (void)x; (void)y; (void)z; (void)radius; return 0; }
	virtual void removeSphere(int handle) { (void)handle; }

	// World, time, weather, area, streaming, stats & entry-exits
	virtual void advanceDay() {}
	virtual void readClock(ClockSnapshot& c) { getTimeOfDay(c.hour, c.minute); }
	virtual void restoreClock(const ClockSnapshot& c) { setTimeOfDay(c.hour, c.minute); }
	virtual void setTimeOfDay(int h, int m) { (void)h; (void)m; }
	virtual void getTimeOfDay(int& h, int& m) { h = 12; m = 0; }
	virtual void forceWeather(int w, bool now) { (void)w; (void)now; }
	virtual void releaseWeather() {}
	virtual void setArea(int area) { (void)area; }
	virtual int getArea() { return 0; }
	virtual float getGroundZ(float x, float y, float z) { (void)x; (void)y; return z; }
	virtual void setCharArea(int, int) {}
	virtual int charArea(int) { return 0; }
	virtual void useEntry(int, float, float, float) {}
	virtual void usedEntry(int, char*, float*) {}
	virtual void disableEntries(bool) {}
	virtual void namedEntryFlag(const char*, int, bool) {}
	virtual void closestEntryFlag(float, float, float, int, bool) {}
	virtual void setGroupWarp(float, float, float, bool) {}
	virtual void hideGang(bool) {}
	virtual bool canDismiss(int) { return false; }
	virtual float totalRespect() { return getFloatStat(64); }
	virtual int nearestEntry(float,float,float) { return -1; }
	virtual void switchEntryExit(const char* name, bool enable) { (void)name; (void)enable; }
	virtual bool modelDefined(int) { return false; }
	virtual bool modelInArchive(int) { return false; }
	virtual bool modelResident(int) { return false; }
	virtual uint8_t vehicleType(int) { return vehdata::VEH_UNKNOWN; }
	virtual void loadedCars(LoadedCarChoices&) {}
	enum ModelState { Pending, Ready, Failed };
	enum { ModelMissing = -2, ModelBusy = -1 };
	virtual int modelRequestKey(int id) { return id; }
	virtual int requestModel(int) { return ModelMissing; }
	virtual ModelState modelState(int id, int) { return modelResident(id) ? Ready : Pending; }
	virtual bool hasModelLoaded(int id) { return modelResident(id); }
	virtual void releaseModel(int, int) {}
	virtual void setIntStat(int statId, int value) { (void)statId; (void)value; }
	virtual int getIntStat(int statId) { (void)statId; return 0; }
	virtual void setFloatStat(int statId, float value) { (void)statId; (void)value; }
	virtual float getFloatStat(int statId) { (void)statId; return 0.0f; }

	// Camera, fade, cutscenes, text, audio & blips
	virtual void playAnimation(int, const Animation&) {}
	virtual bool animationBlocked(int) { return false; }
	virtual bool deferAnimation(int, const Animation&) { return false; }
	virtual void stopFacialTalk(int) {}
	virtual void threatScanner(int, bool, bool, bool) {}
	virtual float animationCommand(int, int op, const char*, float) { return op == 0x062E ? 7 : 0; }
	virtual void requestAnimation(const char*) {}
	virtual bool animationLoaded(const char*) { return false; }
	virtual void removeAnimation(const char*) {}
	virtual int charEvent(int) { return -1; }
	virtual void setCharReaction(int, int, Reaction) {}
	virtual CameraView gameCamera() { return {}; }
	virtual bool unfixedCamera(float, float) { return false; }
	virtual bool garageCamera() const { return false; }
	virtual void clipCamera(CameraView&) const {}
	virtual void faceCamera(bool) {}
	virtual void switchWidescreen(bool on) { (void)on; }
	virtual bool explodeSceneCar(int, bool, bool) { return false; }
	virtual void appendSceneModel(const char*, const char*) {}
	virtual void sceneOffset(float*) {}
	virtual void preloadBeat(int) {}
	virtual void beatProximity(int, int&, int&, int&) {}
	virtual int beatStatus() { return 0; }
	virtual void playBeat() {}
	virtual void stopBeat() {}
	virtual void pauseBeat(bool) {}
	virtual void loadCutscene(const char* name) { (void)name; }
	virtual bool hasCutsceneLoaded() { return true; }
	virtual void startCutscene() {}
	virtual uint32_t getCutsceneTimeMs() { return 0; }
	virtual bool hasCutsceneFinished() { return true; }
	virtual void clearCutscene() {}
	virtual void loadMissionText(const char* table) { (void)table; }
	virtual void printText(const char* key, int durationMs, int style) { (void)key; (void)durationMs; (void)style; }
	virtual void printBigNumber(const char* key, int number, int durationMs, int style) { (void)key; (void)number; (void)durationMs; (void)style; }
	virtual void playMissionPassedTune(int tuneId) { (void)tuneId; }
	virtual bool subtitlesOn() { return true; }
	virtual int conversationAnswer() { return 0; }
	virtual int speechModel(int) { return -1; }
	virtual void missionAmbience(int) {}
	virtual void configureEvent(int, int) {}
	virtual bool oneOffSound(int, const float*) { return false; }
	virtual bool scriptAudioAvailable() { return false; }
	virtual bool sampleReady(int, int) { return false; }
	virtual bool retainMissionSample(int, int bank, int id) { return sampleReady(bank,id); }
	virtual void releaseMissionSample(int) {}
	virtual bool retainMissionBank(int, int) { return false; }
	virtual void releaseMissionBank(int) {}
	virtual bool playVoice(int, int, int, const float*) { return false; }
	virtual void positionVoice(int, const float*) {}
	virtual bool voicePlaying(int) { return false; }
	virtual void stopVoice(int) {}
	virtual void timerBeep() {}
	virtual void clearScriptBanner() {}
	virtual void clearPrints() {}
	virtual void clearPrint(const char*) {}
	virtual ScriptRadar* scriptRadar() { return nullptr; }
	virtual int addBlipForPickup(int) { return 0; }
	virtual int addBlipForCoord(float x, float y, float z, int sprite) { (void)x; (void)y; (void)z; (void)sprite; return 0; }
	virtual int addBlipForCar(int carHandle) { (void)carHandle; return 0; }
	virtual bool doesBlipExist(int blipHandle) { return blipHandle > 0; }
	virtual void removeBlip(int blipHandle) { (void)blipHandle; }
	virtual void changeBlipColour(int h, int colour) { if (auto* r = scriptRadar()) r->setColour(h, colour); }

	// Diagnostics & memory allocator hooks (defaults use malloc/free if null)
	virtual void* allocBytes(size_t bytes) { (void)bytes; return nullptr; }
	virtual void freeBytes(void* p) { (void)p; }
	virtual void log(const char* msg) { (void)msg; }
	virtual void debugString(const char*) {}
	virtual void debugStep(const char*,uint32_t,uint16_t) {}
	virtual void mouseDelta(float&,float&) {}
	virtual bool mouseInverted() { return false; }
	virtual void shakePad(int,int) {}
	virtual void onStubbedOpcode(uint16_t op) { (void)op; }
	virtual void onUnknownOpcode(uint16_t op, uint32_t ip, const char* threadName) {
		(void)op; (void)ip; (void)threadName;
	}
};

// One source per victim. Cars and actors have overlapping SCM handles.
struct DamageHistory {
	static constexpr int Cars = Host::CarSlots, Peds = 16;
	// Desktop and handheld free roam use handles 2..26 alongside
	// the original mission pool at 100..115. Keep ARM9 storage unchanged.
#ifdef ARM9
	static constexpr int StreetActors=0;
#else
	static constexpr int StreetActors=25;
#endif
	static constexpr int Entries=1+Cars+1+Peds+StreetActors;
#ifdef ARM9
	uint8_t source[Entries]{};
#else
	// Online attacker handles 1001..2000 are sources only, never pool indices.
	uint16_t source[Entries]{};
#endif
	static int attackerKey(Parent kind,int handle) {
#ifndef ARM9
		if (kind==Parent::Char && handle>=1001 && handle<=2000) return handle;
#endif
		return key(kind,handle);
	}
	// 051C needs the driver at impact even when 051D reports the car.
	uint8_t driver[Cars]{};
	// Store ID + 1 so a zero-filled slot differs from an unarmed hit (ID 0).
	uint8_t cause[Entries]{};
	void setCause(Parent kind, int handle, int type) {
		if (const int i = key(kind, handle)) cause[i] = (unsigned)type <= Fall ? type + 1 : 0;
	}
	bool matchesCause(Parent kind, int handle, int type) const {
		const int actual=int(cause[key(kind,handle)])-1;
		if (actual<0) return false;
		if (type==AnyMelee) return actual<=15;
		if (type==AnyWeapon) return actual<=46 || actual==52;
		return actual==type;
	}
	static int key(Parent kind, int handle) {
		if (kind == Parent::Car && handle > 0 && handle <= Cars) return handle;
		if (kind == Parent::Char) {
			if (handle == 1) return Cars + 1;
			if (handle >= 100 && handle < 100 + Peds) return Cars + 2 + handle - 100;
			if (handle>=2 && handle<2+StreetActors) return Cars+Peds+handle;
		}
		return 0;
	}
	void record(Parent victim, int id, Parent attacker, int other) {
		if (const int i=key(victim,id)) {
			source[i]=attackerKey(attacker,other);
			if (victim==Parent::Car) driver[id-1]=0;
		}
	}
	void vehicleImpact(int victim,int car,int actor,int slot=-1) {
		if (!key(Parent::Car,victim)) return;
		record(Parent::Car,victim,Parent::Car,car);
		if (!car && unsigned(slot)<contacts::Cars) source[victim]=Ambient+slot;
		driver[victim-1]=key(Parent::Char,actor);
	}
	bool byCar(int victim,int car,Host* host) const {
		if (!key(Parent::Car,victim) || !key(Parent::Car,car)) return false;
		const int src=source[victim];
		return src==car || (src>=Ambient && src<Ambient+128 && host && host->contactSlot(Parent::Car,car)==contacts::car(src-Ambient));
	}
	bool matches(Parent victim, int id, Parent attacker, int other) const {
		const int i = key(victim, id);
		const int target=attackerKey(attacker,other);
		if (!i || !target) return false;
		return source[i]==target || (victim==Parent::Car && attacker==Parent::Char && driver[id-1]==target);
	}
	// A traffic car can hurt a mission actor before it has a script handle.
	static constexpr int Ambient = 128;
	static_assert(Entries<=Ambient);
	void recordAmbient(int victim, int slot) {
		if (const int i = key(Parent::Char,victim))
			source[i] = unsigned(slot) < 128 ? Ambient + slot : 0;
	}
	void forgetAmbient(int slot) {
		if (unsigned(slot) < 128)
			for (auto& s : source) if (s == Ambient + slot) s = 0;
	}
	bool byChar(int victim, int actor, Host* host) const {
		const int src = source[key(Parent::Char,victim)];
		if (!src || !attackerKey(Parent::Char,actor)) return false;
		if (src == attackerKey(Parent::Char,actor)) return true;
		if (src>=Ambient+128 || !key(Parent::Char,actor)) return false;
		if (!host) return false;
		if (src >= Ambient) return host->occupiedVehicleSlot(actor) == src - Ambient;
		return src <= Cars && host->charInCar(actor,src);
	}
	void remove(Parent kind, int id) {
		const int k = key(kind, id);
		if (!k) {
			if (const int remote=attackerKey(kind,id))
				for (auto& s:source) if (s==remote) s=0;
			return;
		}
		source[k] = cause[k] = 0;
		if (kind==Parent::Car) driver[id-1]=0;
		else for (auto& d:driver) if (d==k) d=0;
		for (auto& s : source) if (s == k) s = 0;
	}
};

// CStuckCarCheck and CUpsideDownCarCheck share the DS car handle pool.
struct CarCheck {
	enum : uint8_t { Stuck = 1, Flipped = 2, Water = 4 };
	float x, y, z, distance2;
	uint32_t limit, elapsed;
	uint16_t roofMs, warpRoofMs, retryMs;
	uint8_t warp, nodes;
	bool roofEnabled;
	bool onRoof() const { return roofMs > 2000; }
	bool stuck() const { return limit && elapsed >= limit; }
	void removeStuck() { limit = elapsed = warp = retryMs = 0; }
	void watch(Host& host, int car, float distance, int time, uint8_t flags, int count);
	void tick(Host& host, int car, uint32_t dt);
};

// CPlayerInfo stunt counters. A new attempt replaces only its own category.
struct StuntStats {
	enum Kind : uint8_t { TwoWheels, Wheelie, Stoppie, None };
	struct Attempt { int32_t ms; float distance; } last[3]{};
	Kind active=None, shown=None;
	uint16_t showMs=0;
	int vehicle=-1;
	float x=0, y=0;
	void sample(int id,bool bike,unsigned contacts,float pitch,float roll,float speed,uint32_t ms,float px,float py);
};

class Vm {
public:
	const uint8_t* requestedMods() const { return m_requestedMods; }
	int scriptedSwim(int actor) const {
		for (const auto& p:m_pendingAnim)
			if (p.actor==actor && p.slide.clip.task==0x07E1) return p.swimState;
		return -1;
	}
	static constexpr int MAX_SCRIPT_CARS = DamageHistory::Cars;
	DamageHistory damage{};
	Vm() = default;
	~Vm() { shutdown(); }
	Vm(const Vm&) = delete;
	Vm& operator=(const Vm&) = delete;

	void setHost(Host* host) { m_host = host; }

	// Opens main.scm (paged cache) and optionally script.img (VER2 streamed scripts).
	bool openFile(const char* path);
	bool openScriptImg(const char* path);
	bool openBuffer(const uint8_t* data, uint32_t size, uint32_t globalBytes = 4096, bool parseSaHeader = false);
	void shutdown();

	bool ready() const { return m_ready; }
	// Optional host event bytecode alongside file-backed MAIN. The caller owns
	// both buffers for the session. Only scalar globals are supported here.
#ifndef ARM9
	void attachEvents(const uint8_t* code, uint32_t bytes, Param* words, unsigned count) {
		m_embedded = {code,bytes,words,count};
	}
	int startEvent(uint32_t ip,const char* name);
	bool hasEvents(const void* code) const { return code && m_embedded.code==code; }
	bool inEvent() const { return m_inEvent; }
	bool inMissionThread() const { return m_inMissionThread; }
#endif
	bool campaignBusy() const {
		return m_missionRunning || (m_hasMissionFlag && globalInt(m_missionFlagOff));
	}
	bool usesBuffer(const void* data) const { return m_ready && data && m_memBuf==data; }
	const Header& header() const { return m_hdr; }
	// Returns -1 for the native response and 200 for an explicitly empty rule.
	bool groupReaction(int handle, Reaction& out) const { return decisionReaction(handle,out,true); }
	int pedEventTask(int decision, Reaction profile, int event, int relation, bool inCar, uint32_t roll) const;
	int eventTask(int decision, int event, int relation, bool inCar, uint32_t roll) const;
	StuntStats stunts{};
	Groups& groups() { return m_groups; }
	const Relationships& relationships() const { return m_relationships; }
	void restoreStoryRelationships();
	Restarts& restarts() { return m_restarts; }
	void recordVehicleCheat() { m_vehicleCheat=true; }
	void setRandomTrains(bool enabled) { m_rules.randomTrains = enabled; }
	Roadblocks& roadblocks() { return m_rules.roadblocks; }
	CarExtras& extras() { return m_rules.extras; }
#ifndef ARM9
	Plate takePlate(int model) { return m_rules.plates.take(model); }
#endif
	Presentation& presentation() { return m_rules.presentation; }
	bool gangCasualty(int gang,float x,float y,float z);
	void enableGangWars(bool on) {
		if (on && !m_rules.gangWars) m_rules.war.defenseCheck=m_timeMs+180000;
		m_rules.gangWars=on;
		if (!on) m_rules.war.local={};
	}
	void waveDefeat() {
		auto& e=m_rules.war.local;
		if (e.phase==GangWar::Fighting && e.defeated<e.wave) ++e.defeated;
	}
	bool canStartGangWar() const {
		return m_rules.gangWars && (m_rules.missionGangWars ||
		       !(m_missionRunning || (m_host && m_host->gangMission()) || (m_hasMissionFlag && globalInt(m_missionFlagOff))));
	}
	bool standingStill(int actor);
	void endJetpack() { m_rules.playerCombat.jetpack=false; }
	// CDarkel::RegisteredKills. 0806 sums the same model counters as 0298,
	// including vehicles destroyed by the player.
	struct ModelKills {
#if defined(ARM9) || defined(__PSP__)
		struct Entry { uint16_t model, count; } entries[16]{};
		int total = 0;
		int count(int model) const {
			for (const auto& e : entries) if (e.model==model) return e.count;
			return 0;
		}
		void add(int model) {
			// Keep the total independent of the small per-model table.
			if (total<INT32_MAX) ++total;
			if (model<=0 || model>65535) return;
			for (auto& e : entries) if (!e.count || e.model==model) {
				e.model=model;
				if (e.count<65535) ++e.count;
				return;
			}
		}
#else
		static constexpr unsigned Capacity=800;
		uint16_t entries[Capacity]{};
		int total=0;
		int count(int model) const {
			if (unsigned(model)>=Capacity) return 0;
			const int n=entries[model];
			return n<32768 ? n : n-65536;
		}
		void add(int model) {
			if (unsigned(model)>=Capacity) return;
			// Maintain the signed 16-bit sum without rescanning all 800 slots.
			total-=count(model);
			++entries[model];
			total+=count(model);
		}
#endif
	} modelKills;
	// CDarkel::eDarkelStatus. The temporary loadout occupies one inventory slot.
	struct Frenzy {
		enum Status { Initial, Running, Passed, Failed, Coop } status=Initial;
		int models[4]{},type=0,ms=0,remaining=0;
		int previous=0,stored=0,ammo=0;
		bool active() const { return status==Running || status==Coop; }
		bool matches(int model,bool car,bool bike) const {
			if (models[0]==(car ? -2 : -1) || (car && bike && models[0]==-3)) return true;
			for (int id:models) if (id>0 && id==model) return true;
			return false;
		}
	} frenzy;
	void finishFrenzy(Frenzy::Status result);
	void frenzyEvent(int model,int cause,bool car=false,bool bike=false);
	struct Descent {
		int actor,area;
		float x,y,top,z;
	};
	Descent descents[4]{};
	void updateDescents(uint32_t ms);
	const Clothes& outfit() { initClothes(); return m_clothes; }
    void restoreOutfit(const Clothes& clothes) {
        m_clothes=clothes;
        m_dressed=true;
        if (m_host) m_host->buildClothes(clothes);
    }
    bool saveMenuRequested() const { return m_saveMenuRequested; }
	void saveMenuShown() { m_saveMenuRequested = false; }
	const WorldRules& rules() const { return m_rules; }
	enum class GymSet : uint8_t { Weights, Treadmill, Bench, Bike, Lesson };
	bool shopAvailable() const {
		return m_ready && m_host && !m_missionRunning && !hasForegroundThreads() &&
		       !m_barber.branch && !(m_hasMissionFlag && globalInt(m_missionFlagOff));
	}
	bool gymReward(GymSet set, int branch);
	uint8_t learnedStyles() const { return m_learnedStyles; }
	void restoreStyles(uint8_t learned, uint8_t style, uint8_t moves) {
		m_learnedStyles = learned & 7;
		setFightingStyle(style, moves);
	}
	void cycleFightingStyle() {
		const int active = m_rules.playerCombat.style;
		int next = active >= 5 && active <= 7 ? active : 4;
		do { next = next == 7 ? 4 : next + 1; }
		while (next != 4 && !(m_learnedStyles & (1 << (next-5))));
		setFightingStyle(next, next == 4 ? 0 : 6);
	}
	void setFightingStyle(uint8_t style, uint8_t moves) {
		if (style >= 5 && style <= 7) m_learnedStyles |= 1 << (style-5);
		m_rules.playerCombat.style = style;
		m_rules.playerCombat.moves = moves;
	}
	void resetMissionRules(bool keepStyle = true) {
		const bool wars=m_rules.gangWars;
		const auto defense=m_rules.war.defenseCheck;
		const auto combat = m_rules.playerCombat;
		m_rules.reset();
		if (keepStyle) {
			setFightingStyle(combat.style, combat.moves);
			m_rules.gangWars=wars;
			m_rules.war.defenseCheck=defense;
		}
		else m_learnedStyles = 0;
	}
	void useDetonator() {
		if (!m_host) return;
		m_host->detonateProjectiles();
		for (auto& c:effects.charges) if (c.active && c.area==m_host->objectArea()) {
			const auto event=c;
			c={};
			m_host->triggerCharge(event);
		}
	}
	void buildingHit(int index) { m_rules.lastBuilding=index; }
	bool sitePulse(float x,float y,float z) {
		if (m_rules.siteWait || !m_rules.siteActive(x,y,z)) return false;
		m_rules.siteWait=2500;
		return true;
	}
	const Conversation& conversation() const { return m_chat; }
	void conversationActorRemoved(int actor);
	const ScriptMenu* panel(int slot) const { return unsigned(slot)<2 ? m_panels[slot] : nullptr; }
	const ScriptMenu* activePanel() const;
	void selectShop(const char* name);
	const Shop* loadedShop() const { return m_shop; }
	const char* loadedShopName() const { return m_shopName; }
	static const Shop* shopByName(const char* name);
	static const ShopItem* stockAt(const Shop* shop,unsigned index);
	static int workshopParts(int branch,int model,const ShopItem** out,int capacity);
	int workshopPrice(const ShopItem& item) const { return priceOf(item); }
	bool payWorkshop(const ShopItem* item,int price);
	const char* brief(unsigned age) const {
		return age<m_briefCount ? m_briefs[(m_nextBrief+2-age)%3] : "";
	}
	const MissionHud& missionHud() const { return m_hud; }
	const HudVisibility& visibility() const { return m_visibility; }
	bool ambientSpeechMuted(int actor) const;
	const TextCommands& textCommands() const { return m_text; }
	void refreshCamera();
	void takePhoto();
	void entityRemoved(Parent kind, int h) {
		if (kind==Parent::Char && m_visitor==h) m_visitor=0;
		if (kind==Parent::Char && events.customer==h) events.customer=0;
		if (kind==Parent::Char) for (auto& d:descents) if (d.actor==h) d={};
		if (kind==Parent::Object && h>0) {
			if (m_rules.playerCombat.ignoredObject==h) m_rules.playerCombat.ignoredObject=0;
			if (m_host) for (int i=0;i<DamageHistory::Peds;++i) {
				auto* c=m_host->actorCombat(100+i);
				if (c && c->ignoredObject==h) c->ignoredObject=0;
			}
		}
		if (kind==Parent::Char || kind==Parent::Object) m_photos &= ~photoBit(kind==Parent::Object,h);
		for (auto& r:m_followers) if (r.op && ((kind==Parent::Char && r.actor==h) ||
		    (kind==Parent::Car && r.task.car==h))) stopRoute(r);
		for (int i=0; i<WorldEffects::Count; ++i) {
			const auto& b=effects.bindings[i];
			if (b.parent==kind && b.owner==h) effects.slots[i+WorldEffects::Count]={};
		}
		for (auto& v : m_voices) {
			if (v.source.parent == kind && v.source.handle == h)
				v.source.parent = Parent::None; // finish at last position, never bind to a recycled handle
		}
		for (auto& w : m_objectWalks)
			if (w.op && ((kind == Parent::Object && w.object == h) || (kind == Parent::Char && w.actor == h)))
				stopObjectWalk(w);
		if (kind == Parent::Char) {
			leaveAttractor(h);
			cancelRun(h);
			conversationActorRemoved(h);
		}
		if (kind == Parent::Object && h > 0)
			for (auto& a : m_spots) if (a.object == h) clearSpot(a);
		if (kind==Parent::Char && m_barber.actor==h) m_barber.actor=0;
		if (kind==Parent::Char && m_restaurant.actor==h) m_restaurant.actor=0;
		if (kind==Parent::Char && m_ammu.actor==h) m_ammu.actor=0;
		if (kind==Parent::Char && events.brainThread>=0) {
			auto& t=m_threads[events.brainThread];
			if (t.mapScript==Thread::FoodVendor && t.locals[2].i==h) {
				t.locals[2].i=0;
				t.active=false;
			}
		}
		if (kind==Parent::Object && h>0 && events.pairOwner==h) {
			events.pairOwner=0;
			if (events.pairThread>=0) m_threads[events.pairThread].active=false;
		}
		if (events.owner == h && kind == (events.object ? Parent::Object : Parent::Char)) {
			events.owner = 0;
			if (events.brainThread >= 0) m_threads[events.brainThread].active = false;
		}
		if (h>0 && (kind==Parent::Car || kind==Parent::Char))
			effects.detach(kind==Parent::Car ? -h : h);
		searchlights.remove(kind,h);
		damage.remove(kind, h);
		if (m_host) m_host->releaseMounts(kind, h);
		if (kind == Parent::Car) {
			if (auto* check = carCheck(h)) *check = {};
		}
		if (kind == Parent::Car && m_host && m_host->garages()) m_host->garages()->release(h);
		for (auto& g : m_looks)
			if (g.op && ((kind == Parent::Char && g.actor == h) || (g.kind == kind && g.target == h)))
				clearLook(g.actor);
		if (m_camera.rig.references(kind, h)) m_camera = {};
	}
	const ScriptCamera& camera() const { return m_camera; }
	const Fade& fade() const { return m_fade; }
	void returnedFromMenu() { m_menuReturnPending=true; }
	bool tripOffered() const { return m_trip.phase==TripSkip::Offered && m_trip.eligible; }
	bool tripLoading() const { return m_trip.phase==TripSkip::Loading || m_trip.phase==TripSkip::Restoring; }
	bool tripBusy() const { return tripLoading() || m_trip.phase==TripSkip::Darkening; }
	void serviceTripLoad();
	bool hasForegroundThreads() const {
		for (int i = 0; i < MAX_THREADS; ++i)
			if (i != events.brainThread && i != events.pairThread && m_threads[i].active) return true;
		return false;
	}
	const Stats& stats() const { return m_stats; }

	uint32_t missionOffset(uint16_t id) const;
	WanderMarks wanderMarks{};
	Searchlights searchlights{};
	WorldEffects effects{};
	UserMarkers userMarkers{};
	WorldEvents events{};
	bool indexEventBatch(int batch, uint8_t* buf, size_t size);
	bool indexPickups(uint8_t* scratch, size_t size);
	bool usedObjectName(int32_t negModelId, char out[25]);

	// FOODBRAINS branches use the original switch order.
	enum Restaurant : uint8_t { Outside, Pizza, Chicken, Burger };
	struct Counter {
		int actor=0, model=0, marker=0, panel=0;
		float counter[3]{};
		uint32_t retry=0;
	};
	struct AmmuShop : Counter {
		enum Feedback : uint8_t { Browse, Bought, Poor, Full, Unavailable } feedback=Browse;
		const Shop* stock=nullptr;
		uint8_t branch=0, page=0;
		float clerk[3]{};
	};
	const AmmuShop& ammu() const { return m_ammu; }
	void visitAmmu(int branch);
	void leaveAmmu();
	void browseAmmu(bool near,bool interact);
	const ShopItem* ammuItem(int row) const;
	int ammuPrice(int row) const;
	struct Dining : Counter {
		uint8_t attractor=0;
		Restaurant branch=Outside;
		uint32_t nextOrder=0;
		int initialHealth=0;
		float initialFat=0;
		uint8_t meals=0;
		bool requested=false, broke=false, full=false;
	};
	const Dining& dining() const { return m_restaurant; }
	void visitRestaurant(Restaurant branch);
	void leaveRestaurant();
	void orderFood(bool near, bool interact);
	const ShopItem* meal(Restaurant branch,int row) const;
	int mealPrice(Restaurant branch,int row) const;
	bool ryderMeal();
	// CTagManager::Save/Load stores the raw alpha, including unfinished tags.
	struct Tags { uint8_t alpha[100]; };
	const Tags& tags() const { return m_tags; }
	void restoreTags(const Tags& tags) { m_tags=tags; }
	int tagProgress(float x,float y,float z) const;
	int sprayTag(const float* origin,const float* direction,float depth);
	void leaveServices() { leaveAmmu(); leaveRestaurant(); leaveBarber(); }

	// BARB owns the shop setup. The DS controller owns interaction and payment.
	struct BarberVisit {
		int branch=0, actor=0, thread=-1;
		float chair[3]{};
		bool served=false;
	};
	const BarberVisit& barber() const { return m_barber; }
	void enterBarber(int branch);
	void leaveBarber();
	int haircutPrice(bool fade) const;
	bool haircut(bool fade, bool ryder);

	// Streamed scripts (script.img)
	bool isStreamMetadata(int id);
	bool loadStreamedScript(int id);
	bool isStreamedScriptLoaded(int id) const;
	int startStreamedScript(int id);
	void unloadStreamedScript(int id);

	// Thread lifecycle
	int startThread(uint32_t entryIp, uint32_t baseIp = 0, const char* name = "noname", bool isMission = false, int8_t streamSlot = -1);
	int startMission(uint16_t missionId);
	void stopAllThreads(bool keepStyle = true);
	// Prepare a sparse save snapshot without executing MAIN or retaining old threads.
	bool resetForLoad(bool hasGlobals);
	void terminateByName(const char* name);

	// Advances all active threads by dtMs milliseconds (bounded per thread).
	void update(uint32_t dtMs, uint32_t maxOpsPerThread = 256);

	// Direct global variable access
	int32_t globalInt(uint32_t byteOffset) const;
	void setGlobalInt(uint32_t byteOffset, int32_t value);
	float globalFloat(uint32_t byteOffset) const;
	void setGlobalFloat(uint32_t byteOffset, float value);
	const uint8_t* globalSpace() const { return m_globals; }
	uint32_t globalSpaceSize() const { return m_globalBytes; }
	const char* lastMission() const { return m_lastMission; }
	int missionsPassed() const { return m_host ? m_host->getIntStat(147) : 0; }
	int missionRespect() const { return m_host ? m_host->getIntStat(224) : 0; }
	float progressMade() const { return m_host ? m_host->getFloatStat(0) : 0.f; }
	const char* lastOddJob() const { return m_lastOddJob; }
	uint32_t missionFlagOffset() const { return m_missionFlagOff; }

#ifndef ARM9
    uint32_t scriptTime() const { return m_timeMs; }
    void setGameTimerOffset(uint32_t offset) { m_gameTimerOffset=offset; }
    void resumeClockAndMission(uint32_t time,uint32_t flag,const char (&last)[9]) {
        m_timeMs=time;
        m_missionFlagOff=flag;
        m_hasMissionFlag=flag!=0;
        for (unsigned i=0;i<sizeof m_lastMission;i++) m_lastMission[i]=last[i];
    }
    Thread* resumeMainThread(uint32_t ip,const char* name) {
        const int i=startThread(ip,0,name);
        return i<0 ? nullptr : &m_threads[i];
    }
#endif
	const Thread* thread(int idx) const {
		return (idx >= 0 && idx < MAX_THREADS) ? &m_threads[idx] : nullptr;
	}

	// Backends pin only requests accepted by the host. Ownership stays in the VM.
	static constexpr unsigned ModelCapacity = 16;
	unsigned requestedModels(int* ids) const {
		unsigned count=0;
		for (const auto& r:m_models)
			if (r.owners && r.handle>=0) ids[count++]=r.id;
		return count;
	}
private:
	struct Page {
		uint32_t block;
		uint32_t lastUse;
		uint8_t* data;
	};
	struct ImgEntry {
		uint32_t offset;
		uint32_t size;
		char name[24];
	};
	struct StreamSlot {
		int16_t scriptId;
		bool releasePending;
		uint32_t size;
		uint8_t* data;
		bool fromHost;
	};

	bool allocStorage(uint32_t globalBytes, bool needPages);
	bool ensureStorage();
	bool parseHeader();
	bool readBytes(uint32_t off, void* dst, uint32_t len, int8_t streamSlot = -1);
	uint8_t readU8(Thread& t);
	int8_t readS8(Thread& t);
	uint16_t readU16(Thread& t);
	int16_t readS16(Thread& t);
	uint32_t readU32(Thread& t);
	int32_t readS32(Thread& t);
	float readF32(Thread& t);

	uint8_t* globalPtr(uint32_t byteOffset, uint32_t accessBytes);
	int allocateThread(uint32_t entryIp, uint32_t baseIp, const char* name, bool isMission, int8_t streamSlot, unsigned extraWords=0);
	Param* varPtr(Thread& t, uint32_t accessBytes = 4);
	void readArrayInfo(Thread& t, bool advanceIp, uint16_t& base, int32_t& idx);
	void collectParams(Thread& t, int count);
	void storeParams(Thread& t, int count);
	void readTextLabel(Thread& t, char* out, uint16_t outCap);
	void readNewThreadParams(Thread& src, Thread& dst);
	bool skipOneParam(Thread& t, bool zeroIfVar);

	void updateCompareFlag(Thread& t, bool state);
	void updatePc(Thread& t, int32_t target);
	int stepThread(Thread& t,bool& traced);
	uint32_t nextRand();
	int findStreamSlot(int id) const;


	static_assert(MAX_THREADS <= 32);
	struct ModelRequest { uint32_t owners; int id, handle; uint8_t wait; bool ready; };
	ModelRequest m_models[ModelCapacity]{};
	uint8_t m_nextModel = 0;
	void releaseModels(Thread&, const int32_t* id = nullptr);
	void requestModel(Thread&, int id);
	void serviceModels();
	Host* m_host = nullptr;
	FILE* m_file = nullptr;
	FILE* m_imgFile = nullptr;
	#ifndef ARM9
	static constexpr int8_t EventSlot = -2;
	struct EmbeddedProgram {
		const uint8_t* code;
		uint32_t size;
		Param* words;
		unsigned count;
	} m_embedded{};
	bool m_inEvent = false, m_inMissionThread = false;
#endif
	const uint8_t* m_memBuf = nullptr;
	uint32_t m_memSize = 0;
	bool m_ready = false;
	Header m_hdr{};
	Stats m_stats{};

	uint8_t* m_globals = nullptr;
	uint32_t m_globalBytes = 0;
	uint8_t* m_pageMem = nullptr;
	bool m_globalsFromHost = false;
	bool m_pagesFromHost = false;
	Page m_pages[PAGE_COUNT]{};
	uint32_t m_pageClock = 0;
	uint32_t m_missionOffsets[MAX_MISSIONS]{};
	uint32_t m_missionFlagOff = 0;
	bool m_hasMissionFlag = false;
	char m_lastOddJob[12]{}, m_lastMission[9]{};
	bool m_vehicleCheat = false;
	bool m_missionRunning = false;

	ImgEntry m_imgDir[MAX_STREAMED_ENTRIES]{};
	uint16_t m_imgCount = 0;
	StreamSlot m_streamSlots[MAX_STREAM_SLOTS]{};

	static constexpr int MAX_SEQUENCE_DEPTH = 8;
	struct Sequence;
	struct Cursor {
		Sequence* seq;
		uint8_t first, index, last;
	};
	struct Carry {
		int object, bone, orientation, ms;
		float offset[3];
		char name[24], block[24];
	};
	struct Slide {
		Animation clip;
		float x, y, z, heading, speed;
	};
	struct PendingAnim {
		uint8_t swimState;
		int actor;
		Slide slide;
		float start[3];
		uint32_t elapsed;
	} m_pendingAnim[4]{};
	PendingAnim* pendingAnim(int actor);
	void advancePendingAnim(uint32_t ms);
	void swimPose(PendingAnim& p, int state, float speed);
	bool canDuck(int actor);
	struct Social {
		int actor,partner,style;
		uint32_t elapsed;
		uint16_t op;
		bool approaching;
		uint8_t phase;
		float approach, goalX, goalY;
		uint32_t nextCheck;
	} m_social[4]{};
	bool socialPending(int actor,int op) const;
	void cancelSocial(int actor);
	void advanceSocial(uint32_t ms);
	bool touchingActors(int first,int second);
	// CPointRoute snapshots are shared until a script edits its builder.
	struct RoutePoint { float x,y,z; };
	struct PatrolClip { char anim[24], block[24]; };
	struct Route {
		static constexpr unsigned Capacity = 8;
		RoutePoint points[Capacity];
		uint8_t count, refs;
		bool fromHost;
	};
	struct PatrolRoute : Route { PatrolClip clips[Capacity]; };
	struct RouteTask {
		Route* path;
		float speed;
		int car, move, mode;
		int16_t model;
		int8_t style;
		DriveMode driveMode;
	};
	struct Follower {
		RouteTask task;
		int actor;
		uint16_t op;
		uint8_t index;
		bool reverse, animating;
	};
	// A yielding thread must not flush another script's point builder.
	Route* m_routes[MAX_THREADS+1]{};
	Route*& routeBuilder(Thread& t,bool patrol) {
		return m_routes[patrol ? MAX_THREADS : int(&t-m_threads)];
	}
	void flushRoute(Thread& t,bool patrol);
	Follower m_followers[8]{};
	void releaseRoute(Route* path);
	void extendRoute(Thread& t,const RoutePoint& point,const PatrolClip* clip);
	Follower* follower(int actor);
	void stopRoute(Follower& r);
	void routeLeg(Follower& r);
	void advanceRoutes();
	struct MapPoint { float x,y,z,radius; int model; char name[17]; };
	int mapUser(const MapPoint& point, int actor);
	struct Task {
		uint16_t op;
		union { Param args[8]; AimOrder aim; Animation anim; Slide slide; Carry carry; Cursor child; RouteTask route; MapPoint point; };
		bool routed() const { return op==0x05D8 || op==0x0817 || op==0x06BB || op==0x07E7; }
		bool nested() const { return op == 0x0618 || op == 0x07A0; }
	};
	struct Sequence {
		uint16_t handle;
		uint8_t count, height, parents;
		bool closed, repeat, fromHost;
		Task tasks[8];
	};
	// Sanny Builder TaskStatus. Vacant is internal to the task pool.
	enum TaskStage : uint8_t { Queued, Performing, Dormant, Vacant, GroupStage, AttractorStage, Secondary, Finished };
	struct Run {
		Cursor stack[MAX_SEQUENCE_DEPTH];
		int actor;
		uint32_t started;
		uint8_t depth;
		TaskStage stage;
		const Task& current() const {
			const Cursor& c = stack[depth - 1];
			return c.seq->tasks[c.index];
		}
	};
	struct ObjectWalk {
		int actor, object, timeout;
		float radius, x, y, z;
		uint16_t op;
	} m_objectWalks[8]{};
	ObjectWalk* objectWalk(int actor);
	void stopObjectWalk(ObjectWalk& w);
	bool locateParticle(int index);
	bool locateFire(WorldEffects::Slot& s);
	void updateFires(uint32_t ms);
	void updateObjectWalk(ObjectWalk& w, uint32_t ms);
	void advanceObjects(uint32_t ms);
	struct Attractor {
		float x, y, z, heading, radius;
		uint32_t types;
		int area, actor;
		Sequence* seq;
		bool used, arrived;
		uint8_t object;
		int16_t furniture;
		uint8_t first;
		uint16_t action;
		int duration;
		bool map() const { return object || furniture; }
		char name[17];
	} m_spots[16]{};
	Attractor* spot(int h);
	void clearSpot(Attractor& a);
	void leaveAttractor(int actor);
	bool useAttractor(int actor, Attractor& a, bool there);
	bool atSpot(int actor, const Attractor& a);
	void advanceSpots();
	void playActivity(int actor,int op,int duration);
	bool visitFurniture(int actor,int model,const ObjectPose& pose,int duration,const char* name);
	void streetVisits();
	void releaseVisitor();
	int m_visitor=0;
	uint32_t m_visitDeadline=0;
	void runSequence(int actor, Cursor cursor, TaskStage stage=Performing);
	int scriptTaskStatus(int actor,int command);
	struct DirectTask {
		uint16_t command;
		uint32_t started;
		int duration;
	} m_direct[17]{};
	DirectTask* directTask(int actor) {
		if (actor==1) return m_direct;
		if (actor<=0 || !m_host) return nullptr;
		const int index=actor-m_host->firstScriptPed();
		return index>=0 && index<16 ? &m_direct[index+1] : nullptr;
	}
	bool gangZoneAllowed(const char* key) const;
	void advanceGangWar();
	void advanceEvents();
	int startMapScript(const WorldEvents::Brain& binding, const ObjectPose& pose, int& owner);
	Param* mapGlobal(Thread& thread, uint16_t offset);
	static Param* gymGlobal(Thread& thread, uint16_t offset);
	void finishBrain();
	bool usingMapAttractor(int actor);
	void releaseCustomer();
	void advanceCustomer();
	void advanceParking(bool enabled);
	Sequence* m_sequences[24]{};
	struct Look {
		int actor, target, ms;
		float x, y;
		uint16_t op;
		Parent kind;
	};
	Look m_looks[17]{};
	Look* lookFor(int actor);
	void clearLook(int actor);
	void updateLook(Look& g, uint32_t dt);
	Run m_runs[17]{}; // player plus script ped pool
	uint16_t m_nextSequence = 0;
	Sequence* sequence(int handle);
	void clearSequence(Sequence* s);
	// CJ, sixteen mission actors and sixteen objects.
	uint64_t m_photos=0;
	static uint64_t photoBit(bool object,int h) {
		if (object) return h>=1 && h<=ObjectPool::Capacity ? 1ULL<<(DamageHistory::Peds+h) : 0;
		return h==1 ? 1 : h>=100 && h<100+DamageHistory::Peds ? 2ULL<<(h-100) : 0;
	}
	void resetSequences();
	int openSequence(Thread& t);
	Run* running(int actor);
	void cancelRun(int actor);
	void clearActorTasks(int actor,bool immediate=true);
	void submit(Thread& t, int actor, const Task& task);
	void startTask(int actor, const Task& task);
	void perform(Thread& thread, int actor, Sequence* s, int first, int last, TaskStage stage=Performing);
	void startCurrent(Run& r);
	bool waiting(const Run& r);
	void advanceSequences();
	void releaseLocals(Thread& t);
	Thread m_threads[MAX_THREADS]{};
	Param m_params[MAX_PARAMS]{};
	bool resolveCamera(const CameraRig& rig, CameraView& view);
	void bindCamera(const CameraRig& rig, int style);
	ScriptCamera m_camera{};
	Fade m_fade{};
	TripSkip m_trip{};
	bool m_menuReturnPending=false, m_menuReturned=false;
	void advanceTrip(uint32_t ms);
	void clearTrip();
	ScriptMenu* m_panels[2]{};
	uint16_t m_panelSerial = 0;
	uint8_t m_menuKeys = 0;
	const ShopItem* shopItem(uint32_t id) const;
	bool buyItem(const ShopItem& item, bool sponsored=false);
	Dining m_restaurant{};
	AmmuShop m_ammu{};
	void closeCounter(Counter& r);
	bool atCounter(Counter& r,bool near,const float* clerk);
	void ammuPage(ScriptMenu& panel,int page);
	BarberVisit m_barber{};
	const Shop* barberShop() const;
	const ShopItem* haircutItem(bool fade) const;
	uint32_t m_barberDeadline=0;
	int customPlate(Thread& t,bool design);
	void initClothes();
	int fitUpgrade(int car, int model);
	const Shop* m_shop = nullptr;
	const Shop* m_prices = nullptr;
	struct PriceOverride { uint32_t id; int price; };
	PriceOverride m_pricesChanged[16]{};
	uint8_t m_bought[72]{};
	int priceOf(const ShopItem& item) const;
	char m_shopName[9]{};
	ScriptMenu* findPanel(int handle);
	ScriptMenu* createPanel();
	void deletePanel(ScriptMenu* menu);
	void clearShopping();
	void updatePanels();
	TextCommands m_text{};
	Groups m_groups{};
	Relationships m_relationships{};
	Restarts m_restarts{};
	CarCheck m_checks[MAX_SCRIPT_CARS]{};
	CarCheck* carCheck(int car) {
		return car > 0 && car <= MAX_SCRIPT_CARS ? &m_checks[car - 1] : nullptr;
	}
	Tags m_tags{};
	uint8_t m_requestedMods[25]{};
	int upgradeId(int model);
	bool m_saveMenuRequested = false;
	WorldRules m_rules{};
	uint8_t m_learnedStyles = 0;
	ClockSnapshot m_savedClock{};
	bool m_clockStored = false;
	Thread* m_minigame = nullptr;
	bool m_allowOtherHelp = false;
	bool inMinigame() const { return m_minigame && m_minigame->active && !m_minigame->faulted; }
	Conversation m_chat{};
	static constexpr int VoiceCount = 7; // dialogue, four mission slots, two events
	MissionVoice m_voices[VoiceCount]{};
	#ifdef ARM9
	uint8_t m_mutes[17]{};
#else
	uint8_t m_mutes[17+25]{}; // Separate desktop pedestrian and patrol handles 2..26.
#endif
	bool m_silence = false;
	void clearVoice(int slot);
	int speechSlot(int actor) const;
	void stopSpeech(int actor);
	int say(int actor,int sound,int op,bool overrideSilence=false,bool ignoreMute=false,bool frontEnd=false);
	void loadVoice(int slot, VoiceClip clip, bool play);
	void serviceVoice(int slot, uint32_t ms);
	void clearConversation();
	void resetDialogue();
	bool canConverse(int actor) const;
	void startLine(Conversation::Stage stage);
	void advanceDialogue(uint32_t ms);
	Clothes m_clothes{}, m_savedClothes{};
	struct StyleBonus { int8_t respect, appeal; };
	StyleBonus m_style[18]{};
	bool m_dressed = false, m_storedClothes = false;
	int m_language = 0;
	MissionHud m_hud{};
	char m_briefs[3][160]{};
	uint8_t m_nextBrief=0, m_briefCount=0;
	void showMessage(bool big,const HudMessage& msg);
	void advanceMessage(bool big,uint32_t ms);
	void clearMessage(bool big,const char* key,const int* style);
	HudVisibility m_visibility{};
	struct Decision {
		int handle;
		Reaction reaction;
		bool group;
		uint8_t profile;
		// Clearing stock events must not consume a weighted response slot.
		uint32_t cleared[3]{};
		bool suppresses(unsigned event) const {
			return event<96 && (cleared[event/32] & (1u<<(event%32)));
		}
	};
	int decisionProfile(int handle) const;
	Decision m_decisions[16]{};
	struct Response {
		uint16_t handle, task;
		uint8_t event, modes, weights[4];
	};
	Response m_responses[32]{};
	bool copyResponses(int src, int dst);
	uint16_t m_nextDecision = 0;
	bool decisionReaction(int handle, Reaction& out, bool group = false) const;
	uint32_t m_timeMs = 0;
#ifdef ARM9
    static constexpr uint32_t m_gameTimerOffset=0;
#else
    // Only GET_GAME_TIMER observes network time. WAIT and task deadlines stay local.
    uint32_t m_gameTimerOffset=0;
#endif
	float m_objectStep = 1;
	// One shared shoe. Store multiplicities instead of one byte per card.
	uint8_t m_cards[52]{}, m_decks=1;
	uint16_t m_cardsLeft=0;
	uint32_t m_rng = 0x12345678u;
};

} // namespace scm
