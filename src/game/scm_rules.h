#pragma once

#include <stdint.h>
#include "game/scm_traffic.h"
#include "game/vehicle_interaction.h"
#include "game/scm_inventory.h"

namespace scm {

inline uint8_t tyreMask(int tyre) {
	// Bike front/rear each span two suspension contacts.
	static constexpr uint8_t masks[] = {1, 2, 4, 8, 5, 10, 15};
	return (unsigned)tyre < 7 ? masks[tyre] : 0;
}


// CVehicle::CanPedOpenLocks. Script warps bypass ordinary boarding checks.
struct CarAccess {
	enum Lock : uint8_t { Normal, Unlocked, Locked, PlayerOnlyLock, PlayerInside, CopCar, ForceShut, DamageableLock };
	uint8_t lock;
	bool canEnter(bool player) const {
		return lock <= Unlocked || lock == ForceShut || (lock == PlayerOnlyLock && !player);
	}
	bool canDamageDoors() const { return lock <= Unlocked || lock == DamageableLock; }
	bool canPlayerExit() const { return lock != PlayerInside; }
};

struct VehicleTargeting {
	bool disabled, heatDisabled, explicitLock;
	uint8_t selection;
	bool eligible(bool heat) const {
		return !disabled && (heat ? !heatDisabled : explicitLock);
	}
	void set(int op,bool on) {
		if (op==0x084E) { disabled=!on; explicitLock=on; }
		if (op==0x08F2) heatDisabled=!on;
	}
};

struct CarLights {
	enum Mode : uint8_t { Auto, Off, On };
	uint8_t forced, manual;
	bool enabled(bool night, bool engineOn, bool blackout) const {
		if (blackout) return false;
		const auto mode = forced != Auto ? forced : manual;
		return mode == On || (mode == Auto && night && engineOn);
	}
};

// SCM WeaponType also represents environmental damage events.
enum DamageCause : int { UnknownDamage = -1, Rammed = 49, RunOver = 50, Blast = 51, Drowning = 53, Fall = 54, AnyMelee = 56, AnyWeapon = 57 };

// Script peds sample water at 4 Hz. Match CJ's default ten seconds of air.
struct Submersion {
	uint8_t quarters;
	int sample(bool submerged) {
		if (!submerged) { quarters = 0; return 0; }
		if (quarters < 40) { ++quarters; return 0; }
		return 3;
	}
};

// First five bits follow the SET_CHAR_PROOFS / SET_CAR_PROOFS argument order.
struct EntityRules {
	enum : uint16_t {
		Bullet = 1, Fire = 2, Explosion = 4, Collision = 8, Melee = 16,
		Proofs = 31, OnlyPlayer = 32, Invulnerable = 64, ProtectTyres = 128,
		NoCritical = 256, NoTarget = 512, NoDrag = 1024, HideDamage = 2048, IgnoreOrders = 4096, NeverLeave = 8192,
		StayWhenJacked = 16384, StayOverturned = 32768,
		// Ped and vehicle slots never share rules, so reuse type-specific bits.
		NoDrown = ProtectTyres, Watertight = NoCritical, Strong = NoTarget,
		ProvidesCover = IgnoreOrders, PetrolWeakpoint = NeverLeave,
		NoRolloverDamage = 16384 // vehicle-only bit
	};
	uint16_t flags;

	// CPhysical::CanPhysicalBeDamaged. SCM damage causes are shared by
	// actors and CJ. A trace may carry fire or spray, not just bullets.
	static uint16_t proofFor(int cause) {
		if (unsigned(cause) <= 15) return Melee;
		if (cause >= 22 && cause <= 34) return Bullet;
		switch (cause) {
		case 16: case 19: case 20: case 21: case 35: case 36:
		case 39: case 40: case Blast: return Explosion;
		case 18: case 37: return Fire;
		case 38: case 52: return Bullet;
		case Rammed: case RunOver: case Fall: return Collision;
		case Drowning: return NoDrown;
		default: return 0; // Unknown or untyped, still subject to OnlyPlayer.
		}
	}
	bool canDrown() const { return allows(NoDrown); }
	float collisionScale() const { return flags & Strong ? 0.5f : 1.f; }
	void set(uint16_t mask, uint16_t bits) { flags = (flags & ~mask) | (bits & mask); }
	bool allows(uint16_t kind, bool byPlayer = false) const {
		return !(flags & (kind | Invulnerable)) && (byPlayer || !(flags & OnlyPlayer));
	}
};

// SCM loading holds are independent of explicit freezes. A zeroed pool
// slot uses the ordinary placement policy until a script requests a change.
struct CollisionLoad {
	enum Mode : uint8_t { Normal, Skip, Request } mode;
	uint8_t frames;
	uint16_t ticket;
	void begin(bool enabled, bool pending) {
		ticket = 0;
		mode = enabled ? Request : Skip;
		frames = enabled && pending ? 240 : 0;
	}
	void tick(bool pending) {
		if (frames) frames = pending ? frames - 1 : 0;
		if (!frames) ticket = 0;
	}
};

// CPad action gates. Keep physical buttons available to other DS bindings.
// Zero-initialized script state preserves ambient AI defaults. Store
// overrides plus one so a script can also explicitly select zero.
struct Combat {
	uint8_t ignoredObject;
	bool aggressive, ignoreRange, headMissing;
	// Zero is the default multiplier, 1..1025 encode 0..4 in Q8.
	uint16_t swimRate;
	int swimScale() const { return swimRate ? swimRate-1 : 256; }
	uint8_t accuracy, rate, skill, style, moves;
	bool hideWeapon, protectedInCar, noDuck;
	bool bleeding, dropWeapon, upperOnly, signalAfterKill, jetpack;
	bool persistDrops, fastReload, noCollision;
	bool vest, priority, dieInCar, drugged, wanted, informCustom, detained;
	uint8_t informCount;
	float informRadius;
	float sway(uint32_t tick) const {
		if (!drugged) return 0;
		const int phase=tick&127;
		return (phase<64 ? phase-32 : 96-phase)*.009f;
	}
	// A stored zero means the actor has no scripted override.
	float hitChance(float base) const {
		if (!accuracy) return base;
		const float adjusted = base * (accuracy-1) * .02f;
		return adjusted > 1.f ? 1.f : adjusted;
	}
	static uint8_t percent(int n) { return n<0 ? 1 : n>100 ? 101 : n+1; }
	int delay(int fallback) const {
		if (!rate && !skill) return fallback;
		const int ticks=rate ? 120-(rate-1) : fallback;
		return skill==1 ? ticks+6 : skill>=3 ? ticks-5 : ticks;
	}
	// 07FE restricts every standing combo link. A zero mask uses the style defaults.
	int nextMove(int current) const {
		const int mask = (moves & 7) ? moves & 7 : 7;
		for (int i=current+1; i<3; ++i) if (mask & (1<<i)) return i;
		return -1;
	}
	int firstMove() const { return nextMove(-1); }
};

struct PlayerControls {
	bool enterExit = true, duck = true, jump = true, fire = true, cycle = true;
	bool rcDetonate = false, rcContact = false;
	bool driveBy = false;
	bool brakeCar = false;
	bool sprint = true, neverTired = false;
};

// CCarGenerator. DS skips the optional plate operand.
struct CarGenerator {
	float x, y, z, heading;
	int16_t modelId, prim, sec;
	uint16_t minDelay, maxDelay;
	uint8_t alarmChance, lockChance;
	bool forceSpawn, owned, parkingLot;
#ifndef ARM9
	char plate[9]{};
#endif
};

#ifndef ARM9
struct Plate {
	char text[9]{};
	int design=-1;
};
struct PlateRequests {
	struct Entry { int model{}; Plate plate{}; } entries[16]{};
	Plate* reserve(int id) {
		if (id<400 || id>611) return nullptr;
		for (auto& e:entries) if (e.model==id) return &e.plate;
		for (auto& e:entries) if (!e.model) { e.model=id; return &e.plate; }
		return nullptr;
	}
	Plate take(int id) {
		for (auto& e:entries) if (e.model && e.model==id) {
			auto plate=e.plate;
			e={};
			return plate;
		}
		return {};
	}
};
#endif

struct CarExtras {
	int model;
	int first, second;
	uint8_t take(int id) {
		if (!model || id != model) return 0;
		const auto bit = [](int n) { return (unsigned)n < 6 ? 1u << n : 0u; };
		const uint8_t mask = 0x80 | bit(first) | bit(second);
		*this = {};
		return mask;
	}
};

struct PathRequest {
	float x1,y1,x2,y2;
	bool active;
	bool contains(float x,float y) const {
		return active && x>=x1 && x<=x2 && y>=y1 && y<=y2;
	}
};

// Displacement of the last simulated step, sampled after collision. Keep
// the division by elapsed time out of the frame loop until a script asks.
struct ActorStep {
	float dx,dy,dz,slideX,slideY;
	float squared() const { return dx*dx+dy*dy+dz*dz; }
	void velocity(float seconds,float* out) const {
		if (!(seconds>0)) return;
		out[0]=dx/seconds; out[1]=dy/seconds; out[2]=dz/seconds;
	}
	void set(const float* v,float dt) {
		dx=v[0]*dt; dy=v[1]*dt; dz=v[2]*dt;
		slideX=v[2]==0 ? v[0] : 0;
		slideY=v[2]==0 ? v[1] : 0;
	}
	void slide(float& x,float& y,int ticks,float dt) {
		if (!slideX && !slideY) return;
		for (int i=0;i<ticks;++i) {
			x+=slideX*dt; y+=slideY*dt;
			slideX*=.85f; slideY*=.85f;
		}
		if (slideX*slideX+slideY*slideY<.0001f) slideX=slideY=0;
	}
};

// ScriptPed owns this state even when its world model streams out.
struct ActorState {
	Inventory inventory;
	int maxHealth; // zero keeps uncapped mission health until 08AF
	float cappedHealth(float hp) const {
		return maxHealth > 0 && hp > maxHealth ? float(maxHealth) : hp;
	}
	static float healthRatio(float hp, const ActorState* state) {
		const int limit = state && state->maxHealth > 0 ? state->maxHealth : 100;
		return hp <= 0 ? 0.f : hp >= limit ? 1.f : hp / limit;
	}
	bool dropped, stay, duckRequested, acquaintanceAttack;
	float tiltX,tiltY;
	Combat combat;
	float armour, range, followRange;
	bool useFollowRange, ignoreNodeHeight;
	bool customRange, invisible, retained, retiring, timedStand;
	uint16_t fadeMs;
	int opacity() const { return retiring ? 1 + (500-fadeMs)*30/500 : 31; }

	void addArmour(int amount) {
		const float value = armour + amount;
		armour = value < 0 ? 0 : value > 100 ? 100 : value;
	}
	float absorb(float damage) {
		if (damage <= 0) return damage;
		const float used = damage < armour ? damage : armour;
		armour -= used;
		return damage-used;
	}
};

// Vehicle upgrades are stored as model ID minus 999. Zero is an empty slot.
struct CarMods {
	uint8_t fitted[17], saved[17];
	uint16_t boostTicks, savedBoost;
	bool hasSave;
	uint8_t lift[4], savedLift[4]; // FL, RL, FR, RR in 1/1024 metres
	uint8_t colour3, colour4;
	uint8_t savedThird, savedFourth, savedPrimary, savedSecondary, savedPaint;
	int16_t dragDelta; // Q8 offset from a multiplier of one
	bool taxiLight, forceSkids, engineBroken;
	bool hydraulics() const { return fitted[9]!=0; }
	void lower() { for (auto& wheel:lift) wheel=0; }
	void setHydraulics(bool on) {
		fitted[9]=on ? 1087-999 : 0;
		if (!on) lower();
	}
	static bool taxi(int model) { return model==420 || model==438; }
	bool boost(bool freeCharge) {
		if (freeCharge) return true;
		if (!boostTicks) return false;
		--boostTicks;
		return true;
	}
	void snapshot(bool restore) {
		if (restore && !hasSave) return;
		for (int i=0; i<17; ++i) {
			if (restore) fitted[i]=saved[i];
			else saved[i]=fitted[i];
		}
		for (int i=0;i<4;++i) {
			if (restore) lift[i]=savedLift[i];
			else savedLift[i]=lift[i];
		}
		if (restore) {
			boostTicks=savedBoost;
			colour3=savedThird;
			colour4=savedFourth;
		} else {
			savedBoost=boostTicks;
			savedThird=colour3;
			savedFourth=colour4;
		}
		hasSave=!restore;
	}
};

struct Roadblocks {
	struct Line { float x,y,z,dx,dy; int type; };
	Line lines[8];
	uint8_t count;
	uint16_t generation;
	void clear() { count=0; ++generation; }
	void add(float x,float y,float z,float xx,float yy,float zz,int type) {
		const float dx=xx-x, dy=yy-y;
		if (count>=8 || !isfinite(dx) || !isfinite(dy) || !isfinite(z+zz) ||
		    dx*dx+dy*dy<.01f || fabsf(x)>10000 || fabsf(y)>10000 ||
		    fabsf(xx)>10000 || fabsf(yy)>10000 || fabsf(z+zz)>20000) return;
		lines[count++]={(x+xx)*.5f,(y+yy)*.5f,(z+zz)*.5f,dx,dy,type};
	}
};

// CCredits. Ranges address the local GXT directly, including late insertions.
struct Credits {
	struct Range { uint16_t first,last; };
	static constexpr Range ranges[] = {
		{0,9},{19,20},{10,18},{28,36},{47,63},{21,27},{64,75},{37,44},{991,991},{45,46},
		{76,81},{100,100},{82,99},{101,118},{997,997},{119,120},{996,996},{121,121},
		{995,995},{122,122},{994,994},{123,134},{992,992},{135,141},{993,993},{142,159},
		{199,267},{999,999},{998,998},{268,512},{515,527},{529,545},{600,630},{700,716}
	};
	static constexpr int spacing=17, height=192;
	static constexpr uint32_t pixelMs=45;
	static constexpr int rows() {
		int count=0;
		for (auto r:ranges) count+=r.last-r.first+1;
		return count;
	}
	static int key(int row) {
		if (row<0) return -1;
		for (auto r:ranges) {
			if (row<=r.last-r.first) return r.first+row;
			row-=r.last-r.first+1;
		}
		return -1;
	}
	uint32_t elapsed=0;
	bool running=false;
	void tick(uint32_t ms) {
		if (!running) return;
		constexpr uint32_t duration=(height+rows()*spacing)*pixelMs;
		if (ms>=duration-elapsed) running=false;
		else elapsed+=ms;
	}
};

// Mission-scoped CTimer and CCamera settings. Carry fractional 60 Hz
// ticks independently because the subsystems can pause separately.
struct Presentation {
	Credits credits{};
	bool interiorLight=false;
	struct ExtraColour {
		int8_t index=-1;
		bool enabled=false;
		uint16_t weight=0; // milliseconds of the one-second transition
		void set(int n,bool fade) {
			if (n<0 || n>=16) return;
			if (index!=n) weight=0;
			index=n;
			enabled=true;
			if (!fade) weight=1000;
		}
		void clear(bool fade) {
			enabled=false;
			if (!fade) weight=0;
		}
		void tick(uint32_t ms) {
			if (enabled) weight=ms>=1000u-weight ? 1000 : weight+ms;
			else weight=ms>=weight ? 0 : weight-ms;
		}
	} extraColour{};
	enum Clock { Player, Actors, Vehicles, Scripts };
	uint16_t scale=256;
	uint8_t fraction[4]{};
	uint32_t scaled(Clock clock, uint32_t ticks) {
		const uint32_t fixed=ticks*scale+fraction[clock];
		fraction[clock]=uint8_t(fixed);
		return fixed>>8;
	}
	enum Vision : uint8_t { Normal, Night, Infrared } vision=Normal;
	bool haze=false, fadeMusic=false, fixedCollision=false;
	int8_t zoom=-1;
	uint8_t drunk=0, delay=0, cursor=0;
	int16_t history[32]{};
	int steer(int value) {
		if (!delay) return value;
		const int result=history[cursor];
		history[cursor]=value;
		if (++cursor>=delay) cursor=0;
		return result;
	}
	struct Tweak {
		int model;
		float distance, altitude, angle;
	} tweak{};
	float bumpX=0, bumpY=0, amplitude=0;
	uint32_t phase=0, bumpMs=0, shakeMs=0, duration=0;
	uint8_t pattern=0;
	// ShakeCam / CamShakeNoPos. One unit of force decays per second.
	void shakeCam(int ms) {
		const float old=duration ? amplitude*shakeMs/duration : 0;
		if (ms<=0 || ms*.001f<=(old>2.f ? 2.f : old)) return;
		duration=shakeMs=uint32_t(ms);
		amplitude=ms*.001f;
		pattern=1;
	}
	void tick(uint32_t ms) {
		credits.tick(ms);
		extraColour.tick(ms);
		phase=(phase+ms)%60000;
		bumpMs=ms<bumpMs ? bumpMs-ms : 0;
		shakeMs=ms<shakeMs ? shakeMs-ms : 0;
	}
	int musicVolume(int volume, int alpha) const {
		return fadeMusic ? (volume*(31-alpha)+15)/31 : volume;
	}
};

// CGangWars subset. Store zone labels, never pointers into the streamed world.
struct GangWar {
	enum Phase : uint8_t { Idle, Provoked, Fighting };
	struct Encounter {
		char label[9]{};
		uint8_t gang=0, casualties=0, wave=1, defeated=0;
		bool defending=false;
		Phase phase=Idle;
		float x=0,y=0;
		uint32_t started=0,nextCheck=0,lastContact=0;
	} local{};
	uint32_t defenseCheck=0;
	// Indexed by info.zon, independent of the regional DPED subset.
	static constexpr unsigned ZoneLimit=512;
	uint8_t allowed[ZoneLimit/8]{};
	uint16_t count=0;
	char trainingZone[9]{};
	bool training=false, random=true, only=false;
	void allow(unsigned index) {
		if (index>=ZoneLimit) return;
		const uint8_t bit=1u<<(index%8);
		if (!(allowed[index/8]&bit)) {
			allowed[index/8]|=bit;
			++count;
		}
	}
	bool contains(unsigned index) const {
		return index<ZoneLimit && (allowed[index/8] & (1u<<(index%8)));
	}
	bool active() const { return local.phase!=Idle; }
	bool visible() const { return active() && !training; }
	bool gangsOnly() const { return random && only; }
};

struct WorldRules {
	// Only player index zero has a physical actor in the DS runtime.
	struct Coop {
		Inventory partner{};
		bool script=false, camera=false, targeting=false, separateCars=false;
		float distance=-1;
	} coop{};
	bool playerRemoved=false;
	int playerModel=0;
	GangWar war{};
	float playerTiltX=0,playerTiltY=0;
	Presentation presentation{};
	float nearClip = .1f;
	int carCamera = -1;
	uint8_t darkness = 0;
	bool photoView = false;
	Combat playerCombat{};
	int playerMood=0, moodMs=0;
	PlayerControls controls{};
	bool skipPlayerCollisionLoad = false;
	uint8_t maxWanted = 6;
	bool policeIgnore = false, everyoneIgnore = false, randomCops = true;
	bool ignoresPlayer(bool cop) const { return everyoneIgnore || (cop && policeIgnore); }
	bool pursuit(int stars) const { return stars > 0 && !ignoresPlayer(true); }
	// CWanted::UpdateWantedLevel, scaled for the DS traffic and pedestrian pools.
	bool pursuitHeli(int stars) const {
		return stars>=3 && policeHelis && traffic.emergency && pursuit(stars) && !traffic.blocked(497);
	}
	int pursuitCars(int stars) const {
		if (!traffic.emergency || !pursuit(stars)) return 0;
		return stars >= 4 ? 3 : stars >= 2 ? 2 : 1;
	}
	int pursuitCops(int stars) const {
		if (!pursuit(stars) || war.gangsOnly()) return 0;
		return stars > 4 ? 4 : stars;
	}
	float carDensity = 1, pedDensity = 1, wanted = 1;
	// CCarCtrl::GenerateOneRandomCar. Keep a fractional spawn rate even
	// when two different densities round to the same DS population cap.
	static constexpr uint16_t RateUnit = 1000;
	uint16_t carRate = RateUnit;
	// CPopulation: scale the DS-sized population, including small interiors.
	int pedLimit(float base, int capacity) const {
		const float target = (base > capacity ? float(capacity) : base) * pedDensity;
		return target >= capacity ? capacity : target > 0 ? int(target + .5f) : 0;
	}
	void setCarDensity(float scale) {
		carDensity = scale;
		carRate = uint16_t(scale * RateUnit + .5f);
	}
	int trafficLimit() const { return (5 * carRate + RateUnit / 2) / RateUnit; }
	bool trafficDue(uint16_t& phase) const {
		if (!carRate) { phase = 0; return false; }
		phase += carRate;
		if (phase < 24 * RateUnit) return false;
		phase -= 24 * RateUnit;
		return true;
	}
	bool interiorPeds = false;
	bool streaming = true, ambientPlanes = true;
	bool scriptWidescreen = false, pauseInWidescreen = false, vitalStats = true;
	bool canPause() const { return !scriptWidescreen || pauseInWidescreen; }
	bool copsOnBikes = true, stayOnBike = false;
	Roadblocks roadblocks{};
#ifndef ARM9
	PlateRequests plates{};
#endif
	CarExtras extras{};
	PathRequest pathRequest{};
	float railResistance = 1.f;
	bool randomTrains = true;
	int lastBuilding=-1; // Packed world model index. Zero is valid.
	bool militaryDisabled=false, desertSite=false, carrierSite=false;
	uint16_t siteWait=0;
	int militaryArea(float x,float y,float z) const {
		// REST in data/info.zon and the carrier portion of Easter Basin.
		if (militaryDisabled) return 0;
		if (x>=-91.586f && x<=421.234f && y>=1655.05f && y<=2123.01f && z>=-50.f && z<=250.f) return 1;
		if (x>=-1620 && x<=-1320 && y>=250 && y<=500 && z>=-10 && z<=200) return 2;
		return 0;
	}
	bool militaryZone(float x,float y,float z) const { return militaryArea(x,y,z)!=0; }
	bool siteActive(float x,float y,float z) const {
		const int area=militaryArea(x,y,z);
		return (area==1 && desertSite) || (area==2 && carrierSite);
	}
	struct PoolTable {
		float lo[3],hi[3];
		int area;
		bool active;
		bool roll(int model,int currentArea,const float* pos,float* dest,float* velocity,float dt) const {
			if (!active || area!=currentArea || !((model>=2995 && model<=3003) || (model>=3100 && model<=3106)) ||
			    pos[2]<lo[2]-.1f || pos[2]>hi[2]+.1f) return false;
			for (int i=0;i<2;++i) if (pos[i]<lo[i] || pos[i]>hi[i]) return false;
			for (int i=0;i<2;++i) {
				if (dest[i]<lo[i] || dest[i]>hi[i]) {
					dest[i]=dest[i]<lo[i] ? lo[i] : hi[i];
					velocity[i]*=-.8f;
				}
				velocity[i]*=dt<1 ? 1-dt : 0;
			}
			velocity[2]=0;
			dest[2]=pos[2];
			return true;
		}
	} table{};
	bool policeHelis = true, burglary = false, gangWars = false, missionGangWars = false;
	bool stadium = false;
	bool processWorld = true;
	bool riots = false, pimpCheat=false;
	float riotHearing=0.f; // 098A, zero restores mission ped perception
	struct GangGear { uint8_t types[3]; bool custom; } gangGear[10]{};
	int passengerPayment(int money) const {
		return pimpCheat ? (money<=99999989 ? 10 : 0) : money>=10 ? -10 : 0;
	}
	bool taxiNitro = false, vehicleBlackout = false, muteHelis = false, hidePlayer = false;
	bool carsCanBeDamaged = true, ambientCrime = true, playerFrozen = false;
	EntityRules player{};
	TrafficRules traffic{};
	void reset() {
		const uint16_t generation = roadblocks.generation + 1;
		const uint32_t next = traffic.paths.revision + 1;
		*this = {};
		traffic.paths.revision = next;
		roadblocks.generation = generation;
	}

	bool carBurning(const EntityRules& car, float health, bool byPlayer=false) const {
		return health < vehicle_action::FireThreshold && allowsCar(car, EntityRules::Fire, byPlayer);
	}
	bool allowsCar(const EntityRules& car, uint16_t kind, bool byPlayer = false) const {
		return carsCanBeDamaged && car.allows(kind, byPlayer);
	}
};

}

namespace scm_host {
const scm::WorldRules& rules();
bool driverProtected(int vehicle);
void vehicleRemoved(int vehicle);
}
