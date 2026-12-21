#include "game/combat_rules.h"
#include "game/police_stations.h"
#include "game/hospitals.h"
#include "game/contact_log.h"
#include "game/scm_host.h"
#include "game/sfx.h"
#include "game/player.h"
#include "game/arrest.h"
#include "game/weather.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "audio/aepedaudio.h"
#include "audio/aeweaponaudio.h"
#include "backend/math.h"
#include "engine/clock.h"
#include "game/cj.h"
#include "game/scriptanim.h"
#include "game/collision.h"
#include "game/debugopts.h"
#include "game/entryexits.h"
#include "game/hud/chud.h"
#include "game/melee.h"
#include "game/ped_reaction.h"
#include "game/animstore.h"
#include "game/menu/menu.h"
#include "game/missions.h"
#include "game/pad.h"
#include "game/pedmove.h"
#include "game/peds.h"
#include "game/timecycle.h"
#include "game/trig.h"
#include "game/vehicle.h"
#include "game/vehicledata.h"
#include "game/vehiclemodel.h"
#include "game/waterlevel.h"
#include "game/weaponmodel.h"
#include "game/world.h"
#include "game/zones.h"
#include "hud/hud.h"
#include "platform/input.h"
#include "game/workshop.h"
#include "platform/timing.h"

// New-game snapshot (CPlayerInfo::Clear, CStats::Init, CClock::Initialise) plus
// the on-foot controls in PC keyboard mode (button map in game/pad.h):
//   D-pad   WASD: full deflection -> CJ jogs; L held = walk (LALT)
//   B       sprint. Taps raise m_fMoveSpeed the way ControlButtonSprint does,
//           so tapping outruns a held sprint. Energy is m_fTimeCanRun.
//   A       punch (fists / melee) or fire (a gun, once one is given)
//   X       jump (JUMP_launch / glide / land). Not while aiming.
//   Y       enter/exit edge for the vehicle port. Nothing is spawned yet.
//   L tap   next occupied weapon slot (ProcessWeaponSwitch, one direction)
//   R       aim. Fists go to FIGHTIDLE; a gun free-aims along the camera.
//   touch   mouse look: orbits the chase cam.
// Locomotion (move blend, turn, clip blending) lives in game/pedmove.
namespace player {

State g;
unsigned g_clockH, g_clockM, g_clockDay, g_clockMonth;
int g_weekday;

// Grove Street, the on-foot restart the new game leaves CJ at.
static constexpr float SPAWN_X = 2495.0f, SPAWN_Y = -1664.0f, SPAWN_Z = 13.5f;

// weapon.dat, STD skill: slot, clip, and whether the trigger repeats.
// txd/icon are the gta3.dspk names the HUD already knows how to draw.
struct WepDef {
	int type;
	int slot;
	int clip;
	bool melee;
	bool automatic;
	const char* txd;
	const char* icon;
};

static constexpr WepDef gun(int type,int slot,bool automatic,const char* txd,const char* icon) {
	return {type,slot,combat_rules::stats(type).capacity,false,automatic,txd,icon};
}

static const WepDef k_weps[] = {
	{ WEAPON_UNARMED,         0,   1, true,  false, nullptr,            nullptr },
	{ WEAPON_BRASSKNUCKLE,    0,   1, true,  false, "brassknuckle.txd", "brassknuckleicon" },
	{ WEAPON_GOLFCLUB,        1,   1, true,  false, "golfclub.txd",     "golfclubicon" },
	{ WEAPON_NIGHTSTICK,      1,   1, true,  false, "nitestick.txd",    "nitestickicon" },
	{ WEAPON_KNIFE,           1,   1, true,  false, "knifecur.txd",     "knifecuricon" },
	{ WEAPON_BASEBALLBAT,     1,   1, true,  false, "bat.txd",          "baticon" },
	{ WEAPON_SHOVEL,          1,   1, true,  false, "shovel.txd",       "shovelicon" },
	{ WEAPON_POOLCUE,         1,   1, true,  false, "poolcue.txd",      "poolcueicon" },
	{ WEAPON_KATANA,          1,   1, true,  false, "katana.txd",       "katanaicon" },
	{ WEAPON_CHAINSAW,        1,   1, true,  false, "chnsaw.txd",       "chnsawicon" },
	{ WEAPON_DILDO1,         10,   1, true,  false, "gun_dildo1.txd",   "gun_dildo1icon" },
	{ WEAPON_DILDO2,         10,   1, true,  false, "gun_dildo2.txd",   "gun_dildo2icon" },
	{ WEAPON_VIBE1,          10,   1, true,  false, "gun_vibe1.txd",    "gun_vibe1icon" },
	{ WEAPON_VIBE2,          10,   1, true,  false, "gun_vibe2.txd",    "gun_vibe2icon" },
	{ WEAPON_FLOWERS,        10,   1, true,  false, "flowera.txd",      "floweraicon" },
	{ WEAPON_CANE,           10,   1, true,  false, "gun_cane.txd",     "gun_caneicon" },
	{ WEAPON_GRENADE,         8,   1, false, false, "grenade.txd",      "grenadeicon" },
	{ WEAPON_TEARGAS,         8,   1, false, false, "teargas.txd",      "teargasicon" },
	{ WEAPON_MOLOTOV,         8,   1, false, false, "molotov.txd",      "molotovicon" },
	gun(WEAPON_PISTOL, 2, false, "colt45.txd",       "colt45icon"),
	gun(WEAPON_PISTOL_SILENCED, 2, false, "silenced.txd",     "silencedicon"),
	gun(WEAPON_DESERT_EAGLE, 2, false, "desert_eagle.txd", "desert_eagleicon"),
	gun(WEAPON_SHOTGUN, 3, false, "chromegun.txd",    "chromegunicon"),
	gun(WEAPON_SAWNOFF, 3, false, "sawnoff.txd",      "sawnofficon"),
	gun(WEAPON_SPAS12, 3, false, "shotgspa.txd",     "shotgspaicon"),
	gun(WEAPON_MICRO_UZI, 4, true, "micro_uzi.txd",    "micro_uziicon"),
	gun(WEAPON_MP5, 4, true, "mp5lng.txd",       "mp5lngicon"),
	gun(WEAPON_AK47, 5, true, "ak47.txd",         "ak47icon"),
	gun(WEAPON_M4, 5, true, "m4.txd",           "m4icon"),
	gun(WEAPON_TEC9, 4, true, "tec9.txd",         "tec9icon"),
	gun(WEAPON_COUNTRYRIFLE, 6, false, "cuntgun.txd",      "cuntgunicon"),
	gun(WEAPON_SNIPERRIFLE, 6, false, "sniper.txd",       "snipericon"),
	gun(WEAPON_RLAUNCHER, 7, false, "rocketla.txd",     "rocketlaicon"),
	gun(WEAPON_RLAUNCHER_HS, 7, false, "rocketla.txd",     "rocketlaicon"),
	gun(WEAPON_FLAMETHROWER, 7, true, "flame.txd",        "flameicon"),
	gun(WEAPON_MINIGUN, 7, true, "minigun.txd",      "minigunicon"),
	gun(WEAPON_SATCHEL, 8, false, "satchel.txd",      "satchelicon"),
	gun(WEAPON_DETONATOR, 12, false, "bomb.txd",         "bombicon"),
	{ WEAPON_SPRAYCAN,        9, 500, false, true,  "spraycan.txd",     "spraycanicon" },
	{ WEAPON_EXTINGUISHER,    9, 500, false, true,  "fire_ex.txd",      "fire_exicon" },
	{ WEAPON_CAMERA,          9,  36, false, false, "camera.txd",       "cameraicon" },
	{ WEAPON_PARACHUTE,      11,   1, true,  false, "gun_para.txd",     "gun_paraicon" },
};

static constexpr int NUM_SLOTS = 13; // eWeaponSlot, unarmed .. detonator

struct Slot {
	int type;
	int total;
	int clip;
	int clipSize;
	bool melee;
	bool automatic;
	const char* txd;
	const char* icon;
};

static Slot s_slots[NUM_SLOTS];
static int s_slot;

// CPlayerPedData::m_fTimeCanRun. GetFatAndMuscleModifier(STAT_MOD_TIME_CAN_RUN)
// is still an unreversed call. A new game has STAT_STAMINA 100 (CStats::Init,
// not 0). The bar used here is 5s at stamina 0 plus 0.9 per point, drained at
// one CTimer step per frame (timestep 1 at 30 fps). 100 stamina lasts ~8s.
static float s_timeCanRun;
static bool s_spent;             // hit empty -> no sprint until 40% is back
static float s_moveSpeed;        // ControlButtonSprint's m_fMoveSpeed, 0..10

// PLAYER_SPRINT_SET[SPRINT_GROUND] at 0x8D2460.
static constexpr float SP_TAP = 4.0f;        // added on SprintJustDown
static constexpr float SP_HOLD = 0.7f;       // climb toward the threshold
static constexpr float SP_DECAY = 0.2f;      // per timestep, always
static constexpr float SP_THRESHOLD = 5.0f;  // PLAYER_SPRINT_THRESHOLD
static constexpr float SP_CAP = 10.0f;
static constexpr float SP_EXTRA = 0.3f;      // GetButtonSprintResults field_1C

static float s_camYaw;
static float s_camPitch;
static float s_betaSpeed;
static int s_betaSign;
static int s_zoneTimer;
static int s_teleportWait;
static bool s_preserveHeight;
static bool s_camDrag;
static int s_lastTx, s_lastTy;

static uint32_t s_lastVbl;
static uint32_t s_clockAcc;      // vblanks toward the next game minute
static uint32_t s_gameMinutes;

static pedmove::State s_move;    // CJ's locomotion (move blend, phases, clip weights)
static const pedmove::PoseApi k_cjPose = { cj::pose, cj::clipPhase, cj::clipEnded };

// ACT_BEHIT: CTaskSimpleBeHit, ACT_DOWN / ACT_GETUP: CTaskComplexFallAndGetUp,
// ACT_DEAD: CTaskComplexDie (held until the WASTED respawn)
enum Action { ACT_NONE, ACT_LAUNCH, ACT_GLIDE, ACT_LAND, ACT_PUNCH, ACT_BEHIT, ACT_DOWN, ACT_GETUP, ACT_DEAD, ACT_SWIM, ACT_CLIMB, ACT_BUSTED, ACT_PARACHUTE, ACT_ROLL };
static Action s_action;
static int s_combo, s_fightStyle;
static float s_jumpVX, s_jumpVY, s_jumpVZ;
static int s_reload;             // frames left before the clip refills
static int s_fireCd, s_firePoseTicks;
static bool s_queued;            // CTaskSimpleFight::m_nNextCommand: the next move of the combo is asked for
static const char* s_hitClip;    // the be-hit / knock-down / death clip
static const char* s_getupClip;
static int s_recoveryOp, s_groundTicks;
static int s_downSteps;          // lying on the floor before the getup
static int s_downTotal;          // steps since the knock-down, floor kicks included

static constexpr float CAM_TIMESTEP = 0.5f; // CTimer is 1 at 30 fps; we step at 60
static constexpr float DT = 1.0f / 60.0f;
static constexpr uint32_t MAX_STEPS = 4;    // simulation catch-up cap per frame
// CTaskSimpleJump / CTaskSimpleInAir / CTaskComplexInAirAndLand, converted
// from SA's per-step units (1 step = 1/50 s) to world units per second:
//  - the ped stays on the ground for the whole JUMP_launch(_R) clip (its
//    root motion carries the take-off step), and only when it ends Launch()
//    applies the jump: ApplyMoveForce(0,0,8.5) on a 70 kg ped = 0.121/step
//  - horizontal speed 0.1/step standing or walking, 0.1..0.17 by run blend,
//    0.17..0.22 by sprint blend, along the facing
//  - while rising the forward speed is held at >= 0.05/step
//  - gravity GAME_GRAVITY 0.008/step^2; peds keep a little air drag
//  - JUMP_land only when landing at move blend > 1.5 with the stick held,
//    FALL_land otherwise; x2 speed when landing a held sprint
static constexpr float JUMP_H_STAND = 0.10f * 50.0f;             // 5 u/s
static constexpr float JUMP_H_RUN = 0.17f * 50.0f;               // 8.5 u/s
static constexpr float JUMP_H_SPRINT = 0.22f * 50.0f;            // 11 u/s
static constexpr float JUMP_MIN_RISE_FWD = 0.05f * 50.0f;        // 2.5 u/s
static constexpr float JUMP_AIR_DRAG = 0.99f;                    // per 60 Hz step
static const char* s_launchClip = "JUMP_launch";
static const char* s_landClip = "JUMP_land";
static const char* s_glideClip = "JUMP_glide";   // FALL_fall when walking off a ledge
static float s_jumpH;            // horizontal speed Launch() will apply
static int s_landSpeed = 1;      // ticks per step for the land clip
static float s_stepVX, s_stepVY; // last on-foot step velocity (u/s), carried into a fall

// Collision (game/collision): CPed vs the map, reduced. The three ped spheres
// push CJ out of walls every step; the feet follow the highest floor found
// by a vertical probe from STEP_UP above them (curbs and stairs are walked
// up), drops deeper than SNAP_DOWN start a fall (FALL_fall + glide physics).
static constexpr float STEP_UP = 0.5f;
static constexpr float SNAP_DOWN = 0.4f;
static constexpr float FALL_PROBE = 80.0f;     // a floor this far below makes walking off a ledge a fall
static constexpr float COLLAPSE_VZ = -12.0f;   // landing faster than this: FALL_collapse
static constexpr float CAM_MARGIN = 0.3f;      // camera kept this far in front of a wall
static uint8_t s_surface;        // m_nContactSurface: COL surface of the last floor under the feet
static float s_footPhase = -1.0f; // lead cycle phase at the last step (CPed::PlayFootSteps)
static bool s_swung;             // AE_PED_SWING raised for the current punch
static bool s_struck;            // CTaskSimpleFight::FightHitPed done for the current punch
static uint32_t s_chaos;         // CWanted::m_ChaosLevel
static uint32_t s_paroleTicks, s_paroleChaos;
static uint32_t s_wantedMs;      // vblanks toward the next chaos decrease
static bool s_saidFall;          // CTX_GLOBAL_PAIN_CJ_HIGH_FALL said during this fall
static float s_viewZ = SPAWN_Z;  // smoothed feet z: render / camera reference
static float s_camDist = 3.6f;   // chase distance after the camera collision
// vehicle tasks (see the Vehicles section below)
enum CarTask : uint8_t { CT_NONE, CT_GOTO, CT_OPEN, CT_PULL, CT_GETIN, CT_CLOSE, CT_DRIVE, CT_GETOUT, CT_CLOSEOUT };
static CarTask s_carTask;
static int s_car = -1;
static int s_taskSteps;
static bool s_wantExit, s_low;
static uint8_t s_exitBrakeTicks;
static float s_wastedT;
static float s_bustedT;
static int s_bustedStars;
static float s_climbStart[3], s_climbTarget[3];
static bool s_climbHigh;
static int s_climbTicks;
static bool s_crouching;
static bool s_diving;
static float s_rollDir;
static int s_rollTicks;
static AimLock s_lock;
static scm::ActorStep s_step;
static bool s_scriptLaunch;
static int s_swimState, s_swimFraction;
const AimLock& aimLock() { return s_lock; }
void clearAimLock() {
	s_lock={};
	weaponmodel::setLockTarget(false,0,0,0,0);
}
float speedOnFoot() { return math_backend::squareRoot(s_step.squared())/DT; }
static float s_lockPos[3];
static pad::Pad s_goPad;
static float s_camCarDist = 6.0f, s_lookH = CAM_LOOK_H;
static void endCarTask(bool onFoot);

static float wrap(float a) {
	while (a > 3.14159265f) a -= 6.2831853f;
	while (a < -3.14159265f) a += 6.2831853f;
	return a;
}

float camYaw() { return s_camYaw; }
float camPitch() { return s_camPitch; }
float viewZ() { return s_viewZ; }
float camDist() { return s_camDist; }

static bool physics() { return dbg::opts.physics && col::available(); }

// Highest floor between top and bottom under CJ (flat SPAWN_Z without
// collision). Also feeds the ped light from the face's tColLighting.
static bool floorAt(float top, float bottom, float& z) {
	if (!physics()) {
		z = SPAWN_Z;
		return z <= top && z >= bottom;
	}
	col::Hit h;
	if (!col::groundAt(g.x, g.y, top, bottom, h, scm_host::rules().playerCombat.ignoredObject)) return false;
	z = h.z;
	s_surface = h.surface;
	timecycle::setSurfaceLight(h.light);
	return true;
}

void placeOnGround() {
	float z;
	if (floorAt(g.z + 2.0f, g.z - 20.0f, z) || floorAt(g.z + 60.0f, g.z - 60.0f, z)) g.z = z;
	s_viewZ = g.z;
}

void setCutsceneAnchor(float x, float y, float z) {
	g.x = x;
	g.y = y;
	g.z = z;
	s_viewZ = z;
}
#ifdef SANOPENDREAS_DEBUG
void debugSetView(float yaw, float pitch) {
	g.heading = s_camYaw = wrap(yaw);
	s_camPitch = pitch;
}
#endif

// Sound position: the ped origin (CPed::GetPosition is ~1 m above the feet)
static aeped::Pos pedPos() { return { g.x, g.y, g.z + 1.0f }; }

static const WepDef* defFor(int type) {
	for (unsigned i = 0; i < sizeof k_weps / sizeof k_weps[0]; i++)
		if (k_weps[i].type == type) return &k_weps[i];
	return nullptr;
}

static float energyMax() { return 150.0f + g.fitness.stamina * 0.9f; }

static void syncWeapon() {
	const Slot& s = s_slots[s_slot];
	g.weaponType = s.type;
	g.weapon.txd = s.txd;
	g.weapon.icon = s.icon;
	// total < 0: melee, the HUD draws the icon and skips the ammo line.
	if (s.melee || s.type == WEAPON_UNARMED) {
		g.weapon.clip = 0;
		g.weapon.total = -1;
	} else {
		g.weapon.clip = s.clip;
		g.weapon.total = s.total;
	}
}

static void equip(int slot) {
	if (slot < 0 || slot >= NUM_SLOTS) return;
	s_slot = slot;
	s_reload = 0;
	s_fireCd = s_firePoseTicks = 0;
	syncWeapon();
	weaponmodel::setWeapon(s_slots[slot].type);
	aeweapon::prepare(s_slots[slot].type);   // the gun's sounds stream in before the first shot
}

bool ownsWeapon(int type) {
	if (type == WEAPON_UNARMED) return true;
	const auto* d = defFor(type);
	return d && s_slots[d->slot].type == type;
}

int weaponInSlot(int slot) {
	return unsigned(slot)<NUM_SLOTS ? s_slots[slot].type : WEAPON_UNARMED;
}

int weaponAmmo(int type) {
	return type>0 && ownsWeapon(type) ? s_slots[defFor(type)->slot].total : 0;
}

void setAmmo(int type,int amount) {
	const auto* d=defFor(type);
	if (!d || d->melee || !ownsWeapon(type)) return;
	auto& s=s_slots[d->slot];
	s.total=scm::Inventory::amount(0,amount);
	if (s.clip>s.total || (!s.clip && (s_slot!=d->slot || !s_reload)))
		s.clip=combat_rules::magazine(s.total,s.clipSize);
	if (s_slot==d->slot) {
		if (!s.total) s_reload=0;
		syncWeapon();
	}
}

void removeWeapon(int type) {
	if (type==-1) { clearWeapons(); return; }
	if (type<=0 || !ownsWeapon(type)) return;
	const int slot=defFor(type)->slot;
	s_slots[slot]={};
	if (!slot) s_slots[0].melee=true;
	if (s_slot==slot) equip(0);
}

void selectWeapon(int type) {
	if (ownsWeapon(type)) equip(defFor(type)->slot);
}

static void storeWeapon(const WepDef* d, int ammo) {
	const int type = d->type;
	ammo=scm::Inventory::amount(0,ammo);
	Slot& s = s_slots[d->slot];
	if (s.type == type && !d->melee) {
		s.total=scm::Inventory::amount(s.total,ammo);
		if (!s.clip) s.clip=combat_rules::magazine(s.total,s.clipSize);
	} else {
		s.type = type;
		s.total = d->melee ? 1 : ammo;
		s.clipSize = d->clip > 0 ? d->clip : 1;
		s.clip = d->melee ? 1 : combat_rules::magazine(ammo,s.clipSize);
		s.melee = d->melee;
		s.automatic = d->automatic;
		s.txd = d->txd;
		s.icon = d->icon;
	}
}

void giveWeapon(int type, int ammo) {
	const WepDef* d = defFor(type);
	if (!d || type == WEAPON_UNARMED) return;
	storeWeapon(d, ammo);
	// CPed::GiveWeapon selects what it just gave.
	equip(d->slot);
}

void clearWeapons() {
	memset(s_slots, 0, sizeof s_slots);
	s_slots[0].type = WEAPON_UNARMED;
	s_slots[0].melee = true;
	equip(0);
}

static constexpr int YOLO_AMMO = 500;
void initYoloInventory() {
	// Populate each category without loading every model and sound in turn.
	for (const auto& w : k_weps)
		if (w.slot && !s_slots[w.slot].type) storeWeapon(&w, YOLO_AMMO);
	equip(2);
}

void giveAllWeapons() {
	static const int k_set[] = { WEAPON_BASEBALLBAT, WEAPON_DESERT_EAGLE, WEAPON_SPAS12, WEAPON_MP5,
	                             WEAPON_M4, WEAPON_SNIPERRIFLE, WEAPON_RLAUNCHER, WEAPON_GRENADE,
	                             WEAPON_SPRAYCAN, WEAPON_PARACHUTE };
	for (int t : k_set) giveWeapon(t, 500);
	equip(2);   // equip Desert Eagle instead of leaving CJ on Parachute
}

void exportWeapons(int16_t types[13], int16_t ammo[13], uint8_t& equippedSlot) {
	for (int i = 0; i < NUM_SLOTS && i < 13; i++) {
		types[i] = (int16_t)s_slots[i].type;
		ammo[i] = (int16_t)(s_slots[i].total > 30000 ? 30000 : s_slots[i].total);
	}
	equippedSlot = (uint8_t)s_slot;
}

void importWeapons(const int16_t types[13], const int16_t ammo[13], uint8_t equippedSlot) {
	clearWeapons();
	for (int i = 1; i < NUM_SLOTS && i < 13; i++) {
		if (types[i] > 0) giveWeapon(types[i], ammo[i] > 0 ? ammo[i] : 1);
	}
	if (equippedSlot < NUM_SLOTS && (equippedSlot == 0 || s_slots[equippedSlot].type != WEAPON_UNARMED))
		equip(equippedSlot);
}

int weaponTypeAt(int index) {
	return (unsigned)index < sizeof k_weps / sizeof k_weps[0] ? k_weps[index].type : -1;
}

void setBodyStats(float fat, float muscle) {
	g.fat = fat < 0.0f ? 0.0f : fat > 1000.0f ? 1000.0f : fat;
	g.muscle = muscle < 0.0f ? 0.0f : muscle > 1000.0f ? 1000.0f : muscle;
	cj::setStats(g.fat, g.muscle);
}

void refillSprint() {
	s_spent = false;
	s_timeCanRun = energyMax();
	g.sprint = 100.0f;
}

// CRestart: authentic GTA SA hospital and police station respawn coordinates
using scm::RestartPoint;
using scm::k_hospitals;
using scm::k_police;

static const RestartPoint& nearestRestart(bool police) {
	const RestartPoint* list = police ? k_police : k_hospitals;
	const int count = police ? (int)(sizeof k_police / sizeof k_police[0])
	                         : (int)(sizeof k_hospitals / sizeof k_hospitals[0]);
	int best = 0;
	float bestD2 = 1e20f;
	for (int i = 0; i < count; i++) {
		const float dx = list[i].x - g.x, dy = list[i].y - g.y;
		const float d2 = dx * dx + dy * dy;
		if (d2 < bestD2) { bestD2 = d2; best = i; }
	}
	return list[best];
}

// Resolve before the failure handler releases the mission's SCM threads.
// The banner lasts three seconds and mission cleanup can run on its first frame.
static RestartPoint s_destination;
static void selectRestart(bool police) {
	constexpr int STAT_CITIES_UNLOCKED = 181;
	auto& restarts = scm_host::vm().restarts();
	if (!restarts.choose(police, g.x, g.y, g.heading, scm_host::host().getIntStat(STAT_CITIES_UNLOCKED), s_destination))
		s_destination = nearestRestart(police);
}

static void poseOne(const char* name, bool loop, bool extract, bool restart);
static void exitSwim();

// CTaskSimpleClimb: probes a low (0.50..1.45 m) or high (1.45..2.65 m) wall ledge ahead of CJ
bool climbTarget(float x,float y,float z,float heading,float& tx,float& ty,float& tz) {
	if (!physics()) return false;
	float sn, cs;
	trig::sincos(heading, sn, cs);
	const float fx = -sn, fy = cs;
	col::Hit wall{};
	bool hitWall = false;
	const float probeHeights[2] = { 0.85f, 1.55f };
	for (float ph : probeHeights) {
		const float a[3] = { x, y, z + ph };
		const float b[3] = { x + fx * 1.15f, y + fy * 1.15f, z + ph };
		if (col::castSegment(a, b, wall) && fabsf(wall.nz) < 0.45f) {
			hitWall = true;
			break;
		}
	}
	if (!hitWall) return false;
	tx = wall.x + fx * 0.45f;
	ty = wall.y + fy * 0.45f;
	col::Hit top{};
	if (!col::groundAt(tx, ty, z + 2.85f, z + 0.45f, top) || top.nz < 0.65f) return false;
	const float dh = top.z - z;
	if (dh < 0.50f || dh > 2.65f) return false;
	// Verify headroom above ledge
	const float ha[3] = { tx, ty, top.z + 0.25f }, hb[3] = { tx, ty, top.z + 1.65f };
	col::Hit ceil{};
	if (col::castSegment(ha, hb, ceil)) return false;

	tz=top.z;
	return true;
}

static bool tryStartClimb();

bool scriptClimb() {
	if (s_action != ACT_NONE && s_action != ACT_SWIM) return false;
	return tryStartClimb();
}

static bool tryStartClimb() {
	if (s_carTask != CT_NONE || g.health <= 0.0f) return false;
	float tx,ty,tz;
	if (!climbTarget(g.x,g.y,g.z,g.heading,tx,ty,tz)) return false;
	const float dh=tz-g.z;
	if (s_action == ACT_SWIM) exitSwim();
	s_climbStart[0] = g.x; s_climbStart[1] = g.y; s_climbStart[2] = g.z;
	s_climbTarget[0] = tx; s_climbTarget[1] = ty; s_climbTarget[2] = tz;
	s_climbHigh = dh > 1.45f;
	s_climbTicks = 0;
	s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
	s_stepVX = s_stepVY = 0.0f;
	s_action = ACT_CLIMB;
	if (!scm_host::ambientSpeechMuted(-1)) aeped::sayPain(aeped::PAIN_CJ_GENERIC_LOW, pedPos());
	poseOne(s_climbHigh ? "CLIMB_Pull" : "CLIMB_Stand", false, false, true);
	return true;
}

static void enterSwim(float wz) {
	if (s_action == ACT_SWIM) return;
	s_action = ACT_SWIM;
	s_swimFraction=0;
	s_swimState=6; // JustEnteredWater
	s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
	s_stepVX = s_stepVY = 0.0f;
	g.z = wz - 1.25f;
	weaponmodel::addSplash(g.x, g.y, wz);
	aeped::footstep(true, 0.0f, 1.0f, 15, pedPos()); // surface 15 = water splash
	cj::setVehicleBlock("swim");
	poseOne("Swim_Tread", true, false, true);
}

void scriptSwim(float z) {
	float level;
	if (!water::levelAt(g.x,g.y,level)) return;
	enterSwim(level);
	g.z=z;
	s_diving=z<level-1.6f;
}

static void exitSwim() {
	if (s_action != ACT_SWIM && s_action != ACT_PARACHUTE) return;
	s_action = ACT_NONE;
	s_diving = false;
	cj::setVehicleBlock(nullptr);
	pedmove::reset(s_move);
	poseOne(cj::motion().idle, true, false, true);
}

void eatMeal(float health) {
	g.fitness.hoursHungry = 0;
	g.health = fminf(g.health + health, g.maxHealth);
}

void respawn() {
	if (s_carTask != CT_NONE) endCarTask(false);
	if (s_action == ACT_SWIM || s_action == ACT_PARACHUTE) exitSwim();
	s_crouching = s_diving = false;
	s_step={}; s_scriptLaunch=false;
	clearAimLock();
	s_teleportWait = 0;
	s_preserveHeight=false;
	g.x = SPAWN_X; g.y = SPAWN_Y; g.z = SPAWN_Z;
	g.heading = 0.0f;
	s_camYaw = 0.0f;
	s_action = ACT_NONE;
	s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
	pedmove::reset(s_move);
	placeOnGround();
}

void teleport(float x, float y, float z, float heading, bool preserveHeight) {
	contacts::recent.forget(contacts::Player);
	s_preserveHeight=preserveHeight;
	if (s_carTask != CT_NONE) endCarTask(false);
	if (s_action == ACT_SWIM || s_action == ACT_PARACHUTE) exitSwim();
	s_crouching = s_diving = false;
	s_step={}; s_scriptLaunch=false;
	clearAimLock();
	g.x = x; g.y = y; g.z = z;
	g.heading = s_camYaw = wrap(heading);
	s_action = ACT_NONE;
	s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
	s_stepVX = s_stepVY = 0.0f;
	g.speed = 0.0f;
	s_viewZ = z;
	s_lookH = CAM_LOOK_H;
	s_zoneTimer = 0;
	s_camDrag = false;
	pedmove::reset(s_move);
	poseOne(cj::motion().idle, true, false, true);
	s_teleportWait = 300;
}

bool waitingCollision() { return s_teleportWait != 0; }
void loadCollision(bool enabled) {
	if (!enabled) { s_teleportWait=0; s_preserveHeight=false; }
	else if (!s_teleportWait && s_carTask == CT_NONE && col::available() &&
	         (!col::inWindow(g.x,g.y) || col::nearPending())) s_teleportWait = 300;
}

void faceEntry(float heading) { g.heading = wrap(heading); }

void locoDebug(char* buf, int n) {
	static const char* const k_state[] = { "none", "walk", "run", "sprint" };
	snprintf(buf, n, "mbr %.2f %s %s%s", s_move.moveBlend, k_state[s_move.moveState & 3],
	         pedmove::phaseName(s_move), pad::get().pedWalk ? " WALK" : "");
}

void cycleWeapon(int dir) {
	const int step = dir < 0 ? -1 : 1;
	if (missions::yoloMode()) {
		// Variants share native inventory slots. Materialize only the selected one.
		constexpr int count = sizeof k_weps / sizeof k_weps[0];
		const auto* current = defFor(g.weaponType);
		const int index = current ? int(current - k_weps) : 0;
		const auto& next = k_weps[(index + step + count) % count];
		Slot& slot = s_slots[next.slot];
		if (slot.type != next.type || !slot.total) storeWeapon(&next, YOLO_AMMO);
		equip(next.slot);
		return;
	}
	for (int i = 1; i <= NUM_SLOTS; i++) {
		const int sl = (s_slot + i * step + NUM_SLOTS) % NUM_SLOTS;
		const Slot& s = s_slots[sl];
		const bool usable = sl == 0 || (s.type != WEAPON_UNARMED && (s.melee || s.total > 0));
		if (usable) {
			if (sl != s_slot) equip(sl);
			return;
		}
	}
}

static void nextWeapon() { cycleWeapon(1); }

static void refillClip() {
	Slot& s = s_slots[s_slot];
	if (s.melee || s.clipSize <= 0) return;
	int n = combat_rules::magazine(s.total,s.clipSize);
	s.clip = n;
}

// One shot. Returns false when the gun is empty or mid-reload.
static bool fireOne() {
	Slot& s = s_slots[s_slot];
	if (s.melee) return false;
	if (s_reload > 0) return false;
	if (s.clip <= 0 || s.total <= 0) return false;
	g.fired = true;
	s.clip--;
	s.total--;
	if (s.clip == 0 && s.total > 0) {
		const auto gun=combat_rules::stats(s.type);
		s_reload = gun.load ? combat_rules::reloadTicks(gun,scm_host::rules().playerCombat.fastReload) : 54;
		const aeped::Pos p = pedPos();
		aeweapon::reload(s.type, false, p.x, p.y, p.z);
	}
	syncWeapon();
	return true;
}

// GetButtonSprintResults: 0 at rest, 1 up to the threshold, up to 1.3 at the cap.
static float sprintResults() {
	if (s_moveSpeed <= 0.0f) return 0.0f;
	if (s_moveSpeed <= SP_THRESHOLD) return 1.0f;
	float progress = s_moveSpeed / SP_THRESHOLD - 1.0f;
	if (progress < 0.0f) progress = 0.0f;
	return SP_EXTRA * progress + 1.0f;
}

// ControlButtonSprint(SPRINT_GROUND), minus the unreversed body. A press adds
// SP_TAP (the "run faster" tap). Holding climbs to the threshold and the
// decay keeps it there. Another tap while held pushes past it, up to the cap,
// and that extra bleeds off — so tapping outruns holding.
static float controlSprint(bool held, bool justDown) {
	const auto& controls = scm_host::rules().controls;
	if (controls.neverTired) {
		s_timeCanRun = energyMax();
		s_spent = false;
	}
	if (!controls.sprint) { s_moveSpeed = 0; return 0; }
	const float ts = CAM_TIMESTEP;
	if (justDown) {
		s_moveSpeed += SP_TAP;
		if (s_moveSpeed > SP_CAP) s_moveSpeed = SP_CAP;
	}
	if (held && s_moveSpeed < SP_THRESHOLD) {
		s_moveSpeed += SP_HOLD * ts;
		if (s_moveSpeed > SP_THRESHOLD) s_moveSpeed = SP_THRESHOLD;
	}
	s_moveSpeed -= SP_DECAY * ts;
	if (s_moveSpeed < 0.0f) s_moveSpeed = 0.0f;

	if (s_spent || s_timeCanRun <= 0.0f) {
		if (held) s_moveSpeed = 0.0f;
		return 0.0f;
	}
	if (!(held && s_moveSpeed > 0.0f)) return sprintResults();

	// HandleSprintEnergy(true, 1): one timestep per call, floor at 0.
	if (!controls.neverTired) s_timeCanRun -= ts;
	if (s_timeCanRun <= 0.0f) {
		s_timeCanRun = 0.0f;
		s_spent = true;
		s_moveSpeed = 0.0f;
		return 0.0f;
	}
	return sprintResults();
}

static void recoverEnergy(bool running, bool sprinting) {
	if (sprinting) return;
	const float maxE = energyMax();
	if (s_timeCanRun >= maxE) {
		s_timeCanRun = maxE;
		s_spent = false;
		return;
	}
	// Not sprinting: HandleSprintEnergy adds timestep * rate / 2 (rate 1).
	// A run refills slower, CPlayerPed::ProcessControl's 0.15 branch.
	s_timeCanRun += running ? CAM_TIMESTEP * 0.15f : CAM_TIMESTEP * 0.5f;
	if (s_timeCanRun > maxE) s_timeCanRun = maxE;
	if (s_spent && s_timeCanRun > maxE * 0.4f) s_spent = false;
}

// CStats::UpdateStatsWhenSprinting / WhenRunning. The reaction table is
unsigned clockSeconds() { return s_clockAcc; }   // 60 vblanks per game minute -> 1 vblank = 1 game second
uint32_t gameMinutesPassed() { return s_gameMinutes; }
void advanceDay() {
	sa_clock clock = {g_clockH, g_clockM, g_clockDay, g_clockMonth, (unsigned)g_weekday, s_gameMinutes};
	sa_clock_next_day(&clock);
	g_clockDay = clock.day;
	g_clockMonth = clock.month;
	g_weekday = (int)clock.weekday;
	s_gameMinutes += 1440;
}
float minutesToday() { return (float)(g_clockH * 60 + g_clockM) + (float)s_clockAcc / 60.0f; }
void setClock(unsigned h, unsigned m) { setClock(h, m, 0); }
void setClock(unsigned h, unsigned m, unsigned seconds) {
	g_clockH = h % 24;
	g_clockM = m % 60;
	s_clockAcc = seconds % 60;
}

// CClock::Update. dbg::opts.clockRate scales it (0 = gbFreezeTime).
static void tickClock(uint32_t vblanks) {
	s_clockAcc += vblanks * (uint32_t)dbg::opts.clockRate;
	while (s_clockAcc >= 60) { // 60 vblanks = 1 real second = 1 game minute
		s_clockAcc -= 60;
		sa_clock clock = {g_clockH, g_clockM, g_clockDay, g_clockMonth,
		                  (unsigned)g_weekday, s_gameMinutes};
		const bool hour = sa_clock_next_minute(&clock);
		g_clockH = clock.hour;
		g_clockM = clock.minute;
		g_clockDay = clock.day;
		g_clockMonth = clock.month;
		g_weekday = (int)clock.weekday;
		s_gameMinutes = clock.minutes_passed;
		if (!hour) continue;
		// CPlayerInfo::WorkOutEnergyFromHunger
		auto& hours = g.fitness.hoursHungry;
		if (hours < 65535) ++hours;
		if (hours <= 48) continue;
		if (hours == 49) hud::log("CJ hasn't eaten in %d hours", hours);
		else if (g.fat > 0) setBodyStats(g.fat - 15, g.muscle);
		else if (g.muscle > 0) setBodyStats(g.fat, g.muscle - 15);
		else {
			g.health -= 2.0f;
			if (g.health < 0.0f) g.health = 0.0f;
		}
	}
}

// CCam::Process_FollowPed: the camera swings round only behind a ped that
// walks away from it (or sideways). Stick back = CJ turns to face the camera
// and walks straight at it; the camera keeps its heading and just backs off
// (it is on a string around him), it never spins 180 degrees.
// Decided from the stick, not from CJ's heading: the stick is camera-relative,
// so a camera that turns while CJ is still turning drags the target heading
// with it and he walks in circles. With no stick (stopping) the heading rule
// lets the camera settle behind him unless he ended up facing it.
static bool camFollows(int walkUD, bool hasInput) {
	if (hasInput) return walkUD >= 0;
	return fabsf(wrap(g.heading - s_camYaw)) < 1.9f;
}

static void followCam(float targetYaw) {
	float diff = wrap(targetYaw - s_camYaw);
	const float absDiff = fabsf(diff);
	if (absDiff > 2.6f) {
		if (s_betaSign == 0)
			s_betaSign = (s_betaSpeed < 0.0f || (s_betaSpeed == 0.0f && diff < 0.0f)) ? -1 : 1;
		diff = (float)s_betaSign * absDiff;
	} else if (absDiff < 0.8f) {
		s_betaSign = 0;
	}
	float desired = diff * 0.50f;
	if (desired > 0.35f) desired = 0.35f;
	if (desired < -0.35f) desired = -0.35f;
	const float gap = desired - s_betaSpeed;
	float step = fabsf(gap) * 0.25f * CAM_TIMESTEP;
	if (step > fabsf(gap)) step = fabsf(gap);
	s_betaSpeed += gap > 0.0f ? step : -step;
	s_camYaw = wrap(s_camYaw + fminf(CAM_TIMESTEP, 10.0f) * s_betaSpeed);
}

static void poseOne(const char* name, bool loop, bool extract, bool restart) {
	const cj::Clip c = { name, 1.0f, loop, extract, false, restart, 0.0f };
	cj::pose(&c, 1);
}

static void advanceFireTimers() {
	if (s_reload > 0) {
		--s_reload;
		if (s_reload<=0) {
			s_reload=0;
			refillClip();
			const aeped::Pos p = pedPos();
			aeweapon::reload(s_slots[s_slot].type, true, p.x, p.y, p.z);
		}
	}
	if (s_fireCd > 0) s_fireCd--;
	if (s_firePoseTicks > 0) s_firePoseTicks--;
}

static void updateAction(bool jumpDown, bool attackDown, bool aiming, bool melee,
                         bool moveHeld, bool sprintHeld) {
	advanceFireTimers();

	if (s_action == ACT_PUNCH) {
		// CTaskSimpleFight with melee.dat's UNARMED_1..4: the strike lands at the
		// move's hit frame, a press during the move queues the next one, which
		// starts at the chain frame (FightA_1 -> 2 -> 3, then FightA_G on a fallen target)
		const melee::Info& mv = melee::move(s_fightStyle, s_combo);
		const int t = cj::clipTime(mv.clip);
		if (!s_swung && t >= melee::hitTicks(mv) - 4) {
			s_swung = true;
			aeped::swing(s_slots[s_slot].type, pedPos());
			if (!scm_host::ambientSpeechMuted(-1)) aeped::sayPain(aeped::PAIN_CJ_BOXING, pedPos());
		}
		if (!s_struck && t >= melee::hitTicks(mv)) {
			s_struck = true;
			peds::meleeHit(g.x, g.y, g.z, g.heading, melee::REACH, s_slots[s_slot].type, s_combo, s_fightStyle);
		}
		if (attackDown && melee) s_queued = true;
		const bool ended = t < 0 || cj::clipEnded(mv.clip);
		if (s_queued && melee && s_struck && (t >= melee::chainTicks(mv) || ended)) {
			// Resolve after damage. A queued press during the finisher can now
			// reach the newly fallen victim, even if the press preceded impact.
			const bool down = peds::downedInFront(g.x, g.y, g.z, g.heading, melee::REACH);
			const int next = scm_host::rules().playerCombat.nextMove(s_combo);
			if (down || next >= 0) {
				s_combo = down ? int(melee::MOVE_GROUND) : next;
				s_queued = s_swung = s_struck = false;
				poseOne(melee::move(s_fightStyle, s_combo).clip, false, true, true);
				return;
			}
			s_queued = false;
		}
		if (ended) {
			s_action = ACT_NONE;
		} else {
			poseOne(mv.clip, false, true, false);
		}
		return;
	}
	if (s_action == ACT_BEHIT) {
		if (cj::clipEnded(s_hitClip) || cj::clipPhase(s_hitClip) < 0.0f) {
			s_action = ACT_NONE;
			pedmove::resume(s_move, false);
		} else {
			poseOne(s_hitClip, false, false, false);
		}
		return;
	}
	if (s_action == ACT_DOWN) {
		// on the floor until the knock-down (or floor hit) clip ends + ~1 s
		poseOne(s_hitClip, false, (s_recoveryOp == 0x0673 || s_recoveryOp == 0x06A5), false);
		const bool lying = cj::clipEnded(s_hitClip) || cj::clipPhase(s_hitClip) < 0.0f;
		if (s_recoveryOp) {
			if ((s_recoveryOp==0x0673 && s_downTotal<32) || !lying || !peds::groundElapsed(s_groundTicks, 1)) return;
		}
		if (s_recoveryOp || (lying && ++s_downSteps > 60) || ++s_downTotal > 240) {
			s_action = ACT_GETUP;
			poseOne(s_getupClip, false, false, true);
		}
		return;
	}
	if (s_action == ACT_GETUP) {
		if (cj::clipEnded(s_getupClip) || cj::clipPhase(s_getupClip) < 0.0f) {
			s_recoveryOp = 0;
			s_action = ACT_NONE;
			pedmove::resume(s_move, false);
		} else {
			poseOne(s_getupClip, false, false, false);
		}
		return;
	}
	if (s_action == ACT_LAUNCH) {
		// on the ground (collide() keeps the feet on it): the launch clip's
		// root motion is the take-off step
		if (!cj::clipEnded(s_launchClip) && cj::clipPhase(s_launchClip) >= 0.0f) {
			poseOne(s_launchClip, false, true, false);
			return;
		}
		// CTaskSimpleJump::Launch
		s_jumpVZ = pedmove::JumpSpeed;
		s_jumpVX = -sinf(g.heading) * s_jumpH;
		s_jumpVY = cosf(g.heading) * s_jumpH;
		s_action = ACT_GLIDE;
		s_glideClip = "JUMP_glide";
		poseOne(s_glideClip, true, false, true);
		return;
	}
	if (s_action == ACT_GLIDE) {
		const bool hasPara = g.weaponType == WEAPON_PARACHUTE || s_slots[11].type == WEAPON_PARACHUTE;
		if (hasPara && s_jumpVZ < -1.5f && (jumpDown || attackDown)) {
			s_action = ACT_PARACHUTE;
			s_jumpVX = s_jumpVY = 0.0f;
			s_jumpVZ = -3.2f;
			cj::setVehicleBlock("parachute");
			poseOne("PARA_open", false, false, true);
			return;
		}
		if (s_jumpVZ > -2.5f && moveHeld && tryStartClimb()) return;
		// CTaskSimpleInAir: hold a minimum forward speed while rising
		const float fx = -sinf(g.heading), fy = cosf(g.heading);
		const float fwd = s_jumpVX * fx + s_jumpVY * fy;
		if (!s_scriptLaunch && s_jumpVZ > 0.0f && fwd < JUMP_MIN_RISE_FWD) {
			s_jumpVX += fx * (JUMP_MIN_RISE_FWD - fwd);
			s_jumpVY += fy * (JUMP_MIN_RISE_FWD - fwd);
		}
		// CTaskSimpleInAir: a long fall (-20 m/s) makes CJ yell, once
		if (s_jumpVZ <= -20.0f && !s_saidFall) {
			s_saidFall = true;
			if (!scm_host::ambientSpeechMuted(-1)) aeped::sayPain(aeped::PAIN_CJ_HIGH_FALL, pedPos());
		}
		g.x += s_jumpVX * DT;
		g.y += s_jumpVY * DT;
		const float zPrev = g.z;
		g.z += (s_jumpVZ - (s_scriptLaunch ? 0.f : .5f * pedmove::Gravity * DT)) * DT;
		s_jumpVZ -= pedmove::Gravity * DT;
		s_jumpVX *= JUMP_AIR_DRAG;
		s_jumpVY *= JUMP_AIR_DRAG;
		// the feet crossed a floor on the way down (probe from where they were)
		float fz;
		if (s_jumpVZ < 0.0f && floorAt(zPrev + 0.05f, g.z - 0.01f, fz)) {
			g.z = fz;
			const float vz = s_jumpVZ;
			// DS fall model: only the excess speed of a collapse causes damage.
			if (vz < COLLAPSE_VZ && scm_host::rules().player.allows(scm::EntityRules::Collision))
				takeDamage((COLLAPSE_VZ - vz) * 12.f, -1, scm::Fall);
			s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
			// CTaskComplexInAirAndLand: a running landing with the stick held
			// rolls on with JUMP_land (its root motion is the follow-through);
			// anything else plants with FALL_land, a long fall collapses
			const bool runLand = pedmove::runningLanding(s_move.moveBlend,moveHeld);
			s_landClip = vz < COLLAPSE_VZ ? "FALL_collapse" : runLand ? "JUMP_land" : "FALL_land";
			s_landSpeed = pedmove::landingRate(runLand && vz>=COLLAPSE_VZ,sprintHeld);
			s_action = ACT_LAND;
			s_saidFall = false;
			// AE_PED_COLLAPSE_AFTER_FALL / AE_PED_LAND_ON_FEET_AFTER_FALL
			aeped::landing(vz < COLLAPSE_VZ, s_surface, pedPos());
			poseOne(s_landClip, false, true, true);
		} else {
			poseOne(s_glideClip, true, false, false);
		}
		return;
	}
	if (s_action == ACT_LAND) {
		if (cj::clipEnded(s_landClip) || cj::clipPhase(s_landClip) < 0.0f) {
			s_action = ACT_NONE;
			s_landSpeed = 1;
			// back to locomotion with the move blend the jump started with
			pedmove::resume(s_move, moveHeld);
		} else {
			poseOne(s_landClip, false, true, false);
		}
		return;
	}

	if (jumpDown && !aiming) {
		if (s_crouching) { s_crouching = false; return; }
		if (tryStartClimb()) return;
		// StartLaunchAnim: the foot that is down picks launch / launch_R
		// (moving cycle phase + 0.367), and the run/sprint blend sets the
		// horizontal speed Launch() will give
		const cj::Motion mo = cj::motion();
		const pedmove::Cycle c = pedmove::dominantCycle(s_move);
		const char* cyc = c == pedmove::CYCLE_SPRINT ? mo.sprint : c == pedmove::CYCLE_RUN ? mo.run : mo.walk;
		float ph = pedmove::cycleWeight(s_move, c) > 0.3f ? cj::clipPhase(cyc) : -1.0f;
		s_launchClip = pedmove::launchRight(ph) ? "JUMP_launch_R" : "JUMP_launch";
		const float wSprint = pedmove::cycleWeight(s_move, pedmove::CYCLE_SPRINT);
		const float wRun = pedmove::cycleWeight(s_move, pedmove::CYCLE_RUN);
		if (wSprint > 0.0f) s_jumpH = JUMP_H_RUN + (JUMP_H_SPRINT - JUMP_H_RUN) * wSprint;
		else if (wRun > 0.0f) s_jumpH = JUMP_H_STAND + (JUMP_H_RUN - JUMP_H_STAND) * wRun;
		else s_jumpH = JUMP_H_STAND;
		s_action = ACT_LAUNCH;
		poseOne(s_launchClip, false, true, true);
		return;
	}
	if (attackDown && melee) {
		// a ped on the floor in front gets the kick (AGROUND), else the combo starts
		s_action = ACT_PUNCH;
		s_fightStyle = s_slots[s_slot].type == WEAPON_UNARMED ?
		               animstore::readyFightStyle(scm_host::rules().playerCombat.style) : 0;
		s_combo = peds::downedInFront(g.x, g.y, g.z, g.heading, melee::REACH) ? int(melee::MOVE_GROUND) : scm_host::rules().playerCombat.firstMove();
		s_queued = s_swung = s_struck = false;
		poseOne(melee::move(s_fightStyle, s_combo).clip, false, true, true);
	}
}

// CPed::PlayFootSteps: a step when the leading walk / run / sprint cycle
// passes 1/15 of its length (one foot) and 1/2 + 1/15 (the other), once the
// cycles carry more than half the blend. Volume / pitch by the move state.
static void playFootSteps(const char* duckClip) {
	const float w = pedmove::cycleWeight(s_move, pedmove::CYCLE_WALK) + pedmove::cycleWeight(s_move, pedmove::CYCLE_RUN) +
	                pedmove::cycleWeight(s_move, pedmove::CYCLE_SPRINT);
	const cj::Motion mo = cj::motion();
	const pedmove::Cycle c = duckClip ? pedmove::CYCLE_WALK : pedmove::dominantCycle(s_move);
	const char* cyc = duckClip ? duckClip : c == pedmove::CYCLE_SPRINT ? mo.sprint : c == pedmove::CYCLE_RUN ? mo.run : mo.walk;
	const float ph = duckClip || w > 0.5f ? cj::clipPhase(cyc) : -1.0f;
	static const char* previousDuck;
	if (duckClip!=previousDuck) s_footPhase=-1.f;
	previousDuck=duckClip;
	const int duration=duckClip ? cj::clipDuration(duckClip) : 0;
	const float prev = s_footPhase;
	s_footPhase = ph;
	const unsigned contacts=pedmove::contacts(prev,ph,1.f,duration>0 ? pedmove::DuckStepDelay*60/duration : 0.f);
	const float vol = c == pedmove::CYCLE_SPRINT ? 0.0f : c == pedmove::CYCLE_RUN ? -6.0f : -12.0f;
	const float speed = c == pedmove::CYCLE_SPRINT ? 1.2f : c == pedmove::CYCLE_RUN ? 1.1f : 0.9f;
	const bool left=contacts&1, right=contacts&2;
	if (left || right) peds::hearFootstep(c==pedmove::CYCLE_WALK ? 3.f : c==pedmove::CYCLE_RUN ? 7.f : 10.f);
	if (left) aeped::footstep(true, vol, speed, s_surface, pedPos());
	if (right) aeped::footstep(false, vol, speed, s_surface, pedPos());
}

static void updateBreath(bool submerged) {
	if (submerged && scm_host::rules().player.canDrown()) {
		g.breath = fmaxf(0.0f, g.breath - 10.0f * DT);
		if (g.breath <= 0.0f) takeDamage(12.0f * DT, -1, scm::Drowning);
	} else if (g.breath < g.maxBreath) {
		g.breath = fminf(g.maxBreath, g.breath + 18.0f * DT);
	}
}

// CTaskSimpleJetPack reduced to direct flight with collision and ground clearance.
static void jetpackStep(const input::State& in) {
	const auto& pd=pad::get();
	g.aiming=false;
	g.speed=0;
	if (pd.walkLR || pd.walkUD) {
		const float wish=wrap(s_camYaw+trig::atan2(-(float)pd.walkLR,(float)pd.walkUD));
		pedmove::turn(g.heading,wish,DT,false);
		float sn,cs;
		trig::sincos(wish,sn,cs);
		g.speed=6.f;
		g.x-=sn*g.speed*DT;
		g.y+=cs*g.speed*DT;
	}
	const float dz=(in.held & input::JUMP) ? 4.f : (in.held & input::PRIMARY) ? -4.f : 0.f;
	g.z+=dz*DT;
	float z;
	if (floorAt(g.z+.5f,g.z-.35f,z) && g.z<z+.25f) g.z=z+.25f;
	if (col::available() && !scm_host::rules().playerCombat.noCollision) col::pushSphere(g.x,g.y,g.z+1.f,col::PED_RADIUS, scm_host::rules().playerCombat.ignoredObject, contacts::Player);
	poseOne("JUMP_glide",true,false,false);
	cj::advance(1);
}

static int vehicleLock(bool heat,float& x,float& y,float& z,float& hp) {
	float sn,cs;
	trig::sincos(s_camYaw,sn,cs);
	float best=25.f*25.f;
	int found=-1;
	for (int i=0;i<veh::MAX;++i) {
		const auto* v=veh::get(i);
		if (!v || !v->targeting.eligible(heat) || !v->inArea(world::area()) || !v->scriptAlpha ||
		    v->status==veh::STATUS_WRECKED || v->health<=0) continue;
		const float dx=v->pos[0]-g.x,dy=v->pos[1]-g.y,dz=v->pos[2]-g.z;
		const float d=dx*dx+dy*dy+dz*dz,forward=dy*cs-dx*sn;
		if (d>=best || forward<=0 || forward*forward<.8f*d) continue;
		best=d;
		x=v->pos[0]; y=v->pos[1]; z=v->pos[2]; hp=fminf(1,v->health*.001f);
		found=i;
	}
	return found;
}

static int objectLock(float& x,float& y,float& z,float& hp) {
	float sn,cs;
	trig::sincos(s_camYaw,sn,cs);
	float best=25.f*25.f;
	int found=0;
	const auto& slots=scm_host::host().objects.slots;
	for (const auto& o : slots) {
		if (!o.used || !o.targetable || !o.visible || o.area!=world::area() || o.health<=0) continue;
		const float dx=o.pos[0]-g.x, dy=o.pos[1]-g.y, dz=o.pos[2]-g.z;
		const float d=dx*dx+dy*dy+dz*dz, forward=dy*cs-dx*sn;
		if (d>=best || forward<=0 || forward*forward<.8f*d) continue;
		best=d;
		x=o.pos[0]; y=o.pos[1]; z=o.pos[2]; hp=1.f;
		found=int(&o-slots)+1;
	}
	return found;
}

static void updateMove(const input::State& in) {
	const pad::Pad& pd = pad::get();
	const bool inAction = s_action != ACT_NONE;
	const auto& controls = scm_host::rules().controls;

	g.aiming = pd.target && !inAction && !g.inVehicle;
	if (pd.nextWeaponJustDown) {
		auto& groups = scm_host::vm().groups();
		if (pd.target && groups.entries[0].size()) {
			if (groups.toggleWait()) sfx::select_();
		} else if (controls.cycle) nextWeapon();
	}
	const Slot& wep = s_slots[s_slot];
	const bool fists = wep.type == WEAPON_UNARMED;
	const bool melee = wep.melee || fists;
	const bool fistAim = fists && pd.target && !g.inVehicle && (!inAction || s_action == ACT_PUNCH);
	const int stance = fistAim && !inAction ? animstore::readyFightStyle(scm_host::rules().playerCombat.style) : 0;
	if (!g.aiming && !fistAim && s_lock.active()) clearAimLock();

	// Touch is the mouse: a drag orbits the camera, it does not steer CJ.
	bool looking = false;
	// on the debug screen the touch panel drives the debug UI, not the camera
	if (in.touching && hud::screen() == hud::Screen::GAME) {
		if (s_camDrag) {
			s_camYaw = wrap(s_camYaw + (float)(in.touchX - s_lastTx) * 0.012f * FrontEndMenuManager.m_touchSensitivity);
			s_camPitch += (float)(in.touchY - s_lastTy) * (FrontEndMenuManager.m_bInvertMouseY ? -0.010f : 0.010f) * FrontEndMenuManager.m_touchSensitivity;
		}
		s_lastTx = in.touchX;
		s_lastTy = in.touchY;
		s_camDrag = true;
		looking = true;
	} else {
		s_camDrag = false;
	}
	if (s_camPitch < -0.45f) s_camPitch = -0.45f;
	if (s_camPitch > 1.05f) s_camPitch = 1.05f;

	float goalX=0,goalY=0;
	const int goalMode=inAction ? 0 : scm_host::playerWalk(goalX,goalY);
	const bool hasMoveInput = goalMode || pd.walkLR || pd.walkUD;

	if (s_action == ACT_BUSTED) {
		poseOne("handsup", true, false, false);
		cj::advance(1);
		g.speed = 0.0f;
		return;
	}
	if (s_action == ACT_CLIMB) {
		s_footPhase = -1.0f;
		s_climbTicks++;
		cj::advance(1);
		const int total = s_climbHigh ? 36 : 22;
		if (s_climbHigh && s_climbTicks == 18) poseOne("CLIMB_Stand", false, false, true);
		const float t = (float)s_climbTicks / (float)total;
		if (t >= 1.0f) {
			g.x = s_climbTarget[0];
			g.y = s_climbTarget[1];
			g.z = s_climbTarget[2];
			s_action = ACT_NONE;
			pedmove::resume(s_move, hasMoveInput);
		} else if (s_climbHigh && t < 0.5f) {
			// Pull up along wall face first
			const float u = t * 2.0f;
			g.x = s_climbStart[0] + (s_climbTarget[0] - s_climbStart[0]) * (u * 0.25f);
			g.y = s_climbStart[1] + (s_climbTarget[1] - s_climbStart[1]) * (u * 0.25f);
			g.z = s_climbStart[2] + (s_climbTarget[2] - 0.5f - s_climbStart[2]) * u;
		} else {
			// Vault / stand onto ledge
			const float u = s_climbHigh ? (t - 0.5f) * 2.0f : t;
			const float bx = s_climbHigh ? s_climbStart[0] + (s_climbTarget[0] - s_climbStart[0]) * 0.25f : s_climbStart[0];
			const float by = s_climbHigh ? s_climbStart[1] + (s_climbTarget[1] - s_climbStart[1]) * 0.25f : s_climbStart[1];
			const float bz = s_climbHigh ? s_climbTarget[2] - 0.5f : s_climbStart[2];
			g.x = bx + (s_climbTarget[0] - bx) * u;
			g.y = by + (s_climbTarget[1] - by) * u;
			g.z = bz + (s_climbTarget[2] - bz) * u;
		}
		g.speed = 1.5f;
		return;
	}
	if (s_action == ACT_ROLL) {
		s_footPhase = -1.0f;
		s_rollTicks++;
		float s, c;
		trig::sincos(g.heading, s, c);
		// Sideways roll along right axis (cos h, sin h)
		g.x += c * s_rollDir * 4.2f * DT;
		g.y += s * s_rollDir * 4.2f * DT;
		g.speed = 4.2f;
		cj::advance(1);
		if (s_rollTicks >= 22) {
			s_action = ACT_NONE;
			pedmove::resume(s_move, hasMoveInput);
		}
		return;
	}
	if (s_action == ACT_PARACHUTE) {
		s_footPhase = -1.0f;
		if (pd.walkLR) g.heading = wrap(g.heading - (float)pd.walkLR * (1.0f / 128.0f) * 1.4f * DT);
		float s, c;
		trig::sincos(g.heading, s, c);
		const float glideSpd = pd.walkUD > 0 ? 8.5f : pd.walkUD < 0 ? 3.5f : 6.2f;
		const float sinkSpd = pd.walkUD > 0 ? -4.5f : -2.6f;
		g.x -= s * glideSpd * DT;
		g.y += c * glideSpd * DT;
		g.z += sinkSpd * DT;
		g.speed = glideSpd;
		const char* pc = pd.walkLR < 0 ? "PARA_steerL" : pd.walkLR > 0 ? "PARA_steerR" : "PARA_float";
		if (cj::clipEnded("PARA_open") || cj::clipPhase("PARA_open") < 0.0f)
			poseOne(pc, true, false, false);
		cj::advance(1);
		if (FrontEndMenuManager.m_cameraFollowDpad && !looking) followCam(g.heading);
		float gz;
		if (floorAt(g.z + 1.2f, g.z - 0.35f, gz)) {
			g.z = gz;
			exitSwim();
			s_landClip = "JUMP_land";
			s_action = ACT_LAND;
			poseOne(s_landClip, false, true, true);
		}
		return;
	}
	if (s_action == ACT_SWIM) {
		if (controls.jump && pd.jumpJustDown && !s_diving && tryStartClimb()) return;
		const int scripted=scm_host::vm().scriptedSwim(1);
		if (scripted>=0) {
			s_swimState=scripted;
			updateBreath(s_diving);
			const int scale=scm_host::rules().playerCombat.swimScale();
			g.speed=2.f*scale/256.f;
			poseOne(scripted==0 ? "Swim_Tread" : scripted==5 ? "Swim_Glide" : scripted>=3 ? "Swim_Under" :
			        scripted==2 ? "SWIM_crawl" : "Swim_Breast",true,false,false);
			s_swimFraction+=scale ? scale : 256;
			cj::advance(s_swimFraction>>8);
			s_swimFraction&=255;
			return;
		}
		const bool surfacing=s_diving && pd.attackJustDown;
		const bool diveStart=pd.attackJustDown && !s_diving;
		if (pd.attackJustDown) {
			s_diving = !s_diving;
			if (s_diving) {
				g.z -= 0.7f;
				poseOne("Swim_Dive_Under", false, false, true);
			}
		}
		s_footPhase = -1.0f;
		updateBreath(s_diving);
		s_swimState=surfacing ? 5 : diveStart ? 3 : s_diving ? 4 : !hasMoveInput ? 0 : pd.sprint ? 2 : 1;
		const int rate=scm_host::rules().playerCombat.swimScale();
		const float swimSpeed=rate/256.f;
		if (s_diving) {
			if (in.held & input::PRIMARY) g.z -= 1.8f * DT * swimSpeed;
			if (in.held & input::JUMP) g.z += 2.4f * DT * swimSpeed;
		}
		if (hasMoveInput) {
			const float ix = (float)pd.walkLR, iy = (float)pd.walkUD;
			const float wish = wrap(s_camYaw + trig::atan2(-ix, iy));
			pedmove::turn(g.heading, wish, DT, false);
			const bool fast = pd.sprint;
			const float spd = swimSpeed*(s_diving ? (fast ? 3.8f : 2.6f) : (fast ? 4.8f : 2.8f));
			float s, c;
			trig::sincos(g.heading, s, c);
			g.x -= s * spd * DT;
			g.y += c * spd * DT;
			g.speed = spd;
			poseOne(s_diving ? "Swim_Under" : (fast ? "SWIM_crawl" : "Swim_Breast"), true, false, false);
		} else {
			g.speed = 0.0f;
			poseOne(s_diving ? "Swim_Glide" : "Swim_Tread", true, false, false);
		}
		s_swimFraction+=hasMoveInput ? rate : 256;
		cj::advance(s_swimFraction>>8);
		s_swimFraction&=255;
		if (FrontEndMenuManager.m_cameraFollowDpad && !looking && camFollows(pd.walkUD, hasMoveInput))
			followCam(g.heading);
		return;
	}

	// PlayerControlZelda: stick -> move blend + aiming rotation. Aiming owns
	// the ped (no blend). During a jump/punch PlayerControlZelda does not run
	// at all: the move blend is frozen (the landing picks its clip from it and
	// the run resumes at it) and the heading stays put (no air steering).
	bool moving = false;
	if (!inAction) {
		pedmove::Input mi = { (float)pd.walkLR, (float)pd.walkUD, pd.pedWalk, !g.aiming, s_camYaw };
		if (goalMode) {
			const float scale=128.f/math_backend::squareRoot(goalX*goalX+goalY*goalY);
			mi={goalX*scale,goalY*scale,goalMode==4,true,0.f};
		}
		float wish = g.heading;
		moving = pedmove::control(s_move, mi, CAM_TIMESTEP, wish);
		if (moving) pedmove::turn(g.heading, wish+scm_host::rules().playerCombat.sway(timing::vblanks()), DT, false);
		else if (g.aiming && !fists) pedmove::turn(g.heading, s_camYaw, DT, true);
	}

	// sprint keeps its pace through a jump while the button stays held
	const bool sprintable = (moving || (inAction && hasMoveInput)) && !g.aiming;
	const bool wantSprint = sprintable && (goalMode>=7 || pd.sprint);
	const bool tapSprint = sprintable && pd.sprintJustDown;
	const float sprintR = controlSprint(wantSprint, tapSprint);
	const bool sprinting = sprintR >= 1.0f;

	recoverEnergy(moving && !sprinting && s_move.moveBlend > 1.0f, sprinting);
	g.sprint = s_timeCanRun <= 0.0f ? 0.0f : s_timeCanRun * 100.0f / energyMax();
	if (g.sprint > 100.0f) g.sprint = 100.0f;

	// Aiming + Jump: combat roll left/right or toggle crouch!
	const bool canDuck=!scm_host::rules().playerCombat.noDuck;
	const bool toggleDuck=controls.duck && canDuck && g.aiming && !inAction && pd.jumpJustDown;
	if (toggleDuck) {
		if (pd.walkLR != 0) {
			clearAimLock();
			s_action = ACT_ROLL;
			s_rollDir = pd.walkLR > 0 ? 1.0f : -1.0f;
			s_rollTicks = 0;
			pedmove::suspend(s_move);
			poseOne(pd.walkLR > 0 ? "Crouch_Roll_R" : "Crouch_Roll_L", false, false, true);
			return;
		}
	}
	s_crouching=pedmove::crouch(s_crouching,toggleDuck,canDuck,wantSprint,false);

	// Keep the unarmed target through CTaskSimpleFight, including chained punches.
	const int previousPed = fistAim ? s_lock.ped : -1;
	s_lock={};
	if (fistAim || (g.aiming && !melee && wep.type != WEAPON_SNIPERRIFLE)) {
		float lx = 0, ly = 0, lz = 0, lhp = 1.0f;
		const bool heat=wep.type==WEAPON_RLAUNCHER_HS || wep.type==WEAPON_SATCHEL;
		if (!heat) {
			s_lock.ped=peds::findLockTarget(g.x,g.y,g.z,s_camYaw,fists,lx,ly,lz,lhp,previousPed);
			if (!fists && s_lock.ped<0) s_lock.object=objectLock(lx,ly,lz,lhp);
		}
		if (!fists && !s_lock.active()) s_lock.vehicle=vehicleLock(heat,lx,ly,lz,lhp);
		if (s_lock.active()) {
			s_lockPos[0] = lx; s_lockPos[1] = ly; s_lockPos[2] = lz;
			const float wantH = wrap(trig::atan2(-(lx - g.x), ly - g.y));
			pedmove::turn(g.heading, wantH, DT, true);
			weaponmodel::setLockTarget(true, lx, ly, lz, lhp);
		}
	}
	if (!s_lock.active()) {
		if (fistAim && !inAction) pedmove::turn(g.heading, s_camYaw, DT, true);
		weaponmodel::setLockTarget(false, 0, 0, 0, 0);
	}

	if (controls.fire && !melee && !inAction && wep.type != WEAPON_CAMERA) {
		const bool trigger = wep.automatic ? pd.attack : pd.attackJustDown;
		const auto stats=combat_rules::stats(wep.type);
		const int gap = stats.interval ? stats.interval
		              : wep.type == WEAPON_SPRAYCAN || wep.type == WEAPON_EXTINGUISHER ? 3
		              : wep.type == WEAPON_GRENADE || wep.type == WEAPON_MOLOTOV ? 32
		              : wep.automatic ? 5 : 16;
		if (trigger && !s_fireCd && wep.type==WEAPON_DETONATOR) {
			scm_host::vm().useDetonator();
			s_fireCd=16;
		} else if (trigger && !s_fireCd && wep.type==WEAPON_SATCHEL) {
			auto& effects=scm_host::vm().effects;
			if (wep.clip>0 && wep.total>0 && !s_reload &&
			    effects.addCharge(g.x,g.y,g.z,s_lock.vehicle,world::area())) {
				fireOne();
				s_fireCd=16;
				giveWeapon(WEAPON_DETONATOR,1);
			}
		} else if (trigger && s_fireCd == 0 && fireOne()) {
			s_fireCd = gap;
			if ((wep.type >= WEAPON_PISTOL && wep.type <= WEAPON_MINIGUN) ||
			    wep.type == WEAPON_SPRAYCAN || wep.type == WEAPON_EXTINGUISHER)
				s_firePoseTicks = 15;
			const aeped::Pos p = pedPos();
			aeweapon::fire(wep.type, p.x, p.y, p.z);   // CAEWeaponAudioEntity::WeaponFire
			const float pitch = s_camPitch - 0.25f, cp = cosf(pitch);
			const float sn = sinf(g.heading), cs = cosf(g.heading);
			const float muzzleZ = s_crouching ? 0.92f : 1.32f;
			const float a[3] = { g.x - sn * 0.45f + cs * 0.15f, g.y + cs * 0.45f + sn * 0.15f, g.z + muzzleZ };
			float dir[3] = { -sn * cp, cs * cp, -sinf(pitch) };
			if (s_lock.active()) {
				const float dx = s_lockPos[0] - a[0], dy = s_lockPos[1] - a[1], dz = s_lockPos[2] - a[2];
				const float dl = sqrtf(dx * dx + dy * dy + dz * dz);
				if (dl > 0.2f) { dir[0] = dx / dl; dir[1] = dy / dl; dir[2] = dz / dl; }
			}
			if (wep.type == WEAPON_GRENADE || wep.type == WEAPON_TEARGAS || wep.type == WEAPON_MOLOTOV) {
				const float v[3] = { dir[0] * 14.0f, dir[1] * 14.0f, dir[2] * 10.0f + 6.5f };
				weaponmodel::spawnProjectile(wep.type == WEAPON_MOLOTOV ? weaponmodel::PROJ_MOLOTOV : weaponmodel::PROJ_GRENADE, a, v, wep.type);
				peds::gunShot(g.x, g.y, g.z);
			} else if (wep.type == WEAPON_RLAUNCHER || wep.type == WEAPON_RLAUNCHER_HS) {
				const float v[3] = { dir[0] * 34.0f, dir[1] * 34.0f, dir[2] * 34.0f };
				weaponmodel::spawnProjectile(weaponmodel::PROJ_ROCKET, a, v, wep.type);
				peds::gunShot(g.x, g.y, g.z);
			} else if (wep.type == WEAPON_FLAMETHROWER || wep.type == WEAPON_SPRAYCAN || wep.type == WEAPON_EXTINGUISHER) {
				weaponmodel::addSpray(a, dir, wep.type);
			} else {
				const bool shotgun = wep.type == WEAPON_SHOTGUN || wep.type == WEAPON_SAWNOFF || wep.type == WEAPON_SPAS12;
				const int pellets = shotgun ? 4 : 1;
				static const float k_sp[4][2] = { { 0.0f, 0.0f }, { 0.045f, 0.02f }, { -0.045f, 0.015f }, { 0.0f, -0.035f } };
				for (int pi = 0; pi < pellets; pi++) {
					float ddx = dir[0] + cs * k_sp[pi][0], ddy = dir[1] + sn * k_sp[pi][0], ddz = dir[2] + k_sp[pi][1];
					const float range = stats.range ? float(stats.range) : 45.f;
					float b[3] = { a[0] + ddx * range, a[1] + ddy * range, a[2] + ddz * range };
					col::Hit h;
					bool hitWall = false;
					if (col::castSegment(a, b, h)) {
						hitWall = true;
						for (int k = 0; k < 3; k++) b[k] = a[k] + (b[k] - a[k]) * h.t;
					}
					const bool hitPed = peds::bulletHit(a, b, wep.type);
					const bool hitVeh = veh::bulletHit(a, b, shotgun ? 18.0f : 25.0f, wep.type);
					if (hitWall && !h.object && !hitPed && !hitVeh) scm_host::vm().buildingHit(h.model);
					if (hitWall && h.object && !hitPed && !hitVeh) {
						if (auto* o = scm_host::host().objects.get(h.object))
							o->hit(shotgun ? 18 : 25, scm::EntityRules::Bullet, wep.type, true);
					}
					weaponmodel::addTracer(a, b, hitWall || hitPed || hitVeh, pi == 0);
				}
				peds::gunShot(g.x, g.y, g.z);      // CEventGunShot
			}
		}
	}

	// X and A also deploy a parachute in free fall.
	const bool falling = s_action == ACT_GLIDE;
	updateAction((controls.jump || falling) && pd.jumpJustDown && !g.aiming,
	             (controls.fire || falling) && pd.attackJustDown, g.aiming, melee, hasMoveInput,
	             pd.sprint && sprinting);
	if (s_action != ACT_NONE) {
		s_footPhase = -1.0f;   // bIsInTheAir / an action owns the legs: no steps
		cj::advance(s_action == ACT_LAND ? s_landSpeed : 1);
		float mx, my;
		cj::rootDelta(mx, my);
		float s, c;
		trig::sincos(g.heading, s, c);
		if (s_action == ACT_DOWN && s_recoveryOp == 0x0673) {
			mx = 0.f;
			my = peds::evadeStep(s_downTotal,1,true);
			if (s_downTotal<32) ++s_downTotal;
		}
		if (s_action == ACT_PUNCH) {
			// Keep the planted foot still and stop authored lunges at contact.
			if (s_combo == melee::MOVE_GROUND) mx = my = 0.f;
			else if (my > 0.f) my = peds::meleeAdvance(g.x, g.y, g.z, -s, c, my);
		}
		const float wx = mx * c - my * s;
		const float wy = mx * s + my * c;
		g.x += wx;
		g.y += wy;
		s_stepVX = wx / DT;
		s_stepVY = wy / DT;
		// Jump displacement is physics-driven (not root motion), so retain it
		// in the speed snapshot the radar uses while CJ is airborne. Only the
		// glide still integrates s_jumpVX; the launch's carry is root motion.
		const float vx = wx / DT + (s_action == ACT_GLIDE ? s_jumpVX : 0.0f);
		const float vy = wy / DT + (s_action == ACT_GLIDE ? s_jumpVY : 0.0f);
		g.speed = math_backend::squareRoot(vx * vx + vy * vy);
		if (FrontEndMenuManager.m_cameraFollowDpad && !looking && !g.aiming &&
		    camFollows(pd.walkUD, hasMoveInput)) followCam(g.heading);
		else { s_betaSpeed = 0.0f; s_betaSign = 0; }
		return;
	}

	// Free fire uses the aim clips without enabling lock-on or changing camera controls.
	const bool gunPose = g.aiming || (s_firePoseTicks && !melee);
	const char* duckClip=nullptr;
	if (s_crouching) {
		pedmove::suspend(s_move);
		const char* pose = hasMoveInput ? (pd.walkUD < 0 ? "GunCrouchBwd" : "GunCrouchFwd") : "WEAPON_crouch";
		if (hasMoveInput) duckClip=pose;
		poseOne(pose, true, hasMoveInput, false);
	} else if (!gunPose) {
		pedmove::setRealMoveAnim(s_move, cj::motion(), sprinting, s_spent, DT, k_cjPose);
	} else {
		pedmove::suspend(s_move);
		g.blocking = fists && pd.sprint && controls.fire;
		const char* pose = melee ? "FIGHTIDLE" : "IDLE_armed";
		if (g.blocking) pose = melee::guard(stance);
		else if (!hasMoveInput && stance) {
			static const char* const idle[] = {"FIGHTIDLE", "FightB_IDLE", "FightC_IDLE", "FightD_IDLE"};
			pose = idle[stance];
		} else if (hasMoveInput) {
			// Stick relative to the aim heading: forward / back / strafe
			// (ControlGunMove / the fight shuffle).
			const float ix = pd.walkLR / 128.0f, iy = pd.walkUD / 128.0f;
			float s, c, camS, camC;
			trig::sincos(g.heading, s, c);
			trig::sincos(s_camYaw, camS, camC);
			const float fx = -s, fy = c;
			const float rx = c, ry = s;
			const float dx = -camS * iy + camC * ix;
			const float dy = camC * iy + camS * ix;
			const float fwd = dx * fx + dy * fy;
			const float side = dx * rx + dy * ry;
			if (melee) {
				if (fabsf(side) > fabsf(fwd)) pose = side > 0.0f ? "FightSh_Right" : "FightSh_Left";
				else pose = fwd >= 0.0f ? "FightSh_FWD" : "FightSh_BWD";
			} else {
				if (fabsf(side) > fabsf(fwd)) pose = side > 0.0f ? "GunMove_R" : "GunMove_L";
				else pose = fwd >= 0.0f ? "GunMove_FWD" : "GunMove_BWD";
			}
		} else if (!melee) {
			pose = "Gun_stand";
		}
		// The aim shuffles and FIGHTIDLE all carry CAN_EXTRACT_VELOCITY; the
		// gun idles (Gun_stand / IDLE_armed) do not.
		poseOne(pose, true, hasMoveInput || melee, false);
	}

	cj::advance(1);
	if (duckClip || !gunPose) playFootSteps(duckClip);
	else s_footPhase = -1.0f;
	float mx, my;
	cj::rootDelta(mx, my);
	if (sprinting && sprintR > 1.0f) {
		mx *= sprintR;
		my *= sprintR;
	}
	mx *= dbg::opts.playerSpeedQ * 0.25f;
	my *= dbg::opts.playerSpeedQ * 0.25f;
	float s, c;
	trig::sincos(g.heading, s, c);
	const float wx = mx * c - my * s;
	const float wy = mx * s + my * c;
	g.x += wx;
	g.y += wy;
	g.speed = math_backend::squareRoot(wx * wx + wy * wy) / DT;
	s_stepVX = wx / DT;
	s_stepVY = wy / DT;

	// keyboard-mode camera: swings back behind CJ while he moves (or is
	// still finishing a start/stop) unless the player is looking around
	if (FrontEndMenuManager.m_cameraFollowDpad && !looking && !g.aiming &&
	    (moving || s_move.phase != 0) && camFollows(pd.walkUD, hasMoveInput))
		followCam(g.heading);
	else { s_betaSpeed = 0.0f; s_betaSign = 0; }
}

// CTaskComplexInAirAndLand from a walk off a ledge: the glide physics with
// the step's velocity and FALL_fall.
static void startFall() {
	s_action = ACT_GLIDE;
	s_saidFall = false;
	s_jumpVX = s_stepVX;
	s_jumpVY = s_stepVY;
	s_jumpVZ = 0.0f;
	s_glideClip = "FALL_fall";
	poseOne(s_glideClip, true, false, true);
}

int swimState() { return isSwimming() ? s_swimState : 0; }
void scriptVelocity(float* out) { s_step.velocity(DT,out); }

void setScriptVelocity(const float* v) {
	if (s_carTask!=CT_NONE || g.health<=0 || scm_host::rules().playerFrozen) return;
	if (v[2] || s_action==ACT_GLIDE) {
		if (s_action==ACT_SWIM || s_action==ACT_PARACHUTE) exitSwim();
		if (s_action!=ACT_GLIDE) startFall();
		s_jumpVX=v[0]; s_jumpVY=v[1]; s_jumpVZ=v[2];
		s_scriptLaunch=true;
	}
	s_step.set(v,DT);
	if (s_action==ACT_GLIDE) s_step.slideX=s_step.slideY=0;
}

// After every step: walls, then the feet (the glide lands by itself).
static void collide() {
	if (s_action == ACT_CLIMB || s_action == ACT_BUSTED || s_action == ACT_PARACHUTE) return;
	const bool solid = !scm_host::rules().playerCombat.noCollision;
	if (solid && physics())
		for (const float hz : col::PED_SPHERE_Z) col::pushSphere(g.x, g.y, g.z + hz, col::PED_RADIUS, scm_host::rules().playerCombat.ignoredObject, contacts::Player);
	// hit by a moving vehicle: knocked back and hurt (CPed::KillPedWithCar, reduced)
	veh::PedHit hit{};
	hit.id = -1;
	if (solid) veh::pushPed(g.x, g.y, g.z + 1.0f, col::PED_RADIUS, vehicleId(), &hit, contacts::Player);
	static uint32_t s_lastHit;
	if (hit.id >= 0 && hit.speed > 0.08f && timing::vblanks() - s_lastHit > 30 &&
	    scm_host::rules().player.allows(scm::EntityRules::Collision)) {
		s_lastHit = timing::vblanks();
		hitByVehicle(hit.vx * 60.0f, hit.vy * 60.0f, hit.speed * 120.0f, hit.id);
		veh::pedHitSound(hit.id, g.x, g.y, g.z);
	}
	if (solid) peds::pushPlayer(g.x, g.y, g.z, col::PED_RADIUS);
	// Water surface buoyancy / swimming transition (CTaskSimpleSwim-lite)
	if (world::area() == 0 && s_action != ACT_DEAD) {
		float wz = 0.0f;
		if (water::levelAt(g.x, g.y, wz)) {
			if (s_action == ACT_SWIM) {
				if (scm_host::vm().scriptedSwim(1)>=0) return;
				float z;
				if (!s_diving && floorAt(g.z + 1.4f, g.z - 0.5f, z) && z >= wz - 1.0f) {
					g.z = z;
					exitSwim();
					return;
				}
				if (s_diving) {
					if (g.z >= wz - 1.35f) { s_swimState=5; s_diving = false; g.z = wz - 1.25f; }
					else if (floorAt(g.z + 1.0f, g.z - 0.4f, z) && g.z < z) g.z = z;
				} else {
					g.z = wz - 1.25f;
				}
				return;
			}
			if (wz > g.z + 1.15f) {
				enterSwim(wz);
				return;
			}
		} else if (s_action == ACT_SWIM) {
			exitSwim();
		}
	}
	if (s_action == ACT_GLIDE) return;
	float z;
	if (floorAt(g.z + STEP_UP, g.z - SNAP_DOWN, z)) {
		// steps up ease in over a few frames, slopes and steps down snap
		g.z = z > g.z + 0.02f ? g.z + (z - g.z) * 0.5f : z;
		return;
	}
	if (physics() && col::nearPending()) return;   // the floor may still be streaming: hold
	if (floorAt(g.z + STEP_UP, g.z - FALL_PROBE, z)) {
		startFall();
		return;
	}
	// nothing below at all: under the map (teleport, respawn): back on top
	if (floorAt(g.z + 60.0f, g.z, z)) g.z = z;
}

// CCam::Process_FollowPed's line of sight: CJ's head -> the eye. A wall in
// between pulls the camera in at once; it eases back out when clear.
static void updateCamera(bool snap = false) {
	const bool inCar = s_carTask != CT_NONE && s_carTask != CT_GOTO;
	const int zoom=scm_host::rules().presentation.zoom;
	const float zoomScale=zoom==0 ? .55f : zoom==1 ? .78f : zoom==3 ? 1.35f : 1.f;
	const float want = inCar ? s_camCarDist : entryexits::limitExitCamera(dbg::opts.camDist*zoomScale);
	float d = want;
	if (physics()) {
		float sp, cp, sy, cy;
		trig::sincos(s_camPitch, sp, cp);
		trig::sincos(s_camYaw, sy, cy);
		const float len = want + CAM_MARGIN;
		const float a[3] = { g.x, g.y, s_viewZ + s_lookH };
		const float b[3] = { a[0] + sy * cp * len, a[1] - cy * cp * len, a[2] + sp * len };
		col::Hit h;
		if (col::castSegment(a, b, h)) d = h.t * len - CAM_MARGIN;
		// The eye can be closer than half a metre at an interior threshold.
		const float minimum = world::area() ? 0.12f : 0.5f;
		if (d < minimum) d = minimum;
	}
	s_camDist = snap || d < s_camDist ? d : s_camDist + (d - s_camDist) * 0.08f;
}

// Normal player simulation pauses while a door is animated. Resolve the eye
// against the current area's COL before either side of the fade is visible.
void positionEntryCamera(float yaw) {
	s_camYaw = wrap(yaw);
	updateCamera(true);
}

// ----------------------------------------------------------------------------
// Vehicles: CTaskComplexEnterCarAsDriver (go to door, CAR_open_LHS,
// CAR_getin_LHS, CAR_closedoor_LHS), CTaskSimpleCarDrive (CAR_sit + Drive_L/R
// by the steer), CTaskComplexLeaveCar (CAR_getout_LHS, CAR_close_LHS).
// The CAR_* clips are not velocity-extracted: the ped origin stays at the door
// point D while their root translation carries the mesh into the seat, so
// D = seat - root translation at the end of CAR_getin_LHS (ped.ifp:
// (0.951, 0.486, -0.35), the low-car L variant (0.96, 0.51, -0.693)).
// Bikes / BMX / quads (CTaskSimpleCarGetIn with the bike anim group): the
// vehicle block's jumpon / getoff clips with the root extracted while the ped
// origin slides from the side point to the seat; riding = <group>_Ride +
// Left / Right by steer, or Ride / pedal on bicycles. Boats, aircraft,
// trains: CJ walks to the side and sits down at once (Drive_boat / CAR_sit).
// RC toys (CVehicle::IsRCVehicle): driven from outside, CJ is hidden.
// ----------------------------------------------------------------------------
enum EntryStyle : uint8_t { ES_CAR, ES_BIKE, ES_DIRECT };
static EntryStyle s_style;
static char s_animPrefix[12];     // bike group clip prefix ("BIKEs_", "BMX_", "QUAD_"...)
static int s_waterCheck;
static bool s_submerged;
static bool s_restoreRemote;
static float s_returnX, s_returnY, s_returnZ, s_returnHeading;
static bool s_remote;             // RC: CJ hidden while driving
static unsigned s_pedalTicks;
static bool s_pedalBike;          // BMX / MTB / choppa: the pedal cycle while accelerating

int vehicleId() { return s_carTask == CT_NONE ? -1 : s_car; }
bool stoppedOnFoot() {
	if (s_carTask != CT_NONE) return false;
	return scm_host::rules().playerFrozen ||
	       (g.speed < .2f && s_action != ACT_GLIDE && s_action != ACT_CLIMB && s_action != ACT_PARACHUTE);
}

bool driving() { return s_carTask == CT_DRIVE; }
bool enteringCar() { return s_carTask >= CT_GOTO && s_carTask <= CT_CLOSE; }
bool canStartMission() {
	return g.health > 0 && !s_teleportWait && s_action == ACT_NONE && (s_carTask == CT_NONE || driving());
}
float camLookH() { return s_lookH; }
bool hiddenInVehicle() { return s_remote && s_carTask == CT_DRIVE; }

static const char* carClip(CarTask t) {
	static char buf[32];
	if (s_style == ES_BIKE) {
		const bool quad = !strcmp(s_animPrefix, "QUAD_");
		const char* suffix = t == CT_GETIN ? (quad ? "geton_LHS" : "jumponL") : t == CT_GETOUT ? (quad ? "getoff_LHS" : "getoffLHS") : nullptr;
		if (!suffix) return nullptr;
		snprintf(buf, sizeof buf, "%s%s", s_animPrefix, suffix);
		return buf;
	}
	switch (t) {
	case CT_OPEN: return "CAR_open_LHS";
	case CT_PULL: return s_low ? "CAR_pulloutL_LHS" : "CAR_pullout_LHS";
	case CT_GETIN: return s_low ? "CAR_getinL_LHS" : "CAR_getin_LHS";
	case CT_CLOSE: return s_low ? "CAR_closedoorL_LHS" : "CAR_closedoor_LHS";
	case CT_GETOUT: return s_low ? "CAR_getoutL_LHS" : "CAR_getout_LHS";
	case CT_CLOSEOUT: return "CAR_close_LHS";
	default: return nullptr;
	}
}

// driver seat / door point (ped origin, vehicle model space)
static bool carPoints(const veh::Vehicle& v, float seat[3], float door[3]) {
	const vehmdl::Model* m = vehmdl::get(v.model);
	if (!m) return false;
	memcpy(seat, m->seat, 12);
	if (s_style == ES_CAR) {
		const float t[3] = { s_low ? 0.96f : 0.951f, s_low ? 0.51f : 0.486f, s_low ? -0.693f : -0.35f };
		for (int k = 0; k < 3; k++) door[k] = seat[k] - t[k];
	} else if (s_style == ES_BIKE) {
		door[0] = seat[0] - 0.85f;
		door[1] = seat[1] - 0.3f;
		door[2] = seat[2];
	} else {
		// beside the hull, level with the seat
		door[0] = m->bmin[0] - 0.6f;
		door[1] = seat[1];
		door[2] = seat[2];
	}
	return true;
}

bool arrestPoint(float out[3]) {
	if (!g.wantedLevel || g.health <= 0 || s_teleportWait || scm_host::rules().playerFrozen ||
	    !scm_host::controlOn()) return false;
	if (s_carTask == CT_NONE) {
		// Slow movement, hit reactions and getting up all leave CJ free to act.
		if (s_action != ACT_DOWN || !s_downSteps || s_recoveryOp) return false;
		out[0] = g.x;
		out[1] = g.y;
		out[2] = g.z;
		return true;
	}
	if (!driving() || s_remote || s_wantExit) return false;
	const auto* v = veh::get(s_car);
	float seat[3], door[3];
	if (!v || !arrest::stopped(v->moveSpeed) || !carPoints(*v, seat, door)) return false;
	veh::toWorld(*v, door, out);
	out[2] -= cj::lift(); // Match placeAt and the officer's foot height.
	return true;
}

static float smooth01(float x, float a, float b) {
	const float t = x <= a ? 0.0f : x >= b ? 1.0f : (x - a) / (b - a);
	return t * t * (3.0f - 2.0f * t);
}

// the ped origin at a vehicle-space point: g = its world xy, feet below it
static void placeAt(const veh::Vehicle& v, const float l[3]) {
	float w[3];
	veh::toWorld(v, l, w);
	g.x = w[0];
	g.y = w[1];
	g.z = w[2] - cj::lift();
	g.heading = veh::heading(v);
}

void syncTripSeat() {
	const auto* v=veh::get(s_car);
	float seat[3],door[3];
	if (!driving() || !v || !carPoints(*v,seat,door)) return;
	placeAt(*v,seat);
	s_viewZ=g.z;
	positionEntryCamera(g.heading);
}

bool attachedMatrix(float ox, float oy, float oz, s32 out[12]) {
	if (s_carTask == CT_NONE || s_carTask == CT_GOTO) return false;
	const veh::Vehicle* v = veh::get(s_car);
	float seat[3], door[3];
	if (!v || !carPoints(*v, seat, door)) return false;
	float at[3];
	if (s_carTask == CT_DRIVE) memcpy(at, seat, 12);
	else if (s_style == ES_BIKE) {
		// the origin slides between the side point and the seat over the clip
		float ph = cj::clipPhase(carClip(s_carTask));
		if (ph < 0.0f) ph = 0.0f;
		const float t = s_carTask == CT_GETIN ? smooth01(ph, 0.1f, 0.8f) : 1.0f - smooth01(ph, 0.15f, 0.85f);
		for (int k = 0; k < 3; k++) at[k] = door[k] + (seat[k] - door[k]) * t;
	} else memcpy(at, door, 12);
	veh::attachMatrix(*v, at, ox, oy, oz, out);
	return true;
}

static void endCarTask(bool onFoot) {
	s_exitBrakeTicks = 0;
	pad::setOverride(nullptr);
	veh::Vehicle* v = veh::get(s_car);
	if (v && s_carTask != CT_GOTO) {
		float seat[3], door[3];
		if (carPoints(*v, seat, door)) {
			// boats: step off on whichever side has ground above the water
			if (v->cls == veh::CLS_BOAT) {
				const vehmdl::Model* m = vehmdl::get(v->model);
				const float sides[4][2] = { { m->bmin[0] - 0.6f, seat[1] }, { m->bmax[0] + 0.6f, seat[1] },
				                            { 0.0f, m->bmin[1] - 0.8f }, { 0.0f, m->bmax[1] + 0.8f } };
				for (const auto& sd : sides) {
					const float l[3] = { sd[0], sd[1], seat[2] };
					float w[3], wz;
					veh::toWorld(*v, l, w);
					col::Hit h;
					const bool ground = col::groundAt(w[0], w[1], w[2] + 2.0f, w[2] - 8.0f, h);
					if (ground && (!water::levelAt(w[0], w[1], wz) || h.z > wz)) { door[0] = sd[0]; door[1] = sd[1]; break; }
				}
			} else if (physics()) {
				// Exit wall check: if driver side is blocked, try passenger side, then above roof
				const vehmdl::Model* m = vehmdl::get(v->model);
				auto blocked = [&](const float target[3]) {
					const float aL[3] = { seat[0], seat[1], seat[2] + 0.35f };
					const float bL[3] = { target[0], target[1], target[2] + 0.35f };
					float aW[3], bW[3];
					veh::toWorld(*v, aL, aW);
					veh::toWorld(*v, bL, bW);
					col::Hit h;
					return col::castSegment(aW, bW, h);
				};
				if (blocked(door)) {
					const float alt[3] = { -door[0], door[1], door[2] };
					if (!blocked(alt)) {
						door[0] = alt[0];
					} else if (m) {
						door[0] = seat[0]; door[1] = seat[1]; door[2] = m->bmax[2] + 0.35f;
					}
				}
			}
			placeAt(*v, door);
		}
		veh::setDoor(s_car, veh::DOOR_LF, 0.0f);
		if (s_carTask == CT_DRIVE) veh::setDriver(s_car, false);
	}
	s_carTask = CT_NONE;
	s_car = -1;
	s_remote = false;
	cj::setVehicleBlock(nullptr);
	g.inVehicle = false;
	s_firePoseTicks = 0;
	weaponmodel::setWeapon(g.weaponType);
	g.vehicleName = nullptr;
	s_action = ACT_NONE;
	if (s_restoreRemote) {
		s_restoreRemote = false;
		teleport(s_returnX, s_returnY, s_returnZ, s_returnHeading);
		return;
	}
	if (onFoot) {
		placeOnGround();
		pedmove::reset(s_move);
		poseOne(cj::motion().idle, true, false, true);
	}
}

void leaveVehicleNow() { endCarTask(true); }

bool vehicleTransition() {
	return s_carTask != CT_NONE && (s_carTask != CT_DRIVE || s_wantExit);
}
bool rollingFromCar() {
	return s_action==ACT_GLIDE && !strcmp(s_glideClip,"CAR_rollout_LHS");
}
void scriptBailout(bool bikeImpact) {
	const auto* v=driving() ? veh::get(s_car) : nullptr;
	if (!v || (!bikeImpact && (fabsf(v->speedFwd)<.06f || s_style==ES_DIRECT))) {
		if (s_carTask!=CT_NONE) endCarTask(true);
		return;
	}
	// Moving-vehicle bailout (CAR_rollout_LHS) with momentum + road-rash damage!
	const float bvx = v->moveSpeed[0] * 42.0f, bvy = v->moveSpeed[1] * 42.0f;
	const float dmg = fminf(25.0f, fabsf(v->speedFwd) * 45.0f);
	endCarTask(true);
	if (dmg>0 && scm_host::rules().player.allows(scm::EntityRules::Collision)) takeDamage(dmg, -1, scm::Fall);
	if (g.health<=0.f) return;
	s_action = ACT_GLIDE;
	s_jumpVX = bvx; s_jumpVY = bvy; s_jumpVZ = 1.8f;
	s_glideClip = "CAR_rollout_LHS";
	poseOne(s_glideClip, false, false, true);
}

void requestScriptExit() {
	if (enteringCar()) { endCarTask(true); return; }
	const auto* v = driving() ? veh::get(s_car) : nullptr;
	if (!v || !v->access.canPlayerExit() || s_wantExit) return;
	s_wantExit = true;
	s_exitBrakeTicks = 180; // Give the driver time to stop before the usual moving exit.
}
void cancelScriptExit() {
	if (s_exitBrakeTicks && driving()) s_wantExit = false;
	s_exitBrakeTicks = 0;
}

static void startDriving(bool scripted = false) {
	s_waterCheck = 0;
	s_carTask = CT_DRIVE;
	s_pedalTicks = 0;
	s_exitBrakeTicks = 0;
	s_wantExit = false;
	g.inVehicle = true;
	veh::setDriver(s_car, true, scripted);
	vehdata::Info info;
	auto* v = veh::get(s_car);
	if (v && v->freebies && !scripted) {
		v->freebies=false;
		switch (v->modelId) {
		case 420: case 438: if (g.money<=99999899) g.money+=100; break;
		case 416: if (g.health<g.maxHealth) g.health=fminf(g.maxHealth,g.health+20); break;
		case 427: if (g.armour<g.maxArmour) g.armour=g.maxArmour; break;
		default:
			if (veh::isPatrolCar(v->modelId)) {
				// Keep an existing shotgun variant and the current equipment selection.
				const int held = weaponInSlot(defFor(WEAPON_SHOTGUN)->slot);
				if (held == WEAPON_UNARMED) giveWeapon(WEAPON_SHOTGUN, 5);
				else setAmmo(held, weaponAmmo(held) + 5);
			}
			break;
		}
	}
	if (v && vehdata::read(v->vehIndex, info)) g.vehicleName = TheText.get(info.gxt);
}

// entry style + the bike clip prefix from the IDE anim group
static void chooseStyle(const veh::Vehicle& v, const vehdata::Info& info) {
	s_low = info.modelFlags & 4;   // IS_LOW: the L clip set
	s_remote = veh::isRemote(v.modelId);
	s_pedalBike = v.type == vehdata::VEH_BMX;
	s_animPrefix[0] = 0;
	if (s_remote) s_style = ES_DIRECT;
	else if (v.cls == veh::CLS_BIKE || v.type == vehdata::VEH_QUAD) {
		static const char* const k_groups[][2] = { { "bikes", "BIKEs_" }, { "bikev", "BIKEv_" }, { "bikeh", "BIKEh_" },
		                                           { "biked", "BIKEd_" }, { "bmx", "BMX_" }, { "choppa", "CHOPPA_" },
		                                           { "mtb", "MTB_" }, { "wayfarer", "WF_" }, { "quad", "QUAD_" } };
		const char* pre = v.type == vehdata::VEH_BMX ? "BMX_" : v.type == vehdata::VEH_QUAD ? "QUAD_" : "BIKEs_";
		const char* blk = v.type == vehdata::VEH_BMX ? "bmx" : v.type == vehdata::VEH_QUAD ? "quad" : "bikes";
		for (const auto& gr : k_groups)
			if (!strcmp(info.anims, gr[0])) { blk = gr[0]; pre = gr[1]; }
		snprintf(s_animPrefix, sizeof s_animPrefix, "%s", pre);
		cj::setVehicleBlock(blk);
		s_style = ES_BIKE;
	} else if (v.cls == veh::CLS_AUTOMOBILE) s_style = ES_CAR;
	else s_style = ES_DIRECT;
}

bool takeRemote(int id) {
	const float x=g.x, y=g.y, z=g.z, heading=g.heading;
	enterVehicleNow(id);
	if (!driving() || vehicleId()!=id) return false;
	s_returnX=x; s_returnY=y; s_returnZ=z; s_returnHeading=heading;
	s_restoreRemote=s_remote=true;
	s_style=ES_DIRECT;
	return true;
}

void enterVehicleNow(int id) {
	veh::Vehicle* v = veh::get(id);
	// Script warps may follow CREATE_CAR in the same VM tick. The model
	// slot exists before texture upload and carPoints refreshes each step.
	const auto* model = v ? vehmdl::get(v->model) : nullptr;
	if (!model || model->state==vehmdl::STATE_FAILED || v->status==veh::STATUS_WRECKED) return;
	vehdata::Info info;
	if (!vehdata::read(v->vehIndex, info)) return;
	if (s_carTask != CT_NONE) endCarTask(false);
	s_car = id;
	chooseStyle(*v, info);
	startDriving(true);
}

static void startCarTask(CarTask t) {
	s_carTask = t;
	s_taskSteps = 0;
	if (const char* clip = carClip(t)) poseOne(clip, false, s_style == ES_BIKE, true);
}

// Y on foot: the nearest vehicle with its door in reach
static void tryEnter() {
	const int id = veh::findEnterable(g.x, g.y, g.z, 5.0f);
	if (id < 0) return;
	veh::Vehicle* v = veh::get(id);
	vehdata::Info info;
	if (!v || !vehdata::read(v->vehIndex, info)) return;
	s_car = id;
	chooseStyle(*v, info);
	s_carTask = CT_GOTO;
	s_taskSteps = 0;
	s_action = ACT_NONE;
}

// SCM 0501 opts into the DS X button action. Leave steering, throttle,
// horn and the aircraft controls untouched.
static void driveBy(const veh::Vehicle& v, u32 held) {
	const auto& controls = scm_host::rules().controls;
	if (!controls.driveBy || !controls.fire || s_remote || v.cls != veh::CLS_AUTOMOBILE ||
	    v.status == veh::STATUS_WRECKED || g.health <= 0.f) return;
	advanceFireTimers();
	if (!(held & input::JUMP) || s_fireCd || s_wantExit) return;
	const int type = g.weaponType;
	if (type != WEAPON_MICRO_UZI && type != WEAPON_MP5 && type != WEAPON_TEC9) return;
	if (!fireOne()) return;
	s_fireCd = 5;
	const float side = held & input::RIGHT ? 1.f : -1.f;
	const float a[3] = {g.x, g.y, g.z + 1.f};
	float b[3] = {a[0]+side*v.right[0]*25.f, a[1]+side*v.right[1]*25.f, a[2]};
	col::Hit wall;
	const bool blocked = col::castSegment(a,b,wall);
	if (blocked) for (int k=0; k<3; ++k) b[k]=a[k]+(b[k]-a[k])*wall.t;
	const bool hit = peds::bulletHit(a,b,type);
	if (blocked && !hit && !wall.object) scm_host::vm().buildingHit(wall.model);
	weaponmodel::addTracer(a,b,blocked || hit,true);
	aeweapon::fire(type,a[0],a[1],a[2]);
	peds::gunShot(g.x,g.y,g.z);
}

// CTaskSimpleCarDrive per vehicle type: the pad -> veh::Controls and the pose
static void driveStep(veh::Vehicle& v, u32 held) {
	const pad::Pad& pd = pad::raw();
	const bool flying = v.cls == veh::CLS_HELI || v.cls == veh::CLS_PLANE;
	veh::Controls c = {};
	c.steer = (float)scm_host::vm().presentation().steer(pd.walkLR) / 128.0f;
	if (flying) {
		// A throttle, B descend / brake, d-pad up/down pitch (up = nose down), left/right roll, L / R yaw
		c.accel = held & input::PRIMARY ? 1.0f : 0.0f;
		c.brake = held & input::SECONDARY ? 1.0f : 0.0f;
		c.pitch = held & input::UP ? -1.0f : held & input::DOWN ? 1.0f : 0.0f;
		c.yaw = (held & input::AIM ? 1.0f : 0.0f) - (held & input::WALK ? 1.0f : 0.0f);
	} else {
		c.accel = (held & (input::UP | input::PRIMARY)) ? 1.0f : 0.0f;
		c.brake = (held & (input::DOWN | input::SECONDARY)) ? 1.0f : 0.0f;
		c.handbrake = held & input::AIM;
		if (!s_remote && !s_wantExit && v.cls==veh::CLS_AUTOMOBILE &&
		    v.mods.hydraulics() && (held & input::WALK)) {
			// CAutomobile::HydraulicControl. Intersect axle and side for a single corner.
			const unsigned axle=held&input::UP ? 5 : held&input::DOWN ? 10 : 15;
			const unsigned side=held&input::LEFT ? 3 : held&input::RIGHT ? 12 : 15;
			if (c.handbrake || axle!=15 || side!=15) {
				c.hydraulics=c.handbrake ? 15 : axle & side;
				pad::consumeHorn();
				c.steer=0;
				c.accel=(held&input::PRIMARY) ? 1.f : 0.f;
				c.brake=(held&input::SECONDARY) ? 1.f : 0.f;
				c.handbrake=false;
			}
		}
		c.horn = pad::hornHeld();
		// CBike::ProcessControlInputs. Keep single D-pad pedals and let
		// an explicit face button free the opposite direction for balance.
		if (v.cls==veh::CLS_BIKE && !c.handbrake) {
			const u32 chord=held & (input::PRIMARY|input::SECONDARY|input::UP|input::DOWN);
			if (chord==(input::PRIMARY|input::DOWN)) { c.pitch=1; c.brake=0; }
			if (chord==(input::SECONDARY|input::UP)) { c.pitch=-1; c.accel=0; }
		}
	}
	if (!v.access.canPlayerExit()) { s_wantExit = false; s_exitBrakeTicks = 0; }
	else if (scm_host::rules().controls.enterExit && pd.enterExitJustDown) s_wantExit = true;
	if (s_wantExit) { c.hydraulics=0; c.pitch = 0; c.accel = 0.0f; c.brake = v.speedFwd > 0.0f && !flying ? 1.0f : 0.0f; c.steer = 0.0f; }
	veh::setControls(s_car, c);
	const float s = v.rawSteer;
	const float ws = fabsf(s) > 1.0f ? 1.0f : fabsf(s);
	if (s_style == ES_BIKE && s_pedalBike) {
		// CBmx: attachMatrix already leans the rider with the frame. The short
		// Left/Right clips move both legs and snap back if played on a loop.
		// Keep the crank cycle independent of steering, even at full lock.
		constexpr unsigned fade = 8;
		if (v.gas > 0.1f) {
			if (s_pedalTicks < fade) ++s_pedalTicks;
		} else if (s_pedalTicks) --s_pedalTicks;
		const float weight = (float)s_pedalTicks / fade;
		char ride[24], pedal[24];
		snprintf(ride, sizeof ride, "%sRide", s_animPrefix);
		snprintf(pedal, sizeof pedal, "%spedal", s_animPrefix);
		const cj::Clip cl[2] = { { ride, 1.0f - weight, true, false, false, false, 0.0f },
		                         { pedal, weight, true, false, false, false, 0.0f } };
		cj::pose(cl, 2);
	} else if (s_style == ES_BIKE) {
		char ride[24], turn[24];
		snprintf(ride, sizeof ride, "%sRide", s_animPrefix);
		snprintf(turn, sizeof turn, "%s%s", s_animPrefix, s > 0.0f ? "Left" : "Right");
		const cj::Clip cl[2] = { { ride, 1.0f - ws * 0.999f, true, false, false, false, 0.0f },
		                         { turn, ws * 0.999f + 0.001f, true, false, false, false, 0.0f } };
		cj::pose(cl, 2);
	} else if (!s_remote) {
		const bool boat = v.cls == veh::CLS_BOAT;
		const char* sit = boat ? "Drive_boat" : s_low ? "CAR_Lsit" : "CAR_sit";
		const char* turnClip = boat ? (s > 0.0f ? "Drive_boat_L" : "Drive_boat_R")
		                       : s > 0.0f ? (s_low ? "Drive_LO_l" : "Drive_L") : (s_low ? "Drive_LO_R" : "Drive_R");
		const cj::Clip cl[2] = { { sit, 1.0f - ws * 0.999f, true, false, false, false, 0.0f },
		                         { turnClip, ws * 0.999f + 0.001f, true, false, false, false, 0.0f } };
		cj::pose(cl, 2);
	}
	cj::advance(1);
}

// One 60 Hz step while a car task owns CJ. True = it did (no on-foot step).
static bool carStep(u32 held) {
	veh::Vehicle* v = veh::get(s_car);
	float seat[3], door[3];
	if (!v || (v->status == veh::STATUS_WRECKED && s_carTask != CT_DRIVE) || !carPoints(*v, seat, door)) {
		endCarTask(true);
		return false;
	}
	if ((s_carTask == CT_GOTO || s_carTask == CT_OPEN) && !v->access.canEnter(true)) {
		endCarTask(true);
		return false;
	}
	s_taskSteps++;
	if (s_carTask == CT_GOTO) {
		// CTaskComplexGoToCarDoorAndStandStill: walk at the door point with a
		// scripted stick (camera-relative, like the real pad)
		float w[3];
		veh::toWorld(*v, door, w);
	const float dx = w[0] - g.x, dy = w[1] - g.y, d = math_backend::squareRoot(dx * dx + dy * dy);
		const float reach = s_style == ES_DIRECT ? 1.2f : 0.45f;
		if (d < reach || s_taskSteps > 240) {
			pad::setOverride(nullptr);
			if (d > 1.5f && s_style != ES_DIRECT) { endCarTask(true); return false; }
			pedmove::suspend(s_move);
			if (s_style == ES_CAR) startCarTask(CT_OPEN);
			else if (s_style == ES_BIKE) startCarTask(CT_GETIN);
			else startDriving();
			return true;
		}
		const float ux = dx / d, uy = dy / d, cy = cosf(s_camYaw), sy = sinf(s_camYaw);
		s_goPad = {};
		s_goPad.walkUD = (int16_t)((-sy * ux + cy * uy) * 128.0f);
		s_goPad.walkLR = (int16_t)((cy * ux + sy * uy) * 128.0f);
		s_goPad.pedWalk = d < 1.2f;
		pad::setOverride(&s_goPad);
		return false;
	}
	pad::setOverride(nullptr);
	if (s_carTask == CT_DRIVE) {
		if (s_remote && scm_host::rules().controls.rcDetonate && (held & input::JUMP)) {
			veh::blowUp(s_car);
			return true;
		}
		if (!s_remote) {
			if (!s_waterCheck) {
				s_submerged = veh::cabinSubmerged(*v);
				s_waterCheck = 15; // sample the water mesh at 4 Hz
			}
			--s_waterCheck;
			updateBreath(s_submerged && !(v->rules.flags & scm::EntityRules::Watertight));
		}
		if (!s_remote && (scm_host::equipmentChord(v->modelId,held) ||
		    (v->cls==veh::CLS_PLANE && (held&input::WALK) && (held&input::JUMP)))) {
			pad::consumeHorn();
			held&=~(input::JUMP|input::WALK|input::UP|input::DOWN);
		}
		driveBy(*v, held);
		driveStep(*v, held);
		placeAt(*v, seat);
		g.speed = fabsf(v->speedFwd) * 50.0f;
		const bool flying = v->cls == veh::CLS_HELI || v->cls == veh::CLS_PLANE;
		const float still = flying ? 0.12f : 0.06f;
		if (s_wantExit) {
			if (fabsf(v->speedFwd) < still || s_style == ES_DIRECT) {
				veh::setDriver(s_car, false);
				g.vehicleName = nullptr;
				if (s_style == ES_DIRECT) endCarTask(true);
				else startCarTask(CT_GETOUT);
			} else if (s_exitBrakeTicks) {
				--s_exitBrakeTicks;
			} else {
				scriptBailout();
			}
		}
		return true;
	}
	// the enter / exit clips at the door point (bikes: root extracted, the origin slides)
	const char* clip = carClip(s_carTask);
	poseOne(clip, false, s_style == ES_BIKE, false);
	cj::advance(1);
	{
		float dx, dy;
		cj::rootDelta(dx, dy);   // the extracted bike-clip root motion is replaced by the slide below
	}
	const float ph = cj::clipPhase(clip);
	if (s_style == ES_BIKE) {
		float at[3];
		const float t = s_carTask == CT_GETIN ? smooth01(ph < 0.0f ? 0.0f : ph, 0.1f, 0.8f) : 1.0f - smooth01(ph < 0.0f ? 0.0f : ph, 0.15f, 0.85f);
		for (int k = 0; k < 3; k++) at[k] = door[k] + (seat[k] - door[k]) * t;
		placeAt(*v, at);
	} else {
		placeAt(*v, door);
	}
	switch (s_carTask) {
	case CT_OPEN: veh::setDoor(s_car, veh::DOOR_LF, smooth01(ph, 0.2f, 0.65f)); break;
	case CT_PULL:
	case CT_GETIN: if (s_style == ES_CAR) veh::setDoor(s_car, veh::DOOR_LF, 1.0f); break;
	case CT_CLOSE: veh::setDoor(s_car, veh::DOOR_LF, 1.0f - smooth01(ph, 0.15f, 0.6f)); break;
	case CT_GETOUT: if (s_style == ES_CAR) veh::setDoor(s_car, veh::DOOR_LF, smooth01(ph, 0.0f, 0.3f)); break;
	case CT_CLOSEOUT: veh::setDoor(s_car, veh::DOOR_LF, 1.0f - smooth01(ph, 0.25f, 0.65f)); break;
	default: break;
	}
	// a clip that never streamed in must not hang the task
	const bool done = cj::clipEnded(clip) || (ph < 0.0f && s_taskSteps > 10) || s_taskSteps > 240;
	if (done) {
		switch (s_carTask) {
		case CT_OPEN:
			// CTaskComplexEnterCarAsDriver: clear the seat before getting in.
			if (v->scriptOwned && scm_host::driverProtected(s_car)) {
				veh::setDoor(s_car, veh::DOOR_LF, 0.f);
				endCarTask(true);
				break;
			}
			if (v->npcDriver) {
				veh::ejectDriver(s_car);
				startCarTask(CT_PULL);
			} else if (v->scriptOwned && scm_host::pullDriver(s_car, s_low)) {
				startCarTask(CT_PULL);
			} else startCarTask(CT_GETIN);
			break;
		case CT_PULL: startCarTask(CT_GETIN); break;
		case CT_GETIN:
			if (s_style == ES_BIKE) startDriving();
			else startCarTask(CT_CLOSE);
			break;
		case CT_CLOSE: veh::setDoor(s_car, veh::DOOR_LF, 0.0f); startDriving(); break;
		case CT_GETOUT:
			if (s_style == ES_BIKE) endCarTask(true);
			else startCarTask(CT_CLOSEOUT);
			break;
		default: endCarTask(true); break;
		}
	}
	return true;
}

void vehicleExploded(int id) {
	if (id != s_car) return;
	const bool remote = s_remote;
	endCarTask(true);
	if (remote) return;
	if (scm_host::rules().player.allows(scm::EntityRules::Explosion)) {
		scm_host::pedDamaged(-1, -1, id, false, scm::Blast);
		g.health = 0.0f;
	}
}

// CPedDamageResponseCalculator::AccountForPedDamageStats / AccountForPedArmour.
// Keep the original attacker and vehicle for SCM damage queries.
static void applyDamage(float damage, int attacker, int cause, int sourceCar, uint16_t kind) {
	if (damage <= 0.0f || g.health <= 0.0f || !scm_host::rules().player.allows(kind)) return;
	scm_host::pedDamaged(-1, attacker, sourceCar, false, cause);
	damage *= 0.33f;
	if (cause != scm::Fall && cause != scm::Drowning) {
		const float absorbed = g.armour < damage ? g.armour : damage;
		g.armour -= absorbed;
		damage -= absorbed;
	}
	g.health -= damage;
	if (g.health < 1.0f) g.health = 0.0f;
	else if (kind == scm::EntityRules::Bullet && scm_host::rules().playerCombat.upperOnly && !isDown())
		cj::playScriptAnimation({"HIT_front","ped",0x0946,400,20,false,true,true,false,false,false});
}

void explosionDamage(float x, float y, float, float damage, int sourceCar) {
	if (g.health <= 0.0f) return;
	if (!scm_host::rules().player.allows(scm::EntityRules::Explosion)) return;
	applyDamage(damage, -1, scm::Blast, sourceCar, scm::EntityRules::Explosion);
	if (s_carTask != CT_NONE) return;
	const float dx = g.x - x, dy = g.y - y, d = math_backend::squareRoot(dx * dx + dy * dy) + 0.1f;
	s_action = ACT_GLIDE;
	s_jumpVX = dx / d * 6.0f;
	s_jumpVY = dy / d * 6.0f;
	s_jumpVZ = 5.0f;
	s_glideClip = "FALL_fall";
	poseOne(s_glideClip, true, false, true);
}

void hitByVehicle(float vx, float vy, float damage, int sourceCar) {
	if (g.health <= 0.0f) return;
	if (!scm_host::rules().player.allows(scm::EntityRules::Collision)) return;
	if (s_carTask != CT_NONE && s_carTask != CT_GOTO) return;
	if (s_carTask == CT_GOTO) endCarTask(false);
	applyDamage(damage, -1, scm::RunOver, sourceCar, scm::EntityRules::Collision);
	s_action = ACT_GLIDE;
	s_jumpVX = vx * 0.8f;
	s_jumpVY = vy * 0.8f;
	s_jumpVZ = 3.0f;
	s_glideClip = "FALL_fall";
	poseOne(s_glideClip, true, false, true);
}

void takeDamage(float damage, int attacker, int cause) {
	applyDamage(damage, attacker, cause, -1, scm::EntityRules::proofFor(cause));
}

bool isDown() { return s_action == ACT_DOWN || s_action == ACT_GETUP || s_action == ACT_DEAD || s_action == ACT_BUSTED; }
bool isBusted() { return s_action == ACT_BUSTED; }
bool isClimbing() { return s_action == ACT_CLIMB; }
bool isSwimming() { return s_action == ACT_SWIM; }
int recoveryTask() { return s_action == ACT_DOWN || s_action == ACT_GETUP ? s_recoveryOp : 0; }

void clearRecovery() {
	if (recoveryTask()) {
		s_action = ACT_NONE;
		pedmove::resume(s_move, false);
	}
	s_recoveryOp = 0;
}

void scriptRecover(int op, bool front, float dx, float dy, int ticks) {
	if (g.inVehicle || g.health <= 0 || s_carTask != CT_NONE || (s_action != ACT_NONE && !recoveryTask())) return;
	cj::scriptTrack().stop();
	if (dx || dy) g.heading = trig::atan2(-dx, dy);
	s_crouching = false;
	s_recoveryOp = op;
	s_groundTicks = ticks;
	s_action = ACT_DOWN;
	s_hitClip = (op == 0x0673 || op == 0x06A5) ? "EV_dive" : front ? "KO_skid_back" : "KO_skid_front";
	s_getupClip = front ? "getup_front" : "getup";
	s_downSteps = s_downTotal = 0;
	pedmove::suspend(s_move);
	poseOne(s_hitClip, false, (op == 0x0673 || op == 0x06A5), true);
}

void beginScriptMount() {
	if (s_carTask != CT_NONE) endCarTask(false);
	if (s_action == ACT_SWIM || s_action == ACT_PARACHUTE) exitSwim();
	clearRecovery();
	s_action = ACT_NONE;
	s_crouching = s_diving = false;
	s_teleportWait = 0;
	s_preserveHeight=false;
	s_step={}; s_scriptLaunch=false;
	s_stepVX = s_stepVY = s_jumpVX = s_jumpVY = s_jumpVZ = g.speed = 0;
	pedmove::reset(s_move);
	poseOne(cj::motion().idle, true, false, true);
}

void scriptJump() {
	if (g.inVehicle || g.health <= 0 || s_action != ACT_NONE || s_carTask != CT_NONE || !physics()) return;
	s_crouching = false;
	s_launchClip = "JUMP_launch";
	s_jumpH = JUMP_H_STAND;
	s_action = ACT_LAUNCH;
	poseOne(s_launchClip, false, true, true);
}

bool inAir() { return s_action == ACT_GLIDE || s_action == ACT_PARACHUTE; }

bool jumping() { return s_action == ACT_LAUNCH || s_action == ACT_GLIDE || s_action == ACT_LAND; }

void scriptCrouch(bool enabled) {
	if (!enabled || (!g.inVehicle && g.health > 0 && s_action == ACT_NONE)) s_crouching = enabled;
}

bool isCrouching() { return s_crouching && s_action == ACT_NONE && !g.inVehicle; }
bool isDiving() { return s_action == ACT_SWIM && s_diving; }
bool isParachuting() { return s_action == ACT_PARACHUTE; }
bool isSniperZoom() { return g.aiming && g.weaponType == WEAPON_SNIPERRIFLE && !g.inVehicle; }

void bust() {
	if (s_action == ACT_BUSTED || s_action == ACT_DEAD || g.health <= 0.0f) return;
	if (s_carTask != CT_NONE) endCarTask(true);
	if (s_action == ACT_SWIM) exitSwim();
	selectRestart(true);
	s_bustedStars = g.wantedLevel > 0 ? g.wantedLevel : 1;
	s_bustedT = 0.0f;
	s_action = ACT_BUSTED;
	s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
	pedmove::suspend(s_move);
	poseOne("handsup", true, false, true);
	chud::showBanner(chud::BANNER_BUSTED, "BUSTED", nullptr, 0, 0, 210);
	hud::log("busted (stars=%d)", s_bustedStars);
}

static float relHeading(float fx, float fy) {
	return wrap(atan2f(-(fx - g.x), fy - g.y) - g.heading);   // 0 = in front, > 0 on the left
}

static void dieNow(float rel) {
	const bool front = fabsf(rel) < 0.785f, back = fabsf(rel) > 2.356f;
	s_hitClip = front ? "KO_skid_front" : back ? "KO_skid_back" : rel > 0.0f ? "KO_spin_L" : "KO_spin_R";
	// A full-weight script track would mask the fall even after the clip ends.
	cj::scriptTrack().stop();
	clearAimLock();
	g.aiming = g.blocking = s_crouching = s_diving = false;
	s_firePoseTicks = s_recoveryOp = 0;
	s_scriptLaunch = false;
	g.speed = s_stepVX = s_stepVY = 0.0f;
	s_step = {};
	s_action = ACT_DEAD;
	s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
	pedmove::suspend(s_move);
	if (!scm_host::ambientSpeechMuted(-1)) aeped::sayPain(aeped::PAIN_CJ_DEATH, pedPos());
	poseOne(s_hitClip, false, false, true);
	if (cj::clipTime(s_hitClip) < 0) {
		s_hitClip = "KO_skid_front"; // pinned even under streaming pressure
		poseOne(s_hitClip, false, false, true);
	}
	chud::showBanner(chud::BANNER_WASTED, "WASTED", nullptr, 0, 0, 210);
}

void meleeHitBy(float fx, float fy, int move, float damage, int attacker, int cause, int style) {
	if (!scm_host::rules().player.allows(scm::EntityRules::Melee)) return;
	if (s_action == ACT_DEAD || g.health <= 0.0f) return;
	if (s_carTask != CT_NONE && s_carTask != CT_GOTO) { applyDamage(damage, attacker, cause, -1, scm::EntityRules::Melee); return; }
	if (g.blocking && s_action == ACT_NONE && fabsf(relHeading(fx, fy)) <= 1.22f) {
		aeped::pedHit(pedPos());
		return;
	}
	if (s_carTask == CT_GOTO) endCarTask(false);
	applyDamage(damage, attacker, cause, -1, scm::EntityRules::Melee);
	aeped::pedHit(pedPos());
	const float rel = relHeading(fx, fy);
	const bool front = fabsf(rel) < 0.785f, back = fabsf(rel) > 2.356f;
	if (g.health <= 0.0f) { dieNow(rel); return; }
	if (scm_host::rules().playerCombat.upperOnly && !isDown() && !melee::knocksDown(style,move)) {
		cj::playScriptAnimation({"HIT_front","ped",0x0946,400,20,false,true,true,false,false,false});
		return;
	}
	if (s_action == ACT_GETUP) {
		// CTaskSimpleGetUp::MakeAbortable: once the getup is under way a
		// non-fatal hit does not put CJ back on the floor
		if (!scm_host::ambientSpeechMuted(-1)) aeped::sayPain(aeped::PAIN_CJ_GENERIC_LOW, pedPos());
		return;
	}
	pedmove::suspend(s_move);
	s_footPhase = -1.0f;
	s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
	if (s_action == ACT_DOWN) {
		// kicked on the floor (AGROUND): FLOOR_hit lying on the back, _f face down
		// (the time on the floor keeps counting: a crowd kicking CJ does not
		// keep him down forever, CTaskSimpleGetUp still starts)
		s_hitClip = !strcmp(s_getupClip, "getup") ? "FLOOR_hit" : "FLOOR_hit_f";
		s_action = ACT_DOWN;
		if (!scm_host::ambientSpeechMuted(-1)) aeped::sayPain(aeped::PAIN_CJ_GENERIC_LOW, pedPos());
	} else if (melee::knocksDown(style, move)) {
		// CTaskComplexFallAndGetUp: hit from the front = on the back
		s_hitClip = back ? "KO_skid_back" : "KO_skid_front";
		s_getupClip = back ? "getup_front" : "getup";
		s_action = ACT_DOWN;
		s_recoveryOp = 0;
		s_downSteps = s_downTotal = 0;
		if (!scm_host::ambientSpeechMuted(-1)) aeped::sayPain(aeped::PAIN_CJ_GENERIC_HIGH, pedPos());
	} else {
		// CTaskSimpleBeHit::StartAnim: the attacker's combo move from the front
		s_hitClip = front ? melee::frontHitClip(move) : back ? "HIT_back" : rel > 0.0f ? "HIT_L" : "HIT_R";
		s_action = ACT_BEHIT;
		if (!scm_host::ambientSpeechMuted(-1)) aeped::sayPain(aeped::PAIN_CJ_GENERIC_LOW, pedPos());
	}
	poseOne(s_hitClip, false, false, true);
}

static wanted_rules::Queue<60> s_reports;
static uint32_t s_crimeTicks;

int suspendedStars() {
	const int stars=s_paroleTicks ? wanted_rules::stars(s_paroleChaos) : 0;
	return stars>scm_host::rules().maxWanted ? scm_host::rules().maxWanted : stars;
}

// CWanted::UpdateWantedLevel
static void updateWanted() {
	// Cap chaos too, so raising the limit cannot resurrect blocked stars.
	const uint32_t maximum = wanted_rules::limit(scm_host::rules().maxWanted);
	if (s_chaos > maximum) s_chaos = maximum;
	if (s_paroleChaos > maximum) s_paroleChaos = maximum;
	g.wantedLevel = wanted_rules::stars(s_chaos);
}

// CWanted::Suspend: a new offence during parole restores the previous chaos.
void suspendWanted() {
	if (!s_chaos && !s_paroleTicks) return;
	if (s_chaos) s_paroleChaos = s_chaos;
	s_paroleTicks = 20 * 60;
	s_chaos = s_wantedMs = 0;
	updateWanted();
}

static void applyCrime(const wanted_rules::Report& event) {
	const auto& rules=scm_host::rules();
	if (!rules.maxWanted || rules.wanted<=0 || rules.war.local.phase==scm::GangWar::Fighting) return;
	s_chaos=wanted_rules::score(s_chaos,event.type,rules.wanted,event.reduced,rules.maxWanted);
	if (s_paroleTicks) {
		if (s_chaos<s_paroleChaos) s_chaos=s_paroleChaos;
		s_paroleTicks=0;
	}
	updateWanted();
}

void forgetCrimeVictim(int victim) { s_reports.forget(victim); }

void registerCrime(Crime crime,int victim,bool reduced) {
	const auto& rules=scm_host::rules();
	if (!rules.maxWanted || rules.wanted<=0 || rules.ignoresPlayer(true) ||
	    rules.war.local.phase==scm::GangWar::Fighting || g.health<=0) return;
	const bool seen=peds::copNear(g.x,g.y,wanted_rules::radius(crime));
	s_reports.add(s_crimeTicks,crime,victim,reduced,seen,applyCrime);
	s_chaos=wanted_rules::detect(s_chaos,crime,seen,rules.maxWanted);
	updateWanted();
}

void setWantedLevel(int level) {
	s_reports={};
	s_paroleTicks=s_wantedMs=0;
	s_chaos=wanted_rules::preset(level,scm_host::rules().maxWanted);
	updateWanted();
}

// CCam::Process_FollowCar_SA, reduced: behind the vehicle (its velocity
// heading once it moves), distance and height from the model's size;
// aircraft sit further back and look along their pitch a little
static void updateCarCamera(const veh::Vehicle& v, bool looking) {
	if (veh::workshop().active()) {
		s_camYaw=wrap(s_camYaw+.012f);
		s_camPitch=.23f;
		s_camCarDist=4.9f;
		s_lookH=.45f;
		return;
	}
	const vehmdl::Model* m = vehmdl::get(v.model);
	const float len = m ? m->bmax[1] - m->bmin[1] : 4.5f;
	const float top = m ? m->bmax[2] : 1.0f;
	const auto& tweak=scm_host::rules().presentation.tweak;
	const bool custom=tweak.model && tweak.model==v.modelId;
	const float sp = math_backend::squareRoot(v.moveSpeed[0] * v.moveSpeed[0] + v.moveSpeed[1] * v.moveSpeed[1]);
	const bool flying = v.cls == veh::CLS_HELI || v.cls == veh::CLS_PLANE;
	float target = veh::heading(v);
	if (sp > 0.05f && v.speedFwd > 0.0f && v.cls != veh::CLS_HELI) target = trig::atan2(-v.moveSpeed[0], v.moveSpeed[1]);
	if (!looking && FrontEndMenuManager.m_cameraFollowDpad) {
		const float d = wrap(target - s_camYaw);
		s_camYaw = wrap(s_camYaw + d * (sp > 0.02f ? 0.12f : 0.05f));
		const float wantPitch = custom ? tweak.angle : flying ? 0.3f - v.fwd[2] * 0.6f : 0.22f;
		s_camPitch += (wantPitch - s_camPitch) * 0.05f;
	}
	const int mode = scm_host::rules().carCamera;
	const float scale = mode == 0 ? .55f : mode == 1 ? .78f : mode == 3 ? 1.35f : 1.f;
	const float want = custom ? tweak.distance : (len * (flying ? 1.4f : 1.05f) + (flying ? 4.0f : 2.2f) + sp * 4.0f) * scale;
	s_camCarDist += (want - s_camCarDist) * 0.1f;
	s_lookH += ((custom ? tweak.altitude : top + 0.9f) - s_lookH) * 0.2f;
}

void resetUponResurrection() {
	scm_host::pedDamaged(-1);
	g.health = g.maxHealth;
	g.breath = g.maxBreath;
	s_bustedT = s_wastedT = 0;
	if (s_action == ACT_DEAD || s_action == ACT_BUSTED) {
		s_action = ACT_NONE;
		pedmove::reset(s_move);
		poseOne(cj::motion().idle, true, false, true);
	}
	setWantedLevel(0);
	chud::clearBanner();
}

static void finishRestart(bool arrested) {
	auto& rules = scm_host::vm().restarts();
	const bool penalties = arrested ? rules.arrestPenalties : rules.deathPenalties;
	const int fine = rules.restartFine(arrested, s_bustedStars);
	if (penalties) {
		g.armour = 0;
		if (fine) g.money = g.money >= fine ? g.money - fine : 0;
		clearWeapons();
	}
	hud::log("%s -> %.0f,%.0f (-$%d)", arrested ? "busted" : "wasted", s_destination.x, s_destination.y, fine);
	setClock((g_clockH + 12) % 24, g_clockM);
	world::setArea(0);
	entryexits::setPlayerEntry(-1);
	col::resetScene();
	teleport(s_destination.x, s_destination.y, s_destination.z, s_destination.heading);
	resetUponResurrection();
	if (missions::yoloMode()) initYoloInventory();
}

void init() {
	s_step={}; s_scriptLaunch=false;
	s_bustedT = s_wastedT = 0;
	g = {};
	g.x = SPAWN_X; g.y = SPAWN_Y; g.z = SPAWN_Z;
	g.health = g.maxHealth = 100.0f;     // STAT_MAX_HEALTH 569 -> 100
	g.armour = 0.0f;
	g.maxArmour = 100.0f;                // CPlayerInfo::m_nMaxArmour
	g.maxBreath = 100.0f;                // lung capacity stat starts at 0
	g.breath = g.maxBreath;              // on land the breath bar stays hidden
	g.money = 0;
	g.wantedLevel = 0;
	s_reports={};
	s_chaos = s_wantedMs = s_paroleTicks = 0;
	g.fat = 0.0f;
	g.muscle = 0.0f;
	g_clockH = 12; g_clockM = 0;
	g_clockDay = 1; g_clockMonth = 1;
	g_weekday = 4;                       // CClock::CurrentDay
	s_camYaw = 0;
	s_camPitch = 0.42f;
	s_viewZ = SPAWN_Z;
	s_camDist = dbg::opts.camDist;
	s_stepVX = s_stepVY = 0.0f;
	s_betaSpeed = 0;
	s_betaSign = 0;
	s_zoneTimer = 0;
	s_teleportWait = 0;
	s_preserveHeight=false;
	s_camDrag = false;
	pedmove::reset(s_move);
	s_spent = false;
	s_action = ACT_NONE;
	s_combo = 0;
	s_jumpVX = s_jumpVY = s_jumpVZ = 0.0f;
	s_reload = 0;
	s_fireCd = s_firePoseTicks = 0;
	s_timeCanRun = energyMax();
	s_moveSpeed = 0;
	g.sprint = 100.0f;
	g.fitness.hoursHungry = 0;
	s_clockAcc = 0;
	s_gameMinutes = 0;
	s_lastVbl = timing::vblanks();
	memset(s_slots, 0, sizeof s_slots);
	s_slots[0].type = WEAPON_UNARMED;
	s_slots[0].melee = true;
	s_slot = 0;
	syncWeapon();
	g.zoneName = nullptr;
	g.vehicleName = nullptr;
	g.aiming = false;
	g.inVehicle = false;
	g.vehicleRequest = false;
	cj::setStats(0.0f, 0.0f);   // the model itself is loaded by the loading screen (cj::initStep)
	hud::log("new game $%d fists wanted %d", g.money, g.wantedLevel);
}

void update(bool control) {
	g.fired = false;
	// Keep simulation and script button polling live while CJ ignores the pad.
	static const input::State neutral{};
	if (g.health<=0 || g.inVehicle) scm_host::vm().endJetpack();
	static uint32_t lastBleed;
	if (scm_host::rules().playerCombat.bleeding && g.health>0 && timing::vblanks()-lastBleed>=16) {
		lastBleed=timing::vblanks();
		weaponmodel::addBlood(g.x,g.y,g.z+1.f);
	}
	const bool frozen = (scm_host::rules().playerRemoved || scm_host::rules().playerFrozen || scm_host::host().mountFor(1)) && s_carTask == CT_NONE;
	if (frozen || g.health <= 0.0f) control = false;
	const auto& in = control ? input::get() : neutral;
	pad::update(in, s_carTask == CT_DRIVE);
	if (!control) pad::consumeEdges();
	g.vehicleRequest = scm_host::rules().controls.enterExit && pad::get().enterExitJustDown;
	// inVehicle stays false until a car exists to enter. Y is the edge the
	// vehicle port will consume; pressing it on foot changes nothing else.

	const u32 v = timing::vblanks();
	uint32_t dv = v - s_lastVbl;
	s_lastVbl = v;
	if (dv > 6) dv = 6; // a stall shouldn't skip the clock or the exercise timers
	dv=scm_host::vm().presentation().scaled(scm::Presentation::Player,dv);
	tickClock(dv);

	if (s_teleportWait) {
		col::Hit hit;
		// only what CJ stands in has to be there: waiting for the whole
		// ~180 m sector window held him for up to 300 frames after a warp
		// A centre-based teleport can deliberately target open air. Wait
		// for streaming, but only require a floor if we intend to snap to it.
		if (s_teleportWait == 300 || (col::available() && (col::nearPending() ||
		    (!s_preserveHeight && !col::groundAt(g.x, g.y, g.z + 4.0f, g.z - 30.0f, hit))))) {
			if (--s_teleportWait) {
				input::consumeEdges();
				pad::consumeEdges();
				return;
			}
		} else {
			if (col::available() && !s_preserveHeight) g.z = hit.z;
			s_teleportWait = 0;
		}
		s_preserveHeight=false;
		s_viewZ = g.z;
	}

	// Fixed 60 Hz simulation: one step per elapsed vblank, so a 30 fps frame
	// runs two. Every constant below (CAM_TIMESTEP, DT, sprint rates, clip
	// advance(1)) is per 1/60 s — stepping once per *frame* played animations
	// and movement in slow motion whenever the frame rate dropped. Button
	// edges belong to the first step only. Capped so a long stall can't
	// spiral into more work.
	// Debug: sim speed scales the step count (quarter steps accumulate, so
	// x0.25 runs one step every 4 vblanks); fixedStep off = old 1 step/frame.
	static uint32_t s_stepAcc;
	s_stepAcc += (dbg::opts.fixedStep ? dv : 1) * (uint32_t)dbg::opts.simSpeedQ;
	uint32_t steps = s_stepAcc / 4;
	s_stepAcc %= 4;
	const uint32_t stepCap = s_carTask == CT_DRIVE ? 2 : MAX_STEPS;
	if (steps > stepCap) steps = stepCap;
	for (uint32_t i = 0; i < steps; i++) {
		// Y on foot (not mid-jump / punch): CTaskComplexEnterCarAsDriver
		if (!frozen && s_carTask == CT_NONE && s_action == ACT_NONE && pad::raw().enterExitJustDown && g.health > 0.0f) {
			if (scm_host::rules().playerCombat.jetpack) scm_host::vm().endJetpack();
			else if (pad::raw().target) scm_host::toggleRecruit();
			else if (scm_host::rules().controls.enterExit) tryEnter();
		}
		if (s_lock.active() && (frozen || s_carTask!=CT_NONE || scm_host::rules().playerCombat.jetpack))
			clearAimLock();
		if (s_carTask!=CT_NONE) s_step={};
		else s_step.dx=s_step.dy=s_step.dz=0;
		const float px=g.x, py=g.y, pz=g.z;
		g.blocking = false;
		if (s_action == ACT_DEAD || frozen) cj::advance(1); // advance the current pose without root motion
		else if (scm_host::rules().playerCombat.jetpack && g.health>0 && s_carTask==CT_NONE &&
		         s_action==ACT_NONE) jetpackStep(in);
		else if (!(s_carTask != CT_NONE && carStep(in.held))) {
			if (s_action != ACT_SWIM && g.breath < g.maxBreath) updateBreath(false);
			updateMove(in);
			if (s_action!=ACT_GLIDE) s_scriptLaunch=false;
			s_step.slide(g.x,g.y,1,DT);
			collide();
		}
		if (!frozen && s_carTask==CT_NONE) {
			const float dx=g.x-px,dy=g.y-py,dz=g.z-pz;
			s_step.dx=dx; s_step.dy=dy; s_step.dz=dz;
		}
		veh::step();
		if (s_carTask == CT_DRIVE) {   // the driver follows the car it just moved
			float seat[3], door[3];
			const veh::Vehicle* cv = veh::get(s_car);
			if (cv && carPoints(*cv, seat, door)) placeAt(*cv, seat);
		}
		if (i == 0) {
			input::consumeEdges();
			pad::consumeEdges();
		}
	}
	// WASTED -> nearest hospital respawn; BUSTED -> nearest police station respawn (CRestart)
	if (g.health <= 0.0f) {
		if (s_carTask != CT_NONE) endCarTask(true);
		// shot / starved / blown up on foot: CTaskComplexDie (a fall finishes first)
		if (s_action != ACT_DEAD && s_action != ACT_GLIDE) dieNow(0.0f);
		if (s_wastedT == 0.f && dv) selectRestart(false);
		if ((s_wastedT += (float)dv / 60.0f) > 3.0f) finishRestart(false);
	} else if (s_action == ACT_BUSTED) {
		s_wastedT = 0.0f;
		if ((s_bustedT += (float)dv / 60.0f) > 3.0f) finishRestart(true);
	} else {
		s_wastedT = 0.0f;
		s_bustedT = 0.0f;
	}
	// render reference height: follows the feet, smoothed (stairs, jumps)
	s_viewZ = fabsf(g.z - s_viewZ) > 4.0f ? g.z : s_viewZ + (g.z - s_viewZ) * 0.25f;
	if (s_carTask != CT_NONE && s_carTask != CT_GOTO) {
		if (const veh::Vehicle* cv = veh::get(s_car)) updateCarCamera(*cv, s_camDrag);
	} else {
		const float wantH = s_crouching ? CAM_LOOK_H - 0.45f : CAM_LOOK_H;
		s_lookH += (wantH - s_lookH) * 0.2f;
	}
	updateCamera();

	if (s_paroleTicks) {
		s_paroleTicks = dv < s_paroleTicks ? s_paroleTicks - dv : 0;
		if (!s_paroleTicks) s_paroleChaos=0;
	}
	if (g.health>0 && g.wantedLevel<4 && g.wantedLevel<scm_host::rules().maxWanted && !world::area() &&
	    scm_host::rules().militaryZone(g.x,g.y,g.z)) setWantedLevel(4);
	// CWanted::Update
	if (s_chaos && (s_wantedMs += dv) >= 60) {
		const unsigned seconds=s_wantedMs/60;
		s_wantedMs%=60;
		if (scm_host::rules().ignoresPlayer(true) || !peds::copNear(g.x, g.y, 18.0f)) {
			const bool remote=world::area() || weather::g.region==weather::REGION_DEFAULT ||
			                  weather::g.region==weather::REGION_DESERT;
			const auto* v=driving() ? veh::get(s_car) : nullptr;
			const bool exposed=v && (v->cls==veh::CLS_HELI || v->cls==veh::CLS_PLANE ||
			                         scm::TrafficRules::policeModel(v->modelId));
			s_chaos=wanted_rules::decay(s_chaos,seconds,remote,exposed);
			updateWanted();
		}
	}

	s_crimeTicks+=dv;
	s_reports.update(s_crimeTicks,applyCrime);

	if (!frozen && g.health > 0 && !scm_host::rules().playerCombat.jetpack) {
		const auto* bike = s_carTask == CT_DRIVE && s_pedalBike ? veh::get(s_car) : nullptr;
		const bool cycling = bike && bike->gas > 0.1f && bike->speedFwd > 0.01f;
		const bool swimming = s_action == ACT_SWIM && (pad::get().walkLR || pad::get().walkUD);
		const bool onFoot = s_carTask == CT_NONE && s_action == ACT_NONE && !g.aiming;
		const bool sprint = onFoot && pedmove::isSprinting(s_move);
		if (cycling || swimming || sprint || (onFoot && pedmove::isRunning(s_move))) {
			const auto activity = cycling ? Fitness::Cycle : swimming ? Fitness::Swim :
			                      sprint ? Fitness::Sprint : Fitness::Run;
			if (g.fitness.train(activity, dv, g.maxHealth, g.health))
				setBodyStats(g.fat - 15, g.muscle + 10);
		}
	}

	if (--s_zoneTimer <= 0) {
		s_zoneTimer = 30;
		g.zoneName = zones::nameAt(g.x, g.y);
	}
}

}
