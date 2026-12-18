#include "game/missions.h"
#include "game/vigilante.h"
#include "game/taxi.h"

#include <initializer_list>
#include <math.h>
#include <string.h>

#include "audio/aestream.h"
#include "game/animstore.h"
#include "game/collision.h"
#include "game/cutscene.h"
#include "game/entryexits.h"
#include "game/hud/chud.h"
#include "game/hud/radar.h"
#include "game/pedmodel.h"
#include "game/player.h"
#include "game/scm_host.h"
#include "game/sfx.h"
#include "game/vehicle.h"
#include "game/vehicledata.h"
#include "game/world.h"
#include "hud/hud.h"
#include "platform/save.h"
#include "platform/scripts.h"
#include "platform/timing.h"
#include "render/sprite2d.h"

namespace missions {

static constexpr int BLIP = 15, BMX_MODEL = 481;
static constexpr float HOUSE_X = 2495.33f, HOUSE_Y = -1689.183f;

static uint8_t s_passed, s_objective;
static bool s_ready, s_warping, s_active, s_failed, s_newGame;
static int s_pendingLoadSlot = -1;
static bool s_pendingYolo, s_yolo;

void setPendingYolo(bool enabled) {
	s_pendingLoadSlot = -1;
	s_pendingYolo = enabled;
}
bool yoloMode() { return s_yolo; }
static int s_bike = -1;
static uint32_t s_retryAt, s_warpAt;
static bool s_beginArrival;
static bool s_houseVisit;
static constexpr float HOUSE_DOOR_Y = -1690.75f;

static bool insideJohnsonHouse() {
	if (!world::area() || entryexits::playerEntry()<0) return false;
	char name[8]{};
	float pos[4];
	entryexits::describe(entryexits::playerEntry(),name,pos);
	return !strncmp(name,"carls",8);
}

static bool funeralAtDoor() {
	if (world::area() || cutscene::enabled()) return false;
	const float dx=player::g.x-HOUSE_X, dy=player::g.y-HOUSE_DOOR_Y;
	return dx*dx+dy*dy<9.f && fabsf(player::g.z-13.78f)<3.f &&
	       !entryexits::usableOnFoot(entryexits::nearest(HOUSE_X,HOUSE_DOOR_Y,.6f));
}

// MAIN's INTRO2 trigger and INITIAL globals. Resume at a mission boundary:
// running MAIN here would replay the new-game clock and spawn setup.
struct Point { float x, y, z; };
static constexpr Point RYDER = {2459.55f, -1687.75f, 12.56f};
static constexpr Point SWEET = {2515.07f, -1673.98f, 12.71f};
static constexpr Point BARBER = {2077.84f, -1792.59f, 12.38f};
static constexpr Point SHOP = {2070.86f, -1793.84f, 12.661f};
static constexpr Point PIZZA = {2105.32f, -1806.49f, 12.694f};
static constexpr Point CHAIR = {414.3f, -19.9f, 1000.806f}; // Ryder fallback if BARB cannot load
static constexpr Point COUNTER = {372.f, -120.1f, 1000.45f};
static bool s_inShop, s_served;
static constexpr Point HOME = {2473.88f, -1692.81f, 12.52f};
enum RyderStage : uint8_t { START, INTRO, GET_CAR, DRIVE_OUT, HAIRCUT, FOOD, RETURN_CAR, DRIVE_HOME, DROP_OFF };
static int s_thread = -1, s_car, s_ryder;
static uint32_t s_started, s_nextLine;
static uint8_t s_dialogue;
static int s_ring;
static int16_t s_outside;
static uint8_t s_on[64], s_off[64];

// MAIN's three GYM interior checks. Use one marked circuit per room so
// only one exercise prop and one animation directory are needed at a time.
static constexpr Point gyms[] = {{767.15f,4.83f,999.72f}, {768.48f,-37.17f,999.69f},
                                 {766.60f,-65.29f,999.66f}};
struct Drill {
	const char *label, *block, *clip;
	int model;
};
// Order matches scm::Vm::GymSet. Models index MAIN's used-object table.
static constexpr Drill drills[] = {
	{"Weights", "freeweights", "gym_free_A", -29},
	{"Treadmill", "gymnasium", "gym_tread_jog", -28},
	{"Bench", "benchpress", "gym_bp_up_A", -27},
	{"Bike", "gymnasium", "gym_bike_pedal", -26},
	{"Shadowboxing", "gymnasium", "gym_shadowbox", 0}
};
static_assert(sizeof drills/sizeof *drills == unsigned(scm::Vm::GymSet::Lesson)+1);
struct GymVisit {
	int branch, stage, reps, prop;
	uint32_t started;
	bool waiting, borrowed, failed, complete;
};
static GymVisit gym;

static void releaseDrill() {
	auto& host=scm_host::host();
	const auto& drill=drills[gym.stage];
	if (gym.prop) {
		auto* o=host.objects.get(gym.prop);
		if (o && o->model==drill.model && o->frozen && !o->collision) host.deleteObject(gym.prop);
		gym.prop=0;
	}
	if (gym.borrowed) host.removeAnimation(drill.block);
	gym.borrowed=gym.waiting=false;
	gym.reps=0;
}

static void leaveGym() {
	if (!gym.branch) return;
	releaseDrill();
	if (s_ring) scm_host::host().removeSphere(s_ring);
	s_ring=0;
	gym={};
}

static void campaignGlobals() {
	auto& vm = scm_host::vm();
	if (!vm.ready() || s_passed < 2) return;
	if (!vm.globalSpace() && !vm.resetForLoad(true)) return;
	vm.setGlobalInt(0x0c, 1);
	vm.setGlobalInt(0x700, s_passed == 2 ? 1 : 2);
	vm.setGlobalFloat(0x238, 2473.53f);
	vm.setGlobalFloat(0x23c, -1690.21f);
	vm.setGlobalFloat(0x240, 13.f);
	vm.setGlobalInt(0x210, 0);
	vm.setGlobalInt(0x224, 0);
	vm.setGlobalInt(0x664, 0);
}

// Hash only immutable bounds. Regional DPED packs may omit entire districts.
static uint32_t zoneHash(const peddata::Zone* zones,int count) {
	uint32_t hash=2166136261u;
	for (int i=0;i<count;++i) {
		const auto& z=zones[i];
		for (int16_t edge:{z.x1,z.y1,z.x2,z.y2}) hash=(hash^uint16_t(edge))*16777619u;
	}
	return hash;
}

static bool saveToSlot(int slot) {
	if (s_yolo) return false;
	save::Progress p{};
	scm_host::host().pickups.save(p.pickups);
	memcpy(p.cars,scm_host::garages().stored,sizeof p.cars);
	memcpy(p.tuning,scm_host::garages().tuning,sizeof p.tuning);
	const auto& events = scm_host::vm().events;
	if (events.indexed) memcpy(p.jumps,events.done,sizeof p.jumps);
	p.missionsPassed = s_passed;
	p.gangWars=scm_host::vm().rules().gangWars;
	int count=0;
	const auto* zones=scm_host::host().gangZones(count);
	p.zoneHash=zoneHash(zones,count);
	for (int i=0;i<count && i<int(sizeof p.territory)*4;++i)
		if (zones[i].grove()) p.territory[i/4]|=zones[i].capturedFrom<<(2*(i%4));
	vigilante::saveProgress(p);
	p.taxiFares = taxi::fares();
	p.money = player::g.money;
	p.highFade = player::g.highFade;
	p.hasState = true;
	p.x = player::g.x; p.y = player::g.y; p.z = player::g.z; p.heading = player::g.heading;
	p.area = (uint8_t)world::area();
	p.clockH = (uint8_t)player::g_clockH; p.clockM = (uint8_t)player::g_clockM;
	p.clockDay = (uint8_t)player::g_clockDay; p.clockMonth = (uint8_t)player::g_clockMonth;
	p.health = (uint16_t)(player::g.health > 0.0f ? player::g.health : 100.0f);
	p.armour = (uint16_t)(player::g.armour > 0.0f ? player::g.armour : 0.0f);
	const auto& stats = player::g;
	p.fitness = stats.fitness;
	p.maxHealth = stats.maxHealth > 0 ? stats.maxHealth : 100;
	p.maxArmour = stats.maxArmour;
	p.fat = stats.fat;
	p.muscle = stats.muscle;
	p.learnedStyles = scm_host::vm().learnedStyles();
	p.style = scm_host::vm().rules().playerCombat.style;
	p.moves = scm_host::vm().rules().playerCombat.moves;
	p.wantedLevel = (uint8_t)player::g.wantedLevel;
	entryexits::exportSaveState(p.outsideEntry, p.entryOn, p.entryOff);
	player::exportWeapons(p.weaponType, p.weaponAmmo, p.equippedSlot);
	const bool restartRyder = s_passed == 2 && s_active;
	if (restartRyder) {
		// No transient script handles, cutscene interior or door locks in a checkpoint.
		p.area = 0;
		p.x = RYDER.x + 4.f; p.y = RYDER.y; p.z = RYDER.z + 1.f;
		p.outsideEntry = s_outside;
		memcpy(p.entryOn, s_on, sizeof s_on);
		memcpy(p.entryOff, s_off, sizeof s_off);
	}
	// Reserve space for ONMISSION and Sweet progress before the capped sparse scan.
	const scm::Vm& vm = scm_host::vm();
	if (vm.globalSpace() && vm.globalSpaceSize() >= 4) {
		const uint32_t maxOff = vm.globalSpaceSize() > 65532u ? 65532u : vm.globalSpaceSize();
		if (!restartRyder && 0x0664u + 4 <= maxOff && vm.globalInt(0x0664) != 0)
			p.globals[p.numGlobals++] = { 0x0664, vm.globalInt(0x0664) };
		if (vm.globalInt(0x710) != 0)
			p.globals[p.numGlobals++] = { 0x710, vm.globalInt(0x710) };
		for (uint32_t off = 8; off + 4 <= maxOff && p.numGlobals < save::MAX_SAVED_GLOBALS; off += 4) {
			if (off == 0x0664u || off == 0x710u || (restartRyder && (off == 0x210 || off == 0x224))) continue;
			const int32_t v = vm.globalInt(off);
			if (v != 0) p.globals[p.numGlobals++] = { (uint16_t)off, v };
		}
	}
	const bool ok = save::write(p, slot);
	if (!ok) hud::log("missions: save slot %d failed", slot);
	return ok;
}

static void clearBike();

static bool applyLoaded(const save::Progress& progress, bool applyPos) {
	scm::Vm& vm = scm_host::vm();
	for (uint16_t i = 0; i < progress.numGlobals; ++i) {
		const uint32_t offset = progress.globals[i].offset;
		if ((offset & 3u) || offset + 4 > vm.globalSpaceSize()) return false;
	}
	leaveGym();
	if (!scm_host::resetForLoad(progress.numGlobals != 0 || progress.missionsPassed >= 2)) return false;
	if (s_yolo) {
		s_yolo = false;
		player::clearWeapons();
	}
	vigilante::reset(&progress);
	taxi::reset(progress.taxiFares);
	scm_host::host().pickups.restore(progress.pickups);
	memcpy(scm_host::garages().stored,progress.cars,sizeof progress.cars);
	memcpy(scm_host::garages().tuning,progress.tuning,sizeof progress.tuning);
	if (vm.events.indexed) {
		memcpy(vm.events.done,progress.jumps,sizeof progress.jumps);
		vm.events.done[8] &= 0x3f; // Only the first 70 stock jumps have stable IDs.
	}
	clearBike();   // dismount before restoring the saved position
	chud::clearBanner();
	for (uint16_t i = 0; i < progress.numGlobals; ++i) {
		const auto& word = progress.globals[i];
		// Older v4 saves included the two words of main.scm's file header.
		if (word.offset >= 8) vm.setGlobalInt(word.offset, word.value);
	}
	vm.restoreStoryRelationships();
	vm.enableGangWars(progress.gangWars);
	int count=0;
	auto* zones=scm_host::host().gangZones(count);
	if (progress.zoneHash==zoneHash(zones,count)) {
		for (int i=0;i<count && i<int(sizeof progress.territory)*4;++i) {
			const int owner=(progress.territory[i/4]>>(2*(i%4)))&3;
			if (owner) zones[i].capture(owner==2 ? 2 : 0);
		}
		scm_host::host().refreshPopulation(false);
	}
	s_houseVisit = s_beginArrival = false;
	s_passed = progress.missionsPassed;
	s_thread = -1;
	s_car = s_ryder = 0;
	campaignGlobals();
	player::g.missionRespect = s_passed >= 3 ? 5 : s_passed;
	player::g.money = progress.money;
	player::g.highFade = progress.highFade;
	player::g.fitness = progress.fitness;
	player::g.maxHealth = progress.maxHealth < progress.health ? progress.health : progress.maxHealth;
	player::g.maxArmour = progress.maxArmour < progress.armour ? progress.armour : progress.maxArmour;
	player::setBodyStats(progress.fat, progress.muscle);
	player::refillSprint();
	vm.restoreStyles(progress.learnedStyles, progress.style, progress.moves);
	s_inShop = s_served = false;
	if (applyPos && progress.hasState) {
		world::setArea(progress.area);
		player::teleport(progress.x, progress.y, progress.z, progress.heading);
		player::setClock(progress.clockH, progress.clockM);
		player::g_clockDay = progress.clockDay;
		player::g_clockMonth = progress.clockMonth;
		player::g.health = (float)progress.health;
		player::g.armour = (float)progress.armour;
		player::setWantedLevel(progress.wantedLevel);
		entryexits::importSaveState(progress.outsideEntry, progress.entryOn, progress.entryOff);
		player::importWeapons(progress.weaponType, progress.weaponAmmo, progress.equippedSlot);
	}
	return true;
}

static bool save() { return saveToSlot(0); }
static void target();
bool saveNow() { return saveToSlot(0); }
bool saveSlot(int slot) { return saveToSlot(slot); }
bool loadSlot(int slot) {
	save::Progress p{};
	if (save::read(p, slot) != save::ReadStatus::OK) return false;
	if (!applyLoaded(p, true)) return false;
	s_objective = 0;
	s_newGame = false;
	s_active = s_warping = s_failed = false;
	target();
	hud::log("missions: loaded slot %d ($%ld)", slot, (long)p.money);
	return true;
}

void setPendingLoadSlot(int slot) { s_pendingYolo = false; s_pendingLoadSlot = slot; }

static void celebratePassed(const char* sub, int cash, int respect) {
	if (cash > 0) player::g.money += cash;
	player::g.missionRespect += respect;
	chud::showBanner(chud::BANNER_MISSION_PASSED, "MISSION PASSED!", sub, cash, respect, 300);
	// Play iconic Mission Passed jingle (aa.dsst track 1) or fallback SFX
	if (!aestream::play(1, 0.0f, false, false)) sfx::select_();
}

static void target() {
	if (s_ring) {
		scm_host::host().removeSphere(s_ring);
		s_ring = 0;
	}
	if (s_yolo || !s_ready || s_failed || s_warping || s_passed > 3) {
		radar::clearBlip(BLIP);
		return;
	}
	if (s_passed >= 2) {
		const Point* point = s_passed == 3 ? &SWEET : &RYDER;
		switch (s_objective) {
		case INTRO: case GET_CAR: case RETURN_CAR: case DROP_OFF:
			radar::clearBlip(BLIP);
			return;
		case DRIVE_OUT: point = &BARBER; break;
		case HAIRCUT: case FOOD:
			if (s_inShop && s_served) {
				radar::clearBlip(BLIP);
				return; // The normal exit marker takes over.
			}
			point = s_objective == HAIRCUT ? (s_inShop ? &CHAIR : &SHOP) : (s_inShop ? &COUNTER : &PIZZA);
			break;
		case DRIVE_HOME: point = &HOME; break;
		}
		radar::setBlip(BLIP, point->x, point->y, "", 255, 220, 40);
		// Exterior shop doors already have an entrance marker.
		if (s_passed == 2 && (s_inShop || (s_objective != HAIRCUT && s_objective != FOOD)))
			s_ring = scm_host::host().addSphere(point->x, point->y, point->z, s_inShop ? 1.5f : (s_active ? 2.5f : 1.7f));
		return;
	}
	if (!s_active) {
		radar::setBlip(BLIP, HOUSE_X, HOUSE_Y, "", 255, 220, 40);
		return;
	}
	static const float route[][2] = {
		{ 971.8f, -1108.0f }, { 1644.773f, -1051.334f },
		{ 1891.0f, -1347.78f }, { 2493.82f, -1669.91f }
	};
	radar::setBlip(BLIP, route[s_objective][0], route[s_objective][1], "", 255, 220, 40);
}

void init() {
	vigilante::reset();
	taxi::reset();
	leaveGym();
	scm_host::vm().leaveRestaurant();
	s_houseVisit = s_beginArrival = false;
	s_passed = s_objective = 0;
	player::g.missionRespect = 0;
	player::g.highFade = s_inShop = s_served = false;
	s_thread = -1;
	s_car = s_ryder = 0;
	s_bike = -1;
	s_warping = s_active = s_failed = false;
	s_newGame = false;
	s_ready = scripts::hasPrologue();
	s_yolo = s_pendingYolo;
	s_pendingYolo = false;
	if (s_yolo) {
		scm_host::vm().enableGangWars(true);
		// Keep the normal Grove Street spawn. Do not read the story autosave.
		player::g.money = 350;
		target();
		return;
	}
	if (!s_ready) {
		hud::log("missions: stock INTRO/INTRO1 SCM missing");
		radar::clearBlip(BLIP);
		return;
	}
	save::Progress progress{};
	const int loadIdx = s_pendingLoadSlot >= 1 && s_pendingLoadSlot <= save::MAX_SLOTS ? s_pendingLoadSlot : 0;
	s_pendingLoadSlot = -1;
	const save::ReadStatus status = save::read(progress, loadIdx);
#if defined(SANOPENDREAS_QUICKTEST) && !defined(SANOPENDREAS_SCMLOADTEST)
	const bool applyPos = false;
#else
	const bool applyPos = true;
#endif
	if (status == save::ReadStatus::OK) {
		if (!applyLoaded(progress, applyPos)) {
			hud::log("missions: slot %d SCM restore failed", loadIdx);
			s_ready = false;
			radar::clearBlip(BLIP);
			return;
		}
	} else {
		if (status == save::ReadStatus::INVALID)
			hud::log("missions: invalid save; starting prologue");
		s_newGame = true;
		scm_host::vm().restoreStyles(0,0,0);
		player::g.money = 350;
#ifndef SANOPENDREAS_QUICKTEST
		player::teleport(2239.367f, -1261.939f, 23.9f, 4.76f);
		player::setClock(6, 30);
#endif
	}
#if defined(SANOPENDREAS_DEBUG) && (defined(SANOPENDREAS_CUTSKIPTEST) || defined(SANOPENDREAS_CUTTEST))
	s_newGame = true;
	player::teleport(2239.367f, -1261.939f, 23.9f, 4.76f);
#endif
	target();
	hud::log("SCM mission 2 INTRO, mission 11 INTRO1: %u passed", s_passed);
}

uint8_t completed() { return s_passed; }
bool newGame() { return s_newGame; }
uint8_t objective() { return s_objective; }
const char* title() {
	if (s_yolo) return "YOLO MODE";
	if (!s_ready) return "SCM NOT AVAILABLE";
	if (scm_host::vm().ammu().branch) return "Ammu-Nation";
	const auto branch=scm_host::vm().dining().branch;
	if (branch==scm::Vm::Pizza) return "Well Stacked Pizza";
	if (branch==scm::Vm::Chicken) return "Cluckin' Bell";
	if (branch==scm::Vm::Burger) return "Burger Shot";
	if (gym.branch) return gym.complete ? "STYLE LEARNED" : drills[gym.stage].label;
	return s_passed == 0 ? "IN THE BEGINNING" : s_passed == 1 ? "BIG SMOKE" : s_passed == 2 ? "RYDER" : "SWEET";
}
static bool nearService(const Point& p) {
	const float dx = player::g.x - p.x, dy = player::g.y - p.y;
	return fabsf(player::g.z - p.z) < 2.f && dx * dx + dy * dy <= 1.5f * 1.5f;
}

static bool atService() {
	const auto& visit=scm_host::vm().barber();
	if (s_objective==FOOD) return nearService(COUNTER);
	if (!visit.actor) return s_objective==HAIRCUT && nearService(CHAIR);
	return nearService({visit.chair[0],visit.chair[1],visit.chair[2]});
}

static scm::Vm::Restaurant restaurant(const char* name) {
	if (!strncmp(name,"fdpiza",8)) return scm::Vm::Pizza;
	if (!strncmp(name,"fdchick",8)) return scm::Vm::Chicken;
	if (!strncmp(name,"fdburg",8)) return scm::Vm::Burger;
	return scm::Vm::Outside;
}

static scm::Vm::Restaurant restaurantBranch() {
	const int area=world::area();
	if ((area!=5 && area!=9 && area!=10) || entryexits::busy() || player::g.inVehicle ||
	    player::g.health<=0 || player::isBusted() || !scm_host::vm().shopAvailable()) return scm::Vm::Outside;
	char name[8]{};
	float pos[4];
	entryexits::describe(entryexits::playerEntry(),name,pos);
	const auto branch=restaurant(name);
	static constexpr int areas[]={0,5,9,10};
	return areas[branch]==area ? branch : scm::Vm::Outside;
}

static int ammuDoor(const char* name) {
	return !strncmp(name,"ammun",5) && name[5]>='1' && name[5]<='5' && !name[6] ? name[5]-'0' : 0;
}

static int ammuBranch() {
	const int area=world::area();
	if ((area!=1 && area!=4 && area!=6 && area!=7) || entryexits::busy() || player::g.inVehicle ||
	    player::g.health<=0 || player::isBusted() || !scm_host::vm().shopAvailable()) return 0;
	char name[8]{};
	float pos[4];
	entryexits::describe(entryexits::playerEntry(),name,pos);
	static constexpr int areas[]={0,1,4,6,7,6};
	const int branch=ammuDoor(name);
	return areas[branch]==area ? branch : 0;
}

static bool atCounter() {
	const auto& r=scm_host::vm().dining();
	return nearService({r.counter[0],r.counter[1],r.counter[2]});
}

static int gymBranch() {
	const int area=world::area();
	if (area<5 || area>7 || entryexits::busy() || player::g.inVehicle ||
	    player::g.health<=0 || player::isBusted() || !scm_host::vm().shopAvailable()) return 0;
	char name[8]{};
	float pos[4];
	entryexits::describe(entryexits::playerEntry(),name,pos);
	return !strncmp(name,"gym",3) && name[3]=='1'+area-5 && !name[4] ? area-4 : 0;
}

static void updateGym(bool interact) {
	auto& host=scm_host::host();
	const Point& spot=gyms[gym.branch-1];
	if (gym.complete) return;
	if (!nearService(spot)) {
		if (gym.reps || gym.borrowed) releaseDrill();
		gym.failed=false;
		return;
	}
	const auto& drill=drills[gym.stage];
	if (gym.waiting) {
		if (timing::vblanks()-gym.started<48) return;
		gym.waiting=false;
		if (gym.reps==3) {
			const auto set=scm::Vm::GymSet(gym.stage);
			gym.failed=!scm_host::vm().gymReward(set,gym.branch);
			if (gym.failed) { gym.reps=2; return; }
			releaseDrill();
			if (set==scm::Vm::GymSet::Lesson) {
				gym.complete=true;
				if (s_ring) host.removeSphere(s_ring);
				s_ring=0;
			} else ++gym.stage;
			sfx::select_();
			return;
		}
	}
	if (!host.animationLoaded(drill.block) && !gym.borrowed) {
		host.requestAnimation(drill.block);
		gym.borrowed=true;
	}
	if (!interact || !player::canStartMission() || !scm_host::controlOn()) return;
	gym.failed=false;
	if (!gym.reps && drill.model) {
		const auto& g=player::g;
		gym.prop=host.createObject(drill.model,g.x,g.y,g.z);
		if (auto* o=host.objects.get(gym.prop)) {
			o->collision=o->breakable=false;
			o->frozen=true;
			o->rotate(0,0,host.getPlayerHeading());
		}
	}
	// A missing clip should not block progress on a memory-constrained DS.
	if (host.animationLoaded(drill.block)) {
		scm::Animation anim{};
		strcpy(anim.block,drill.block);
		strcpy(anim.name,drill.clip);
		anim.task=0x0605;
		anim.ms=800;
		anim.blend=8;
		anim.lockX=anim.lockY=true;
		host.playAnimation(1,anim);
	}
	++gym.reps;
	gym.started=timing::vblanks();
	gym.waiting=true;
	sfx::select_();
}

static int barberBranch() {
	const int area=world::area();
	if ((area!=2 && area!=3 && area!=12) || entryexits::busy() ||
	    player::g.health<=0 || player::isBusted()) return 0;
	char name[8]{};
	float pos[4];
	entryexits::describe(entryexits::playerEntry(),name,pos);
	if (area==2 && !strncmp(name,"barbers",8)) return 1;
	if (area==3 && !strncmp(name,"barber2",8)) return 2;
	if (area==12 && !strncmp(name,"barber3",8)) return 3;
	return 0;
}

// shopping.dat HIGHFAD and PIZHEAL. Ryder covers the cost if CJ is broke.
static int servicePrice() {
	if (s_objective == HAIRCUT) return player::g.highFade ? 0 : scm_host::vm().haircutPrice(true);
	return scm_host::vm().mealPrice(scm::Vm::Pizza,3);
}

const char* instruction() {
	if (s_yolo) return "Tap icon to switch";
	if (!s_ready) return "Check main.scm";
	const auto& shop=scm_host::vm().ammu();
	if (shop.branch) {
		if (!shop.model || (shop.actor && scm_host::host().isCharDead(shop.actor))) return "Counter closed";
		if (!shop.actor) return "Waiting for clerk";
		return nearService({shop.counter[0],shop.counter[1],shop.counter[2]}) ? "Y  Shop" : "Go to the counter";
	}
	const auto& r=scm_host::vm().dining();
	if (r.branch) {
		if (!r.model || (r.actor && scm_host::host().isCharDead(r.actor))) return "Counter closed";
		if (r.full) return "Too much food!";
		if (!r.actor) return "Waiting for server";
		if (!atCounter()) return "Go to the counter";
		return "Y  Order food";
	}
	if (gym.branch) {
		static const char* const styles[]={"Boxing","Kung Fu","Kickboxing"};
		if (gym.complete) return styles[gym.branch-1];
		if (gym.failed) return "Script unavailable";
		if (!nearService(gyms[gym.branch-1])) return "Go to the marker";
		static const char* const ready[]={"Y  Train 0/3","Y  Train 1/3","Y  Train 2/3"};
		static const char* const active[]={"Training 1/3","Training 2/3","Training 3/3"};
		return gym.waiting ? active[gym.reps-1] : ready[gym.reps];
	}
	if (s_failed) return s_passed == 2 ? "Failed - return to Ryder" : "Mission failed - retrying";
	if (s_warping) return "Loading cemetery";
	if (s_passed == 0) return "Get to Grove Street";
	if (s_passed >= 3) {
		auto& vm=scm_host::vm();
		const auto& visit=vm.barber();
		if (!visit.branch) return "Sweet unlocked";
		if (visit.served) return "Leave the barber";
		if (visit.thread>=0) return "Waiting for barber";
		if (!visit.actor || scm_host::host().isCharDead(visit.actor)) return "Barber unavailable";
		const int price=vm.haircutPrice(!player::g.highFade);
		if (price<0) return "No new styles here";
		if (!atService()) return "Walk to the chair";
		if (player::g.money<price) return "Not enough money";
		return player::g.highFade ? "Y  Original $50" : "Y  High fade $150";
	}
	if (s_passed == 2) {
		if (s_inShop) {
			const bool hair = s_objective == HAIRCUT;
			if (s_served) return hair ? "Leave the barber" : "Leave the pizzeria";
			if (!atService()) return hair ? "Walk to the chair" : "Walk to the counter";
			if (player::g.money < servicePrice()) return hair ? "Y  Free haircut" : "Y  Free meal";
			if (hair) return player::g.highFade ? "Y  Free touch-up" : "Y  High fade $150";
			return "Y  Healthy meal $10";
		}
		static const char* const hints[] = {
			"Visit Ryder on foot", "Meet Ryder", "Get in Ryder's car", "Drive to the barber",
			"Walk to the barber", "Walk to the pizzeria", "Return to Ryder's car", "Stop at Ryder's home",
			"Wait for Ryder to get out"
		};
		return hints[s_objective];
	}
	if (!s_active) return s_houseVisit || funeralAtDoor() ? "Y  Go to funeral" : "Enter CJ's house";
	static const char* const text[] = {
		"Get on the BMX (Y)", "Ride to East LS", "Follow the gang home", "Reach Grove Street"
	};
	return text[s_objective];
}

bool entryAllowed(const char* name, float, float) {
	if (s_ready && s_passed>=3 && (restaurant(name) || ammuDoor(name))) return true;
	if (s_ready && s_passed>=3 && !strncmp(name,"gym",3) && name[3]>='1' && name[3]<='3' && !name[4]) return true;
	const bool visitSmoke=s_passed==1 && !s_active && !s_yolo && !cutscene::enabled();
	return s_ready && (s_passed>=2 || visitSmoke) && !strncmp(name, "carls", 8);
}

bool pointAllowed(float x, float y) {
	if (s_passed < 2) return false;
	if (s_passed>=3) {
		static constexpr Point doors[]={{2229.63f,-1721.63f,0},{-2270.46f,-155.957f,0},{1968.7f,2295.3f,0}};
		for (auto door:doors) if (fabsf(x-door.x)<12 && fabsf(y-door.y)<12) return true;
	}
	const float dx = x - HOUSE_X, dy = y - HOUSE_Y;
	return dx * dx + dy * dy < 20.0f * 20.0f;
}

void vehicleRemoved(int id) {
	vigilante::removed(id);
	if (id == s_bike) s_bike = -1;
}

void spawnIntroBike() {
	if (!s_ready || s_yolo || s_passed || s_bike >= 0 || !vehdata::ready()) return;
	const float dx = player::g.x - 2246.508f, dy = player::g.y + 1263.087f;
	if (dx * dx + dy * dy < 45.0f * 45.0f)
		s_bike = veh::spawn(vehdata::findModel(BMX_MODEL), 2246.508f, -1263.087f, 23.9f, 4.97f);
}

static void clearBike() {
	if (s_bike >= 0) {
		if (player::vehicleId() == s_bike) player::leaveVehicleNow();
		veh::remove(s_bike);
		s_bike = -1;
	}
}

static void fail() {
	hud::log("mission failed: Big Smoke");
	s_failed = true;
	s_retryAt = timing::vblanks() + 180;
	target();
}

static void beginSmoke(bool fromHouse) {
	s_houseVisit=false;
	if (fromHouse) entryexits::setPlayerEntry(-1);
	s_active = s_warping = true;
	s_objective = 0;
	// INTRO1A switches to the house interior and discards the exterior.
	// Start the arrival timeout only after the last scene finishes or skips.
	s_beginArrival = true;
	player::setClock(9, 0);
	// If the player enabled scenes while already inside, do not replay the entrance.
	if (fromHouse) cutscene::triggerChain("intro1b");
	else cutscene::triggerChain("intro1a", "intro1b");
	hud::log("SCM mission 11 INTRO1: Big Smoke");
	target();
}

static void spawnSmokeBike() {
	if (s_bike>=0 || !vehdata::ready()) return;
	s_bike=veh::spawn(vehdata::findModel(BMX_MODEL),971.8f,-1108.f,23.9f,2.44f);
	if (auto* bike=veh::get(s_bike)) bike->scriptOwned=true;
}

static bool closeTo(const Point& p, float radius) {
	const float dx = player::g.x - p.x, dy = player::g.y - p.y;
	return world::area() == 0 && fabsf(player::g.z - p.z) < 4.f && dx * dx + dy * dy <= radius * radius;
}

static void ryderStage(RyderStage stage) {
	s_objective = stage;
	s_inShop = s_served = false;
	if (stage == HAIRCUT) entryexits::setMissionEntrance("barbers", SHOP.x, SHOP.y);
	if (stage == FOOD) entryexits::setMissionEntrance("fdpiza", PIZZA.x, PIZZA.y);
	if (stage == RETURN_CAR) entryexits::setMissionEntrance(nullptr, 0, 0);
	scm_host::clearMissionUi();
	auto& host = scm_host::host();
	if (stage == GET_CAR || stage == RETURN_CAR) host.addBlipForCar(s_car);
	if (stage == DRIVE_OUT) {
		host.printText("HOOD2_A", 2500, 1);
		s_nextLine = timing::vblanks() + 180;
	}
	if (stage == DRIVE_HOME) host.printText("INT2_O", 2500, 1);
	target();
}

static void finishRyder(bool passed) {
	auto& host = scm_host::host();
	scm_host::vm().stopAllThreads();
	if (s_ryder) host.deleteChar(s_ryder);
	if (s_car) host.deleteCar(s_car);
	host.onMissionCleanup();
	s_thread = -1;
	s_car = s_ryder = 0;
	s_active = false;
	s_objective = START;
	s_inShop = s_served = false;
	entryexits::importSaveState(s_outside, s_on, s_off);
	if (passed) {
		s_passed = 3;
		for (const char* shop : { "BARBERS", "BARBER2", "BARBER3", "FDPIZA", "FDCHICK", "FDBURG", "TATTOO", "AMMUN1", "AMMUN2", "AMMUN3", "AMMUN4", "AMMUN5", "GYM1", "GYM2", "GYM3" })
			host.switchEntryExit(shop, true);
		celebratePassed("RYDER", 0, 3);
	} else {
		s_failed = true;
		s_retryAt = timing::vblanks() + 180;
		if (world::area() != 0 && player::g.health > 0 && !player::isBusted()) {
			world::setArea(0);
			player::teleport(RYDER.x + 4.f, RYDER.y, RYDER.z + 1.f, 0);
		}
	}
	campaignGlobals();
	target();
	if (passed) save();
}

static void updateRyder(bool interact) {
	auto& vm = scm_host::vm();
	auto& host = scm_host::host();
	if (s_failed) {
		if ((int32_t)(timing::vblanks() - s_retryAt) < 0) return;
		s_failed = false;
		target();
		return;
	}
	if (!s_active) {
		if (player::g.health <= 0 || player::isBusted() || player::vehicleId() >= 0 ||
		    !closeTo(RYDER, 1.7f) || !vm.ready() || vm.hasForegroundThreads()) return;
		s_thread = vm.startMission(12);
		if (s_thread < 0) return;
		entryexits::exportSaveState(s_outside, s_on, s_off);
		campaignGlobals();
		s_active = true;
		s_started = timing::vblanks();
		s_dialogue = 0;
		s_objective = INTRO;
		host.setPlayerControl(false);
		target();
		return;
	}
	if (player::g.health <= 0 || player::isBusted()) { finishRyder(false); return; }
	if (s_objective == INTRO) {
		const auto* thread = vm.thread(s_thread);
		s_car = vm.globalInt(0x224);
		s_ryder = vm.globalInt(0x210);
		if (!thread || !thread->active || thread->faulted || timing::vblanks() - s_started > 5400) {
			finishRyder(false);
			return;
		}
		if (!scm_host::controlOn() || !s_car || !s_ryder || !host.charInCar(s_ryder, s_car)) return;
		// INTRO2 has created the cast and returned control. The native route
		// owns the route and hands the barber setup to BARB on entry.
		vm.stopAllThreads();
		s_thread = -1;
		ryderStage(GET_CAR);
		return;
	}
	if (host.isCarDead(s_car) || host.isCharDead(s_ryder) ||
	    (s_objective != DROP_OFF && !host.charInCar(s_ryder, s_car))) {
		finishRyder(false);
		return;
	}
	const bool driving = host.isPlayerInCar(s_car);
	switch (s_objective) {
	case GET_CAR: if (driving) ryderStage(DRIVE_OUT); break;
	case DRIVE_OUT:
		if (!driving) ryderStage(GET_CAR);
		else if (closeTo(BARBER, 6.f)) ryderStage(HAIRCUT);
		else if ((int32_t)(timing::vblanks() - s_nextLine) >= 0) {
			static const char* const lines[] = { "INT2_BA", "INT2_BB", "INT2_BC", "INT2_BD", "INT2_BE", "INT2_BF" };
			if (s_dialogue < sizeof lines / sizeof lines[0]) {
				host.printText(lines[s_dialogue++], 3000, 0);
				s_nextLine = timing::vblanks() + 210;
			}
		}
		break;
	case HAIRCUT: case FOOD: {
		const bool inside = entryexits::insideMissionEntrance();
		if (s_objective==HAIRCUT) vm.enterBarber(inside ? 1 : 0);
		if (s_inShop != inside) {
			s_inShop = inside;
			if (!s_inShop && s_served && !world::area())
				ryderStage(s_objective == HAIRCUT ? FOOD : RETURN_CAR);
			else target();
		} else if (s_inShop && !s_served && interact && atService()) {
			if (s_objective==HAIRCUT) {
				if (!vm.haircut(true,true)) break;
			} else if (!vm.ryderMeal()) break;
			s_served = true;
			sfx::select_();
			target();
		}
		break;
	}
	case RETURN_CAR: if (driving) ryderStage(DRIVE_HOME); break;
	case DRIVE_HOME:
		if (!driving) ryderStage(RETURN_CAR);
		else if (closeTo(HOME, 6.f) && host.getCarSpeed(s_car) < 0.5f) {
			ryderStage(DROP_OFF);
			host.setPlayerControl(false);
			host.taskLeaveCar(s_ryder, s_car);
		}
		break;
	case DROP_OFF:
		if (!host.charInCar(s_ryder, s_car)) finishRyder(true);
		break;
	}
}

void update(bool interact) {
	const bool available = (s_ready || s_yolo) && !s_active && !s_warping && !s_failed &&
	                       !world::area() && !entryexits::busy();
	const bool patrol = vigilante::update(available && !taxi::active());
	if (taxi::update(available && !patrol) || patrol) return;
	if (s_yolo || !s_ready) return;
	if (s_passed>2) {
		auto& vm=scm_host::vm();
		const auto& visit=vm.barber();
		// Release the old till before creating a marker in a shared area.
		const int store=ammuBranch();
		if (vm.ammu().branch && store!=vm.ammu().branch) {
			vm.leaveAmmu();
			target();
		}
		const auto food=restaurantBranch();
		if (vm.dining().branch && food!=vm.dining().branch) {
			vm.leaveRestaurant();
			target();
		}
		const int branch=barberBranch();
		if (visit.branch!=branch || (s_inShop && !branch)) {
			s_inShop=branch!=0;
			vm.enterBarber(branch);
			if (visit.branch) radar::clearBlip(BLIP);
			else target();
		}
		const int room=gymBranch();
		if (room!=gym.branch) {
			leaveGym();
			target();
			if (room) {
				gym.branch=room;
				radar::clearBlip(BLIP);
				const auto& spot=gyms[room-1];
				s_ring=scm_host::host().addSphere(spot.x,spot.y,spot.z,1.5f);
			}
		}
		if (store) {
			const auto& r=vm.ammu();
			if (store!=r.branch) {
				vm.visitAmmu(store);
				radar::clearBlip(BLIP);
			}
			const bool open=r.panel!=0;
			const auto cash=player::g.money;
			const auto previous=r.feedback;
			vm.browseAmmu(nearService({r.counter[0],r.counter[1],r.counter[2]}),
			              interact && player::canStartMission() && scm_host::controlOn());
			if (open!=bool(r.panel) || cash!=player::g.money) sfx::select_();
			else if (previous!=r.feedback && r.feedback>=scm::Vm::AmmuShop::Poor) sfx::error();
			return;
		}
		if (food) {
			if (food!=vm.dining().branch) {
				vm.visitRestaurant(food);
				radar::clearBlip(BLIP);
			}
			const auto& r=vm.dining();
			const bool wasOpen=r.panel!=0;
			const auto meals=r.meals;
			vm.orderFood(atCounter(),interact && player::canStartMission() && scm_host::controlOn());
			if (meals!=r.meals || wasOpen!=bool(r.panel)) sfx::select_();
			return;
		}
		if (room) { updateGym(interact); return; }
		if (!visit.branch) return;
		const bool fade=!player::g.highFade;
		const bool available=visit.actor && !visit.served && !scm_host::host().isCharDead(visit.actor)
		                     && vm.haircutPrice(fade)>=0;
		if (available && interact && atService() && vm.haircut(fade,false)) sfx::select_();
		if (available && !visit.served) {
			if (!s_ring) s_ring=scm_host::host().addSphere(visit.chair[0],visit.chair[1],visit.chair[2],1.5f);
		} else if (s_ring) {
			scm_host::host().removeSphere(s_ring);
			s_ring=0;
		}
		return;
	}
	if (s_passed == 2) { updateRyder(interact); return; }
	if (s_failed) {
		if (player::g.health <= 0.0f || (int32_t)(timing::vblanks() - s_retryAt) < 0) return;
		clearBike();
		s_failed = s_warping = s_active = false;
		s_objective = 0;
		player::respawn();
		target();
		return;
	}
	if (player::g.health <= 0.0f) {
		if (s_active && !s_warping) fail();
		return;
	}
	if (s_warping) {
		if (s_beginArrival) {
			s_beginArrival = false;
			s_warpAt = timing::vblanks();
			world::setArea(0);
			pedmodel::discardUnused();
			animstore::trim(0);
			player::teleport(970.0873f, -1107.776f, 23.9f, 4.44f);
			col::resetScene();
		}
		const auto& p = player::g;
		const uint32_t elapsed = timing::vblanks() - s_warpAt;
		const bool nearby = world::preloadAreaStep(p.x, p.y, p.z, elapsed < 150, true);
		// Distant collision requests may remain pending under memory pressure.
		const bool collision = col::preloadAreaStep(p.x, p.y, p.z) || !col::nearPending();
		col::Hit floor;
		if (!nearby || !collision || !col::groundAt(p.x, p.y, p.z + 4.f, p.z - 30.f, floor)) {
			if (elapsed < 600) return;
			hud::log("Big Smoke: cemetery failed to stream");
			s_warping = false;
			fail();
			return;
		}
		world::setExitFloor(floor.model);
		spawnSmokeBike();
		if (!veh::placed(s_bike)) {
			if (elapsed<600) return;
			s_warping=false;
			fail();
			return;
		}
		player::placeOnGround();
		player::positionEntryCamera(p.heading);
		s_warping = false;
		target();
	}
	if (s_passed==1 && !s_active) {
		const bool inside=insideJohnsonHouse();
		if (inside!=s_houseVisit) {
			s_houseVisit=inside;
			if (inside) radar::clearBlip(BLIP);
			else target();
			return; // The entry button cannot also accept the next objective.
		}
		if (inside || funeralAtDoor()) {
			if (interact && player::canStartMission() && player::vehicleId()<0) beginSmoke(inside);
			return;
		}
	}
	if (world::area() != 0) return;
	const float dx = player::g.x - HOUSE_X, dy = player::g.y - HOUSE_Y;
	if (s_passed == 0) {
		if (dx * dx + dy * dy > 10.0f * 10.0f) {
			spawnIntroBike();
			return;
		}
		s_passed = 1;
		clearBike();
		celebratePassed("IN THE BEGINNING", 0, 1);
		save();
		hud::log("SCM INTRO completed; Big Smoke at CJ's house");
		target();
		return;
	}
	if (!s_active && cutscene::enabled() && dx * dx + dy * dy < 2.5f * 2.5f && !player::g.inVehicle) {
		beginSmoke(false);
		return;
	}
	if (!s_active) return;
	const float bikeX = player::g.x - 971.8f, bikeY = player::g.y + 1108.0f;
	if (bikeX*bikeX+ bikeY*bikeY < 45.f*45.f) spawnSmokeBike();
	const veh::Vehicle* bike = veh::get(s_bike);
	if (bike && bike->status == veh::STATUS_WRECKED) {
		fail();
		return;
	}
	if (!bike) return;
	if (s_objective == 0) {
		if (!player::driving() || player::vehicleId() != s_bike) return;
		s_objective = 1;
	} else {
		static const float route[][2] = {
			{ 0, 0 }, { 1644.773f, -1051.334f },
			{ 1891.0f, -1347.78f }, { 2493.82f, -1669.91f }
		};
		if (!player::driving() || player::vehicleId() != s_bike) return;
		const float rx = player::g.x - route[s_objective][0];
		const float ry = player::g.y - route[s_objective][1];
		if (rx * rx + ry * ry > 25.0f * 25.0f) return;
		if (s_objective < 3) s_objective++;
		else {
			s_passed = 2;
			s_active = false;
			s_objective = 0;
			player::setWantedLevel(0);
			celebratePassed("BIG SMOKE", 250, 1);
			clearBike();
			campaignGlobals();
			save();
			hud::log("SCM INTRO1 passed: Ryder unlocked");
		}
	}
	target();
}

bool busy() { return s_warping; }
bool active() { return s_active || vigilante::active() || taxi::active(); }

void drawFade() {
	if (!s_warping || cutscene::active()) return;
	sprite::beginFrame();
	sprite::rect({ 0, 0, 640, 480 }, { 0, 0, 0 });
	sprite::endFrame();
}

}
