#include "game/combat_rules.h"
#include "game/contact_log.h"
#include "game/peds.h"
#include "game/arrest.h"
#include "game/scm_host.h"
#include "game/ped_reaction.h"
#include "game/scriptanim.h"

#include <initializer_list>
#include <math.h>
#include <nds.h>
#include <stdlib.h>
#include <string.h>

#include "backend/agent_proximity.h"
#include "backend/ped_movement.h"
#include "backend/ped_render.h"
#include "render/gxlist.h"
#include <stddef.h>
#include "audio/aepedaudio.h"
#include "audio/aeweaponaudio.h"
#include "game/collision.h"
#include "game/debugopts.h"
#include "game/melee.h"
#include "game/animstore.h"
#include "game/pedanim.h"
#include "game/peddata.h"
#include "game/pedmodel.h"
#include "game/pedmove.h"
#include "game/pedroute.h"
#include "game/player.h"
#include "game/vehicle.h"
#include "game/vehiclemodel.h"
#include "game/weaponmodel.h"
#include "game/weather.h"
#include "game/world.h"
#include "game/waterlevel.h"
#include "hud/hud.h"
#include "mem/pool.h"
#include "platform/timing.h"
#include "platform/video.h"

namespace peds {

static_assert(MAX == mem::budget::MAX_PEDS, "peds::MAX");

using peddata::PedType;

static constexpr int MAX_BONES = 40;
static constexpr int TARGET_NONE = -1, TARGET_PLAYER = -2;
static constexpr float DT = 1.0f / 60.0f;
static constexpr float PI = 3.14159265f;
// CPopulation::Update / ManagePed distances (PC: created 42.5..50.5 m away on
// screen, 15..25 m off screen, removed past 54.5 m, kept while within 25 m),
// scaled by 0.65: the DS crowd is 12 peds and a ped past ~35 m is a few pixels
// that cost the same polygons.
static constexpr float SPAWN_ON_MIN = 27.5f, SPAWN_ON_MAX = 33.0f;
static constexpr float SPAWN_OFF_MIN = 10.0f, SPAWN_OFF_MAX = 16.5f;
static constexpr float REMOVE_DIST = 35.5f, REMOVE_FAR = 48.0f, NEED_DIST = 16.0f;
static constexpr float DRAW_DIST = 46.0f;
static constexpr float COL_RANGE = 13.0f;    // inside the collision near list around CJ (GATHER_M 14)
static constexpr float PED_R = 0.35f;        // CTempColModels::ms_colModelPed1 sphere radius
// CPedIntelligence::m_fSeeingRange: 15 m, gang members 40 m (x0.65 like the
// population distances above); cops look for a wanted CJ further.
static constexpr float SEE_GANG = 26.0f, SEE_PED = 10.0f, SEE_COP = 30.0f;
static constexpr int SCAN_MIN = 120, SCAN_RAND = 120;   // acquaintance scans every 2..4 s
static constexpr int LOSE_TICKS = 300;                  // out of sight this long: the attacker gives up
static constexpr int CHASE_TICKS = 3000;                // CTaskComplexSeekEntity's 50 s
static constexpr int MAX_MELEE_ON_PLAYER = 2;           // attackers striking CJ at the same time

// ----------------------------------------------------------------------------
// Ped
// ----------------------------------------------------------------------------
enum DamageKind : uint8_t { DMG_MELEE, DMG_BULLET, DMG_CAR, DMG_EXPLOSION, DMG_FIRE, DMG_SPRAY };

struct Ped {
	scm::EntityRules rules;
	const scm::Attitudes* attitudes;
	int16_t area; // -1 while the gang is hidden by SCM
	uint8_t socialType, groupSlot;
	int8_t groupLeader;
	bool recruited, scriptedStand, groupWait, scriptFrozen, mountDrop;
	uint8_t blockedScans;
	bool swimming;
	uint8_t shoreTicks;
	float shoreHeading;
	uint16_t recoveryOp;
	uint8_t task, after;          // after: the task a reaction (hit, getup) hands back to
	uint8_t pedType, female, gang;   // gang: eGangID or 0xFF
	uint8_t weapon;               // eWeaponType in hand (0 = fists)
	uint8_t sub, combo, fightStyle;           // ATTACK: 0 approach, 1 strike, 2 recover, 3 guard
	bool struck, chain, onScreen, poseValid, still, dropped, near;
	uint8_t signalTicks;
	scm::ActorStep step;
	uint8_t stepTicks, impactCooldown;
	float hoverBase;
	bool hovering;
	int8_t model;                 // pedmodel handle
	int8_t target, leader;
	uint8_t goalMode;
	bool avoidCars;
	uint8_t missingRootTicks;
	bool stay, holdPosition, smartFlee, fleePlayer, wanderPause, pieceApproach;
	pedroute::Route route;
	int16_t pedIndex;
	int32_t from, to;
	const peddata::Stat* stat;
	float x, y, z, heading;
	float vx, vy, vz;             // thrown (car hit, explosion)
	float health, lane, launchZ;
	float tx, ty;                 // wander / follow target point
	float thx, thy;               // threat point (flee)
	float lastFoot, steer;
	int16_t avoidT;
	int16_t scanT;                // CPedAcquaintanceScanner timer (ticks to the next look around)
	arrest::Hold arrest;
	int16_t ignoreT;              // the group decided not to respond / lost CJ: no new hate event before 0
	int16_t lostT;                // ticks the attack target has been out of sight
	uint8_t acc;                  // ticks owed by the AI LOD (skipped frames)
	int32_t t, dur, attackCooldown, voiceCd;
	uint32_t shotFrame;
	bool scriptAim, scriptCrouch;
	uint32_t needUntil, deathFrame;
	uint16_t money;
	uint8_t poseAge, surface;
	uint8_t passengerCar, seat, shuffleBlend;    // vehicle pool index + 1, zero on foot
	bool approaching, atDoor, dragged;
	int decision;
	PedEvent event;
	scm::Reaction reaction;
	scm::ActorState* actorState;
	bool singleFile;
	bool interiorAmbient, pursuingWanted;
	uint16_t crimeTicks; // limited to ambient actors, independent of SCM wanted flags
	bool assault, detained, responding, waveMember;
	bool scriptOwned;             // created by SCM mission script; never auto-despawned
	const char* clip;             // one-shot reaction clip
	const char* getup;            // the getup that follows the knock-down clip
	cj::Motion mo;
	pedmove::State move;
	pedanim::Set anim;
	scriptanim::Track script;
	s32 world[MAX_BONES * 12];
};

static mem::Pool<Ped> s_pool;
static Stats s_stats;
static uint32_t s_frame;
static int s_crimeDelay;
static bool s_inited;
static int s_driverModel = -1;
static bool s_driverLow;
static s32 s_driverWorld[2][MAX_BONES * 12];


// last frame's camera (spawn / removal visibility, CPed::GetIsOnScreen)
struct Cam { float ex, ey, ez, f[3], r[3], u[3]; int16_t axes[9]; bool valid; };
static_assert(offsetof(Cam, ez) == 8 && offsetof(Cam, r) == offsetof(Cam, f) + 12 &&
              offsetof(Cam, u) == offsetof(Cam, f) + 24);
static_assert(sizeof(Visible::Entry) == 8 && offsetof(Visible::Entry, distanceSquared) == 4);
static Cam s_cam;

// CPopCycle state
struct Pop {
	float density;
	int zoneType = 5, weekend = 0, slot = 6, worldZone = 0;
	const peddata::Zone* zone = nullptr;
	peddata::PopRow row = {};
	float nOther = 0, nGang = 0, nCops = 0, nDealers = 0;
	int maxPeds = 0;
	uint8_t ok[64] = {};          // IsPedAppropriateForCurrentZone per peddata model (bitset)
};
static Pop s_pop;
static int s_numCiv, s_numGang[10], s_numGangTotal, s_numCops, s_numDealers, s_live, s_ambient;

// CStreaming ped models held for the population (one ref each)
static int8_t s_held[pedmodel::MAX];
static uint32_t s_heldFrame[pedmodel::MAX];
static uint8_t s_nextInGroup[peddata::NUM_PERC_GROUPS];

static const char* const k_taskNames[TASK_COUNT] = { "wander", "stand", "follow", "flee", "attack", "hit",
                                                     "fall", "getup", "dive", "cower", "handsup", "dead", "jump" };
const char* taskName(int t) { return (unsigned)t < TASK_COUNT ? k_taskNames[t] : "?"; }

static inline float frand() { return (float)(rand() & 0xFFFF) * (1.0f / 65536.0f); }
static inline float frand(float lo, float hi) { return lo + (hi - lo) * frand(); }
static inline int irand(int n) { return n > 0 ? rand() % n : 0; }

static float wrap(float a) {
	while (a > PI) a -= 2.0f * PI;
	while (a < -PI) a += 2.0f * PI;
	return a;
}

// Soft-float sinf / cosf / atan2f cost tens of microseconds each on the ARM9:
// libnds' sine table and a polynomial atan2 (max error ~0.005 rad) instead.
static inline float fsin(float a) { return (float)sinLerp((s16)(int)(a * 5215.19f)) * (1.0f / 4096.0f); }
static inline float fcos(float a) { return (float)cosLerp((s16)(int)(a * 5215.19f)) * (1.0f / 4096.0f); }
static float fatan2(float y, float x) {
	const float ax = fabsf(x), ay = fabsf(y);
	if (ax < 1e-6f && ay < 1e-6f) return 0.0f;
	const float a = ax > ay ? ay / ax : ax / ay, s = a * a;
	float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
	if (ay > ax) r = 1.57079637f - r;
	if (x < 0.0f) r = PI - r;
	return y < 0.0f ? -r : r;
}

static inline float headingTo(float dx, float dy) { return fatan2(-dx, dy); }   // 0 = north, CCW
static inline aeped::Pos voicePos(const Ped& p) { return { p.x, p.y, p.z + 1.0f }; }

static const mdl::Model* skel(const Ped& p) {
	const pedmodel::Model* m = pedmodel::get(p.model);
	return m ? m->skel : nullptr;
}

static bool isCop(const Ped& p) { return p.pedType == peddata::PT_COP; }
static bool alive(const Ped& p) { return p.health > 0.0f && p.task != TASK_DEAD; }

static int attitude(const Ped& p, int type) {
	if (p.attitudes) {
		const int value = p.attitudes->get(type);
		if (value != scm::Attitudes::Inherit) return value;
	}
	return scm_host::vm().relationships().get(p.socialType, type);
}

static bool ignoresPlayer(const Ped& p) { return scm_host::rules().ignoresPlayer(isCop(p)); }
static bool hatesPlayer(const Ped& p) {
	if (ignoresPlayer(p)) return false;
	if (p.groupSlot && p.groupLeader == TARGET_PLAYER) return false;
	if (p.actorState && p.actorState->combat.aggressive) return true;
	const int value = attitude(p, peddata::PT_PLAYER1);
	if (value == scm::Attitudes::Neutral && isCop(p)) return player::g.wantedLevel > 0;
	return value == scm::Attitudes::Hate;
}
static bool hates(const Ped& a, const Ped& b) {
	return attitude(a, b.socialType) == scm::Attitudes::Hate;
}
static bool friendOfPlayer(const Ped& p) {
	return (p.groupSlot && p.groupLeader == TARGET_PLAYER) ||
	       attitude(p, peddata::PT_PLAYER1) <= scm::Attitudes::Like;
}

static float sense(const Ped& p, float fallback) {
	if (p.actorState && p.actorState->useFollowRange && p.task==TASK_FOLLOW && p.leader<0)
		return p.actorState->followRange;
	return p.actorState && p.actorState->customRange ? p.actorState->range : fallback;
}
static float seeingRange(const Ped& p) {
	return sense(p,isCop(p) ? SEE_COP : p.gang != 0xFF ? SEE_GANG : SEE_PED);
}

// CPedIntelligence::IsInSeeingRange (in range and in front) + the
// acquaintance scanner's line of sight (only where the collision is streamed)
static bool lineOfSight(const Ped& p, float x, float y, float z) {
	if (!p.near || !col::available()) return true;
	const float a[3] = { p.x, p.y, p.z + 1.5f }, b[3] = { x, y, z + 1.2f };
	col::Hit h;
	return !col::castSegment(a, b, h);
}

static bool canSee(const Ped& p, float x, float y, float z, float range) {
	const float from[] = {p.x, p.y}, to[] = {x, y};
	const uint64_t test = agentRangeXY(from, to, range);
	const int32_t inside = int32_t(test);
	if (inside < 0) return false;
	if (!inside) {
		const float dx = x - p.x, dy = y - p.y;
		if (dx * dx + dy * dy > range * range) return false;
	}
	const s16 angle = (s16)(int)(p.heading * 5215.19f);
	const int sn = sinLerp(angle), cs = cosLerp(angle);
	const int facing = inside ? agentFacing(test >> 32, sn, cs) : 0;
	if (facing < 0) return false;
	const float dx=x-p.x, dy=y-p.y;
	const float dot=(-sn*dx+cs*dy)*(1.f/4096);
	return scm::Sight::inFront(dot,dx*dx+dy*dy) && lineOfSight(p,x,y,z);
}

// weapon.dat damage (STD skill) for CJ's hits on peds; melee scaled like
// CTaskSimpleFight's per-move damage
static float weaponDamage(int type) {
	switch (type) {
	case player::WEAPON_UNARMED: return 8.0f;
	case player::WEAPON_BRASSKNUCKLE: return 12.0f;
	case player::WEAPON_KNIFE: return 35.0f;
	case player::WEAPON_KATANA: return 45.0f;
	case player::WEAPON_CHAINSAW: return 60.0f;
	case player::WEAPON_DILDO1: case player::WEAPON_DILDO2: case player::WEAPON_VIBE1: case player::WEAPON_VIBE2:
	case player::WEAPON_FLOWERS: return 4.0f;
	default:
		if ((type>=22 && type<=34) || type==38) {
			// ARM9 traces at most four rays. Preserve the full blast at point blank.
			const auto gun=combat_rules::stats(type);
			const int pellets=combat_rules::pellets(type);
			return float(combat_rules::damage(gun,pellets))/(pellets>4 ? 4 : pellets);
		}
		return type <= player::WEAPON_CANE ? 20.0f : 25.0f;
	}
}

// ----------------------------------------------------------------------------
// Camera / visibility
// ----------------------------------------------------------------------------
static bool onScreen(float x, float y, float z, float r) {
	if (!s_cam.valid) return false;
	static_assert(int(video::TAN_HALF_FOV_X * 4096 + .5f) == 3153 &&
	              int(video::TAN_HALF_FOV_Y * 4096 + .5f) == 2365);
	const float point[] = {x, y, z};
	const int result = pedCull(&s_cam.ex, s_cam.axes, r, point);
	if (result) return result > 0;
	const float dx = x - s_cam.ex, dy = y - s_cam.ey, dz = z - s_cam.ez;
	const float zf = dx * s_cam.f[0] + dy * s_cam.f[1] + dz * s_cam.f[2];
	if (zf < -r) return false;
	const float xr = dx * s_cam.r[0] + dy * s_cam.r[1];
	if (fabsf(xr) > zf * video::TAN_HALF_FOV_X + r * 1.27f) return false;
	const float yu = dx * s_cam.u[0] + dy * s_cam.u[1] + dz * s_cam.u[2];
	return fabsf(yu) <= zf * video::TAN_HALF_FOV_Y + r * 1.16f;
}
bool visible(float x, float y, float z, float radius) { return !s_cam.valid || onScreen(x, y, z, radius); }

// ----------------------------------------------------------------------------
// CPopCycle
// ----------------------------------------------------------------------------
static bool raceAllowed(int race) { return race == 0 || !s_pop.zone || (s_pop.zone->races & (1 << (race - 1))); }
static bool appropriate(int pedIndex) { return pedIndex >= 0 && pedIndex < 512 && (s_pop.ok[pedIndex >> 3] & (1 << (pedIndex & 7))); }

// CPopCycle::Update + UpdatePercentages
static void updatePopCycle() {
	const int wd = player::g_weekday, h = (int)player::g_clockH;
	s_pop.weekend = peddata::weekend(wd,h);
	s_pop.slot = h / 2;
	s_pop.zone = peddata::zoneAt(player::g.x, player::g.y);
	s_pop.zoneType = s_pop.zone ? s_pop.zone->popType : 5;
	const weather::Region rg = weather::g.region;
	s_pop.worldZone = rg == weather::REGION_SF ? 1 : rg == weather::REGION_LV ? 2 : 0;   // CPopulation::CurrentWorldZone
	if (!peddata::popRow(s_pop.zoneType, s_pop.weekend, s_pop.slot, s_pop.row)) s_pop.row = {};
	const peddata::Zone* z = s_pop.zone;
	int gangSum = 0;
	if (z && scm_host::rules().war.random)
		for (int g=0;g<10;++g) gangSum+=z->gang[g];
	float pDealers = (z ? z->dealer : 0) / 100.0f;
	if (pDealers < 0.1f) pDealers = 0.1f;
	float pGangs = gangSum / 100.0f;
	if (pGangs > 0.5f) pGangs = 0.5f;
	float pCops = pGangs >= 0.15f ? fmaxf(0.03f, 0.3f - pGangs) : fmaxf(0.02f, pGangs);
	// (the original compares the zone type with ePopcyclePedGroup values here)
	switch (s_pop.zoneType) {
	case 4: case 14: case 16: pCops = fmaxf(pCops, 0.1f); break;
	case 5: pCops = fmaxf(pCops, 0.05f); break;
	case 8: case 17: pCops = 0.0f; break;
	default: break;
	}
	float pOther;
	const float sum = pDealers + pGangs + pCops;
	if (sum <= 1.0f) pOther = 1.0f - sum;
	else { pOther = 0.0f; pDealers /= sum; pGangs /= sum; pCops /= sum; }
	const peddata::PopRow& r = s_pop.row;
	s_pop.density = scm_host::rules().pedDensity;
	const float base = float(r.maxPeds) * dbg::opts.pedDensity * .01f;
	const float maxPeds = s_pop.density * base;
	// GetCurrentPercOther_Peds: rain keeps people indoors
	const float otherRain = (float)r.percOther * (1.0f - sqrtf(weather::g.rain) * 0.8f);
	s_pop.nDealers = maxPeds * (r.percDealers / 100.0f * pDealers);
	s_pop.nGang = maxPeds * (r.percGang / 100.0f * pGangs);
	if (z && maxPeds>0 && scm_host::rules().gangWars && scm_host::rules().war.random &&
	    (z->gang[0] || z->gang[1] || z->gang[2]))
		s_pop.nGang=fmaxf(s_pop.nGang,z->grove() ? 2.f : 3.f);
	s_pop.nCops = maxPeds * (r.percCops / 100.0f * pCops);
	s_pop.nOther = maxPeds * (pOther * otherRain / 100.0f);
	s_pop.maxPeds = scm_host::rules().pedLimit(base,MAX);
	// IsPedAppropriateForCurrentZone: members of the active groups, race allowed
	memset(s_pop.ok, 0, sizeof s_pop.ok);
	for (int g = 0; g < peddata::NUM_PERC_GROUPS; g++) {
		if (!r.group[g]) continue;
		const int pg = peddata::pedGroupOf(g, s_pop.worldZone);
		for (int k = 0; k < peddata::groupSize(pg); k++) {
			const int mi = peddata::groupMember(pg, k);
			const peddata::Model* m = peddata::model(mi);
			if (m && mi < 512 && raceAllowed(m->race)) s_pop.ok[mi >> 3] |= (uint8_t)(1 << (mi & 7));
		}
	}
	s_stats.zoneType = (uint8_t)s_pop.zoneType;
	s_stats.weekend = (uint8_t)s_pop.weekend;
	s_stats.slot = (uint8_t)s_pop.slot;
	s_stats.maxPeds = (uint16_t)s_pop.maxPeds;
}

// CPopCycle::PickARandomGroupOfOtherPeds
static int pickOtherGroup() {
	int total = 0;
	for (int g = 0; g < peddata::NUM_PERC_GROUPS; g++) total += s_pop.row.group[g];
	if (total <= 0) return -1;
	int r = irand(total);
	for (int g = 0; g < peddata::NUM_PERC_GROUPS; g++) {
		if (r < s_pop.row.group[g]) return g;
		r -= s_pop.row.group[g];
	}
	return -1;
}

// CPopCycle::PickPedMIToStreamInForCurrentZone
static int pickModelToStream() {
	for (int tr = 0; tr < 10; tr++) {
		const int g = pickOtherGroup();
		if (g < 0) return -1;
		const int pg = peddata::pedGroupOf(g, s_pop.worldZone);
		const int n = peddata::groupSize(pg);
		for (int k = 0; k < n; k++) {
			s_nextInGroup[g] = (uint8_t)((s_nextInGroup[g] + 1) % n);
			const int mi = peddata::groupMember(pg, s_nextInGroup[g]);
			const peddata::Model* m = peddata::model(mi);
			if (m && pedmodel::find(mi) < 0 && raceAllowed(m->race)) return mi;
		}
	}
	return -1;
}

enum Cat : uint8_t { CAT_CIV, CAT_GANG, CAT_COP, CAT_DEALER };
static Cat catOf(int pedIndex) {
	const peddata::Model* m = peddata::model(pedIndex);
	if (!m) return CAT_CIV;
	if (peddata::isGang(m->pedType)) return CAT_GANG;
	if (m->pedType == peddata::PT_COP) return CAT_COP;
	if (m->pedType == peddata::PT_DEALER) return CAT_DEALER;
	return CAT_CIV;
}

// The population's wanted ped models (CStreaming::StreamZoneModels): the
// strongest gangs of the zone, a cop while one may spawn, civilians from the
// zone's groups; one swap every 20 s so the street changes faces.
static void streamModels(bool civilianFirst = false) {
	const peddata::Zone* z = s_pop.zone;
	const auto& rules = scm_host::rules();
	const bool needCop = !rules.war.gangsOnly() && (!z || !z->noCops) && ((rules.randomCops && s_pop.nCops >= 0.5f) ||
	                     rules.pursuit(player::g.wantedLevel));
	int gangs[2] = { -1, -1 };
	for (int g = 0; rules.war.random && z && g < 10; g++) {
		if (!z->gang[g]) continue;
		if (gangs[0] < 0 || z->gang[g] > z->gang[gangs[0]]) { gangs[1] = gangs[0]; gangs[0] = g; }
		else if (gangs[1] < 0 || z->gang[g] > z->gang[gangs[1]]) gangs[1] = g;
	}
	// Gang-only population still needs resident models outside normal turf.
	if (rules.war.gangsOnly() && gangs[0]<0) {
		gangs[0]=0;
		gangs[1]=1;
	}
	// 1. let go of what this zone / time does not want
	int held = 0, oldestCiv = -1;
	bool haveGang[2] = { false, false }, haveCop = false, pending = false;
	for (int k = 0; k < pedmodel::MAX; k++) {
		if (s_held[k] < 0) continue;
		const pedmodel::Model* m = pedmodel::get(s_held[k]);
		if (!m || m->state == pedmodel::STATE_FAILED) {
			pedmodel::release(s_held[k]);
			s_held[k] = -1;
			continue;
		}
		const peddata::Model* pm = peddata::model(m->pedIndex);
		const Cat c = catOf(m->pedIndex);
		bool keep = true;
		if (c == CAT_GANG) {
			const int g = pm->pedType - peddata::PT_GANG1;
			keep = g == gangs[0] || g == gangs[1];
			if (g == gangs[0]) haveGang[0] = true;
			if (g == gangs[1]) haveGang[1] = true;
		} else if (c == CAT_COP) {
			keep = needCop;
			haveCop |= keep;
		} else if (c == CAT_DEALER) {
			keep = !rules.war.gangsOnly() && s_pop.nDealers >= 0.5f;
		} else {
			keep = !rules.war.gangsOnly() && appropriate(m->pedIndex);
			if (keep && (oldestCiv < 0 || s_heldFrame[k] < s_heldFrame[oldestCiv])) oldestCiv = k;
		}
		if (!keep) {
			pedmodel::release(s_held[k]);
			s_held[k] = -1;
			continue;
		}
		pending |= m->state != pedmodel::STATE_READY;
		held++;
	}
	// A pending mesh already retries when STREAM is fragmented. Don't fill
	// every slot with competing retries while it waits for a contiguous block.
	const bool dispatch = needCop && !haveCop && rules.pursuit(player::g.wantedLevel);
	if (pending && !dispatch) return;
	if (dispatch && held == pedmodel::MAX) {
		// Only displace an unused population reference, never a live actor.
		for (int k = 0; k < pedmodel::MAX; ++k) {
			if (pedmodel::get(s_held[k])->refs != 1) continue;
			pedmodel::release(s_held[k]);
			s_held[k] = -1;
			--held;
			break;
		}
	}
	// 2. rotation: the longest-held civilian makes room now and then
	if (held == pedmodel::MAX && oldestCiv >= 0 && s_frame - s_heldFrame[oldestCiv] > 20 * 60) {
		pedmodel::release(s_held[oldestCiv]);
		s_held[oldestCiv] = -1;
		held--;
	}
	if (held >= pedmodel::MAX) return;
	// Secure an ordinary pedestrian before optional gang and police variants.
	static const int k_cops[3] = { 280, 281, 282 }; // ChoosePolicePedOccupation
	int want = dispatch ? peddata::findModel(k_cops[s_pop.worldZone]) :
	           civilianFirst && !rules.war.gangsOnly() && oldestCiv < 0 && s_pop.nOther > 0.f
	         ? pickModelToStream() : -1;
	for (int i = 0; i < 2 && want < 0; i++) {
		if (gangs[i] < 0 || haveGang[i]) continue;
		const int pg = peddata::GROUP_BALLAS + gangs[i];
		const int n = peddata::groupSize(pg);
		if (n) want = peddata::groupMember(pg, irand(n));
	}
	if (want < 0 && needCop && !haveCop) {
		want = peddata::findModel(k_cops[s_pop.worldZone]);
	}
	if (want < 0 && !rules.war.gangsOnly()) want = pickModelToStream();
	if (want < 0) return;
	const int h = pedmodel::request(want);
	if (h < 0) return;
	for (int k = 0; k < pedmodel::MAX; k++)
		if (s_held[k] < 0) {
			s_held[k] = (int8_t)h;
			s_heldFrame[k] = s_frame;
			return;
		}
	pedmodel::release(h);
}

// ----------------------------------------------------------------------------
// Path following (CTaskComplexWander / CPathFind)
// ----------------------------------------------------------------------------
static void setTarget(Ped& p) {
	const peddata::PathNode* a = peddata::node(p.from);
	const peddata::PathNode* b = peddata::node(p.to);
	if (!b) return;
	float px = 0.0f, py = 0.0f;
	if (a) {
		const float sx = peddata::nodeX(b) - peddata::nodeX(a), sy = peddata::nodeY(b) - peddata::nodeY(a);
		const float l = hw_sqrtf(sx * sx + sy * sy);
		if (l > 0.01f) { px = sy / l; py = -sx / l; }   // right of the walking direction
	}
	p.tx = peddata::nodeX(b) + px * p.lane;
	p.ty = peddata::nodeY(b) + py * p.lane;
}

// CPathFind::FindNextNodeWandering, reduced: any link but the way back
// (unless it is a dead end), switched-off nodes and don't-wander ones avoided.
static int nextNode(int from, int at) {
	const peddata::PathNode* n = peddata::node(at);
	if (!n) return -1;
	const auto* prev=peddata::node(from);
	int cand[16], nc = 0, back = -1;
	for (int k = 0; k < n->numLinks && nc < 16; k++) {
		const int l = peddata::link(n, k);
		const peddata::PathNode* ln = peddata::node(l);
		if (!ln || (ln->flags & peddata::PATHNODE_SWITCHED_OFF)) continue;
		if (scm_host::vm().wanderMarks.blocked(l)) continue;
		if (l == from) { back = l; continue; }
		if ((ln->flags & peddata::PATHNODE_DONT_WANDER) && irand(4)) continue;
		cand[nc++] = l;
		// Weight forward links twice without excluding turns or allocating a route.
		if (prev && nc<16 && int64_t(n->x-prev->x)*(ln->x-n->x)+int64_t(n->y-prev->y)*(ln->y-n->y)>0)
			cand[nc++]=l;
	}
	return nc ? cand[irand(nc)] : back;
}

static float pathZ(const Ped& p) {
	const peddata::PathNode* a = peddata::node(p.from);
	const peddata::PathNode* b = peddata::node(p.to);
	if (!a || !b) return p.z;
	const float ax = peddata::nodeX(a), ay = peddata::nodeY(a);
	const float sx = peddata::nodeX(b) - ax, sy = peddata::nodeY(b) - ay;
	const float l2 = sx * sx + sy * sy;
	float t = l2 > 0.01f ? ((p.x - ax) * sx + (p.y - ay) * sy) / l2 : 1.0f;
	t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
	return peddata::nodeZ(a) + (peddata::nodeZ(b) - peddata::nodeZ(a)) * t;
}

// ----------------------------------------------------------------------------
// Tasks
// ----------------------------------------------------------------------------
// CTaskComplexPartnerChat / CTaskComplexWanderStandard. One shared clock
// keeps both walkers in sync without replacing their path or owning a task.
struct Encounter {
	Ped *first, *second;
	int ticks, delay, cursor;
	bool argument, shaking;
	void finishGreeting() {
		if (!shaking) return;
		for (Ped* p : {first,second})
			if (p && p->script.command(0x062E,nullptr,0x0823)==1) p->script.stopBody();
		shaking=false;
	}
	bool involves(const Ped& p) const { return first == &p || second == &p; }
	void stop() {
		finishGreeting();
		first = second = nullptr;
		ticks = 0;
		delay = 240;
	}
};
static Encounter s_encounter;

static void setTask(Ped& p, uint8_t task, int32_t dur = 0) {
	if (s_encounter.involves(p)) s_encounter.stop();
	const bool wasAction = p.task >= TASK_HIT;
	if (task != TASK_GETUP) p.recoveryOp = 0;
	p.responding = p.dragged = p.pieceApproach = false;
	if (task!=TASK_ATTACK) p.assault=false;
	if (task!=TASK_HANDSUP) p.detained=false;
	if (p.event.task!=task) p.event.task=0;
	p.task = task;
	p.arrest = {};
	p.scriptAim = p.scriptCrouch = false;
	p.scriptedStand = p.wanderPause = false;
	p.t = 0;
	p.dur = dur;
	p.sub = 0;
	p.struck = false;
	p.still = false;
	if (task <= TASK_ATTACK && wasAction) pedmove::reset(p.move);   // locomotion restarts from idle
}

// back on the path graph from wherever a flee / fight left the ped
static void resumeWander(Ped& p) {
	p.pursuingWanted=false;
	p.target = TARGET_NONE;
	if (p.stay) { setTask(p, TASK_STAND, INT32_MAX); return; }
	const int n = peddata::nearestNode(p.x, p.y, p.z, 30.0f);
	if (n < 0) { setTask(p,TASK_STAND,90); p.wanderPause=true; return; }
	p.from = n;
	const int to = nextNode(-1, n);
	p.to = to >= 0 ? to : n;
	setTarget(p);
	if (p.to==p.from && scm_host::vm().wanderMarks.blocked(n)) {
		setTask(p,TASK_STAND,90);
		p.wanderPause=true;
		return;
	}
	if (p.to == p.from) {   // a lone node: walk onto it and stand
		const peddata::PathNode* a = peddata::node(n);
		p.tx = peddata::nodeX(a);
		p.ty = peddata::nodeY(a);
	}
	setTask(p, p.leader >= 0 ? TASK_FOLLOW : TASK_WANDER);
}

static void startAttack(Ped& p, int target, bool acquaintance = false) {
	if (!alive(p) || (target == TARGET_PLAYER && ignoresPlayer(p))) return;
	p.assault=p.pursuingWanted=false;
	if (p.actorState) p.actorState->acquaintanceAttack = acquaintance;
	if (p.target != target) p.arrest = {};
	p.target = (int8_t)target;
	p.leader = -1;
	p.lostT = 0;
	if (p.task == TASK_HIT || p.task == TASK_FALL || p.task == TASK_GETUP || p.task == TASK_DIVE) { p.after = TASK_ATTACK; return; }
	if (p.task != TASK_ATTACK) setTask(p, TASK_ATTACK);
}

// the reactions themselves hand over with fleeNow; events arriving during one
// only change what follows it
static void fleeNow(Ped& p, float fx, float fy, int32_t dur, bool smart=true) {
	p.smartFlee = smart;
	p.thx = fx;
	p.thy = fy;
	p.leader = -1;
	const bool already = p.task == TASK_FLEE;
	setTask(p, TASK_FLEE, dur);
	p.from = smart ? peddata::nearestNode(p.x, p.y, p.z, 10.0f) : -1;
	p.to = -1;
	if (!already && p.voiceCd <= 0 && irand(2) && !scm_host::ambientSpeechMuted(s_pool.indexOf(&p))) {
		aeped::sayPedPain(p.female, aeped::PAIN_PED_PANIC, voicePos(p));
		p.voiceCd = 240;
	}
}

static void startFlee(Ped& p, float fx, float fy, int32_t dur, int source=TARGET_NONE) {
	if (!alive(p)) return;
	p.fleePlayer=source==TARGET_PLAYER;
	if (p.task == TASK_HIT || p.task == TASK_FALL || p.task == TASK_GETUP || p.task == TASK_DIVE) {
		p.thx = fx;
		p.thy = fy;
		p.after = TASK_FLEE;
		return;
	}
	fleeNow(p, fx, fy, dur);
}

static Ped* pedAt(int i) {
	Ped* p = s_pool.at(i);
	return p && world::visibleInArea(p->area,world::area()) ? p : nullptr;
}
static int indexOf(const Ped& p) { return s_pool.indexOf(&p); }

// CPedGroupIntelligence: a gang walking together answers an event as one
// (GangMbr.ped informs the group, RANDOM.grp picks the group task). `attack`:
// TASK_GROUP_KILL_THREATS_BASIC, else TASK_GROUP_FLEE_THREAT.
static void respondAsGroup(Ped& p, bool attack, int target, float fx, float fy, int event) {
	const int self = indexOf(p);
	const int leader = p.leader >= 0 ? p.leader : self;
	for (int i = 0; i < MAX; i++) {
		Ped* o = pedAt(i);
		if (!o || !alive(*o) || (i != self && i != leader && o->leader != leader)) continue;
		if (o->gang != p.gang || o->event.blocks(event) || o->passengerCar || o->scriptFrozen ||
		    !o->script.interruptible() || (target==TARGET_PLAYER && ignoresPlayer(*o))) continue;
		o->event.begin(event,attack ? TASK_ATTACK : TASK_FLEE);
		o->ignoreT = 0;
		if (attack) startAttack(*o, target);
		else startFlee(*o, fx, fy, 480 + irand(360),target);
	}
}

// the group ignored CJ (TASK_NONE): nobody in it reacts to him again for a while
static void ignoreAsGroup(Ped& p, int16_t ticks) {
	const int self = indexOf(p);
	const int leader = p.leader >= 0 ? p.leader : self;
	for (int i = 0; i < MAX; i++) {
		Ped* o = pedAt(i);
		if (o && (i == self || i == leader || o->leader == leader)) o->ignoreT = ticks;
	}
}

// melee attackers in their strike phase against CJ
static int playerStrikers() {
	int n = 0;
	for (int i = 0; i < MAX; i++) {
		const Ped* o = pedAt(i);
		n += o && o->task == TASK_ATTACK && o->target == TARGET_PLAYER && o->weapon < player::WEAPON_PISTOL && o->sub == 1;
	}
	return n;
}

static bool targetPos(const Ped& p, float& x, float& y, float& z) {
	if (p.target == TARGET_PLAYER) {
		x = player::g.x; y = player::g.y; z = player::g.z;
		return player::g.health > 0.0f;
	}
	const Ped* o = pedAt(p.target);
	if (!o || !alive(*o)) return false;
	x = o->x; y = o->y; z = o->z;
	return true;
}

// The gang members around a victim join in (CEventGroupEvent / ped
// scanner "gang member attacked"), civilians who see a death run.
static bool respondToEvent(Ped& p, int event, int source, float x, float y);

// CEventEditableResponse::InformRespectedFriends. Select by distance so
// reusing a low pool slot cannot steal a limited alert from a closer ally.
static void informFriends(const Ped& p, int source, int event, bool respect, float radius=15.f) {
	if (source==TARGET_NONE) return;
	int limit=MAX;
	if (p.actorState && p.actorState->combat.informCustom) {
		const auto& c=p.actorState->combat;
		limit=c.informCount;
		radius=c.informRadius;
		respect=true;
	}
	if (!limit || radius<=0.f) return;
	const int self=indexOf(p);
	struct Candidate { Ped* ped; float d2; } candidates[MAX];
	int count=0;
	for (int i=0;i<MAX;++i) {
		Ped* o=pedAt(i);
		if (!o || i==self || i==source || !alive(*o) || o->passengerCar || o->approaching || o->atDoor ||
		    o->scriptFrozen || o->scriptedStand || o->task>TASK_FOLLOW || o->event.blocks(event) ||
		    o->reaction==scm::Reaction::Passive || !o->script.interruptible() ||
		    (source==TARGET_PLAYER && (ignoresPlayer(*o) || friendOfPlayer(*o)))) continue;
		const bool group=(p.gang!=0xff && p.gang==o->gang) ||
		    (p.groupSlot && (p.groupLeader==i || (o->groupSlot && p.groupLeader==o->groupLeader))) ||
		    (o->groupSlot && o->groupLeader==self);
		if (!group && (!respect || attitude(p,o->socialType)!=scm::Attitudes::Respect)) continue;
		const float dx=o->x-p.x,dy=o->y-p.y,d2=dx*dx+dy*dy;
		if (d2>radius*radius || fabsf(o->z-p.z)>=4.f) continue;
		int n=count++;
		while (n && candidates[n-1].d2>d2) { candidates[n]=candidates[n-1]; --n; }
		candidates[n]={o,d2};
	}
	for (int n=0;n<count && n<limit;++n) {
		auto& ally=*candidates[n].ped;
		ally.script.stop();
		startAttack(ally,source);
		ally.event.begin(event,TASK_ATTACK);
	}
}

static void alarmOthers(const Ped& victim, int attacker, float ax, float ay, bool died, bool respect=false) {
	const bool turf=died && attacker==TARGET_PLAYER && victim.gang!=0xFF &&
	                scm_host::vm().gangCasualty(victim.gang,victim.x,victim.y,victim.z);
	informFriends(victim,attacker,9,respect,turf ? 30.f : 15.f);
	if (!died) return;
	const int vi=indexOf(victim);
	for (int i=0;i<MAX;++i) {
		Ped* o=pedAt(i);
		if (!o || i==vi || !alive(*o) || i==attacker || o->passengerCar || o->scriptFrozen ||
		    (attacker==TARGET_PLAYER && ignoresPlayer(*o))) continue;
		const float dx=o->x-victim.x,dy=o->y-victim.y;
		if (o->gang==0xff && !isCop(*o) && dx*dx+dy*dy<196.f && o->task!=TASK_ATTACK &&
		    !respondToEvent(*o,11,vi,victim.x,victim.y)) {
			startFlee(*o,ax,ay,420+irand(300),attacker);
			o->event.begin(11,TASK_FLEE);
		}
	}
}

static void attackerPos(int attacker, float& x, float& y) {
	if (attacker == TARGET_PLAYER) { x = player::g.x; y = player::g.y; return; }
	const Ped* o = pedAt(attacker);
	if (o) { x = o->x; y = o->y; }
}

// CEventHandler: convert supported scripted responses to local task types.
// The reduced relationship model has respect, hate, like and dislike columns.
static int eventResponse(Ped& p, int event, int source, bool* inform=nullptr) {
	int decision=p.decision;
	if (!p.scriptOwned || !decision) {
		if (p.scriptOwned || (event!=11 && event!=15) || p.recruited || p.groupSlot ||
		    (p.pedType!=peddata::PT_CIVMALE && p.pedType!=peddata::PT_CIVFEMALE) ||
		    (source==TARGET_PLAYER && friendOfPlayer(p))) return -1;
		const int nerve=p.stat ? int(p.stat->temper)-p.stat->fear : 0;
		decision=65536+(nerve>20 ? 3 : nerve< -20 ? 4 : 2);
	}
	const Ped* other = source >= 0 ? pedAt(source) : nullptr;
	int relation = 3;
	if (source==TARGET_PLAYER || other) {
		const int type=other ? int(other->socialType) : int(peddata::PT_PLAYER1);
		const int value=attitude(p,type);
		if (other ? hates(p,*other) : hatesPlayer(p)) relation=1;
		else if (value==scm::Attitudes::Respect || (!other && p.groupSlot && p.groupLeader==TARGET_PLAYER)) relation=0;
		else if (value==scm::Attitudes::Like || (other && p.pedType==other->pedType)) relation=2;
	}
	const int task = scm_host::vm().pedEventTask(decision, p.reaction, event, relation, p.passengerCar != 0, irand(32768));
	switch (task) {
	case 200: case 203: case 251: return TASK_STAND;
	case 300: case 600: case 920: case 935:
		if (!p.passengerCar && p.script.interruptible() && p.task<=TASK_FOLLOW) {
			if (other) p.heading=headingTo(other->x-p.x,other->y-p.y);
			else if (source==TARGET_PLAYER) p.heading=headingTo(player::g.x-p.x,player::g.y-p.y);
			p.event.begin(event);
		}
		return TASK_STAND;
	case 601: return TASK_HANDSUP;
	case 603: return TASK_DIVE;
	case 427: return TASK_COWER;
	case 726: case 927: return TASK_FLEE;
	case 1200: case 1502: case 1700:
		if (source==TARGET_NONE || relation==0 || !p.script.interruptible()) return TASK_STAND;
		if (inform) *inform=task==1700; // damage notifies once via alarmOthers
		else informFriends(p,source,event,task==1700);
		return TASK_ATTACK;
	case 311: case 412: case 415: return TASK_COWER;
	case 413: return TASK_HANDSUP;
	case 908: case 909: case 910: case 911: return TASK_FLEE;
	case 1020: case 1022: case 1024: case 1029:
	case 1000: case 1001: case 1002: case 1028: case 1105: return source == TARGET_NONE ? TASK_STAND : TASK_ATTACK;
	default: return -1;
	}
}

static bool respondToEvent(Ped& p, int event, int source, float x, float y) {
	if (p.event.blocks(event) || p.scriptFrozen || !p.script.interruptible()) return true;
	if (p.event.current(p.task)==event && p.event.task) return true;
	const int task=eventResponse(p,event,source);
	if (task==TASK_STAND) return true;
	if (p.passengerCar) {
		if (task>=0) p.event.begin(event);
		return true; // seated actors must not start a pedestrian movement task
	}
	if (task<0 || task==TASK_DIVE) {
		if (event==12) p.event.begin(event,TASK_DIVE);
		return false;
	}
	p.event.begin(event,task);
	p.script.stop();
	if (task == TASK_ATTACK) startAttack(p, source, event == 36);
	else if (task == TASK_FLEE) startFlee(p, x, y, 480,source);
	else {
		p.thx = x; p.thy = y;
		p.fleePlayer=source==TARGET_PLAYER;
		setTask(p, task, 180);
	}
	return true;
}

// Persistent SCM drops must survive removal of the original ped. If the
// temporary pickup pool is full, retain the existing body collection path.
static void dropInventory(Ped& p) {
	auto* state=p.actorState;
	if (!state || state->dropped || !state->combat.persistDrops || !state->combat.dropWeapon ||
	    !scm::Inventory::supported(p.weapon)) return;
	const int n=state->inventory.ammo(p.weapon);
	state->dropped=scm_host::host().pickups.deathDrop(scm::Inventory::model(p.weapon),n>0 ? n : 1,
	                                               p.x,p.y,p.z,p.area)!=0;
}

// Drop once at the landing position. If scripts need the remaining slots,
// only the unplaced rewards can still be collected from the body.
static void deadPedPickups(Ped& p) {
	if (p.task != TASK_DEAD || p.health > 0) return;
	auto* state = p.actorState;
	const int type = p.weapon;
	const bool gear = (!p.scriptOwned || (state && state->combat.dropWeapon && !state->dropped)) &&
	                  scm::Inventory::supported(type);
	const int ammo = state ? state->inventory.ammo(type) : type >= player::WEAPON_PISTOL ? 12 : 1;
	if (!p.dropped) {
		p.dropped = true;
		auto& pool = scm_host::host().pickups;
		const uint32_t vb = timing::vblanks();
		const float side = gear && p.money ? .48f : 0.f;
		if (scm_host::ready()) {
			if (p.money && pool.streetDrop(1212, p.money, p.x-side, p.y, p.z, p.area, vb))
				p.money = 0;
			if (gear && pool.streetDrop(scm::Inventory::model(type), ammo > 0 ? ammo : 1,
			                            p.x+side, p.y, p.z, p.area, vb)) {
				p.weapon = 0;
				if (state) state->dropped = true;
			}
		}
		return;
	}
	auto& cj = player::g;
	if ((!p.money && !gear) || p.t < 45 || cj.inVehicle || cj.health <= 0 ||
	    fabsf(cj.z-p.z) > 2.f || !scm_host::controlOn()) return;
	const float dx = cj.x-p.x, dy = cj.y-p.y;
	if (dx*dx + dy*dy > 1.f) return;
	if (p.money) {
		cj.money = p.money > 99999999-cj.money ? 99999999 : cj.money+p.money;
		p.money = 0;
	}
	if (gear) {
		player::giveWeapon(type, ammo > 0 ? ammo : 1);
		p.weapon = 0;
		if (state) state->dropped = true;
	}
}

static bool fightsBack(const Ped& p, int attacker) {
	const bool hurt = p.health < 25.f;
	const bool committed = p.target == attacker && (p.task == TASK_ATTACK ||
	    ((p.task == TASK_HIT || p.task == TASK_FALL || p.task == TASK_GETUP) && p.after == TASK_ATTACK));
	if (committed && !hurt) return true;
	const int temper = p.stat ? p.stat->temper : 50;
	const int fear = p.stat ? p.stat->fear : 50;
	return irand(100) < fightChance(temper, fear, hurt, p.task == TASK_FLEE);
}

// CTaskSimpleFight. Only a ready opponent can guard, never a surprised
// bystander, a falling victim or an attacker mid-swing.
static bool guardPunch(Ped& p, int attacker, float x, float y) {
	if (p.scriptOwned || p.task!=TASK_ATTACK || p.target!=attacker || p.sub!=2 ||
	    p.weapon!=player::WEAPON_UNARMED || p.passengerCar || p.assault || p.pursuingWanted ||
	    fabsf(wrap(headingTo(x-p.x,y-p.y)-p.heading))>1.1f) return false;
	const int temper=p.stat ? p.stat->temper : 50, fear=p.stat ? p.stat->fear : 50;
	if (irand(100)>=guardChance(temper,fear,p.health<25.f)) return false;
	p.sub=3;
	p.t=0;
	// Confident fighters counter after the guard. Normal crowd limits still apply.
	p.attackCooldown=temper>fear && p.health>=25.f ? 15 : 40+irand(30);
	aeped::pedHit(voicePos(p));
	return true;
}

// CEventDamage (decision makers reduced to the ped type and its stats).
// `move`: the melee.dat move of a melee hit (-1 otherwise).
static bool damage(Ped& p, float dmg, float fx, float fy, DamageKind kind, int weapon, int attacker, bool knockDown,
                   float vx = 0.0f, float vy = 0.0f, int move = -1, int sourceCar = -1) {
	using R = scm::EntityRules;
	static constexpr uint16_t kinds[] = { R::Melee, R::Bullet, R::Collision, R::Explosion, R::Fire, 0 };
	if (kind==DMG_BULLET && p.passengerCar && p.actorState && p.actorState->combat.protectedInCar) return false;
	if (dmg <= 0.f || !alive(p) || !p.rules.allows(kinds[kind], attacker == TARGET_PLAYER)) return false;
	if (kind==DMG_MELEE && weapon==player::WEAPON_UNARMED && move>=0 && move<melee::MOVE_GROUND &&
	    guardPunch(p,attacker,fx,fy)) return true;
	// CPedDamageResponseCalculator::AccountForPedDamageStats
	if (p.stat) dmg *= p.stat->defendWeakness / 20.f;
	if (kind == DMG_MELEE || kind == DMG_BULLET) {
		const Ped* source = attacker >= 0 ? pedAt(attacker) : nullptr;
		if (p.groupSlot && ((attacker == TARGET_PLAYER && p.groupLeader == TARGET_PLAYER) ||
		    (p.scriptOwned && source && source->groupSlot == p.groupSlot)))
			dmg = fminf(12.5f, dmg * 0.1f);
	}
	if (dmg > 0.f) {
		const int cause = kind == DMG_CAR ? scm::RunOver : kind == DMG_EXPLOSION ? scm::Blast :
		                  kind == DMG_FIRE ? int(player::WEAPON_FLAMETHROWER) : weapon;
		scm_host::pedDamaged(indexOf(p), attacker, sourceCar, attacker == TARGET_PLAYER, cause);
	}
	p.health -= p.actorState ? p.actorState->absorb(dmg) : dmg;
	if (p.health < 1.f) p.health = 0.f;
	const bool upper=p.health>0 && p.actorState && p.actorState->combat.upperOnly &&
	                 !knockDown && move!=melee::MOVE_GROUND && (kind==DMG_BULLET || kind==DMG_MELEE);
	if (!upper && p.script.active() && (p.health <= 0 || p.script.interruptible())) {
		p.script.stop();
		p.poseValid = false;
	}
	const float rel = wrap(headingTo(fx - p.x, fy - p.y) - p.heading);   // 0 = attacker in front, > 0 on the left
	const bool front = fabsf(rel) < PI * 0.25f, back = fabsf(rel) > PI * 0.75f;
	const aeped::Pos vp = voicePos(p);
	if (kind == DMG_BULLET) aeped::bulletHitPed(vp);
	else if (kind == DMG_MELEE || kind == DMG_CAR) aeped::pedHit(vp);
	if (attacker==TARGET_PLAYER && dmg>0 && (kind<=DMG_CAR || kind==DMG_FIRE)) {
		const int cause=kind==DMG_FIRE ? int(player::WEAPON_FLAMETHROWER) : weapon;
		player::registerCrime(wanted_rules::damage(isCop(p),cause,kind==DMG_CAR),2+indexOf(p),p.gang!=0xff);
	}
	p.vx = vx;
	p.vy = vy;
	p.vz = kind == DMG_CAR ? 2.5f + hw_sqrtf(vx * vx + vy * vy) * 0.15f : kind == DMG_EXPLOSION ? 6.0f : 0.0f;
	if (p.health <= 0.0f) {
		if (attacker==TARGET_PLAYER) {
			const auto* model=peddata::model(p.pedIndex);
			scm_host::vm().modelKills.add(model ? model->modelId : 0);
			const int cause=kind==DMG_CAR ? scm::RunOver : kind==DMG_EXPLOSION ? scm::Blast :
			                kind==DMG_FIRE ? int(player::WEAPON_FLAMETHROWER) : weapon;
			if (model) scm_host::vm().frenzyEvent(model->modelId,cause);
		} else if (attacker>=0) {
			auto* killer=pedAt(attacker);
			if (killer && killer->actorState && killer->actorState->combat.signalAfterKill) killer->signalTicks=45;
		}
		// CTaskComplexDie: KO_* by the weapon and the side it came from
		p.health = 0.0f;
		if (p.waveMember) {
			p.waveMember=false;
			scm_host::vm().waveDefeat();
		}
		dropInventory(p);
		if (kind == DMG_BULLET) p.clip = front ? (irand(2) ? "KO_shot_front" : "KO_shot_stom") : back ? "KO_skid_back" : rel > 0.0f ? "KO_spin_L" : "KO_spin_R";
		else p.clip = front ? "KO_skid_front" : back ? "KO_skid_back" : rel > 0.0f ? "KO_spin_L" : "KO_spin_R";
		if (move == melee::MOVE_GROUND) p.clip = p.getup && !strcmp(p.getup, "getup_front") ? "FLOOR_hit_f" : "FLOOR_hit";
		if (!scm_host::ambientSpeechMuted(indexOf(p))) aeped::sayPedPain(p.female, kind >= DMG_CAR ? aeped::PAIN_PED_DEATH_HIGH : aeped::PAIN_PED_DEATH_LOW, vp);
		p.deathFrame = s_frame;
		p.target = TARGET_NONE;
		setTask(p, TASK_FALL);
		float ax = fx, ay = fy;
		attackerPos(attacker, ax, ay);
		alarmOthers(p, attacker, ax, ay, true);
		return true;
	}
	if (p.voiceCd <= 0 && !scm_host::ambientSpeechMuted(indexOf(p))) {
		aeped::sayPedPain(p.female, aeped::PAIN_PED_GENERIC, vp);
		p.voiceCd = 90;
	}
	p.event.begin(9);
	if (upper) {
		scm::Animation hit{"HIT_front","ped",0x0946,400,20,false,true,true,false,false,false};
		if (!front) strcpy(hit.name,back ? "HIT_back" : rel>0.f ? "HIT_L" : "HIT_R");
		p.script.play(skel(p),hit);
		p.poseValid=false;
		return true;
	}
	if (p.actorState && p.actorState->combat.vest && kind==DMG_BULLET) return true;
	// A nonlethal hit must not lose a scripted fall's hold time or get-up task.
	if (p.recoveryOp && (p.task==TASK_FALL || p.task==TASK_GETUP) && (kind==DMG_MELEE || kind==DMG_BULLET))
		return true;
	// the response once the reaction is over
	uint8_t after = TASK_FLEE;
	const auto reaction = p.scriptOwned ? p.reaction : scm::Reaction::Normal;
	bool inform=false;
	const int response = eventResponse(p,9,attacker,&inform);
	if (attacker == TARGET_PLAYER && ignoresPlayer(p)) after = TASK_STAND;
	else if (response >= 0) {
		after = (uint8_t)response;
		if (after == TASK_ATTACK) p.target = (int8_t)attacker;
	} else if (reaction == scm::Reaction::Passive) after = TASK_STAND;
	else if (kind==DMG_MELEE && !p.scriptOwned && !isCop(p) && p.gang==0xff && p.health<25.f &&
	         p.stat && p.stat->fear>p.stat->temper) after=TASK_FLEE;
	else if (attacker != TARGET_NONE && reaction != scm::Reaction::Weak &&
	         (reaction == scm::Reaction::Tough || p.gang != 0xFF || isCop(p) ||
	                                (kind == DMG_MELEE && fightsBack(p, attacker)))) {
		after = TASK_ATTACK;
		p.target = (int8_t)attacker;
	}
	p.fleePlayer=attacker==TARGET_PLAYER;
	attackerPos(attacker, p.thx, p.thy);
	if (attacker == TARGET_NONE) { p.thx = fx; p.thy = fy; }
	if (move == melee::MOVE_GROUND) {
		// kicked while down (AGROUND): FLOOR_hit on the back, _f face down; stays down
		p.clip = p.getup && !strcmp(p.getup, "getup_front") ? "FLOOR_hit_f" : "FLOOR_hit";
		setTask(p, TASK_FALL);
	} else if (knockDown || kind == DMG_CAR || kind == DMG_EXPLOSION) {
		// CTaskComplexFallAndGetUp
		if (kind == DMG_CAR && !front && !back) { p.clip = rel > 0.0f ? "KD_left" : "KD_right"; p.getup = "getup"; }
		else if (back) { p.clip = "KO_skid_back"; p.getup = "getup_front"; }
		else { p.clip = "KO_skid_front"; p.getup = "getup"; }
		setTask(p, TASK_FALL);
	} else {
		// CTaskSimpleBeHit::StartAnim: the attacker's fist move from the front
		// (HitA_1..3), else HIT_front / back / L / R
		p.clip = front ? (move >= 0 ? melee::frontHitClip(move) : "HIT_front") : back ? "HIT_back" : rel > 0.0f ? "HIT_L" : "HIT_R";
		setTask(p, TASK_HIT);
	}
	if (after == TASK_ATTACK) {
		if (p.actorState) p.actorState->acquaintanceAttack = false;
		p.pursuingWanted = false;
		p.lostT = 0;
	}
	p.after = after;
	p.dur = 480 + irand(360);   // flee time
	p.leader = -1;
	float ax = fx, ay = fy;
	attackerPos(attacker, ax, ay);
	alarmOthers(p,attacker,ax,ay,false,inform);
	return true;
}

static DamageKind traceKind(int cause) {
	using R = scm::EntityRules;
	switch (R::proofFor(cause)) {
	case R::Fire: return DMG_FIRE;
	case R::Explosion: return DMG_EXPLOSION;
	default: return cause == player::WEAPON_SPRAYCAN ? DMG_SPRAY : DMG_BULLET;
	}
}

static void damageTarget(Ped& p, float dmg, DamageKind kind, int move = -1) {
	if (p.target == TARGET_PLAYER) {
		if (friendOfPlayer(p)) dmg = fminf(12.5f / 0.33f, dmg * 0.1f);
		if (kind == DMG_MELEE) {
			player::meleeHitBy(p.x, p.y, move, dmg, indexOf(p), p.weapon, p.fightStyle);
		} else {
			const auto& policy = scm_host::rules();
			if (kind == DMG_BULLET && player::g.inVehicle && policy.playerCombat.protectedInCar) return;
			if (!policy.player.allows(scm::EntityRules::proofFor(p.weapon))) return;
			player::takeDamage(dmg, indexOf(p), p.weapon);
			if (kind == DMG_BULLET) aeped::bulletHitPed({ player::g.x, player::g.y, player::g.z + 1.0f });
		}
		return;
	}
	if (Ped* o = pedAt(p.target))
		damage(*o, dmg, p.x, p.y, kind, p.weapon, indexOf(p), move >= 0 && melee::knocksDown(p.fightStyle, move), 0.0f, 0.0f, move);
}

// ----------------------------------------------------------------------------
// Movement + pose
// ----------------------------------------------------------------------------
static const pedmove::PoseApi k_api = { pedanim::apiPose, pedanim::apiPhase, pedanim::apiEnded };

static void applyRoot(Ped& p) {
	if (p.anim.rootX == 0.f && p.anim.rootY == 0.f) return;
	if (p.scriptOwned && (p.stay || (p.actorState && p.actorState->timedStand) || (p.holdPosition &&
	    (p.task == TASK_ATTACK || p.task == TASK_FLEE || p.task == TASK_DIVE || p.task == TASK_HIT)))) return;
	const float c = fcos(p.heading), s = fsin(p.heading);
	p.x += p.anim.rootX * c - p.anim.rootY * s;
	p.y += p.anim.rootX * s + p.anim.rootY * c;
}

// SetRealMoveAnim for an AI ped: the move blend chases `blend` (walk 1, run
// 2) at PlayerControlZelda's rate, the motion group's clips do the rest.
static bool duckRequested(const Ped& p) {
	return p.actorState && p.actorState->duckRequested && !p.passengerCar;
}

static void locomote(Ped& p, float want, float blend, bool sprint, int dt) {
	const mdl::Model* sk = skel(p);
	// CPed::SetStayInSamePlace allows turning and explicit walking orders.
	if (p.holdPosition && (p.task==TASK_ATTACK || p.task==TASK_FLEE)) blend=0;
	if (blend>0 && p.actorState) want+=p.actorState->combat.sway(s_frame);
	pedmove::turn(p.heading, want, DT * (float)dt, false);
	p.move.prevBlend = p.move.moveBlend;
	const float step = 0.035f * (float)dt;
	p.move.moveBlend = blend <= 0.f ? 0.f : pedApproach(p.move.moveBlend, blend, step);
	p.move.moveState = p.move.moveBlend <= 0.0f ? pedmove::PEDMOVE_NONE : p.move.moveBlend > 1.0f ? pedmove::PEDMOVE_RUN : pedmove::PEDMOVE_WALK;
	pedanim::bind(&p.anim, sk, dt);
	if (duckRequested(p)) {
		const bool moving = blend > 0.f;
		const cj::Clip clip = { moving ? "GunCrouchFwd" : "WEAPON_crouch", 1.f, true, moving, false, false, 0.f };
		pedmove::suspend(p.move);
		pedanim::pose(p.anim, sk, &clip, 1, dt);
	} else pedmove::setRealMoveAnim(p.move, p.mo, sprint && blend > 0.0f, false, DT * (float)dt, k_api);
	pedanim::advance(p.anim, sk, dt);
	applyRoot(p);
}

// CTaskComplexDie: freeze only a fully sampled landing. The last cached
// pose may predate the fall if the ped was off screen or skipped by GX.
static void finishDeath(Ped& p) {
	const auto* sk = skel(p);
	if (!pedanim::playing(p.anim, p.clip)) p.clip = "KO_skid_front";
	const cj::Clip end = { p.clip, 1.f, false, false, true, true, 1.f };
	pedanim::reset(p.anim);
	pedanim::pose(p.anim, sk, &end, 1);
	p.still = true;
	p.poseValid = false;
}

static void oneShot(Ped& p, const char* clip, bool loop, bool extract, int dt) {
	const mdl::Model* sk = skel(p);
	const bool restart = p.t == 0;
	// HitA_* contains metres of staged XY travel. Strip it from the pose
	// without moving the collision body. Keep the authored vertical motion.
	const bool hit = p.task == TASK_HIT || p.recoveryOp==0x0622;
	const bool fall = p.task == TASK_FALL || p.task == TASK_DEAD;
	const cj::Clip c = { clip, 1.0f, loop, extract, false, restart, 0.0f };
	pedmove::suspend(p.move);
	pedanim::pose(p.anim, sk, &c, 1, dt, hit);
	if (sk && (hit || fall || p.task == TASK_GETUP) && !pedanim::playing(p.anim, clip)) {
		if (fall && p.health <= 0.f) {
			// Keep a grounded victim down if the finishing kick clip is absent.
			const bool down = !strncmp(clip, "FLOOR_", 6);
			p.clip = "KO_skid_front";
			const cj::Clip fallback = { p.clip, 1.f, false, false, false, true, down ? 1.f : 0.f };
			pedanim::pose(p.anim, sk, &fallback, 1, 0);
			pedanim::advance(p.anim, sk, dt);
			return;
		}
		// An empty blend draws the sideways DFF bind pose. Try a compact
		// floor clip first, then the resident stance. Keep clipDone's timeout.
		const bool front = p.getup && !strcmp(p.getup, "getup_front");
		const char* floor = front ? "FLOOR_hit_f" : "FLOOR_hit";
		if (fall && p.recoveryOp && !pedanim::playing(p.anim,clip)) {
			// A resident grounded pose also covers a missing streamed dive.
			const cj::Clip down = { "KO_skid_front", 1.f, false, false, true, restart, 1.f };
			pedanim::pose(p.anim,sk,&down,1,0);
		} else if (fall && strcmp(clip, floor)) {
			const cj::Clip down = { floor, 1.f, false, false, false, restart, 0.f };
			pedanim::pose(p.anim, sk, &down, 1, 0);
		}
		if (!fall || (!p.recoveryOp && !pedanim::playing(p.anim, floor))) {
			const cj::Clip stance = { "FIGHTIDLE", 1.f, true, false, false, false, 0.f };
			pedanim::pose(p.anim, sk, &stance, 1, 0);
		}
	}
	pedanim::advance(p.anim, sk, dt);
	if (extract) {
		if (p.recoveryOp==0x0673 || p.task==TASK_DIVE) {
			p.anim.rootX=0.f;
			p.anim.rootY=evadeStep(p.t,dt,p.recoveryOp==0x0673 || !strcmp(clip,"EV_dive"));
		}
		applyRoot(p);
	}
}

static bool clipDone(const Ped& p, const char* clip) {
	return pedanim::ended(p.anim, clip) || (!pedanim::playing(p.anim, clip) && p.t > 20);
}

// CTaskComplexAvoidOtherPedWhileWandering, reduced: turn away from a ped / CJ
// standing in the way.
static float avoid(Ped& p, float want, int dt) {
	if ((p.avoidT -= dt) > 0) return want + p.steer;
	p.avoidT = 8;   // re-scanned every 8 ticks: the steer holds in between
	float fx = 0.f, fy = 0.f;
	bool haveDirection = false;
	float steer = 0.0f;
	const auto origin = agentXY(p.x, p.y);
	auto test = [&](float ox, float oy) {
		// The 1.6 x 0.75 m steering window fits inside a 2 m radius.
		if (!agentInBox(origin, ox, oy, 16)) return;
		if (!haveDirection) {
			fx = -fsin(want);
			fy = fcos(want);
			haveDirection = true;
		}
		const float dx = ox - p.x, dy = oy - p.y;
		const float along = dx * fx + dy * fy, side = dx * fy - dy * fx;
		if (along > 0.1f && along < 1.6f && fabsf(side) < 0.75f) steer += side >= 0.0f ? 0.7f : -0.7f;
	};
	if (!player::g.inVehicle) test(player::g.x, player::g.y);
	for (int i = 0; i < MAX; i++) {
		const Ped* o = pedAt(i);
		if (o && o != &p && alive(*o)) test(o->x, o->y);
	}
	p.steer = steer > 0.9f ? 0.9f : steer < -0.9f ? -0.9f : steer;
	return want + p.steer;
}

static void fireAt(Ped& p, float tx, float ty, float tz, float d, bool point = false, bool* hit=nullptr) {
	p.shotFrame = s_frame + 1;
	// A witness must still see the suspect when scanning for a target.
	if (!p.scriptOwned && !isCop(p) && scm_host::rules().ambientCrime) p.crimeTicks=900;
	aeweapon::fire(p.weapon, p.x, p.y, p.z + 1.2f);
	const float a[3] = { p.x, p.y, p.z + 1.3f };
	float b[3] = { tx, ty, point ? tz : tz + 1.1f };
	// CWeapon::FireInstantHit for a ped: worse with distance, blocked by the map
	float chance = 0.75f - d * 0.025f;
	chance = chance < 0.15f ? 0.15f : chance > 0.7f ? 0.7f : chance;
	if (p.actorState) chance = p.actorState->combat.hitChance(chance);
	if (frand() >= chance) {
		b[0] += (frand() - 0.5f) * 1.4f;
		b[1] += (frand() - 0.5f) * 1.4f;
		weaponmodel::addTracer(a, b, false, true);
		return;
	}
	if (p.near && col::available()) {
		col::Hit h;
		if (col::castSegment(a, b, h)) {
			for (int k = 0; k < 3; k++) b[k] = a[k] + (b[k] - a[k]) * h.t;
			weaponmodel::addTracer(a, b, true, true);
			return;
		}
	}
	weaponmodel::addTracer(a, b, true, true);
	const float dmg = p.weapon == player::WEAPON_MICRO_UZI || p.weapon == player::WEAPON_TEC9 ? 5.0f
	                  : p.weapon == player::WEAPON_DESERT_EAGLE ? 14.0f : p.weapon == player::WEAPON_AK47 ? 9.0f : 8.0f;
	if (hit) *hit=true;
	if (point) return; // A point has no actor handle. Never damage the previous target.
	damageTarget(p, dmg, traceKind(p.weapon));
}

static void advanceScript(Ped& p, int dt) {
	if (!p.script.active()) return;
	p.script.advance(dt, skel(p));
	if (p.still || !p.script.active()) p.poseValid = false;
}

// Steer past the end of a vehicle when a path leaves the door on
// one side and heads back through the body (e.g. after TASK_LEAVE_CAR).
static bool aroundVehicle(const Ped& p, float& dx, float& dy) {
	const auto origin=agentXY(p.x,p.y);
	for (int i=0; i<veh::MAX; ++i) {
		const auto* v=veh::get(i);
		if (!v || v->noCollision || v->hidden || !v->inArea(world::area()) ||
		    !agentInBox(origin,v->pos[0],v->pos[1],49) || fabsf(v->pos[2]-p.z)>2.5f) continue;
		const auto* m=vehmdl::get(v->model);
		if (!m) continue;
		const float pos[]={p.x,p.y,p.z+1};
		float local[3];
		veh::toLocal(*v,pos,local);
		if (local[2]<m->bmin[2]-.3f || local[2]>m->bmax[2]+.2f ||
		    local[1]<m->bmin[1]-PED_R || local[1]>m->bmax[1]+PED_R) continue;
		const float sign=local[0]<0 ? -1.f : 1.f;
		const float edge=sign*(sign<0 ? m->bmin[0] : m->bmax[0])+PED_R;
		const float gap=sign*local[0]-edge;
		if (gap<-.2f || gap>.8f || gap+sign*(dx*v->right[0]+dy*v->right[1])>=0) continue;
		const float along=dx*v->fwd[0]+dy*v->fwd[1];
		const float end=along>0 ? m->bmax[1]+PED_R+.4f : m->bmin[1]-PED_R-.4f;
		const float side=sign*(.3f-gap);
		dx=side*v->right[0]+(end-local[1])*v->fwd[0];
		dy=side*v->right[1]+(end-local[1])*v->fwd[1];
		return true;
	}
	return false;
}

static bool freeWalker(const Ped& p) {
	return p.task == TASK_WANDER && !p.area && p.near && alive(p) &&
	       (p.pedType == peddata::PT_CIVMALE || p.pedType == peddata::PT_CIVFEMALE) &&
	       !p.scriptOwned && (!p.script.state || (s_encounter.shaking && s_encounter.involves(p))) &&
	       !p.scriptFrozen && !p.scriptedStand &&
	       !p.groupSlot && p.leader < 0 && !p.recruited && !p.stay && !p.holdPosition &&
	       !p.approaching && !p.atDoor && !p.passengerCar && !p.signalTicks &&
	       !p.event.ticks && !p.weapon && !p.vz;
}

static bool withinEarshot(const Ped& a, const Ped& b) {
	const float dx = b.x - a.x, dy = b.y - a.y;
	const float d2 = dx * dx + dy * dy;
	return d2 >= 0.81f && d2 <= 5.76f && fabsf(a.z - b.z) < 0.55f;
}

static bool encounterSight(const Ped& a,const Ped& b) {
	const float from[]={a.x,a.y,a.z+1.5f}, to[]={b.x,b.y,b.z+1.5f};
	return scm_host::host().clearActorSight(0,0,from,to);
}

static bool detained(const Ped& p) {
	return p.detained || (p.actorState && p.actorState->combat.detained);
}

static bool wantedSuspect(const Ped& p) {
	if (!alive(p) || detained(p) || p.passengerCar || p.atDoor || p.approaching) return false;
	return p.actorState ? p.actorState->combat.wanted : p.crimeTicks && scm_host::rules().ambientCrime;
}

// Use the existing staggered acquaintance scan. No additional population or
// per-frame search. Only start short, unarmed incidents between free walkers.
static bool streetAssault(Ped& a,Ped& b) {
	if (s_crimeDelay>0 || !scm_host::rules().ambientCrime || !freeWalker(b) ||
	    s_encounter.involves(b) || a.gang==0xff || a.weapon || !a.near || a.scriptOwned ||
	    a.groupSlot || a.leader>=0 || a.task!=TASK_WANDER || a.crimeTicks ||
	    fabsf(a.z-b.z)>1.f || !canSee(a,b.x,b.y,b.z,5.f) ||
	    !scm_host::host().ambientEvents() || !scm_host::controlOn()) return false;
	startAttack(a,indexOf(b));
	a.assault=true;
	a.crimeTicks=900;
	s_crimeDelay=1200+irand(1200);
	return true;
}

static void updateEncounter(int dt) {
	if (s_crimeDelay>0) s_crimeDelay-=dt;
	auto& e = s_encounter;
	if (e.first) {
		const int before=e.ticks;
		e.ticks += dt;
		if (!freeWalker(*e.first) || (e.second && (!freeWalker(*e.second) ||
		    !withinEarshot(*e.first,*e.second) || (e.ticks%15<dt && !encounterSight(*e.first,*e.second)))) ||
		    e.ticks >= (e.second ? (e.argument ? 192 : 312) : 150)) { e.stop(); return; }
		if (e.second && !e.argument && before<30 && e.ticks>=30) {
			const float dx=e.first->x-e.second->x,dy=e.first->y-e.second->y;
			// Ambient greetings never evict a mission animation block.
			if (dx*dx+dy*dy<=1.35f*1.35f && animstore::scriptBlock("gangs")!=animstore::NO_BLOCK) {
				scm::Animation clip={"hndshkca","gangs",0x0823,-1,8,false,true,true,false,false,false};
				e.shaking=e.first->script.play(skel(*e.first),clip);
				strcpy(clip.name,"hndshkcb");
				if (e.shaking && !e.second->script.play(skel(*e.second),clip)) e.finishGreeting();
			}
		}
		if (e.shaking && (!e.first->script.state || !e.second->script.state)) {
			e.finishGreeting();
			e.ticks=30;
		}
		return;
	}
	// Only one walker looks for a partner per scan, even in a dense crowd.
	e.delay -= dt;
	if (e.delay > 0) return;
	e.delay = 24;
	for (int n = 0; n < MAX; ++n) {
		Ped* a = pedAt(e.cursor);
		if (++e.cursor == MAX) e.cursor = 0;
		if (!a || !freeWalker(*a) || a->t < 120) continue;
		for (int i = 0; i < MAX; ++i) {
			Ped* b = pedAt(i);
			if (!b || a == b || !freeWalker(*b) || b->t < 120 ||
			    !withinEarshot(*a, *b) || !encounterSight(*a,*b)) continue;
			const float dx=b->x-a->x,dy=b->y-a->y,d2=dx*dx+dy*dy;
			if (!scm::Sight::inFront(-fsin(a->heading)*dx+fcos(a->heading)*dy,d2) &&
			    !scm::Sight::inFront(fsin(b->heading)*dx-fcos(b->heading)*dy,d2)) continue;
			e.first = a;
			e.second = b;
			const int temper = (a->stat ? a->stat->temper : 50) + (b->stat ? b->stat->temper : 50);
			e.argument = irand(600) < temper;
			if (!e.argument && d2<=1.35f*1.35f) animstore::requestGreeting();
			return;
		}
		if (!irand(12)) e.first = a;
		return;
	}
}

static void encounterStep(Ped& p, int dt) {
	const auto& e = s_encounter;
	Ped* other = e.first == &p ? e.second : e.first;
	const int t = e.ticks;
	const char* clip = nullptr;
	bool loop = false;
	if (!other) {
		clip = p.female ? "roadcross_female" : "roadcross";
		loop = true;
	} else {
		pedmove::turn(p.heading, headingTo(other->x - p.x, other->y - p.y), DT * dt, false);
		const bool first = e.first == &p;
		if (e.shaking) { locomote(p,p.heading,0.f,false,dt); return; }
		if (e.argument) {
			if (first && t >= 30 && t < 102) clip = "fucku";
			if (!first && t >= 102) clip = "fucku";
		} else if (t >= 252) {
			clip = first ? "endchat_01" : "endchat_02";
		} else if (t >= 30 && first == (t < 141)) {
			clip = "IDLE_chat";
			loop = true;
		}
	}
	if (clip && other) {
		const auto* sk = skel(p);
		if (pedanim::gesture(p.anim, sk, p.mo.idle, clip, loop, dt)) {
			pedmove::suspend(p.move);
			pedanim::advance(p.anim, sk, dt);
			return;
		}
		s_encounter.stop();
	} else if (clip) {
		// Road-crossing clips include the complete standing pose.
		oneShot(p, clip, loop, false, dt);
		if (pedanim::playing(p.anim, clip)) return;
		s_encounter.stop(); // clip unavailable under STREAM pressure
	}
	locomote(p, p.heading, 0.f, false, dt);
}

// CTaskComplexSmartFleePoint. Only inspect resident links. Check the
// winning path for a wall, with at most one alternate ray per decision.
static void chooseEscape(Ped& p, float ax, float ay, int avoidNode) {
	const auto* n=peddata::node(p.from);
	if (!n) return;
	const float inv=1.f/fmaxf(1.f,hw_sqrtf(ax*ax+ay*ay));
	const float fx=-fsin(p.heading), fy=fcos(p.heading);
	int best=-1, second=-1;
	float score=-100.f, runner=-100.f;
	for (int i=0; i<n->numLinks && i<12; ++i) {
		const int id=peddata::link(n,i);
		const auto* b=peddata::node(id);
		if (!b || (b->flags & peddata::PATHNODE_SWITCHED_OFF)) continue;
		const float dx=peddata::nodeX(b)-p.x, dy=peddata::nodeY(b)-p.y;
		const float len=hw_sqrtf(dx*dx+dy*dy);
		if (len<1.f || fabsf(peddata::nodeZ(b)-p.z)>2.f+.55f*len) continue;
		bool through=false;
		for (int j=0;j<b->numLinks && j<6;++j) {
			const int out=peddata::link(b,j);
			const auto* c=peddata::node(out);
			if (out!=p.from && c && !(c->flags & peddata::PATHNODE_SWITCHED_OFF)) { through=true; break; }
		}
		const float rank=(3.f*(dx*ax+dy*ay)*inv+fx*dx+fy*dy)/len
		                 -(through ? 0.f : 2.5f)-(id==avoidNode ? 5.f : 0.f);
		if (rank>score) { runner=score; second=best; score=rank; best=id; }
		else if (rank>runner) { runner=rank; second=id; }
	}
	for (int id : {best,second}) {
		const auto* b=peddata::node(id);
		if (b && lineOfSight(p,peddata::nodeX(b),peddata::nodeY(b),peddata::nodeZ(b))) {
			p.to=id;
			setTarget(p);
			return;
		}
	}
}

// CTaskSimpleArrestPed. A suspect is never a melee or shooting target
// just because a script marked them wanted. Use the same hold as on foot.
static void pursueSuspect(Ped& p,int dt) {
	Ped* s=p.target>=0 ? pedAt(p.target) : nullptr;
	if (!s || !wantedSuspect(*s) || p.t>=1200) {
		p.pursuingWanted=false;
		p.scanT=0;
		resumeWander(p);
		return;
	}
	const float dx=s->x-p.x,dy=s->y-p.y,dz=s->z-p.z,d2=dx*dx+dy*dy;
	if (d2>40.f*40.f) { resumeWander(p); return; }
	const float heading=headingTo(dx,dy);
	if (p.arrest.inReach(false,dx,dy,dz) && encounterSight(p,*s)) {
		locomote(p,heading,0.f,false,dt);
		oneShot(p,"ARRESTgun",true,false,dt);
		if (!p.arrest.advance(false,dt)) return;
		if (s->scriptOwned) scm_host::detainPed(p.target);
		else {
			s->crimeTicks=0;
			s->target=TARGET_NONE;
			setTask(*s,TASK_HANDSUP,600);
			s->detained=true;
		}
		resumeWander(p);
		return;
	}
	p.arrest={};
	locomote(p,avoid(p,heading,dt),2.f,false,dt);
}

// CTaskComplexMedicTreatInjuredPed. Recheck the patient at contact so
// recycled slots, mission actors and fatalities cannot be healed.
static Ped* patient(float x,float y,float z,float radius) {
	Ped* best=nullptr;
	float limit=radius*radius;
	for (int i=0;i<MAX;++i) {
		Ped* p=pedAt(i);
		if (!p || p->scriptOwned || !alive(*p) || p->health>60.f || p->passengerCar ||
		    p->atDoor || p->approaching || p->responding || p->task==TASK_ATTACK ||
		    fabsf(p->z-z)>2.f) continue;
		const float dx=p->x-x,dy=p->y-y,d=dx*dx+dy*dy;
		if (d<limit) { best=p; limit=d; }
	}
	return best;
}

bool patientNear(float x,float y,float z,float radius,float* pos,int* slot) {
	const auto* p=patient(x,y,z,radius);
	if (!p) return false;
	if (slot) *slot=indexOf(*p);
	pos[0]=p->x; pos[1]=p->y; pos[2]=p->z;
	return true;
}

static void scan(Ped& p,int i);

// Streamed movement clips can lose root motion after a vehicle exit.
// Wait through brief pauses, then restore the step before collision resolution.
static void recoverRoot(Ped& p,float x,float y,float speed,int dt) {
	if (p.x!=x || p.y!=y || p.stay) p.missingRootTicks=0;
	else if (p.missingRootTicks<15) p.missingRootTicks+=dt;
	else {
		const float step=speed*DT*dt;
		p.x-=fsin(p.heading)*step;
		p.y+=fcos(p.heading)*step;
	}
}

static void taskStep(Ped& p, int dt) {
	// 01F7 releases a pursuit immediately, even during a set-piece approach.
	if (!p.scriptOwned && isCop(p) && p.task==TASK_ATTACK && p.target==TARGET_PLAYER && ignoresPlayer(p)) {
		resumeWander(p);
		p.scanT=0;
		scan(p,indexOf(p));
	}
	if (p.crimeTicks) p.crimeTicks=scm_host::rules().ambientCrime && p.crimeTicks>dt ? p.crimeTicks-dt : 0;
	if (p.actorState && p.actorState->combat.detained && alive(p) && p.task<=TASK_ATTACK) {
		oneShot(p,"handsup",false,false,dt);
		return;
	}
	// CTaskSimpleStandStill uses the VM clock, including after streaming
	// or an AI LOD skip. Hit and recovery clips retain priority.
	if (p.actorState && p.actorState->timedStand && p.task<=TASK_ATTACK && alive(p)) {
		if (p.task!=TASK_STAND) setTask(p,TASK_STAND,0);
		locomote(p,p.heading,0,false,dt);
		return;
	}
	if (s_encounter.involves(p)) {
		if (freeWalker(p)) {
			encounterStep(p, dt);
			return;
		}
		s_encounter.stop();
	}
	if (p.signalTicks && alive(p) && p.task<=TASK_ATTACK) {
		p.arrest = {};
		p.signalTicks=p.signalTicks>dt ? p.signalTicks-dt : 0;
		oneShot(p,"FIGHTIDLE",true,false,dt);
		return;
	}
	// Follow in pairs. Explicit movement, timed waits and reactions take priority.
	if (p.groupSlot && !p.scriptedStand && !p.script.state && !p.stay &&
	    (p.task == TASK_WANDER || p.task == TASK_STAND)) {
		if (p.groupWait) {
			locomote(p, p.heading, 0, false, dt);
			return;
		}
		const bool cj = p.groupLeader == TARGET_PLAYER;
		const Ped* leader = cj ? nullptr : pedAt(p.groupLeader);
		if (cj ? player::g.health > 0 : leader && alive(*leader)) {
			const float h = cj ? player::g.heading : leader->heading;
			const float side = p.singleFile ? 0.f : (p.groupSlot & 1) ? 1.1f : -1.1f;
			const float back = 1.3f * (p.singleFile ? p.groupSlot : (p.groupSlot + 1) / 2);
			const float dx = (cj ? player::g.x : leader->x) - p.x + fcos(h) * side + fsin(h) * back;
			const float dy = (cj ? player::g.y : leader->y) - p.y + fsin(h) * side - fcos(h) * back;
			const float d2 = dx * dx + dy * dy;
			locomote(p, d2 > 0.36f ? headingTo(dx, dy) : h, d2 > 9 ? 2.f : d2 > 0.36f ? 1.f : 0.f, false, dt);
			return;
		}
	}
	switch (p.task) {
	case TASK_WANDER: {
		const auto* target=peddata::node(p.to);
		if (!target || (target->flags & peddata::PATHNODE_SWITCHED_OFF) ||
		    scm_host::vm().wanderMarks.blocked(p.to)) { resumeWander(p); break; }
		const float dx = p.tx - p.x, dy = p.ty - p.y;
		if (dx * dx + dy * dy < 0.5f) {
			const int n = nextNode(p.from, p.to);
			if (n < 0) { setTask(p,TASK_STAND,90); p.wanderPause=true; break; }
			p.from = p.to;
			p.to = n;
			setTarget(p);
		}
		float wx=p.tx-p.x, wy=p.ty-p.y;
		if (p.near && p.scriptOwned) aroundVehicle(p,wx,wy);
		locomote(p,avoid(p,headingTo(wx,wy),dt),1.f,false,dt);
		// CTaskComplexWanderStandard: now and then stop for a while
		if (p.t>600 && irand(5000)<dt) {
			setTask(p,TASK_STAND,120+irand(240));
			p.wanderPause=true;
		}
		break;
	}
	case TASK_STAND:
		if (p.responding && p.t<p.dur) {
			Ped* hurt=p.pedType==peddata::PT_MEDIC ? patient(p.tx,p.ty,p.z,7.f) : nullptr;
			if (hurt) {
				p.tx=hurt->x; p.ty=hurt->y;
				// A cooperative casualty waits for help. Never cancel a reaction.
				if (hurt->task==TASK_WANDER)
					setTask(*hurt,TASK_STAND,p.dur-p.t);
				else if (hurt->task==TASK_STAND && hurt->dur-hurt->t<p.dur-p.t)
					hurt->dur=hurt->t+p.dur-p.t;
			}
			float dx=p.tx-p.x,dy=p.ty-p.y;
			const float d2=dx*dx+dy*dy;
			// Only consecutive contact with the same patient counts. Removal
			// clears target even if the pool slot is reused on the next tick.
			if (hurt && d2<4.f && encounterSight(p,*hurt)) {
				const int id=indexOf(*hurt);
				if (p.target!=id) { p.target=id; p.sub=0; }
				pedmove::turn(p.heading,headingTo(dx,dy),DT*dt,false);
				oneShot(p,"DUCK_cower",true,false,dt);
				if ((p.sub+=dt)>=45) {
					hurt->health=100.f;
					p.target=TARGET_NONE;
					setTask(p,TASK_STAND,90);
				}
			} else {
				if (p.sub) p.target=TARGET_NONE;
				p.sub=0;
				// A patient can be within reach on the far side of the van.
				// Keep moving around it until the line of sight is clear.
				const bool detour=hurt && aroundVehicle(p,dx,dy);
				const bool walk=hurt || d2>12.f;
				const float facing=headingTo(dx,dy);
				const float x=p.x,y=p.y;
				locomote(p,walk && !detour ? avoid(p,facing,dt) : facing,walk ? 1.6f : 0.f,false,dt);
				if (hurt) recoverRoot(p,x,y,2.5f,dt);
			}
			break;
		}
		if (p.scriptAim) oneShot(p, (p.scriptCrouch || duckRequested(p)) ? "WEAPON_crouch" : "Gun_stand", true, false, dt);
		else locomote(p, p.heading, 0.0f, false, dt);
		if (!p.stay && !p.script.state && p.t >= p.dur) {
			if (p.wanderPause || !peddata::node(p.to)) resumeWander(p);
			else setTask(p,p.leader>=0 ? TASK_FOLLOW : TASK_WANDER);
		}
		break;
	case TASK_FOLLOW: {
		// An SCM coordinate target has no group leader. Use the same root
		// motion and collision pass as wandering, with a fixed destination.
		if (p.scriptOwned && p.leader < 0) {
			float dx, dy;
			const bool flat=p.actorState && p.actorState->ignoreNodeHeight;
			if (!p.route.steer(p.x,p.y,p.z,p.tx,p.ty,flat,dt,dx,dy)) {
				setTask(p, TASK_STAND, 300);
				locomote(p, p.heading, 0, false, dt);
			} else {
				const bool detour=p.avoidCars && aroundVehicle(p,dx,dy);
				const float d2=dx*dx+dy*dy;
				const bool run = !duckRequested(p) && p.goalMode >= 6 && d2 > 1.0f;
				float want=headingTo(dx,dy);
				if (!detour && p.route.enabled && d2>2.25f) want=avoid(p,want,dt);
				const float x=p.x, y=p.y;
				locomote(p, want, run ? 2.0f : 1.0f, run && p.goalMode >= 7, dt);
				recoverRoot(p,x,y,run ? (p.goalMode>=7 ? 5.5f : 3.5f) : 1.5f,dt);
				// Clamp only the animation step, before wall and vehicle resolution.
				if (!detour && !p.route.count && (p.x-x)*dx+(p.y-y)*dy>d2) { p.x=p.tx; p.y=p.ty; }
			}
			break;
		}
		// CTaskComplexFollowLeaderInFormation: beside / behind the leader
		const Ped* l = pedAt(p.leader);
		if (!l || !alive(*l) || l->task > TASK_FOLLOW) { p.leader = -1; resumeWander(p); break; }
		const float side = (indexOf(p) & 1) ? 1.1f : -1.1f;
		const float lfx = -fsin(l->heading), lfy = fcos(l->heading);
		const float gx = l->x + lfy * side - lfx * 0.4f, gy = l->y - lfx * side - lfy * 0.4f;
		const float dx = gx - p.x, dy = gy - p.y, d = hw_sqrtf(dx * dx + dy * dy);
		const float lb = l->move.moveBlend;
		locomote(p, d > 0.5f ? headingTo(dx, dy) : l->heading, d > 3.0f ? 1.8f : d > 0.5f ? fmaxf(lb, 1.0f) : lb, false, dt);
		p.from = l->from;
		p.to = l->to;
		break;
	}
	case TASK_FLEE: {
		if (p.fleePlayer && p.dur!=INT32_MAX && player::g.health>0) {
			p.thx=player::g.x; p.thy=player::g.y;
		}
		const float ax = p.x - p.thx, ay = p.y - p.thy;
		float dx=ax, dy=ay;
		if (p.smartFlee && !p.holdPosition) {
			const auto* node=peddata::node(p.to);
			const float tx=p.tx-p.x, ty=p.ty-p.y;
			const bool reached=node && tx*tx+ty*ty<4.f;
			const bool retry=p.t%30<dt;
			const bool blocked=node && ((node->flags & peddata::PATHNODE_SWITCHED_OFF) ||
			                   (retry && (p.sub || tx*ax+ty*ay<0.f)));
			if (reached || blocked || (!node && retry)) {
				const int rejected=blocked ? p.to : -1;
				p.from=reached ? p.to : !p.t ? p.from : peddata::nearestNode(p.x,p.y,p.z,10.f);
				p.to=-1;
				chooseEscape(p,ax,ay,rejected);
			}
			if (peddata::node(p.to)) { dx=p.tx-p.x; dy=p.ty-p.y; }
			if (p.near) aroundVehicle(p,dx,dy);
		}
		float want=dx || dy ? headingTo(dx,dy) : p.heading;
		if (p.sub) want += p.sub == 1 ? 0.8f : -0.8f;
		locomote(p, avoid(p, want, dt), 2.0f, true, dt);
		const float flee = p.stat ? (float)p.stat->fleeDistance : 15.0f;
		if (p.dur != INT32_MAX && (p.t >= p.dur || ax * ax + ay * ay > (flee + 20.0f) * (flee + 20.0f)))
			resumeWander(p);
		break;
	}
	case TASK_ATTACK: {
		if (p.pursuingWanted) { pursueSuspect(p,dt); break; }
		if (p.assault && (!p.crimeTicks || p.struck || p.t>=240)) {
			if (p.crimeTicks) startFlee(p,p.x+fsin(p.heading),p.y-fcos(p.heading),360);
			else resumeWander(p);
			break;
		}
		float tx, ty, tz;
		if (!targetPos(p, tx, ty, tz) || (p.target == TARGET_PLAYER && (ignoresPlayer(p) || (isCop(p) && !hatesPlayer(p))))) { resumeWander(p); break; }
		const float dx = tx - p.x, dy = ty - p.y, d = hw_sqrtf(dx * dx + dy * dy);
		// CTaskSimpleArrestPed: proximity alone never arrests a standing player.
		if (isCop(p) && p.target == TARGET_PLAYER) {
			if (p.pieceApproach) {
				const float ax=p.tx-p.x,ay=p.ty-p.y;
				if (p.t<240 && d>6.f && ax*ax+ay*ay>2.25f && !player::isBusted()) {
					locomote(p,avoid(p,headingTo(ax,ay),dt),2.f,false,dt);
					break;
				}
				p.pieceApproach=false;
			}
			if (player::isBusted()) {
				p.arrest = {};
				locomote(p, headingTo(dx, dy), 0.0f, false, dt);
				oneShot(p, "ARRESTgun", true, false, dt);
				break;
			}
			float at[3];
			if (d < 5.f && player::arrestPoint(at)) {
				const float ax = at[0] - p.x, ay = at[1] - p.y;
				const bool driver = player::driving();
				if (p.arrest.inReach(driver, ax, ay, at[2] - p.z) && lineOfSight(p, at[0], at[1], at[2])) {
					p.sub = 0;
					locomote(p, headingTo(dx, dy), 0.f, false, dt);
					oneShot(p, "ARRESTgun", true, false, dt);
					if (p.arrest.advance(driver, dt)) player::bust();
					break;
				}
				if (driver && !p.holdPosition && fabsf(at[2] - p.z) < 1.25f) {
					p.arrest = {};
					locomote(p, avoid(p, headingTo(ax, ay), dt), 1.2f, false, dt);
					break;
				}
			}
			p.arrest = {};
		}
		// CTaskComplexSeekEntity gives up after 50 s; a target that stays out
		// of sight (outrun, around a corner) is lost, and the hate event is not
		// raised again for a while so CJ can get away
		if (p.target == TARGET_PLAYER && !isCop(p)) {
			bool seen = d < 4.0f;
			if (!seen && d < seeingRange(p))
				seen = ((s_frame + indexOf(p)) & 15) ? p.lostT == 0 : lineOfSight(p, tx, ty, tz);
			p.lostT = seen ? 0 : (int16_t)(p.lostT + dt);
			if (d > 40.0f || p.lostT > LOSE_TICKS || (p.t > CHASE_TICKS && d > 6.0f)) {
				resumeWander(p);
				p.ignoreT = (int16_t)(900 + irand(900));
				break;
			}
		} else if (d > 40.0f || (p.t > 900 && d > 25.0f)) { resumeWander(p); break; }
		const bool targetInCar = p.target == TARGET_PLAYER && player::g.inVehicle;
		const float want = headingTo(dx, dy);
		// At 1 wanted star cops prefer closing in to arrest/melee rather than shooting on sight
		const bool copUseGun = !isCop(p) || player::g.wantedLevel >= 2;
		if (p.weapon >= player::WEAPON_PISTOL && copUseGun) {
			if (p.attackCooldown>15 && d>5.f && d<18.f && !p.holdPosition) {
				for (int i=0; i<veh::MAX; ++i) {
					const auto* v=veh::get(i);
					if (!v || !(v->rules.flags & scm::EntityRules::ProvidesCover) ||
					    !v->inArea(world::area()) || v->status==veh::STATUS_WRECKED) continue;
					const float x=v->pos[0]-p.x,y=v->pos[1]-p.y;
					if (x*x+y*y>16.f || fabsf(v->pos[2]-p.z)>2.f || x*dx+y*dy<=0) continue;
					p.attackCooldown-=dt;
					locomote(p,headingTo(x,y),x*x+y*y>5.f ? 1.5f : 0.f,false,dt);
					return;
				}
			}
			if (d > 18.0f && !(p.actorState && p.actorState->combat.ignoreRange)) { locomote(p, want, 2.0f, false, dt); break; }
			pedmove::turn(p.heading, want, DT * (float)dt, true);
			oneShot(p, duckRequested(p) ? "WEAPON_crouch" : "Gun_stand", true, false, dt);
			if ((p.attackCooldown -= dt) <= 0 && fabsf(wrap(want - p.heading)) < 0.3f) {
				fireAt(p, tx, ty, tz, d);
				p.attackCooldown = 45 + irand(50);
				if (p.actorState) p.attackCooldown = p.actorState->combat.delay(p.attackCooldown);
			}
			break;
		}
		if (targetInCar) {   // fists vs a car: keep away, give up after a while
			if (p.t > 300) resumeWander(p);
			else locomote(p, want, 0.0f, false, dt);
			break;
		}
		// CTaskComplexKillPedOnFootMelee + CTaskSimpleFight::ChooseAttackAI with
		// melee.dat's UNARMED_1: close in to RANGES, then a FightA_1 -> 2 -> 3
		// combo (each move chained at its chain frame, the strike at its hit
		// frame), a FIGHTIDLE pause, again; a target on the floor gets FightA_G
		if (p.sub==3) {
			pedmove::turn(p.heading,want,DT*dt,true);
			oneShot(p,p.t<15 ? melee::guard(p.fightStyle) : "FIGHTIDLE",true,false,dt);
			if ((p.attackCooldown-=dt)<=0) { p.sub=0; p.t=0; }
			break;
		}
		const bool down = p.target == TARGET_PLAYER ? player::isDown()
		                                            : pedAt(p.target) && (pedAt(p.target)->task == TASK_FALL || pedAt(p.target)->task == TASK_GETUP);
		if (p.sub == 0) {
			if (d > melee::RANGE - 0.4f) { locomote(p, avoid(p, want, dt), d > 4.0f ? 2.0f : 1.2f, false, dt); break; }
			// CTaskSimpleFightingControl: a crowd does not swing at CJ all at
			// once, the others square up (FIGHTIDLE) and wait for an opening
			if (p.target == TARGET_PLAYER && playerStrikers() >= MAX_MELEE_ON_PLAYER) {
				p.sub = 2;
				p.t = 0;
				p.attackCooldown = 30 + irand(60);
				break;
			}
			p.sub = 1;
			p.fightStyle = p.actorState ? animstore::readyFightStyle(p.actorState->combat.style) : 0;
			p.combo = down ? int(melee::MOVE_GROUND) : p.actorState ? p.actorState->combat.firstMove() : 0;
			p.struck = false;
			p.t = 0;
		}
		if (p.sub == 1) {
			const melee::Info& mv = melee::move(p.fightStyle, p.combo);
			pedmove::turn(p.heading, want, DT * (float)dt, true);
			oneShot(p, mv.clip, false, true, dt);
			const int at = pedanim::time(p.anim, mv.clip);
			if (!p.struck && at >= melee::hitTicks(mv)) {
				p.struck = true;
				// CalcMoveCommand's random attack: an AI combo often stops short
				const int nerve=p.stat ? int(p.stat->temper)-p.stat->fear : 0;
				p.chain = irand(100) < (nerve>20 ? 75 : nerve< -20 ? 40 : 60);
				aeped::swing(player::WEAPON_UNARMED, voicePos(p));
				const bool kick = p.combo == melee::MOVE_GROUND;
				if (d < melee::REACH + 0.15f && fabsf(wrap(want - p.heading)) < 0.8f && kick == down) {
					// GetStrikeDamage: the move's damage by the ped's attack strength
					const float strength = p.stat ? p.stat->attackStrength / 20.0f : 1.0f;
					damageTarget(p, (float)mv.damage * strength, DMG_MELEE, p.combo);
				}
			}
			const bool ended = clipDone(p, mv.clip);
			const int next=p.actorState ? p.actorState->combat.nextMove(p.combo) : p.combo+1;
			const bool more = next>=0 && next<=melee::MOVE_HIT_3 && !down && d < melee::RANGE && p.chain;
			if (p.struck && more && (at >= melee::chainTicks(mv) || ended)) {
				p.combo=next;
				p.struck = false;
				p.t = 0;
			} else if (ended) {
				p.sub = 2;
				p.t = 0;
				p.attackCooldown = 40 + irand(80);
			}
			break;
		}
		pedmove::turn(p.heading, want, DT * (float)dt, true);
		oneShot(p, "FIGHTIDLE", true, false, dt);
		if ((p.attackCooldown -= dt) <= 0) { p.sub = 0; p.t = 0; }
		break;
	}
	case TASK_HIT:
		oneShot(p, p.clip, false, false, dt);
		if (clipDone(p, p.clip) || p.t > 90) {
			if (p.after == TASK_ATTACK) setTask(p, TASK_ATTACK);
			else if (p.after == TASK_STAND) setTask(p, TASK_STAND, 600);
			else if (p.after == TASK_COWER || p.after == TASK_HANDSUP) setTask(p, p.after, 180);
			else fleeNow(p, p.thx, p.thy, 480 + irand(360));
		}
		break;
	case TASK_JUMP: // CTaskComplexJump, launch / airborne / landing
		if (!p.sub) {
			oneShot(p, "JUMP_launch", false, true, dt);
			if (clipDone(p, "JUMP_launch")) {
				p.launchZ = p.z;
				p.vx = -fsin(p.heading) * 5.f;
				p.vy = fcos(p.heading) * 5.f;
				p.vz = 8.5f / 70.f * 50.f;
				p.sub = 1;
			}
		} else if (p.sub == 1 && (p.vx || p.vy || p.vz)) {
			oneShot(p, "JUMP_glide", true, false, dt);
		} else {
			p.sub = 2;
			oneShot(p, "JUMP_land", false, true, dt);
			if (clipDone(p, "JUMP_land")) setTask(p, TASK_STAND, 30);
		}
		break;
	case TASK_FALL:
		oneShot(p, p.clip, false, p.dragged || p.recoveryOp == 0x0673 || p.recoveryOp == 0x06A5, dt);
		if (p.vz == 0.0f && (p.recoveryOp!=0x0673 || p.t+dt>=32) && clipDone(p, p.clip)) {
			if (p.health <= 0.0f) { setTask(p, TASK_DEAD); finishDeath(p); break; }
			if (p.recoveryOp) {
				// Count only time spent on the ground after the fall clip.
				const bool ready=groundElapsed(p.dur,p.sub ? dt : 0);
				p.sub = 1;
				if (ready) setTask(p, TASK_GETUP);
			} else if (p.t > 160 + irand(40)) setTask(p, TASK_GETUP);
		}
		break;
	case TASK_GETUP:
		oneShot(p, p.getup ? p.getup : "getup", false, false, dt);
		if (clipDone(p, p.getup ? p.getup : "getup")) {
			if (p.after == TASK_ATTACK) setTask(p, TASK_ATTACK);
			else if (p.after == TASK_STAND) setTask(p, TASK_STAND, 600);
			else if (p.after == TASK_COWER || p.after == TASK_HANDSUP) setTask(p, p.after, 180);
			else if (p.after == TASK_FLEE) fleeNow(p, p.thx, p.thy, 480 + irand(360));
			else resumeWander(p);
		}
		break;
	case TASK_DIVE:
		oneShot(p, p.clip, false, true, dt);
		if (p.t+dt>=(!strcmp(p.clip,"EV_dive") ? 32 : 20) && clipDone(p, p.clip)) {
			if (!strcmp(p.clip, "EV_dive")) { p.getup = "getup_front"; p.after = TASK_FLEE; setTask(p, TASK_GETUP); }
			else resumeWander(p);
		}
		break;
	case TASK_COWER:
		oneShot(p, "DUCK_cower", true, false, dt);
		if (p.t >= p.dur) fleeNow(p, p.thx, p.thy, 420 + irand(300));
		break;
	case TASK_HANDSUP:
		if (p.detained && p.t>=p.dur) { resumeWander(p); break; }
		oneShot(p, "handsup", false, false, dt);
		if (p.t >= p.dur) fleeNow(p, p.thx, p.thy, 420 + irand(300));
		break;
	case TASK_DEAD:
		if (!p.still) {
			oneShot(p, p.clip, false, false, dt);
			if (clipDone(p, p.clip)) finishDeath(p);
		}
		break;
	default: break;
	}
	p.t += dt;
}

// ----------------------------------------------------------------------------
// Events (CEventGunShot, CEventGunAimedAt, CEventAcquaintancePedHate,
// CEventVehicleThreat / potential walk into vehicle)
// ----------------------------------------------------------------------------
static bool calm(const Ped& p) { return p.task <= TASK_FOLLOW; }

static bool canScan(const Ped& p) {
	const bool scripted=p.scriptOwned && (p.script.state || p.scriptedStand || p.task==TASK_FOLLOW ||
	                    p.approaching || p.atDoor || p.recoveryOp || p.task==TASK_ATTACK);
	return scannerEnabled(p.blockedScans,p.passengerCar!=0,scripted);
}

// CEventSoundQuiet follows the animation contact even with SFX disabled.
void hearFootstep(float radius) {
	const auto& g=player::g;
	for (int i=0;i<MAX;++i) {
		Ped* p=pedAt(i);
		if (!p || !p->scriptOwned || !p->decision || p->passengerCar || !alive(*p) ||
		    !calm(*p) || ignoresPlayer(*p) || p->event.ticks || p->approaching || p->atDoor ||
		    !canScan(*p)) continue;
		const float dx=p->x-g.x,dy=p->y-g.y,dz=p->z-g.z;
		const float range=fminf(radius,sense(*p,radius));
		if (dx*dx+dy*dy+dz*dz<=range*range) respondToEvent(*p,62,TARGET_PLAYER,g.x,g.y);
	}
}

static void gunShotFrom(float sx, float sy, float sz, int shooter) {
	if (!world::area()) veh::alertTraffic(sx,sy);
	for (int i = 0; i < MAX; i++) {
		Ped* p = pedAt(i);
		if (!p || !alive(*p) || detained(*p) || i == shooter || p->task == TASK_ATTACK || p->task >= TASK_HIT) continue;
		const float dx = p->x - sx, dy = p->y - sy, dz = p->z - sz;
		const float d2 = dx * dx + dy * dy + dz * dz;
		const bool shot = shooter == TARGET_PLAYER;
		const float hearing = shot ? gunshotRange(p->scriptOwned, sense(*p, perceptionRange(p->gang!=0xff)),
		                                         scm_host::rules().riotHearing) : sense(*p,30.f);
		if (d2 > hearing*hearing) continue;
		if (shot && (ignoresPlayer(*p) || (p->groupSlot && p->groupLeader==TARGET_PLAYER))) continue;
		if (shot && player::g.weaponType==23 && !canSee(*p,sx,sy,sz,hearing)) continue;
		if (!canScan(*p)) continue;
		if (respondToEvent(*p, 15, shooter, sx, sy)) continue;
		if (shooter == TARGET_PLAYER) {
			if (hatesPlayer(*p) && !isCop(*p)) {
				// CEventGunShot -> GangMbr informs the group -> RANDOM.grp:
				// KILL_THREATS_BASIC or FLEE_THREAT, even odds (CJ in sight)
				const bool attack = canSee(*p, player::g.x, player::g.y, player::g.z, seeingRange(*p)) ? irand(2) != 0 : irand(4) == 0;
				respondAsGroup(*p, attack, TARGET_PLAYER, sx, sy, 15);
				continue;
			}
			if (hatesPlayer(*p)) { startAttack(*p, TARGET_PLAYER); p->event.begin(15,TASK_ATTACK); continue; }
			if (isCop(*p) && d2 < 20.0f * 20.0f) {   // gunfire next to a cop
				if (player::g.wantedLevel < 1) player::setWantedLevel(1);
				startAttack(*p, TARGET_PLAYER);
				p->event.begin(15,TASK_ATTACK);
				continue;
			}
			if (friendOfPlayer(*p)) continue;
		} else if (p->gang != 0xFF || isCop(*p)) {
			continue;
		}
		if (p->task == TASK_FLEE || p->task == TASK_COWER) continue;
		if (d2 < 8.0f * 8.0f && p->stat && p->stat->fear > 60 && !irand(3)) {
			p->fleePlayer=shooter==TARGET_PLAYER;
			p->thx = sx;
			p->thy = sy;
			setTask(*p, TASK_COWER, 150 + irand(180));
		} else {
			startFlee(*p, sx, sy, 480 + irand(360),shooter);
		}
		p->event.begin(15,p->task);
	}
}

void gunShot(float x, float y, float z) { gunShotFrom(x, y, z, TARGET_PLAYER); }

// CJ aiming a gun at this ped (CEventGunAimedAt)
static bool aimedAt(const Ped& p) {
	const player::State& g = player::g;
	if (!g.aiming || g.weaponType < player::WEAPON_PISTOL || g.inVehicle) return false;
	if (p.passengerCar || (p.groupSlot && p.groupLeader==TARGET_PLAYER)) return false;
	const int locked = player::aimLock().ped;
	if (locked >= 0 && locked != indexOf(p)) return false;
	const float dx=p.x-g.x, dy=p.y-g.y, dz=p.z-g.z;
	const float range=sense(p,perceptionRange(p.gang!=0xff));
	if (dx*dx+dy*dy+dz*dz >= range*range || (locked<0 && fabsf(wrap(headingTo(dx,dy)-g.heading))>=.25f)) return false;
	return canSee(p,g.x,g.y,g.z,range);
}

static void scan(Ped& p, int i) {
	if (detained(p)) return;
	const player::State& g = player::g;
	if (calm(p) && !ignoresPlayer(p) && aimedAt(p)) {
		if (respondToEvent(p, 31, TARGET_PLAYER, g.x, g.y)) return;
		if (isCop(p)) {
			player::registerCrime(player::Crime::Aim,2+indexOf(p));
			startAttack(p, TARGET_PLAYER);
		} else if (hatesPlayer(p)) {
			// CEventGunAimedAt (seen) -> the group: kill or flee, even odds
			respondAsGroup(p, irand(2) != 0, TARGET_PLAYER, g.x, g.y, 31);
		} else if (!friendOfPlayer(p)) {
			p.fleePlayer=true;
			p.thx = g.x;
			p.thy = g.y;
			if (p.stat && p.stat->fear < 70 + irand(30)) setTask(p, TASK_HANDSUP, 120 + irand(100));
			else startFlee(p, g.x, g.y, 480 + irand(360),TARGET_PLAYER);
		}
		if (!calm(p)) p.event.begin(31,p.task);
		return;
	}
	if (!calm(p)) return;
	if (p.scanT > 0) return;
	p.scanT = (int16_t)(SCAN_MIN + irand(SCAN_RAND));
	// CPedAcquaintanceScanner: CJ seen within the seeing range (in front, line
	// of sight). Cops go for a wanted CJ. A hostile gang raises
	// CEventAcquaintancePedHate; GangMbr.ped informs the group and RANDOM.grp
	// answers TASK_NONE 500 : TASK_GROUP_KILL_THREATS_BASIC 200 on foot, so a
	// walk past usually draws looks, not always a fight. Followers wait for
	// their leader's decision.
	const float here[] = {p.x, p.y}, playerXY[] = {g.x, g.y};
	if (p.scriptOwned && p.decision && !ignoresPlayer(p) && g.health>0.f &&
	    attitude(p,peddata::PT_PLAYER1)==scm::Attitudes::Dislike &&
	    canSee(p,g.x,g.y,g.z,seeingRange(p)) && respondToEvent(p,37,TARGET_PLAYER,g.x,g.y)) return;
	if (g.health > 0.0f && hatesPlayer(p) && agentWithin(here, playerXY, seeingRange(p)) &&
	    (!g.inVehicle || p.weapon >= player::WEAPON_PISTOL)) {
		if (p.scriptOwned && canSee(p,g.x,g.y,g.z,seeingRange(p))) {
			// M_Steal investigates silhouettes before identifying a distant actor.
			const bool dim=!world::area() && (player::g_clockH>=21 || player::g_clockH<6);
			if (dim && p.decision && !agentWithin(here,playerXY,5.f) &&
			    respondToEvent(p,63,TARGET_PLAYER,g.x,g.y)) return;
			if (respondToEvent(p,36,TARGET_PLAYER,g.x,g.y)) return;
		}
		if (isCop(p) || (p.attitudes && p.attitudes->get(peddata::PT_PLAYER1) == scm::Attitudes::Hate &&
		                 canSee(p, g.x, g.y, g.z, seeingRange(p)))) {
			startAttack(p, TARGET_PLAYER, true);
			p.event.begin(36,TASK_ATTACK);
			return;
		}
		if (p.leader < 0 && p.ignoreT <= 0 && canSee(p, g.x, g.y, g.z, seeingRange(p))) {
			if (irand(7) < 2) { respondAsGroup(p, true, TARGET_PLAYER, g.x, g.y, 36); return; }
			ignoreAsGroup(p, (int16_t)(SCAN_MIN + irand(SCAN_RAND)));
		}
	}
	for (int j = 0; j < MAX; j++) {
		Ped* o = pedAt(j);
		if (!o || j==i || !alive(*o)) continue;
		if (detained(*o)) continue;
		if (isCop(p) && !p.scriptOwned && wantedSuspect(*o) &&
		    canSee(p,o->x,o->y,o->z,seeingRange(p))) {
			startAttack(p,j);
			p.pursuingWanted=true;
			return;
		}
		if (s_crimeDelay<=0 && p.gang!=0xff && !p.scriptOwned && !p.weapon &&
		    scm_host::rules().ambientCrime && freeWalker(*o) && !irand(8) && streetAssault(p,*o)) return;
		if (!(p.actorState && p.actorState->combat.aggressive) && !hates(p,*o)) {
			if (p.scriptOwned && p.decision && attitude(p,o->socialType)==scm::Attitudes::Dislike &&
			    canSee(p,o->x,o->y,o->z,sense(p,10.f)) && respondToEvent(p,37,j,o->x,o->y)) return;
			continue;
		}
		if ((p.groupSlot && (j == p.groupLeader || (o->groupSlot && o->groupLeader == p.groupLeader))) ||
		    (o->groupSlot && o->groupLeader == i)) continue;
		const float there[] = {o->x, o->y};
		if (agentWithin(here, there, sense(p,10.f))) {
			if (!respondToEvent(p,36,j,o->x,o->y)) { startAttack(p,j,true); p.event.begin(36,TASK_ATTACK); }
			return;
		}
	}
}

// CTaskComplexEvasiveDiveAndGetUp / EvasiveStep: a car coming at the ped
static void vehicleThreat(Ped& p) {
	if (!(calm(p) || p.task == TASK_FLEE) || p.passengerCar || p.approaching || p.atDoor ||
	    p.scriptFrozen || p.responding) return;
	const veh::Vehicle* threat=nullptr;
	float soonest=1e6f,sx=0,sy=0;
	bool dive=false;
	const float here[] = {p.x, p.y};
	for (int i = 0; i < veh::MAX; i++) {
		const veh::Vehicle* v = veh::get(i);
		// CEventPotentialGetRunOver::AffectsPed excludes boats.
		if (!v || v->cls==veh::CLS_BOAT || v->status==veh::STATUS_WRECKED || v->hidden || v->noCollision ||
		    !v->inArea(p.area) || fabsf(p.z-v->pos[2])>2.f) continue;
		if (!pedThreatCandidate(v->pos, v->moveSpeed, here)) continue;
		const float mx = v->moveSpeed[0], my = v->moveSpeed[1];
		const float spd = hw_sqrtf(mx * mx + my * my);
		if (spd < .075f) continue;   // include ordinary traffic at cruise speed
		const float ux = mx / spd, uy = my / spd;
		const float dx = p.x - v->pos[0], dy = p.y - v->pos[1];
		const float along = dx * ux + dy * uy, side = dx * uy - dy * ux;
		if (along < 0.0f || along > 4.0f + spd * 50.0f || fabsf(side) > 1.8f) continue;
		// React to the first arrival, independent of traffic pool order.
		const float time=along/spd;
		if (time>=soonest) continue;
		soonest=time;
		threat=v;
		sx=side>=0 ? uy : -uy;
		sy=side>=0 ? -ux : ux;
		dive=spd>.25f || (spd>.14f && time<24.f);
	}
	if (!threat || respondToEvent(p,12,TARGET_NONE,threat->pos[0],threat->pos[1])) return;
	// Avoid stepping into a wall when the opposite side is reachable.
	const float from[]={p.x,p.y,p.z+1.f};
	auto blocked=[&](float sign) {
		const float to[]={p.x+sign*sx,p.y+sign*sy,from[2]};
		col::Hit hit{};
		if (col::castSegment(from,to,hit)) return true;
		// Reject a landing in another vehicle's path, including a parked car.
		for (int i=0;i<veh::MAX;++i) {
			const auto* other=veh::get(i);
			if (!other || other==threat || other->hidden || other->noCollision ||
			    !other->inArea(p.area) || fabsf(other->pos[2]-p.z)>2.f) continue;
			const float t=fminf(soonest,20.f);
			const float dx=other->pos[0]+t*other->moveSpeed[0]-to[0];
			const float dy=other->pos[1]+t*other->moveSpeed[1]-to[1];
			if (dx*dx+dy*dy<2.25f) return true;
		}
		return false;
	};
	const float reach=dive ? 2.f : 1.6f;
	if (p.near && blocked(reach)) {
		if (blocked(-reach)) return;
		sx=-sx; sy=-sy;
	}
	p.heading=headingTo(sx,sy);
	p.thx=threat->pos[0]; p.thy=threat->pos[1];
	p.clip=dive ? "EV_dive" : "EV_step";
	p.leader=-1;
	p.fleePlayer=false;
	setTask(p,TASK_DIVE);
}

// ----------------------------------------------------------------------------
// Physics: ground, walls, vehicles, the other peds
// ----------------------------------------------------------------------------
static bool solidPed(const Ped& p) {
	return !p.actorState || !p.actorState->combat.noCollision;
}

static void physics(Ped& p, int dt) {
	const bool useCol = p.near && col::available() && dbg::opts.physics;
	const float fdt = DT * (float)dt;
	if (alive(p) && !p.passengerCar && p.actorState && p.actorState->combat.jetpack) {
		if (!p.hovering) { p.hoverBase=p.z; p.hovering=true; }
		p.z=fminf(p.z+2.f*fdt,p.hoverBase+2.f);
		p.vz=0;
		return;
	}
	if (p.hovering) {
		p.hovering=false;
		p.launchZ=p.hoverBase;
		p.mountDrop=true;
		p.vz=-.1f;
	}
	const int ignoredObject=p.actorState ? p.actorState->combat.ignoredObject : 0;
	if (p.vx != 0.0f || p.vy != 0.0f || p.vz != 0.0f) {
		// thrown (CPhysical::ApplyMoveSpeed with gravity, reduced)
		p.x += p.vx * fdt;
		p.y += p.vy * fdt;
		const float zPrev = p.z;
		p.z += p.vz * fdt;
		p.vz -= 20.0f * fdt;
		p.vx *= 0.97f;
		p.vy *= 0.97f;
		// Script actors can have no path nodes. Their current Z is airborne.
		float floor = p.task == TASK_JUMP || p.mountDrop ? p.launchZ : pathZ(p);
		col::Hit h;
		if (useCol && col::groundAt(p.x, p.y, zPrev + 0.5f, p.z - 0.5f, h, ignoredObject)) floor = h.z;
		if (p.vz < 0.0f && p.z <= floor) {
			p.z = floor;
			p.mountDrop = false;
			p.vx = p.vy = p.vz = 0.0f;
		}
		if (useCol && solidPed(p)) col::pushSphere(p.x, p.y, p.z + 1.0f, PED_R, ignoredObject, contacts::ped(indexOf(p)));
		return;
	}
	if (p.task == TASK_DEAD && p.still) return;
	if (useCol) {
		// off the path (fleeing, fighting): the walls; then the floor under the feet
		if (p.task != TASK_WANDER && solidPed(p)) {
			const float ox = p.x, oy = p.y;
			col::pushSphere(p.x, p.y, p.z + 1.0f, PED_R, ignoredObject, contacts::ped(indexOf(p)));
			if (p.task == TASK_FLEE) {
				const float mx = p.x - ox, my = p.y - oy;
				if (mx * mx + my * my > 0.0004f * dt * dt) {
					// Slide along the wall instead of alternating left/right at each hit.
					if (!p.sub) p.sub = mx*fcos(p.heading)+my*fsin(p.heading)<0 ? 1 : 2;
				}
				else if (p.t % 60 < dt) p.sub = 0;
			}
		}
		if (((s_frame + indexOf(p)) & 1) == 0) {
			col::Hit h;
			if (col::groundAt(p.x, p.y, p.z + 0.6f, p.z - 1.5f, h, ignoredObject)) {
				p.z = h.z > p.z ? p.z + (h.z - p.z) * 0.5f : h.z;
				p.surface = h.surface;
			}
		}
		return;
	}
	if (p.task == TASK_WANDER || p.task == TASK_FOLLOW || p.task == TASK_FLEE) {
		const float z = pathZ(p);
		p.z += (z - p.z) * 0.25f;
	}
}

static void vehicles(Ped& p) {
	// Don't push the actor straight out of the cabin before the clip does.
	if (p.task == TASK_DEAD || !solidPed(p)) return;
	const bool pulling = p.dragged && pedanim::playing(p.anim, p.clip) && !pedanim::ended(p.anim, p.clip);
	veh::PedHit hit;
	veh::pushPed(p.x, p.y, p.z + 1.0f, PED_R, pulling ? player::vehicleId() : -1, &hit, contacts::ped(indexOf(p)));
	if (hit.id < 0 || hit.speed < 0.08f || p.impactCooldown || p.task == TASK_FALL) return;
	// CPed::KillPedWithCar: the speed decides how bad it is
	const float kmh = hit.speed * 180.0f;
	const veh::Vehicle* v = veh::get(hit.id);
	const bool cjDriving = player::vehicleId() == hit.id && player::driving();
	const float dmg = kmh < 15.0f ? 0.0f : (kmh - 10.0f) * 2.2f;
	veh::pedHitSound(hit.id, p.x, p.y, p.z);
	if (dmg <= 0.0f || !p.rules.allows(scm::EntityRules::Collision, cjDriving)) return;
	p.impactCooldown = 30;
	damage(p, dmg, v ? v->pos[0] : p.x, v ? v->pos[1] : p.y, DMG_CAR, 0, cjDriving ? TARGET_PLAYER : TARGET_NONE, true,
	       hit.vx * 50.0f * 0.8f, hit.vy * 50.0f * 0.8f, -1, hit.id);
}

static void separate() {
	static_assert(MAX == contacts::Peds && MAX <= 32);
	Ped* active[MAX];
	uint32_t xy[MAX];
	int count = 0;
	for (int i = 0; i < MAX; ++i) {
		Ped* p = pedAt(i);
		if (!p || !solidPed(*p) || p->passengerCar || p->task == TASK_DEAD) continue;
		active[count] = p;
		xy[count++] = agentXY(p->x, p->y);
	}
	constexpr float r = PED_R * 2.0f;
	for (int i = 0; i + 1 < count; ++i) {
		Ped* a = active[i];
		auto candidates = [&](int start) {
			if (start >= count) return 0u;
			return agentNearMask(xy + start, count - start, xy[i], unsigned(r * 8) + 1) << start;
		};
		unsigned mask = candidates(i + 1);
		while (mask) {
			const int j = __builtin_ctz(mask);
			mask &= mask - 1;
			Ped* b = active[j];
			const float dx = b->x - a->x;
			if (fabsf(dx) >= r) continue;
			const float dy = b->y - a->y, d2 = dx * dx + dy * dy;
			if (d2 >= r * r || d2 < 1e-6f || fabsf(a->z - b->z) > 1.5f) continue;
			const float d = hw_sqrtf(d2), push = (r - d) * (a->scriptFrozen || b->scriptFrozen ? 1.f : .5f) / d;
			contacts::recent.record(contacts::ped(indexOf(*a)),contacts::ped(indexOf(*b)));
			if (!a->scriptFrozen) { a->x -= dx * push; a->y -= dy * push; }
			if (!b->scriptFrozen) {
				b->x += dx * push; b->y += dy * push;
				xy[j] = agentXY(b->x, b->y);
			}
			// A push can bring a later slot into range. Preserve pair order.
			const auto moved = agentXY(a->x, a->y);
			if (moved != xy[i]) {
				xy[i] = moved;
				mask = candidates(j + 1);
			}
		}
	}
}

bool pushPlayer(float& x, float& y, float z, float r) {
	bool touched = false;
	const float rr = r + PED_R;
	const unsigned reach = unsigned(rr * 8) + 1;
	auto origin = agentXY(x, y);
	for (int i = 0; i < MAX; i++) {
		Ped* p = pedAt(i);
		if (!p || !solidPed(*p) || p->passengerCar || p->task == TASK_DEAD ||
		    !agentInBox(origin, p->x, p->y, reach) || fabsf(p->z - z) > 1.5f) continue;
		const float dx = x - p->x, dy = y - p->y, d2 = dx * dx + dy * dy;
		if (d2 >= rr * rr || d2 < 1e-6f) continue;
		const float d = hw_sqrtf(d2), push = (rr - d) / d;
		contacts::recent.record(contacts::Player,contacts::ped(i));
		// A frozen actor still blocks CJ, but cannot be pushed.
		const float share = p->scriptFrozen ? 1.f : .4f;
		x += dx * push * share; y += dy * push * share;
		if (!p->scriptFrozen) {
			p->x -= dx * push * .6f; p->y -= dy * push * .6f;
		}
		origin = agentXY(x, y);
		touched = true;
	}
	return touched;
}

bool copNear(float x, float y, float r) {
	const float origin[] = {x, y};
	for (int i = 0; i < MAX; i++) {
		const Ped* p = pedAt(i);
		if (!p || !alive(*p) || !isCop(*p)) continue;
		const float point[] = {p->x, p->y};
		if (agentWithin(origin, point, r)) return true;
	}
	return false;
}

// CPed::PlayFootSteps for the peds close to the camera
static void footsteps(Ped& p) {
	if (p.task > TASK_ATTACK || !p.near) { p.lastFoot = -1.0f; return; }
	const pedmove::Cycle c = pedmove::dominantCycle(p.move);
	if (pedmove::cycleWeight(p.move, c) < 0.5f) { p.lastFoot = -1.0f; return; }
	const char* cyc = c == pedmove::CYCLE_SPRINT ? p.mo.sprint : c == pedmove::CYCLE_RUN ? p.mo.run : p.mo.walk;
	const float ph = pedanim::phase(p.anim, cyc), prev = p.lastFoot;
	p.lastFoot = ph;
	if (ph < 0.0f || prev < 0.0f) return;
	auto crossed = [&](float t) { return prev <= ph ? prev < t && ph >= t : prev < t || ph >= t; };
	const float vol = (c == pedmove::CYCLE_SPRINT ? 0.0f : c == pedmove::CYCLE_RUN ? -6.0f : -12.0f) - 3.0f;
	const float speed = c == pedmove::CYCLE_SPRINT ? 1.2f : c == pedmove::CYCLE_RUN ? 1.1f : 0.9f;
	const aeped::Pos pos = voicePos(p);
	if (crossed(1.0f / 15.0f)) aeped::footstep(true, vol, speed, p.surface, pos);
	if (crossed(0.5f + 1.0f / 15.0f)) aeped::footstep(false, vol, speed, p.surface, pos);
}

// ----------------------------------------------------------------------------
// CPopulation: add / remove
// ----------------------------------------------------------------------------
static void removePed(Ped& p) {
	player::forgetCrimeVictim(2+indexOf(p));
	if (s_encounter.involves(p)) s_encounter.stop();
	const int i = indexOf(p);
	veh::cancelMedicalCall(i);
	contacts::recent.forget(contacts::ped(i));
	if (player::aimLock().ped==i) player::clearAimLock();
	if (p.scriptOwned) scm_host::actorRemoved(i);
	for (int k = 0; k < MAX; k++) {
		Ped* o = pedAt(k);
		if (!o || o == &p) continue;
		if (o->leader == i) o->leader = -1;
		if (o->groupLeader == i) o->groupSlot = 0;
		if (o->target == i) o->target = TARGET_NONE;
	}
	p.script.stop();
	pedanim::reset(p.anim);
	pedmodel::release(p.model);
	s_pool.destroy(&p);
	s_stats.removed++;
}

void clearAmbientSphere(const scm::FireRegion& region) {
	for (int i=0; i<MAX; ++i) {
		auto* p = pedAt(i);
		if (!p || p->scriptOwned || p->recruited || p->groupSlot || p->passengerCar ||
		    p->approaching || p->atDoor) continue;
		if (region.contains(p->x,p->y,p->z)) removePed(*p);
	}
}

void clearAmbientArea(const float* lo, const float* hi) {
	for (int i=0; i<MAX; ++i) {
		auto* p = pedAt(i);
		if (!p || p->scriptOwned) continue;
		if (p->x >= lo[0] && p->x <= hi[0] && p->y >= lo[1] && p->y <= hi[1] &&
		    p->z >= lo[2] && p->z <= hi[2]) removePed(*p);
	}
}

static cj::Motion motionOf(int group) {
	const peddata::AnimGroup* g = peddata::animGroup(group);
	const peddata::AnimGroup* def = peddata::animGroup(0);
	auto clip = [&](int k) -> const char* {
		if (g && pedanim::exists(g->clip[k])) return g->clip[k];
		return def ? def->clip[k] : "IDLE_stance";
	};
	cj::Motion m;
	m.idle = clip(peddata::ANIM_IDLE);
	m.walk = clip(peddata::ANIM_WALK);
	m.run = clip(peddata::ANIM_RUN);
	m.sprint = clip(peddata::ANIM_SPRINT);
	m.start = clip(peddata::ANIM_WALKSTART);
	m.tired = m.idle;
	m.stop = "run_stop";
	m.stopR = "run_stopR";
	return m;
}

// CPopulation::AddPed
static Ped* addPed(int pedIndex, float x, float y, float z, float heading) {
	const peddata::Model* pm = peddata::model(pedIndex);
	const int h = pedmodel::find(pedIndex);
	const pedmodel::Model* mdl = pedmodel::get(h);
	if (!pm || !mdl || mdl->state != pedmodel::STATE_READY || mdl->skel->numBones > MAX_BONES) return nullptr;
	Ped* p = s_pool.create();
	if (!p) return nullptr;
	memset((void*)p, 0, sizeof(Ped));
	p->area = world::area();
	pedmodel::request(pedIndex);   // the ped's own reference
	p->model = (int8_t)h;
	p->pedIndex = (int16_t)pedIndex;
	p->socialType = p->pedType = pm->pedType;
	p->female = pm->pedType == peddata::PT_CIVFEMALE || pm->pedType == peddata::PT_PROSTITUTE;
	p->gang = peddata::isGang(pm->pedType) ? (uint8_t)(pm->pedType - peddata::PT_GANG1) : 0xFF;
	p->stat = peddata::stat(pm->stat);
	p->mo = motionOf(pm->animGroup);
	p->x = x; p->y = y; p->z = z;
	p->heading = heading;
	p->health = 100.0f;
	p->target = TARGET_NONE;
	p->leader = -1;
	p->lastFoot = -1.0f;
	p->money = (uint16_t)(pm->pedType == peddata::PT_DEALER ? 100 + irand(200) : irand(35));
	p->needUntil = s_frame + 240;
	p->scanT = (int16_t)irand(180);   // CEventScanner: first scan within 3 s
	// CGangs::Gang[].GetRandomWeapon (33%), CCopPed's pistol
	static const uint8_t k_gangWeapons[10][2] = {
		{ player::WEAPON_PISTOL, player::WEAPON_MICRO_UZI }, { player::WEAPON_PISTOL, 0 }, { player::WEAPON_PISTOL, 0 },
		{ 0, 0 }, { player::WEAPON_PISTOL, player::WEAPON_MICRO_UZI }, { player::WEAPON_DESERT_EAGLE, 0 },
		{ player::WEAPON_PISTOL, player::WEAPON_AK47 }, { player::WEAPON_PISTOL, player::WEAPON_MICRO_UZI }, { 0, 0 }, { 0, 0 } };
	if (p->gang < 10 && !irand(3)) {
		const auto& gear=scm_host::rules().gangGear[p->gang];
		p->weapon=gear.custom ? gear.types[irand(3)] : k_gangWeapons[p->gang][irand(2)];
	}
	if (pm->pedType == peddata::PT_COP) p->weapon = player::WEAPON_PISTOL;
	pedmove::reset(p->move);
	s_stats.spawned++;
	return p;
}

// CPathFind::GeneratePedCreationCoors: a random point on a ped path link in
// the creation ring (on screen far, off screen nearer), clear of other peds.
static bool creationCoors(bool start, float& x, float& y, float& z, int& from, int& to, float& lane) {
	const float px = player::g.x, py = player::g.y, pz = player::g.z;
	int cand[48], nc = 0;
	const float outer = start ? SPAWN_ON_MAX : SPAWN_ON_MAX + 4.0f;
	peddata::forOpenNodes<true>(px, py, outer, [&](int i, const peddata::PathNode*) {
		if (nc < 48) cand[nc++] = i;
		else cand[irand(48)] = i;
		return true;
	});
	for (int tr = 0; tr < 10 && nc; tr++) {
		const int a = cand[irand(nc)];
		const peddata::PathNode* na = peddata::node(a);
		const int b = peddata::link(na, irand(na->numLinks));
		const peddata::PathNode* nb = peddata::node(b);
		if (!nb || (nb->flags & peddata::PATHNODE_SWITCHED_OFF) ||
		    scm_host::vm().wanderMarks.blocked(a) || scm_host::vm().wanderMarks.blocked(b)) continue;
		const float t = frand();
		const float ax = peddata::nodeX(na), ay = peddata::nodeY(na);
		const float sx = peddata::nodeX(nb) - ax, sy = peddata::nodeY(nb) - ay;
		const float l = hw_sqrtf(sx * sx + sy * sy);
		const float width = fmaxf(1.0f, fminf(4.0f, (na->width + nb->width) * (0.5f / 16.0f)));
		lane = (frand() - 0.5f) * width * 0.8f;
		x = ax + sx * t + (l > 0.01f ? sy / l : 0.0f) * lane;
		y = ay + sy * t - (l > 0.01f ? sx / l : 0.0f) * lane;
		z = peddata::nodeZ(na) + (peddata::nodeZ(nb) - peddata::nodeZ(na)) * t;
		if (fabsf(z - pz) > 25.0f) continue;
		const float dx = x - px, dy = y - py, d = hw_sqrtf(dx * dx + dy * dy);
		// The two spawn bands are disjoint. Only project candidates that
		// could pass one of them. Initial population ignores visibility.
		if (d < SPAWN_OFF_MIN || d > SPAWN_ON_MAX) continue;
		if (!start) {
			if (d > SPAWN_OFF_MAX && d < SPAWN_ON_MIN) continue;
			if (onScreen(x, y, z + 1.0f, 1.0f) != (d >= SPAWN_ON_MIN)) continue;
		}
		const peddata::Zone* zone = peddata::zoneAt(x, y);
		if (zone != s_pop.zone && (!zone || !s_pop.zone || zone->popType != s_pop.zone->popType ||
		                            zone->races != s_pop.zone->races || memcmp(zone->gang, s_pop.zone->gang, 10))) continue;
		bool clear = true;
		for (int i = 0; i < MAX && clear; i++) {
			const Ped* o = pedAt(i);
			if (o && (o->x - x) * (o->x - x) + (o->y - y) * (o->y - y) < 2.5f * 2.5f) clear = false;
		}
		float vx = x, vy = y;
		if (!clear || veh::pushPed(vx, vy, z + 1.0f, PED_R)) continue;
		// pick the walking direction: from -> to
		if (irand(2)) { from = a; to = b; }
		else { from = b; to = a; lane = -lane; }
		return true;
	}
	return false;
}

static int usersOf(int handle) {
	int n = 0;
	for (int i = 0; i < MAX; i++) {
		const Ped* p = pedAt(i);
		if (p && p->model == handle) n++;
	}
	return n;
}

// a resident model of this category (the least used one: variety)
static int residentModel(Cat cat, int gang) {
	int best = -1, bestUsers = 1 << 20;
	for (int h = 0; h < pedmodel::MAX; h++) {
		const pedmodel::Model* m = pedmodel::get(h);
		if (!m || m->state != pedmodel::STATE_READY) continue;
		const peddata::Model* pm = peddata::model(m->pedIndex);
		if (!pm || catOf(m->pedIndex) != cat) continue;
		if (cat == CAT_GANG && pm->pedType - peddata::PT_GANG1 != gang) continue;
		if (cat == CAT_CIV && (!raceAllowed(pm->race) || !appropriate(m->pedIndex))) continue;
		const int u = usersOf(h) * 4 + irand(4);
		if (u < bestUsers) { bestUsers = u; best = m->pedIndex; }
	}
	return best;
}

// CPopCycle::FindNewPedType (+ PickGangToCreateMembersOf)
static int findNewPedType(Cat& cat) {
	float civ = s_pop.nOther - (float)s_numCiv;
	const auto& rules = scm_host::rules();
	if (rules.war.gangsOnly()) {
		cat=CAT_GANG;
		const int start=irand(pedmodel::MAX);
		for (int k=0;k<pedmodel::MAX;++k) {
			const int h=s_held[(start+k)%pedmodel::MAX];
			if (h<0 || !pedmodel::ready(h)) continue;
			const int index=pedmodel::get(h)->pedIndex;
			if (catOf(index)==CAT_GANG) return index;
		}
		return -1;
	}
	float cops = (rules.randomCops && !player::g.wantedLevel ? s_pop.nCops : 0.f) - (float)s_numCops;

	if (s_pop.zone && s_pop.zone->noCops) cops = 0.f;
	float dealers = s_pop.nDealers - (float)s_numDealers;
	if (rules.gangWars && rules.war.random && !rules.war.active() && s_pop.zone &&
	    s_pop.zone->capturedFrom && s_pop.zone->grove() && s_numGang[1]<2) {
		const int mi=residentModel(CAT_GANG,1);
		if (mi>=0) { cat=CAT_GANG; return mi; }
	}
	float gangs = rules.war.random ? s_pop.nGang - (float)s_numGangTotal : 0.f;
	for (float* c : { &civ, &cops, &dealers, &gangs })
		if (*c < 2.0f) *c *= frand();
	for (int tries = 0; tries < 4; tries++) {
		const float best = fmaxf(fmaxf(civ, cops), fmaxf(dealers, gangs));
		if (best <= 0.0f) return -1;
		if (best == gangs) {
			// the gang furthest under its share of the zone's strength
			const peddata::Zone* z = s_pop.zone;
			int g = -1, sum = 0;
			float bestScore = -1e9f;
			for (int k = 0; z && k < 10; k++) sum += z->gang[k];
			for (int k = 0; z && sum && k < 10; k++) {
				if (!z->gang[k]) continue;
				const float score = (float)z->gang[k] / sum - (s_pop.nGang > 0.0f ? s_numGang[k] / s_pop.nGang : 0.0f);
				if (score > bestScore) { bestScore = score; g = k; }
			}
			const int mi = g >= 0 ? residentModel(CAT_GANG, g) : -1;
			if (mi >= 0) { cat = CAT_GANG; return mi; }
			gangs = 0.0f;
		} else if (best == cops) {
			const int mi = residentModel(CAT_COP, 0);
			if (mi >= 0) { cat = CAT_COP; return mi; }
			cops = 0.0f;
		} else if (best == dealers) {
			const int mi = residentModel(CAT_DEALER, 0);
			if (mi >= 0) { cat = CAT_DEALER; return mi; }
			dealers = 0.0f;
		} else {
			const int mi = residentModel(CAT_CIV, 0);
			if (mi >= 0) { cat = CAT_CIV; return mi; }
			civ = 0.0f;
		}
	}
	return -1;
}

// CPopulation::AddToPopulation (+ PlaceGangMembers: gangs walk in twos and threes)
static bool needsOfficer() {
	return s_numCops < scm_host::rules().pursuitCops(player::g.wantedLevel) &&
	       dbg::opts.pedDensity > 0 && (!s_pop.zone || !s_pop.zone->noCops);
}

// CPopulation::AddPed. Only recycle a distant ambient walker once the
// replacement mesh and a valid spawn point are both available.
static bool retireWalker() {
	Ped* victim = nullptr;
	float farthest = 16.f * 16.f;
	for (int i = 0; i < MAX; ++i) {
		Ped* p = pedAt(i);
		if (!p || !alive(*p) || !calm(*p) || isCop(*p) || p->scriptOwned || p->groupSlot ||
		    p->passengerCar || p->approaching || p->atDoor || p->dragged || p->onScreen ||
		    i == player::aimLock().ped) continue;
		const float dx = p->x - player::g.x, dy = p->y - player::g.y;
		const float d2 = dx * dx + dy * dy;
		if (d2 <= farthest || visible(p->x, p->y, p->z + 1.f, 1.2f)) continue;
		victim = p;
		farthest = d2;
	}
	if (!victim) return false;
	removePed(*victim);
	return true;
}

static bool officerSlot() {
	return !s_pool.full() || retireWalker();
}

static void countPeds();

// CSetPiece::TryToGenerateCopPed. Reserve the last slot for script actors.
static int responderIndex(int model) {
	return peddata::findModel(model==416 ? 274 : model==407 ? 277 : 280);
}

void requestResponder(int model) {
	const int mi=responderIndex(model);
	if (mi<0 || pedmodel::find(mi)>=0 || !pedmodel::inArchive(mi)) return;
	// Queue a normal LRU load. Only an actual pedestrian pins this model.
	const int h=pedmodel::request(mi);
	if (h>=0) pedmodel::release(h);
}

bool deployResponder(int model,float x,float y,float z,float tx,float ty) {
	if (!dbg::opts.peds || dbg::opts.pedDensity<=0 || count()>=MAX-1 || world::area()) return false;
	const bool police=scm::TrafficRules::policeModel(model);
	const auto* zone=peddata::zoneAt(x,y);
	if (police && ((zone && zone->noCops) || copNear(x,y,3.f))) return false;
	int mi=responderIndex(model);
	if (police && (mi<0 || !pedmodel::ready(pedmodel::find(mi)))) mi=residentModel(CAT_COP,0);
	if (mi<0 || !pedmodel::ready(pedmodel::find(mi))) return false;
	col::Hit ground{};
	if (col::groundAt(x,y,z+1.f,z-2.f,ground)) z=ground.z;
	else {
		const int n=peddata::nearestNode(x,y,z,7.f);
		if (n<0) return false;
		const auto* node=peddata::node(n);
		x=peddata::nodeX(node); y=peddata::nodeY(node); z=peddata::nodeZ(node);
	}
	auto* p=addPed(mi,x,y,z,headingTo(tx-x,ty-y));
	if (!p) return false;
	if (police && scm_host::rules().pursuit(player::g.wantedLevel)) startAttack(*p,TARGET_PLAYER);
	else {
		setTask(*p,TASK_STAND,480);
		p->wanderPause=true;
		p->responding=!police;
		p->tx=tx; p->ty=ty;
	}
	return true;
}

bool dispatchOfficer(float x,float y,float tx,float ty) {
	const auto& rules=scm_host::rules();
	if (!dbg::opts.peds || dbg::opts.pedDensity<=0 || !rules.streaming ||
	    !rules.pursuitCops(player::g.wantedLevel)) return false;
	countPeds();
	Ped* officer=nullptr;
	if (needsOfficer() && count()<MAX-1) {
		const int mi=residentModel(CAT_COP,0);
		const int n=peddata::nearestNode(x,y,player::g.z,12.f);
		if (mi>=0 && n>=0) {
			const auto* node=peddata::node(n);
			const float px=peddata::nodeX(node),py=peddata::nodeY(node);
			const float dx=px-player::g.x,dy=py-player::g.y;
			const auto* zone=peddata::zoneAt(px,py);
			if (dx*dx+dy*dy>=36.f && (!zone || !zone->noCops) && !copNear(px,py,2.f))
				officer=addPed(mi,px,py,peddata::nodeZ(node),headingTo(tx-px,ty-py));
		}
	}
	if (!officer) {
		float best=30.f*30.f;
		for (int i=0;i<MAX;++i) {
			auto* p=pedAt(i);
			if (!p || !isCop(*p) || !alive(*p) || p->scriptOwned || p->groupSlot || p->passengerCar ||
			    p->pieceApproach || !(calm(*p) || (p->task==TASK_ATTACK && p->target==TARGET_PLAYER))) continue;
			const float dx=p->x-x,dy=p->y-y,px=p->x-player::g.x,py=p->y-player::g.y;
			if (dx*dx+dy*dy<best && px*px+py*py>12.f*12.f) { best=dx*dx+dy*dy; officer=p; }
		}
	}
	if (!officer) return false;
	startAttack(*officer,TARGET_PLAYER);
	officer->tx=tx; officer->ty=ty; officer->pieceApproach=true; officer->t=0;
	countPeds();
	return true;
}

void deployOfficer(float x, float y, float z) {
	if (!dbg::opts.peds || !scm_host::rules().streaming || !needsOfficer()) return;
	const int mi = residentModel(CAT_COP, 0);
	if (mi < 0) return;
	const int index = peddata::nearestNode(x, y, z, 10.f);
	if (index < 0) return;
	const auto* node = peddata::node(index);
	if (!node) return;
	x = peddata::nodeX(node);
	y = peddata::nodeY(node);
	z = peddata::nodeZ(node);
	const auto* zone = peddata::zoneAt(x, y);
	if ((zone && zone->noCops) || !officerSlot()) return;
	if (Ped* p = addPed(mi, x, y, z, 0.f)) {
		startAttack(*p, TARGET_PLAYER);
		countPeds();
	}
}

static bool addToPopulation(bool start) {
	const bool full = s_pool.full() || s_ambient >= s_pop.maxPeds;
	const bool dispatch = !start && needsOfficer() && veh::officerReady(s_numCops);
	if (full && !dispatch) return false;
	Cat cat = CAT_COP;
	int mi = dispatch ? residentModel(cat, 0) : -1;
	if (mi < 0 && !full) mi = findNewPedType(cat);
	if (mi < 0) return false;
	float x, y, z, lane;
	int from, to;
	if (!creationCoors(start, x, y, z, from, to, lane)) return false;
	if (cat == CAT_COP) {
		const auto* zone = peddata::zoneAt(x, y);
		if (zone && zone->noCops) return false;
		if (full && !officerSlot()) return false;
	}
	const peddata::PathNode* nt = peddata::node(to);
	const float heading = headingTo(peddata::nodeX(nt) - x, peddata::nodeY(nt) - y);
	Ped* p = addPed(mi, x, y, z, heading);
	if (!p) return false;
	p->from = from;
	p->to = to;
	p->lane = lane;
	setTarget(*p);
	p->task = TASK_WANDER;
	if (cat == CAT_COP && dispatch) {
		startAttack(*p, TARGET_PLAYER);
		countPeds();
	}
	if (cat == CAT_GANG) {
		const int members = 1 + irand(2);
		for (int k = 0; k < members && !s_pool.full() && s_ambient + 1 + k < s_pop.maxPeds; k++) {
			const float side = (k & 1) ? 1.1f : -1.1f;
			const int m2 = residentModel(CAT_GANG, p->gang);
			Ped* f = addPed(m2 >= 0 ? m2 : mi, x + fcos(heading) * side, y + fsin(heading) * side, z, heading);
			if (!f) break;
			f->leader = (int8_t)indexOf(*p);
			f->from = p->from;
			f->to = p->to;
			f->task = TASK_FOLLOW;
		}
	}
	return true;
}

static void countPeds() {
	s_numCiv = s_numCops = s_numDealers = s_numGangTotal = s_live = s_ambient = 0;
	memset(s_numGang, 0, sizeof s_numGang);
	for (int i = 0; i < MAX; i++) {
		const Ped* p = pedAt(i);
		if (!p || !alive(*p)) continue;
		s_live++;
		if (!p->scriptOwned && !p->groupSlot) ++s_ambient;
		if (p->gang != 0xFF) { s_numGang[p->gang]++; s_numGangTotal++; }
		else if (isCop(*p)) s_numCops++;
		else if (p->pedType == peddata::PT_DEALER) s_numDealers++;
		else s_numCiv++;
	}
	s_stats.live = (uint16_t)s_live;
	s_stats.civ = (uint16_t)s_numCiv;
	s_stats.gang = (uint16_t)s_numGangTotal;
	s_stats.cops = (uint16_t)s_numCops;
	s_stats.dealers = (uint16_t)s_numDealers;
}

// CPopulation::ManagePed
static void manage(Ped& p) {
	if (p.scriptOwned) return;
	const float dx = p.x - player::g.x, dy = p.y - player::g.y, d2 = dx * dx + dy * dy;
	if (p.task == TASK_DEAD || (p.health <= 0.0f && p.deathFrame)) {
		const uint32_t age = s_frame - p.deathFrame;
		if (!visible(p.x, p.y, p.z + 1.0f, 1.2f) && (age > 30 * 60 || d2 > REMOVE_FAR * REMOVE_FAR)) removePed(p);
		return;
	}
	if (!p.pieceApproach && d2 > REMOVE_DIST * REMOVE_DIST && !visible(p.x, p.y, p.z + 1.0f, 1.2f)) { removePed(p); return; }
	if (scm_host::rules().riots && !s_pop.worldZone && s_frame % 60 == 1 &&
	    !isCop(p) && p.gang == 0xff && calm(p) && d2 < 25*25)
		startFlee(p,player::g.x,player::g.y,360);
	const bool chasing = p.task == TASK_ATTACK && p.target == TARGET_PLAYER;
	if (d2 <= NEED_DIST * NEED_DIST || p.onScreen || chasing) p.needUntil = s_frame + (isCop(p) ? 600 : 240);
	else if (s_frame > p.needUntil) removePed(p);
}

// ----------------------------------------------------------------------------
// Public
// ----------------------------------------------------------------------------
void init() {
	s_encounter = {};
	s_crimeDelay=900;
	if (s_driverModel >= 0) pedmodel::release(s_driverModel);
	s_driverModel = -1;
	if (s_pool.capacity()) {
		for (int i = 0; i < MAX; i++)
			if (Ped* p = s_pool.at(i)) removePed(*p);
	} else {
		s_pool.init(MAX, mem::TAG_PED);
	}
	for (int k = 0; k < pedmodel::MAX; k++) {
		if (s_held[k] >= 0 && s_inited) pedmodel::release(s_held[k]);
		s_held[k] = -1;
	}
	s_inited = true;
	s_cam.valid = false;
	s_stats = {};
}

// After jobPedData: the first ped models (read and compiled now, their
// textures go up in the loading screen's vblanks), then
// CPopulation::GeneratePedsAtStartOfGame.
bool initStep() {
	static bool started;
	static u32 start;
	if (!peddata::ready()) return true;
	if (!started) {
		started = true;
		start = timing::vblanks();
		updatePopCycle();
	}
	// A job can run many times before a texture gets its next VBlank.
	// Build one mesh at a time so its source block can be reused.
	int ready = 0;
	bool pending = false, retrying = false;
	for (int h : s_held) {
		const auto* m = pedmodel::get(h);
		if (!m) continue;
		if (m->state == pedmodel::STATE_READY) ++ready;
		else if (m->state != pedmodel::STATE_FAILED) {
			pending = true;
			retrying |= m->retries != 0;
		}
	}
	if (ready < 2 && !retrying && timing::vblanks() - start < 24) {
		if (!pending) streamModels(true);
		pedmodel::update();
		return false;
	}
	started = false;
	countPeds();
	for (int i = 0; i < 40 && !s_pool.full() && s_ambient < s_pop.maxPeds; i++) {
		addToPopulation(true);
		countPeds();
	}
	int driver = -1;
	for (int k = 0; k < pedmodel::MAX; k++) {
		const pedmodel::Model* m = pedmodel::get(s_held[k]);
		if (!m || !pedmodel::ready(s_held[k])) continue;
		if (driver < 0 || catOf(m->pedIndex) == CAT_CIV) driver = m->pedIndex;
		if (catOf(m->pedIndex) == CAT_CIV) break;
	}
	if (driver >= 0) {
		const int h = pedmodel::request(driver);
		const pedmodel::Model* m = pedmodel::get(h);
		if (m && m->skel && m->skel->numBones <= MAX_BONES) {
			pedanim::Set anim = {};
			const cj::Clip sit = { "CAR_sit", 1.0f, true, false, false, false, 0.0f };
			pedanim::pose(anim, m->skel, &sit, 1);
			if (pedanim::playing(anim, sit.name)) {
				pedanim::evaluate(anim, m->skel, s_driverWorld[0]);
				s_driverModel = h;
			}
			pedanim::reset(anim);
			if (s_driverModel >= 0) {
				const cj::Clip low = { "CAR_Lsit", 1.0f, true, false, false, false, 0.0f };
				pedanim::pose(anim, m->skel, &low, 1);
				s_driverLow = pedanim::playing(anim, low.name);
				if (s_driverLow) pedanim::evaluate(anim, m->skel, s_driverWorld[1]);
				pedanim::reset(anim);
			}
		}
		if (s_driverModel < 0 && h >= 0) pedmodel::release(h);
	}
	hud::log("peds: %d spawned, %u models, zone %d max %d", s_live, pedmodel::stats().ready, s_pop.zoneType, s_pop.maxPeds);
	return true;
}

// The CAR_* clips contain root motion relative to the door. The final
// get-in translation lands at the passenger dummy, mirrored for the RHS.
static bool passengerAnchor(const vehmdl::Model& m, int seat, bool door, float out[3]) {
	if (seat == DRIVER_SEAT) {
		for (int i = 0; i < 3; ++i) out[i] = m.seat[i];
	} else if (!vehmdl::passengerPosition(m, seat, out)) return false;
	if (door) {
		const bool low = m.info.modelFlags & 4;
		const bool left = seat == 1 || seat == DRIVER_SEAT;
		out[0] += (left ? -1.f : 1.f) * (low && left ? 0.96f : 0.951f);
		out[1] -= low ? (left ? 0.51f : 0.50f) : 0.486f;
		out[2] += low ? (left ? 0.693f : 0.672f) : (left ? 0.35f : 0.358f);
	}
	return true;
}

static int passengerDoor(int seat) {
	return seat == DRIVER_SEAT ? veh::DOOR_LF : seat == 0 ? veh::DOOR_RF : seat == 1 ? veh::DOOR_LR : veh::DOOR_RR;
}

static float doorProgress(float phase, float a, float b) {
	const float t = phase <= a ? 0.f : phase >= b ? 1.f : (phase - a) / (b - a);
	return t * t * (3.f - 2.f * t);
}

// CTaskComplexEnterCarAsPassenger. Go around the nearer end of the body
// when starting on the opposite side. Recompute the target as the car moves.
static bool walkToDoor(Ped& p, const veh::Vehicle& car, const vehmdl::Model& m, float door[3], int dt, int mode) {
	const float pos[3] = {p.x, p.y, p.z};
	float local[3], goal[3];
	veh::toLocal(car, pos, local);
	const bool left = door[0] < 0;
	const float side = left ? m.bmin[0] - PED_R : m.bmax[0] + PED_R;
	const bool around = left ? local[0] > side : local[0] < side;
	if (around) {
		const bool front = local[1] > (m.bmin[1] + m.bmax[1]) * 0.5f;
		door[1] = front ? m.bmax[1] + PED_R + 0.3f : m.bmin[1] - PED_R - 0.3f;
		door[0] = side + (left ? -0.35f : 0.35f);
	}
	veh::toWorld(car, door, goal);
	const float dx = goal[0] - p.x, dy = goal[1] - p.y;
	const float d2 = dx * dx + dy * dy;
	if (!around && d2 < 0.32f * 0.32f && fabsf(car.speedFwd) < 0.04f) return true;
	const bool run = d2 > 4.f && (!mode || mode >= 6);
	locomote(p, headingTo(dx, dy), run ? 1.8f : d2 > 0.05f ? 1.f : 0.f, run && mode == 7, dt);
	// Some walk cycles barely advance during the turn around the bumper.
	// Keep a minimum approach speed once facing the waypoint, before collision.
	if (d2 > .05f && mode == 0) {
		const float d = hw_sqrtf(d2);
		const float step = fminf(d, (run ? 3.2f : 1.55f) * DT * dt);
		if (dy*fcos(p.heading) - dx*fsin(p.heading) > .6f*d &&
		    (p.x-pos[0])*dx + (p.y-pos[1])*dy < step*d) {
			p.x = pos[0] + dx * (step/d);
			p.y = pos[1] + dy * (step/d);
		}
	}
	physics(p, dt);
	veh::pushPed(p.x, p.y, p.z + 1.f, PED_R);
	footsteps(p);
	return false;
}

PassengerStage stepPassenger(int idx, int vehicle, int seat, PassengerStage stage, int dt, int mode) {
	Ped* p = pedAt(idx);
	const veh::Vehicle* car = veh::get(vehicle);
	const vehmdl::Model* m = car ? vehmdl::get(car->model) : nullptr;
	float door[3];
	if (!p || !p->scriptOwned || !alive(*p) || !m || !passengerAnchor(*m, seat, true, door))
		return PassengerStage::None;
	if (stage==PassengerStage::Shuffle) {
		// CAR_shuffle_RHS is authored relative to the door. Drive lateral
		// travel from the car's seat dummies so wide and low cars agree.
		const char* clip=(m->info.modelFlags & 4) ? "CAR_Lshuffle_RHS" : "CAR_shuffle_RHS";
		if (!p->shuffleBlend) {
			pedanim::reset(p->anim);
			p->t=0;
			p->still=false;
		}
		const cj::Clip c={clip,1.f,false,false,false,!p->shuffleBlend,0.f};
		pedanim::pose(p->anim,skel(*p),&c,1,dt,true);
		pedanim::advance(p->anim,skel(*p),dt);
		p->t+=dt;
		p->poseValid=false;
		if (clipDone(*p,clip) || p->t>=60) return PassengerStage::Seated;
		const float phase=pedanim::phase(p->anim,clip);
		p->shuffleBlend=1+int(254.f*fminf(1.f,fmaxf(0.f,phase)));
		return stage;
	}
	if (stage == PassengerStage::Walk) {
		if (!p->approaching) {
			setTask(*p, TASK_STAND);
			p->approaching = true;
		}
		if (!walkToDoor(*p, *car, *m, door, dt, mode)) return stage;
		stage = PassengerStage::Open;
	}
	p->approaching = false;
	p->passengerCar = vehicle + 1;
	p->seat = seat;
	p->atDoor = true;
	p->heading = veh::heading(*car);
	float w[3];
	veh::toWorld(*car, door, w);
	p->x = w[0]; p->y = w[1]; p->z = w[2] - pedmodel::get(p->model)->lift;

	const bool left = seat == 1 || seat == DRIVER_SEAT, low = m->info.modelFlags & 4;
	const char* clip;
	PassengerStage next;
	float a, b;
	bool closing = false;
	switch (stage) {
	case PassengerStage::Open:
		clip = left ? "CAR_open_LHS" : "CAR_open_RHS";
		a = 0.2f; b = 0.65f; next = PassengerStage::GetIn; break;
	case PassengerStage::GetIn:
		clip = low ? (left ? "CAR_getinL_LHS" : "CAR_getinL_RHS") : (left ? "CAR_getin_LHS" : "CAR_getin_RHS");
		a = 0.f; b = 1.f; next = PassengerStage::CloseIn; break;
	case PassengerStage::CloseIn:
		clip = low ? (left ? "CAR_closedoorL_LHS" : "CAR_closedoorL_RHS") : (left ? "CAR_closedoor_LHS" : "CAR_closedoor_RHS");
		a = 0.15f; b = 0.6f; closing = true; next = PassengerStage::Seated; break;
	case PassengerStage::GetOut:
		clip = low ? (left ? "CAR_getoutL_LHS" : "CAR_getoutL_RHS") : (left ? "CAR_getout_LHS" : "CAR_getout_RHS");
		a = 0.f; b = 0.3f; next = PassengerStage::CloseOut; break;
	case PassengerStage::CloseOut:
		clip = left ? "CAR_close_LHS" : "CAR_close_RHS";
		a = 0.25f; b = 0.65f; closing = true; next = PassengerStage::None; break;
	default: return stage;
	}
	if (p->clip != clip) {
		p->clip = clip;
		p->t = 0;
		p->still = false;
		p->poseValid = false;
		// Door and seat clips have different origins. Never blend across them.
		pedanim::reset(p->anim);
	}
	oneShot(*p, clip, false, false, dt);
	p->t += dt;
	const float phase = pedanim::phase(p->anim, clip);
	const float ratio = stage == PassengerStage::GetIn || phase < 0 ? 1.f : doorProgress(phase, a, b);
	veh::setDoor(vehicle, passengerDoor(seat), closing ? 1.f - ratio : ratio);
	return clipDone(*p, clip) || p->t >= 240 ? next : stage;
}

// CPopulation::AddToPopulation has no indoor path nodes on DS. Use a
// small number of idle civilians with resident models and validated floors.
static void interiorPopulation(int area) {
	static int previousArea;
	if (!area && !previousArea) return;
	previousArea=area;
	const auto& rules=scm_host::rules();
	const int limit = area && rules.interiorPeds ? rules.pedLimit(2.f * dbg::opts.pedDensity * .01f,2) : 0;
	int count=0;
	for (int i=0;i<MAX;++i) {
		auto* p=s_pool.at(i);
		if (!p || !p->interiorAmbient || p->scriptOwned) continue;
		const float dx=p->x-player::g.x,dy=p->y-player::g.y;
		if (!area || !rules.interiorPeds || p->area!=area || dx*dx+dy*dy>18*18 ||
		    (count>=limit && calm(*p) && !p->onScreen && i!=player::aimLock().ped &&
		     !visible(p->x,p->y,p->z+1.f,1.2f)) ||
		    (p->deathFrame && s_frame-p->deathFrame>600)) removePed(*p);
		else ++count;
	}
	if (!rules.streaming || count>=limit || s_frame%30!=1 || col::nearPending()) return;
	const int model=residentModel(CAT_CIV,0);
	if (model<0) return;
	const auto& g=player::g;
	for (int attempt=0;attempt<4;++attempt) {
		const float angle=irand(628)*.01f, radius=3.f+irand(40)*.1f;
		float x=g.x+radius*fcos(angle),y=g.y+radius*fsin(angle);
		col::Hit floor{},wall{};
		if (!col::groundAt(x,y,g.z+1.f,g.z-1.f,floor) || col::pushSphere(x,y,floor.z+1.f,PED_R)) continue;
		const float start[]={g.x,g.y,g.z+1.f},end[]={x,y,floor.z+1.f};
		if (col::castSegment(start,end,wall) || veh::pushPed(x,y,end[2],PED_R)) continue;
		bool clear=true;
		for (int i=0;i<MAX;++i) if (const auto* other=pedAt(i)) {
			const float dx=other->x-x,dy=other->y-y;
			if (dx*dx+dy*dy<2.25f) { clear=false; break; }
		}
		if (!clear) continue;
		if (s_pool.full()) for (int i=0;i<MAX;++i) {
			auto* old=s_pool.at(i);
			if (old && !old->scriptOwned && !old->area) { removePed(*old); break; }
		}
		if (auto* p=addPed(model,x,y,floor.z,headingTo(g.x-x,g.y-y))) {
			p->interiorAmbient=true;
			setTask(*p,TASK_STAND,600);
		}
		return;
	}
}

void refreshPopulation() {
	if (!peddata::ready() || !s_pool.capacity() || world::area()) return;
	updatePopCycle();
	for (int i=0; i<MAX; ++i) if (auto* p = pedAt(i)) manage(*p);
}


// CTaskComplexInWater. Probe a few directions at intervals. A dry map
// edge alone is not a walkable exit: require a reachable collision floor.
void escapeWater(int idx) {
	if (auto* p=pedAt(idx)) {
		p->swimming=true;
		p->shoreTicks=0;
		p->shoreHeading=p->heading;
		p->vx=p->vy=p->vz=0;
		p->mountDrop=false;
		p->script.stopBody();
	}
}
bool swimming(int idx) {
	const auto* p=pedAt(idx);
	return p && p->swimming;
}
static bool swimStep(Ped& p,int idx,int dt) {
	if (!alive(p) || p.passengerCar || p.hovering || (p.scriptOwned && p.task==TASK_FOLLOW)) {
		if (p.swimming) { p.swimming=false; p.script.stopBody(); }
		return false;
	}
	if (!p.swimming && (p.scriptOwned || ((s_frame+idx)&7))) return false;
	float level;
	if (!water::levelAt(p.x,p.y,level) || level-p.z<1.f) {
		if (p.swimming) { p.swimming=false; p.script.stopBody(); }
		return false;
	}
	if (!p.swimming) escapeWater(idx);
	const bool nearby=p.near && col::available();
	if (p.shoreTicks<=dt) {
		p.shoreTicks=30;
		if (!p.script.state) {
			animstore::requestScriptBlock("swim");
			p.script.play(skel(p),{"Swim_Breast","swim",0x07E1,-1,8,true,true,true,false,false,false});
		}
		float best=100.f;
		for (int i=0;i<8;++i) {
			const float a=p.heading+i*.78539816f;
			const float dx=-fsin(a),dy=fcos(a);
			for (float r:{3.f,9.f,24.f}) {
				if (r>=best) break;
				const float x=p.x+r*dx,y=p.y+r*dy;
				col::Hit hit;
				float z;
				const bool dry=!water::levelAt(x,y,z);
				const bool floor=nearby && r<=9 && col::groundAt(x,y,level+.6f,level-.9f,hit) && hit.nz>.55f;
				if (floor || dry) { best=r; p.shoreHeading=a; break; }
			}
		}
	} else p.shoreTicks-=dt;
	pedmove::turn(p.heading,p.shoreHeading,DT*dt,false);
	const float stride=1.8f*DT*dt;
	const float x=p.x-fsin(p.heading)*stride,y=p.y+fcos(p.heading)*stride;
	col::Hit hit;
	if (nearby && col::groundAt(x,y,level+.55f,level-.95f,hit) && hit.nz>.55f) {
		p.x=x; p.y=y; p.z=hit.z;
		p.swimming=false;
		p.script.stopBody();
		if (!p.scriptOwned) resumeWander(p);
		return true;
	}
	float next;
	if (water::levelAt(x,y,next) && fabsf(next-level)<1.f) {
		p.x=x; p.y=y; level=next;
		if (nearby) col::pushSphere(p.x,p.y,level-.25f,PED_R);
	} else p.shoreHeading+=1.57f;
	p.z=fminf(level-1.15f,p.z+3.f*DT*dt);
	p.poseValid=false;
	return true;
}

void update(int dt) {
	if (!peddata::ready() || !s_pool.capacity()) return;
	const u32 t0 = timing::ticks();
	if (dt < 1) dt = 1;
	if (dt > 4) dt = 4;
	s_frame++;
	pedmodel::update();
	interiorPopulation(world::area());
	if (world::area()) {
		if (s_encounter.first) s_encounter.stop();
		for (int i = 0; i < MAX; ++i) {
			auto* p = pedAt(i);
			if (!p || (!p->scriptOwned && !p->interiorAmbient)) continue;
			if (!p->scriptOwned && p->task==TASK_WANDER) setTask(*p,TASK_STAND,600);
			p->near = true;
			p->event.advance(dt);
			advanceScript(*p, dt);
			if (p->scriptFrozen && alive(*p)) continue;
			if (p->attitudes && alive(*p) && !p->passengerCar && !p->approaching && !p->atDoor) {
				if (canScan(*p) && ((s_frame + i) & 7) == 0) scan(*p, i);
				if (p->scanT > 0) p->scanT -= dt;
				if (p->ignoreT > 0) p->ignoreT -= dt;
			}
			taskStep(*p, dt);
			physics(*p, dt);
			deadPedPickups(*p);
			footsteps(*p);
		}
		separate();
		return;
	}
#ifdef SANOPENDREAS_ASMTEST
	s_stats.modelUs = timing::usSince(t0);
	const u32 populationStart = timing::ticks();
#endif
	const auto& rules=scm_host::rules();
	static unsigned lastPolicy=0;
	const bool pursuing = rules.pursuit(player::g.wantedLevel);
	const unsigned policy=rules.war.random | (rules.war.gangsOnly()<<1) | (pursuing<<2) | (rules.gangWars<<3);
	const bool changed=rules.streaming && policy!=lastPolicy;
	if (changed || s_frame % 60 == 1 || s_pop.density != rules.pedDensity) updatePopCycle();
	if (rules.streaming && (changed || s_frame % 90 == 7 || (pursuing && !s_numCops && s_frame % 24 == 7))) {
		streamModels();
		lastPolicy=policy;
	}
	countPeds();
	for (int i = 0; i < MAX; i++)
		if (Ped* p = pedAt(i)) {
			if (p->waveMember && rules.war.local.phase!=scm::GangWar::Fighting) {
				p->waveMember=false;
				if (alive(*p) && p->task==TASK_ATTACK && p->target==TARGET_PLAYER) resumeWander(*p);
			}
			manage(*p);
		}
#ifdef SANOPENDREAS_ASMTEST
	s_stats.populationUs = timing::usSince(populationStart);
	const u32 spawnStart = timing::ticks();
#endif
	if (rules.streaming && dbg::opts.peds && s_frame % 6 == 0) {
		if (rules.pedDensity < 1.f && s_ambient > s_pop.maxPeds && !needsOfficer()) {
			if (retireWalker()) countPeds();
		} else addToPopulation(false);
	}
#ifdef SANOPENDREAS_ASMTEST
	s_stats.spawnUs = timing::usSince(spawnStart);
#endif

	const player::State& g = player::g;
	u32 taskUs = 0, physUs = 0;
	updateEncounter(dt);
	for (int i = 0; i < MAX; i++) {
		Ped* p = pedAt(i);
		if (!p) continue;
		// Vehicle contacts have their own 30-tick debounce, including during attacks.
		if (p->impactCooldown) p->impactCooldown=p->impactCooldown>dt ? p->impactCooldown-dt : 0;
		static_assert(COL_RANGE == 13.f);
		const float here[] = {p->x, p->y}, playerXY[] = {g.x, g.y};
		unsigned period = agentThinkPeriod(here, playerXY);
		if (!period) {
			const float dx = p->x - g.x, dy = p->y - g.y;
			const float d2 = dx * dx + dy * dy;
			period = d2 < COL_RANGE * COL_RANGE ? 1 : d2 < 25.f * 25.f ? 2 : 4;
		}
		p->near = period == 1;
		p->event.advance(dt);
		advanceScript(*p, dt);
		if (p->approaching || p->atDoor) continue; // stepped by the SCM passenger task
		if (p->passengerCar) {
			if (p->attackCooldown>0) p->attackCooldown-=dt;
			if (p->stepTicks) { p->step={}; p->stepTicks=0; }
			const veh::Vehicle* car = veh::get(p->passengerCar - 1);
			if (car) {
				p->x = car->pos[0]; p->y = car->pos[1]; p->z = car->pos[2];
				p->heading = veh::heading(*car);
				continue;
			}
			setScriptPassenger(i, -1, 0);
		}
		if (p->scriptFrozen && alive(*p)) continue;
		// AI LOD: peds near CJ or on screen think every frame, the rest every
		// 2nd / 4th frame with the ticks they missed
		const unsigned every = p->onScreen || p->task >= TASK_HIT || p->vz != 0.0f ? 1 : period;
		p->acc = (uint8_t)(p->acc + dt);
		if (((s_frame + i) & (every - 1)) != 0 && p->acc < 12) continue;
		const int pdt = p->acc > 12 ? 12 : p->acc;
		p->acc = 0;
		if (swimStep(*p,i,pdt)) continue;
		if (p->scriptOwned && p->script.state && p->script.command(0x062E,nullptr,0x07E1)==1) {
			p->poseValid=false;
			continue;
		}
		if (alive(*p) && canScan(*p)) {
			if (((s_frame + i) & 7) < (uint32_t)every) scan(*p, i);
			if (((s_frame + i) & 3) < (uint32_t)every) vehicleThreat(*p);
		}
		const u32 ta = timing::ticks();
		if (p->voiceCd > 0) p->voiceCd -= pdt;
		if (p->scanT > 0) p->scanT = (int16_t)(p->scanT - pdt);
		if (p->ignoreT > 0) p->ignoreT = (int16_t)(p->ignoreT - pdt);
		if (p->task != TASK_ATTACK && p->attackCooldown > 0) p->attackCooldown -= pdt;
		if (p->actorState && p->actorState->combat.bleeding && alive(*p) && ((s_frame+i)&15)<(unsigned)every)
			weaponmodel::addBlood(p->x,p->y,p->z+1.f);
		const float px=p->x, py=p->y, pz=p->z;
		taskStep(*p, pdt);
		if (p->scriptOwned) p->step.slide(p->x,p->y,pdt,DT);
		taskUs += timing::usSince(ta);
		const u32 tb = timing::ticks();
		physics(*p, pdt);
		vehicles(*p);
		if (p->scriptOwned) {
			const float sx=p->x-px,sy=p->y-py,sz=p->z-pz;
			p->step.dx=sx; p->step.dy=sy; p->step.dz=sz;
			p->stepTicks=pdt;
		}
		physUs += timing::usSince(tb);
		footsteps(*p);
		deadPedPickups(*p);
	}
	separate();
	s_stats.models = pedmodel::stats().ready;
	s_stats.wanted = (uint16_t)g.wantedLevel;
	s_stats.updateUs = timing::usSince(t0);
	s_stats.taskUs = taskUs;
	s_stats.physUs = physUs;
}

void vblank() { pedmodel::vblank(); }

static inline void storeCam(const View& v) {
	s_cam.ex = v.eyeX; s_cam.ey = v.eyeY; s_cam.ez = v.eyeZ;
	const float sy = fsin(v.yaw), cy = fcos(v.yaw), sp = fsin(v.pitch), cp = fcos(v.pitch);
	s_cam.f[0] = -cp * sy; s_cam.f[1] = cp * cy; s_cam.f[2] = -sp;
	s_cam.r[0] = cy; s_cam.r[1] = sy; s_cam.r[2] = 0.0f;
	s_cam.u[0] = -sp * sy; s_cam.u[1] = sp * cy; s_cam.u[2] = cp;
	pedCameraAxes(s_cam.f, s_cam.axes);
	s_cam.valid = true;
}

int reservePolys(const View& v, Visible& visible) {
	storeCam(v);
	visible.count = visible.driverCount = 0;
	// The renderer skips draw() when the entire population is off camera.
	s_stats.drawn = s_stats.drivers = s_stats.passengers = 0;
	s_stats.posed = s_stats.polys = 0;
	s_stats.drawUs = s_stats.poseUs = 0;
#ifdef SANOPENDREAS_ASMTEST
	s_stats.inView = s_stats.readyInView = 0;
#endif
	if (!s_pool.capacity()) return 0;
	int reserve = 0;
	for (int i = 0; i < MAX; i++) {
		Ped* p = pedAt(i);
		if (!p) continue;
		p->onScreen = !(p->actorState && p->actorState->invisible) && onScreen(p->x, p->y, p->z + 1.0f, 1.2f);
		if (!p->onScreen) continue;
		const float dx = p->x - v.eyeX, dy = p->y - v.eyeY, dz = p->z - v.eyeZ;
		const float d2 = dx * dx + dy * dy + dz * dz;
		if (d2 > DRAW_DIST * DRAW_DIST) continue;
#ifdef SANOPENDREAS_ASMTEST
		++s_stats.inView;
#endif
		if (!pedmodel::ready(p->model)) continue;
		reserve += pedmodel::get(p->model)->tris / 2 + 8;
		pedVisibleInsert(visible.peds, visible.count++, i, p->dragged ? 0.f : d2);
	}
	if (!world::area() && s_driverModel >= 0 && pedmodel::ready(s_driverModel)) {
		const int cost = pedmodel::get(s_driverModel)->tris / 2 + 8;
		int& drivers = visible.driverCount;
		for (int i = 0; i < veh::MAX && drivers < 2; i++) {
			const veh::Vehicle* car = veh::get(i);
			if (!car || !car->inArea(0) || car->hidden || !car->npcDriver || !vehmdl::ready(car->model)) continue;
			const float dx = car->pos[0] - v.eyeX, dy = car->pos[1] - v.eyeY;
			if (dx * dx + dy * dy > veh::TRAFFIC_DETAIL_DIST * veh::TRAFFIC_DETAIL_DIST) continue;
			if (!onScreen(car->pos[0], car->pos[1], car->pos[2] + 1.0f, 2.0f)) continue;
			reserve += cost;
			visible.drivers[drivers++] = i;
		}
	}
	if (reserve > dbg::opts.pedPolys) reserve = dbg::opts.pedPolys;
	return reserve < 320 ? reserve : 320;
}

#ifdef SANOPENDREAS_PREDICTTEST
unsigned draggedDraws;
#endif
void draw(const View& v, const Visible& visible) {
	if (!s_pool.capacity()) return;
	const u32 t0 = timing::ticks();
	const int n = visible.count;
	const auto* vis = visible.peds;
	int occupied = 0;
	glGetInt(GL_GET_POLYGON_RAM_COUNT, &occupied);
	const int available = 2048 - 32 - occupied;
	int polys = 0, drawn = 0, posed = 0;
	u32 poseUs = 0;
	MATRIX_STORE = pedmodel::SLOT_VIEW;
	int drivers = 0;
	s_stats.passengers = 0;
	// Keep room for the nearest pedestrian even when two traffic drivers are visible.
	if (visible.driverCount) {
		const Ped* first = n ? pedAt(vis[0].index) : nullptr;
		const int reserved = first ? pedmodel::get(first->model)->tris / 2 + 8 : 0;
		const pedmodel::Model& m = *pedmodel::get(s_driverModel);
		const int est = m.tris / 2 + 8;
		for (int i = 0; i < visible.driverCount; i++) {
			if (polys + est + reserved > dbg::opts.pedPolys || polys + est + reserved > available) break;
			const veh::Vehicle* car = veh::get(visible.drivers[i]);
			const vehmdl::Model* carModel = vehmdl::get(car->model);
			s32 attached[12];
			veh::attachMatrix(*car, carModel->seat, v.originX, v.originY, v.originZ, attached);
			MATRIX_RESTORE = pedmodel::SLOT_VIEW;
			gx::gxMultiply43(&MATRIX_MULT4x3, attached);
			MATRIX_STORE = pedmodel::SLOT_ENTITY;
			pedmodel::draw(m, s_driverWorld[s_driverLow && (carModel->info.modelFlags & 4) ? 1 : 0]);
			polys += est;
			drivers++;
		}
	}
	for (int k = 0; k < n; k++) {
		Ped& p = *pedAt(vis[k].index);
		const pedmodel::Model& m = *pedmodel::get(p.model);
		const int est = m.tris / 2 + 8;   // back faces culled: about half reach the polygon RAM
		if (polys + est > dbg::opts.pedPolys || polys + est > available) continue;
		// Validate the passenger attachment before sampling an expensive pose.
		const veh::Vehicle* car = nullptr;
		float seat[3];
		if (p.passengerCar) {
			car = veh::get(p.passengerCar - 1);
			if (!car || !car->inArea(world::area()) || car->hidden || !vehmdl::ready(car->model)) continue;
			const auto& model=*vehmdl::get(car->model);
			if (!passengerAnchor(model,p.seat,p.atDoor,seat)) continue;
			if (p.shuffleBlend) {
				float to[3];
				if (passengerAnchor(model,p.seat==DRIVER_SEAT ? 0 : 2,false,to)) {
					const float t=p.shuffleBlend*(1.f/255.f);
					for (int j=0;j<3;++j) seat[j]+=(to[j]-seat[j])*t;
					seat[2]+=(model.info.modelFlags & 4) ? .672f : .358f;
				}
			}
		}
		if (!p.poseValid || (!p.still && ++p.poseAge >= pedPoseRateSquared(vis[k].distanceSquared))) {
			const u32 te = timing::ticks();
			pedanim::evaluate(p.anim, m.skel, p.world, &p.script);
			if (p.script.headYaw || p.script.headPitch) p.script.turnHead(m.skel, p.world);
			const u32 one = timing::usSince(te);
			poseUs += one;
			if (one > s_stats.posePeakUs) s_stats.posePeakUs = one;
			s_stats.poseTotalUs += one;
			s_stats.poseCount++;
			p.poseValid = true;
			p.poseAge = 0;
			posed++;
		}
		MATRIX_RESTORE = pedmodel::SLOT_VIEW;
		if (car) {
			s32 attached[12];
			veh::attachMatrix(*car, seat, v.originX, v.originY, v.originZ, attached);
			gx::gxMultiply43(&MATRIX_MULT4x3, attached);
			MATRIX_STORE = pedmodel::SLOT_ENTITY;
			pedmodel::draw(m, p.world, p.actorState ? p.actorState->opacity() : 31);
			++s_stats.passengers;
			polys += est;
			drawn++;
			continue;
		}
		const float x = p.x - v.originX, y = p.z - v.originZ, z = -(p.y - v.originY);
		const float degrees = p.heading * 57.2958f;
		const int angle = (int)(degrees * DEGREES_IN_CIRCLE / 360.0);
		const int32_t sn = sinLerp(angle), cs = cosLerp(angle);
		const int32_t translation[] = {floattof32(x), floattof32(y + m.lift), floattof32(z)};
		if (p.actorState && (p.actorState->tiltY || p.actorState->tiltX)) {
			glTranslatef32(translation[0], translation[1], translation[2]);
			gx::gxAxisRotation(&MATRIX_MULT3x3, 1, sn, cs);
			if (p.actorState->tiltY) glRotatef(-p.actorState->tiltY,0,0,1);
			if (p.actorState->tiltX) glRotatef(p.actorState->tiltX,1,0,0);
			gx::gxAxisRotation(&MATRIX_MULT3x3, 0, -4096, 0);
		} else {
			gxPedMatrix(&MATRIX_MULT4x3, sn, cs, translation);
		}
		MATRIX_STORE = pedmodel::SLOT_ENTITY;
		pedmodel::draw(m, p.world, p.actorState ? p.actorState->opacity() : 31);
#ifdef SANOPENDREAS_PREDICTTEST
		if (p.dragged && pedanim::playing(p.anim, p.clip) && !pedanim::ended(p.anim, p.clip)) ++draggedDraws;
#endif
		// 3D held weapon in armed NPC/cop/gang right hand (BONE_R_HAND = 24)
		if (p.weapon >= player::WEAPON_PISTOL && alive(p) && m.skel && !(p.actorState && p.actorState->combat.hideWeapon)) {
			int rh = -1;
			for (int b = 0; b < m.skel->numBones; b++)
				if (m.skel->nodes[b].boneId == 24) { rh = b; break; }
			if (rh >= 0) {
				MATRIX_RESTORE = pedmodel::SLOT_ENTITY;
				glMultMatrix4x3((const m4x3*)(p.world + rh * 12));
				weaponmodel::drawNpcGun();
			}
		}
		// Ground contact shadow under NPC
		MATRIX_RESTORE = pedmodel::SLOT_VIEW;
		weaponmodel::drawShadow(x, y, z, 0.45f, 0.45f, p.heading);
		polys += est;
		drawn++;
	}
	MATRIX_RESTORE = pedmodel::SLOT_VIEW;
	pedmodel::endDraw();
#ifdef SANOPENDREAS_ASMTEST
	s_stats.readyInView = (uint16_t)n;
#endif
	s_stats.drawn = (uint16_t)drawn;
	s_stats.drivers = (uint16_t)drivers;
	s_stats.posed = (uint16_t)posed;
	s_stats.polys = (uint16_t)polys;
	s_stats.drawUs = timing::usSince(t0);
	s_stats.poseUs = poseUs;
}

// --- interactions -----------------------------------------------------------
static bool isDown(const Ped& p) { return p.health > 0.0f && (p.task == TASK_FALL || p.task == TASK_GETUP) && p.vz == 0.0f; }

float meleeAdvance(float x, float y, float z, float fx, float fy, float step) {
	constexpr float clearance = .75f;
	const auto origin = agentXY(x, y);
	const unsigned reach = unsigned((step + clearance + .6f) * 8.f) + 1;
	for (int i = 0; i < MAX; ++i) {
		const Ped* p = pedAt(i);
		if (!p || !alive(*p) || p->passengerCar || !solidPed(*p) ||
		    !agentInBox(origin, p->x, p->y, reach) || fabsf(p->z - z) > 1.2f) continue;
		const float dx = p->x - x, dy = p->y - y;
		const float along = dx * fx + dy * fy;
		if (along < 0.f || along >= step + clearance || fabsf(dx * fy - dy * fx) > .6f) continue;
		if (along <= clearance) return 0.f;
		step = along - clearance;
	}
	return step;
}

// nearest ped in the strike's path: standing ones for the fist moves, lying ones for the kick
static Ped* strikeTarget(float x, float y, float z, float heading, float range, bool ground) {
	const float fx = -fsin(heading), fy = fcos(heading);
	Ped* best = nullptr;
	float bestD = range;
	// A marked pedestrian still has to be in the normal strike volume.
	const int locked = player::g.weaponType == player::WEAPON_UNARMED ? player::aimLock().ped : -1;
	for (int i = 0; i < MAX; i++) {
		if (locked >= 0 && i != locked) continue;
		Ped* p = pedAt(i);
		if (!p || p->passengerCar || !alive(*p) || isDown(*p) != ground || fabsf(p->z - z) > 1.2f) continue;
		// The punch lunge can carry CJ just past a prone ped's origin.
		// Allow foot overlap without hitting anyone standing behind CJ.
		const float dx = p->x - x, dy = p->y - y;
		const float along = dx * fx + dy * fy, side = fabsf(dx * fy - dy * fx);
		if (along < 0.f && (!ground || dx*dx + dy*dy > .35f*.35f)) continue;
		if (fabsf(along) > bestD || side > (ground ? 0.9f : 0.6f)) continue;
		best = p;
		bestD = fabsf(along);
	}
	return best;
}

bool downedInFront(float x, float y, float z, float heading, float range) {
	return strikeTarget(x, y, z, heading, range + 0.3f, true) != nullptr;
}

bool meleeHit(float x, float y, float z, float heading, float range, int weaponType, int move, int style) {
	const bool ground = move == melee::MOVE_GROUND;
	Ped* best = strikeTarget(x, y, z, heading, ground ? range + 0.3f : range, ground);
	if (!best && ground) return false;
	// melee.dat damage for fists, weapon.dat's for melee weapons (their own
	// combos are not ported: the fist moves carry them)
	const bool fists = weaponType == player::WEAPON_UNARMED || weaponType == player::WEAPON_BRASSKNUCKLE;
	float dmg = fists ? (float)melee::move(style, move).damage * melee::muscleFactor(player::g.muscle) : weaponDamage(weaponType);
	if (weaponType == player::WEAPON_BRASSKNUCKLE) dmg *= 1.5f;
	if (!best) {
		const float a[] = {x,y,z+0.85f};
		const float b[] = {x-fsin(heading)*range,y+fcos(heading)*range,a[2]};
		col::Hit wall{};
		if (col::available() && col::castSegment(a,b,wall)) {
			const float end[] = {wall.x,wall.y,wall.z};
			return veh::bulletHit(a,end,dmg,weaponType);
		}
		return veh::bulletHit(a,b,dmg,weaponType);
	}
	const bool knock = melee::knocksDown(style, move) || (!fists && !ground && !irand(3));
	damage(*best, dmg, x, y, DMG_MELEE, weaponType, TARGET_PLAYER, knock, 0.0f, 0.0f, move);
	return true;
}

bool inVehicle(int idx,int vehicle) {
	const auto* p=pedAt(idx);
	return p && vehicle>=0 && p->passengerCar==vehicle+1;
}

void scriptImpact(int idx,int amount,const float* origin) {
	if (auto* p=pedAt(idx))
		damage(*p,amount,origin[0],origin[1],DMG_BULLET,scm::UnknownDamage,TARGET_NONE,false);
}

bool bulletHit(const float a[3], float b[3], int weaponType) {
	const float sx = b[0] - a[0], sy = b[1] - a[1], sz = b[2] - a[2];
	const float l2 = sx * sx + sy * sy + sz * sz;
	if (l2 < 1e-4f) return false;
	Ped* best = nullptr;
	float bestT = 1.0f;
	bool head = false;
	for (int i = 0; i < MAX; i++) {
		Ped* p = pedAt(i);
		if (!p || p->health <= 0.0f) continue;
		// closest approach of the shot to the ped's vertical axis (0.2 .. 1.8 m)
		const float px = p->x - a[0], py = p->y - a[1];
		const float sl2 = sx * sx + sy * sy;
		if (sl2 < 1e-6f) continue;
		float t = (px * sx + py * sy) / sl2;
		if (t < 0.0f || t > bestT) continue;
		const float cx = a[0] + sx * t - p->x, cy = a[1] + sy * t - p->y;
		if (cx * cx + cy * cy > 0.4f * 0.4f) continue;
		const float hz = a[2] + sz * t - p->z;
		if (hz < 0.1f || hz > 1.9f) continue;
		best = p;
		bestT = t;
		head = hz > 1.55f;
	}
	if (!best) return false;
	for (int k = 0; k < 3; k++) b[k] = a[k] + (b[k] - a[k]) * bestT;
	// Proofs stop damage and hit effects, while the trace still ends here.
	const auto kind = traceKind(weaponType);
	const bool critical = kind == DMG_BULLET && head && !(best->rules.flags & scm::EntityRules::NoCritical);
	if (!damage(*best, weaponDamage(weaponType) * (critical ? 3.f : 1.f), a[0], a[1],
	            kind, weaponType, TARGET_PLAYER, false)) return true;
	if (kind == DMG_BULLET) weaponmodel::addBlood(b[0], b[1], b[2]);
	if (critical && best->health<=0 && best->actorState)
		best->actorState->combat.headMissing=true;
	return true;
}

void pullFromSeat(int idx, const veh::Vehicle& car, bool low) {
	Ped* p = pedAt(idx);
	const auto* m = vehmdl::get(car.model);
	if (!p || !alive(*p) || !m) return;
	float seat[3];
	veh::toWorld(car, m->seat, seat);
	p->x = seat[0]; p->y = seat[1];
	p->z = seat[2] + (low ? .693f : .35f) - pedmodel::get(p->model)->lift;
	p->heading = veh::heading(car);
	p->clip = low ? "CAR_LjackedLHS" : "CAR_jackedLHS";
	p->getup = "getup";
	p->poseValid = false;
	if (p->scriptOwned) {
		const int response=eventResponse(*p,7,TARGET_PLAYER);
		p->after=response<0 ? uint8_t(TASK_STAND) : uint8_t(response);
		if (p->after==TASK_ATTACK) p->target=TARGET_PLAYER;
		p->thx=player::g.x; p->thy=player::g.y;
		p->event.begin(7);
	}
	setTask(*p, TASK_FALL);
	p->dragged = true;
}

void carjackEject(const veh::Vehicle& car, bool low, bool cop, bool byPlayer) {
	const float x = car.pos[0], y = car.pos[1];
	// Reuse the seated model. No path node or new model I/O required.
	if (!s_pool.capacity()) return;
	int driver = s_driverModel;
	if (!pedmodel::ready(driver)) {
		for (int h : s_held) if (pedmodel::ready(h)) { driver = h; break; }
		if (!pedmodel::ready(driver)) return;
	}
	if (s_pool.full()) {
		Ped* victim = nullptr;
		float farthest = 0.0f;
		for (int i = 0; i < MAX; ++i) {
			Ped* p = pedAt(i);
			if (!p || p->scriptOwned) continue;
			const float dx = p->x - x, dy = p->y - y;
			const float d2 = dx * dx + dy * dy;
			if (!victim || d2 > farthest) { victim = p; farthest = d2; }
		}
		if (!victim) return;
		removePed(*victim);
	}
	const int officer = cop ? peddata::findModel(280) : -1;
	const int model = officer >= 0 && pedmodel::ready(pedmodel::find(officer))
	                  ? officer : pedmodel::get(driver)->pedIndex;
	Ped* p = addPed(model, x, y, car.pos[2], veh::heading(car));
	if (!p) return;
	p->from = p->to = -1;
	p->fleePlayer=byPlayer;
	p->thx = byPlayer ? player::g.x : x;
	p->thy = byPlayer ? player::g.y : y;
	p->after = byPlayer && (cop || p->gang != 0xFF) ? TASK_ATTACK : TASK_FLEE;
	if (p->after == TASK_ATTACK) p->target = TARGET_PLAYER;
	if (!byPlayer && car.inWater && veh::cabinSubmerged(car)) {
		p->x-=car.right[0]*1.8f;
		p->y-=car.right[1]*1.8f;
		escapeWater(indexOf(*p));
		return;
	}
	if (!byPlayer && car.cls==veh::CLS_BIKE && car.bikeImpact) {
		p->x-=car.right[0]*.8f;
		p->y-=car.right[1]*.8f;
		rollFromCar(indexOf(*p),car,true);
		return;
	}
	if (!byPlayer && car.burnTimer>0) {
		p->x-=car.right[0]*1.8f;
		p->y-=car.right[1]*1.8f;
		startFlee(*p,x,y,480);
		return;
	}
	pullFromSeat(indexOf(*p), car, low);
}

int spawnScriptPed(int modelId, float x, float y, float z) {
	// If pool is full, free one non-script ped so mission actors always spawn
	if ((int)s_pool.count() >= MAX) {
		for (int i = 0; i < MAX; i++) {
			Ped* o = pedAt(i);
			if (o && !o->scriptOwned) { removePed(*o); break; }
		}
	}
	const int idx = spawnNear(x, y, z, modelId > 0 ? modelId : -1);
	if (idx < 0) return -1;
	Ped* p = pedAt(idx);
	if (!p) return -1;
	p->scriptOwned = true;
	p->x = x; p->y = y; p->z = z;
	p->health = 100.0f;
	setTask(*p, TASK_STAND, 600);
	return idx;
}

void setScriptPassenger(int idx, int vehicle, int seat) {
	contacts::recent.forget(contacts::ped(idx));
	Ped* p = s_pool.at(idx);
	if (!p || !p->scriptOwned) return;
	const veh::Vehicle* car = veh::get(vehicle);
	if (p->atDoor) veh::setDoor(p->passengerCar - 1, passengerDoor(p->seat), 0.f);
	p->approaching = p->atDoor = false;
	p->shuffleBlend=0;
	p->clip = nullptr;
	pedanim::reset(p->anim);
	if (car && p->actorState) p->actorState->duckRequested = false;
	p->passengerCar = car ? vehicle + 1 : 0;
	p->seat = seat;
	p->poseValid = false;
	p->vx = p->vy = p->vz = 0.f;
	setTask(*p, TASK_STAND, 300);
	if (car) {
		p->x = car->pos[0]; p->y = car->pos[1]; p->z = car->pos[2];
		const vehmdl::Model* model = vehmdl::get(car->model);
		oneShot(*p, model && (model->info.modelFlags & 4) ? "CAR_Lsit" : "CAR_sit", true, false, 1);
		p->still = true;
	}
}

// A mission can assign a seat before its asynchronous model request finishes.
// Retry only the resident lookup, without another reference or a path search.
int spawnReadyScriptPed(int modelId, float x, float y, float z) {
	if (!peddata::ready() || !s_pool.capacity()) return -1;
	const int mi = peddata::findModel(modelId);
	if (mi < 0 || !pedmodel::ready(pedmodel::find(mi))) return -1;
	Ped* p = addPed(mi, x, y, z, 0.f);
	if (!p) return -1;
	p->scriptOwned = true;
	p->from = p->to = -1;
	setTask(*p, TASK_STAND, 600);
	return indexOf(*p);
}

void removeScriptPed(int idx, bool releaseOnly) {
	Ped* p = s_pool.at(idx);
	if (!p) return;
	if (p->area != 0) releaseOnly = false;
	p->script.stop();
	p->script.headYaw = p->script.headPitch = 0;
	p->poseValid = false;
	p->holdPosition = false;
	if (releaseOnly && p->stay && p->task == TASK_STAND) setTask(*p, TASK_STAND, 30);
	p->stay = false;
	if (releaseOnly && p->task == TASK_FLEE && p->dur == INT32_MAX) resumeWander(*p);
	p->decision=0;
	p->reaction=scm::Reaction::Normal;
	p->event={};
	p->blockedScans = 0;
	p->scriptFrozen = false;
	p->scriptOwned = false;
	p->attitudes = nullptr;
	p->actorState = nullptr;
	p->socialType = p->pedType;
	p->groupSlot = 0;
	if (p->recruited && alive(*p) && calm(*p)) resumeWander(*p);
	p->recruited = false;
	p->rules = {};
	if (!releaseOnly) removePed(*p);
}

bool getScriptPed(int idx, float& x, float& y, float& z, float& heading, float& health) {
	const Ped* p = s_pool.at(idx);
	if (!p) return false;
	x = p->x; y = p->y; z = p->z;
	heading = p->heading;
	health = p->health;
	return true;
}

void setScriptPedPos(int idx, float x, float y, float z) {
	contacts::recent.forget(contacts::ped(idx));
	if (Ped* p = s_pool.at(idx)) {
		p->step={};
		p->stepTicks=0;
		if (p->swimming) { p->swimming=false; p->script.stopBody(); }
		if (p->mountDrop) { p->mountDrop=false; p->vx=p->vy=p->vz=0; }
		p->x = x; p->y = y; p->z = z;
	}
}

void resetScriptMotion(int idx) {
	auto* p=pedAt(idx);
	if (!p || !p->scriptOwned) return;
	p->vx=p->vy=p->vz=0;
	p->from=p->to=-1;
	p->launchZ=p->hoverBase=p->z;
	p->onScreen=p->poseValid=false;
}

void setScriptPedHeading(int idx, float heading) {
	if (Ped* p = s_pool.at(idx)) p->heading = heading;
}

void setScriptPedHealth(int idx, float hp) {
	if (Ped* p = pedAt(idx)) {
		if (p->health>0 && hp<=0) dropInventory(*p);
		if (p->health<=0 && hp>0 && p->actorState) {
			p->dropped=false;
			p->actorState->dropped=false;
			p->actorState->combat.headMissing=false;
		}
		p->health = p->actorState ? p->actorState->cappedHealth(hp) : hp;
		if (hp <= 0) p->script.stop();
	}
}

void setScriptPedWeapon(int idx, int weaponType) {
	if (Ped* p = pedAt(idx)) p->weapon = (uint8_t)weaponType;
}

scriptanim::Track* scriptTrack(int idx) {
	Ped* p = pedAt(idx);
	return p && p->scriptOwned ? &p->script : nullptr;
}

void setHeadAngles(int idx, int16_t yaw, int16_t pitch) {
	if (Ped* p = s_pool.at(idx); p && p->scriptOwned &&
	    (p->script.headYaw != yaw || p->script.headPitch != pitch)) {
		p->script.headYaw = yaw;
		p->script.headPitch = pitch;
		p->poseValid = false;
	}
}

// CTaskComplexFallAndGetUp / CTaskComplexEvasiveDiveAndGetUp
void rollFromCar(int idx,const veh::Vehicle& car,bool left) {
	auto* p=pedAt(idx);
	if (!p || !alive(*p) || p->passengerCar) return;
	setTask(*p,TASK_FALL,12);
	p->recoveryOp=0x0622;
	p->clip=left ? "CAR_rollout_LHS" : "CAR_rollout_RHS";
	p->getup="getup";
	p->after=TASK_STAND;
	p->heading=veh::heading(car);
	p->vx=car.moveSpeed[0]*42.f;
	p->vy=car.moveSpeed[1]*42.f;
	p->vz=1.8f;
	p->launchZ=p->z;
	p->mountDrop=true;
	p->poseValid=false;
}

void scriptRecover(int idx, int op, bool front, int ticks) {
	Ped* p = pedAt(idx);
	if (!p || !p->scriptOwned || !alive(*p) || p->passengerCar) return;
	setTask(*p, TASK_FALL, ticks);
	p->recoveryOp = op;
	p->clip = (op == 0x0673 || op == 0x06A5) ? "EV_dive" : front ? "KO_skid_back" : "KO_skid_front";
	p->getup = front ? "getup_front" : "getup";
	p->after = TASK_STAND;
	p->poseValid = false;
}

int recoveryTask(int idx) {
	const Ped* p = pedAt(idx);
	return p && p->scriptOwned ? p->recoveryOp : 0;
}

void scriptJump(int idx) {
	Ped* p = pedAt(idx);
	if (!p || !p->scriptOwned || !alive(*p) || p->passengerCar || p->scriptFrozen) return;
	setTask(*p, TASK_JUMP);
}

bool inAir(int idx) {
	const Ped* p = pedAt(idx);
	return p && p->scriptOwned && !p->passengerCar && (p->vz != 0.f ||
	       (p->task == TASK_JUMP && p->sub == 1 && (p->vx || p->vy)));
}

bool jumping(int idx) {
	const Ped* p = pedAt(idx);
	return p && p->scriptOwned && p->task == TASK_JUMP;
}

void scriptDie(int idx, bool immediate) {
	Ped* p = pedAt(idx);
	if (!p || !p->scriptOwned) return;
	p->script.stop();
	dropInventory(*p);
	p->health = 0;
	p->target = TARGET_NONE;
	p->deathFrame = s_frame;
	p->clip = "KO_skid_front";
	p->poseValid = false;
	setTask(*p, immediate ? TASK_DEAD : TASK_FALL);
	if (immediate) finishDeath(*p);
}

void stopScriptFace(int idx) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) {
		p->script.stopFace();
		p->poseValid = false;
	}
}

bool playScriptAnimation(int idx, const scm::Animation& request) {
	Ped* p = pedAt(idx);
	if (!p || !p->scriptOwned || !alive(*p) || !p->script.play(skel(*p), request)) return false;
	p->swimming=false;
	p->poseValid = false;
	return true;
}

void setScriptAnimGroup(int idx, int group) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) {
		p->mo = motionOf(group);
		p->poseValid = false;
	}
}

// Give mission models priority over the ambient cache, never over a live actor.
bool freePopulationModel() {
	if (!s_inited) return false;
	for (auto& h : s_held) {
		const auto* model = pedmodel::get(h);
		if (model && model->refs == 1) {
			pedmodel::release(h);
			h = -1;
			return true;
		}
	}
	return false;
}

void setScriptArea(int idx, int area) {
	Ped* p = s_pool.at(idx);
	if (!p || !p->scriptOwned) return;
	if (p->area != area) contacts::recent.forget(contacts::ped(idx));
	p->area = area;
	p->onScreen = p->poseValid = false;
	p->from = p->to = -1;
}

void setGroupArea(int idx, int area, float x, float y, float z) {
	Ped* p = s_pool.at(idx);
	if (!p || !p->scriptOwned) return;
	contacts::recent.forget(contacts::ped(idx));
	p->area = area;
	p->onScreen = p->poseValid = false;
	if (area < 0) return;
	p->x = x; p->y = y; p->z = z;
	p->vx = p->vy = p->vz = 0;
	p->from = p->to = -1;
	if (alive(*p) && !p->script.state && !p->scriptedStand) setTask(*p, TASK_STAND, 600);
}

void refreshAcquaintances(int idx) {
	auto* p = s_pool.at(idx);
	if (!p || !p->actorState || !alive(*p)) return;
	p->scanT = p->ignoreT = 0;
	// Preserve explicit tasks, retaliation and responses to wanted suspects.
	if (!p->actorState->acquaintanceAttack || p->actorState->combat.aggressive) return;
	const auto* target = p->target >= 0 ? s_pool.at(p->target) : nullptr;
	if (p->target == TARGET_PLAYER ? hatesPlayer(*p) : target && hates(*p, *target)) return;
	p->actorState->acquaintanceAttack = false;
	if (p->task == TASK_ATTACK) {
		p->target = TARGET_NONE;
		setTask(*p, TASK_STAND, 300);
	} else if (p->task >= TASK_HIT && p->after == TASK_ATTACK) p->after = TASK_STAND;
}

void bindScriptActor(int idx, int type, const scm::Attitudes* attitudes, scm::ActorState* state, bool recruited) {
	if (Ped* p = pedAt(idx)) {
		if (!p->scriptOwned) {
			if (state) {
				state->combat.detained=p->detained;
				state->combat.wanted=p->crimeTicks!=0;
			}
			p->crimeTicks=0;
			p->recruited = p->scriptOwned = true;
			p->leader = -1;
			setTask(*p, TASK_STAND);
		}
		if (recruited) p->recruited = true;
		if ((unsigned)type < 32) p->socialType = type;
		p->attitudes = attitudes;
		p->actorState = state;
		if (state) {
			auto& inv=state->inventory;
			if (!inv.initialized) {
				inv.give(p->weapon,1);
				inv.initialized=true;
			}
			p->weapon=inv.selected;
		}
	}
}

bool canBoardWithGroup(int idx, const float pos[3]) {
	const auto* p = pedAt(idx);
	if (!p || !p->scriptOwned || !alive(*p) || p->scriptedStand || p->stay || p->script.state ||
	    (p->task != TASK_WANDER && p->task != TASK_STAND)) return false;
	const float dx = p->x - pos[0], dy = p->y - pos[1];
	return dx * dx + dy * dy <= 18.f * 18.f && fabsf(p->z - pos[2]) < 3.f;
}

void setGroupLeader(int idx, int leader, int slot, bool wait, bool singleFile) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) {
		p->groupLeader = leader;
		p->groupSlot = slot + 1;
		p->groupWait = wait;
		p->singleFile = singleFile;
	}
}

// CPedGroupIntelligence: react to an actual hit on the leader. Keep scripted
// tasks and passengers intact. Never turn friendly fire into a group fight.
void defendPlayer(int attacker) {
	const auto* source = pedAt(attacker);
	if (!source || !alive(*source) || (source->groupSlot && source->groupLeader == TARGET_PLAYER)) return;
	for (int i = 0; i < MAX; ++i) {
		auto* p = pedAt(i);
		if (!p || !p->recruited || !p->groupSlot || p->groupLeader != TARGET_PLAYER ||
		    p->groupWait || !alive(*p) || !calm(*p) || p->passengerCar || p->atDoor ||
		    p->approaching || p->scriptFrozen || p->scriptedStand || p->script.state || p->stay) continue;
		const float dx = player::g.x - p->x, dy = player::g.y - p->y, dz = player::g.z - p->z;
		if (dx*dx + dy*dy + dz*dz > 18.f*18.f || !lineOfSight(*p,source->x,source->y,source->z)) continue;
		startAttack(*p,attacker);
	}
}

int nearbyRecruit() {
	int best = -1;
	float distance = 6.f * 6.f;
	const auto& g = player::g;
	const float fx = -fsin(g.heading), fy = fcos(g.heading);
	for (int i = 0; i < MAX; ++i) {
		const auto* p = pedAt(i);
		if (!p || !alive(*p) || p->passengerCar || p->atDoor || p->approaching || p->scriptFrozen ||
		    (p->scriptOwned && !p->recruited)) continue;
		if (!p->recruited && (p->pedType != peddata::PT_GANG2 || !friendOfPlayer(*p) || !calm(*p))) continue;
		const float dx = p->x - g.x, dy = p->y - g.y, d2 = dx * dx + dy * dy;
		const float dot = dx * fx + dy * fy;
		if (d2 > 36.f || fabsf(p->z - g.z) > 2.f) continue;
		if (i != player::aimLock().ped && (d2 >= distance || dot <= 0 || dot * dot < 0.75f * d2)) continue;
		if (!lineOfSight(*p, g.x, g.y, g.z)) continue;
		if (i == player::aimLock().ped) return i;
		best = i;
		distance = d2;
	}
	return best;
}

void setScannerMask(int idx, uint8_t blocked) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned && p->blockedScans!=blocked) {
		p->blockedScans = blocked;
		if (canScan(*p)) p->scanT=0;
	}
}

void setScriptRules(int idx, scm::EntityRules rules) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) p->rules = rules;
}

int scriptEvent(int idx) {
	const auto* p = pedAt(idx);
	return p && alive(*p) ? p->event.current(p->task) : -1;
}

void setScriptReaction(int idx, int decision, scm::Reaction reaction) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) {
		p->decision = decision;
		p->reaction = reaction;
	}
}

float scriptLift(int idx) {
	const auto* p=s_pool.at(idx);
	const auto* m=p ? pedmodel::get(p->model) : nullptr;
	return m && m->lift>0 ? m->lift : .9f;
}

void scriptVelocity(int idx,float* out) {
	const auto* p=pedAt(idx);
	if (p && p->scriptOwned && !p->scriptFrozen && !p->atDoor && !p->approaching)
		p->step.velocity(p->stepTicks*DT,out);
}

void setScriptVelocity(int idx,const float* v) {
	auto* p=pedAt(idx);
	if (!p || !p->scriptOwned || p->scriptFrozen || p->passengerCar || p->atDoor || p->approaching) return;
	p->step.set(v,DT);
	p->stepTicks=1;
	p->vx=p->vy=p->vz=0;
	p->mountDrop=false;
	if (v[2]) {
		p->vx=v[0]; p->vy=v[1]; p->vz=v[2];
		p->mountDrop=true;
		col::Hit hit;
		p->launchZ=p->near && col::available() &&
		           col::groundAt(p->x,p->y,p->z+.1f,p->z-80.f,hit) ? hit.z : p->z;
	}
}

float scriptSpeed(int idx) {
	const auto* p=pedAt(idx);
	if (!p || !p->scriptOwned || p->scriptFrozen || !p->stepTicks || p->atDoor || p->approaching) return 0;
	return hw_sqrtf(p->step.squared())/(p->stepTicks*DT);
}

bool prepareEscapeAim(int idx) {
	auto* p=pedAt(idx);
	if (!p || !p->scriptOwned || p->task>=TASK_HIT || p->passengerCar) return false;
	if (p->task!=TASK_STAND || !p->scriptedStand || p->dur!=INT32_MAX)
		clearScriptPedTasks(idx,INT32_MAX);
	return true;
}

bool scriptStopped(int idx) {
	const auto* p = pedAt(idx);
	if (!p || !p->scriptOwned) return false;
	if (p->scriptFrozen) return true;
	if (p->approaching || p->atDoor || p->passengerCar) return false;
	return p->move.moveBlend == 0.f && p->vx*p->vx + p->vy*p->vy + p->vz*p->vz < .2f*.2f;
}

float clipPhase(int idx, const char* name) {
	const auto* p = pedAt(idx);
	return p && p->scriptOwned ? pedanim::phase(p->anim, name) : -1.f;
}

bool playingClip(int idx, const char* name) {
	const auto* p = pedAt(idx);
	return p && p->scriptOwned && pedanim::playing(p->anim, name);
}

bool scriptWandering(int idx) {
	const auto* p = idx >= 0 ? pedAt(idx) : nullptr;
	return p && alive(*p) && (p->task==TASK_WANDER || p->wanderPause);
}

bool scriptAttacking(int idx) {
	const auto* p = idx >= 0 ? pedAt(idx) : nullptr;
	return p && alive(*p) && p->task == TASK_ATTACK && p->target != TARGET_NONE;
}

bool scriptWalking(int idx) {
	const Ped* p = pedAt(idx);
	return p && p->scriptOwned && p->task == TASK_FOLLOW && p->leader < 0;
}

void mountScriptPed(int idx, bool attached) {
	Ped* p = pedAt(idx);
	if (!p || !p->scriptOwned || !alive(*p)) return;
	if (attached) {
		p->step={}; p->stepTicks=0;
		p->vx = p->vy = p->vz = 0;
		p->mountDrop = false;
		clearScriptPedTasks(idx, 30);
		pedmove::reset(p->move);
		locomote(*p, p->heading, 0, false, 1);
		p->poseValid = false;
		return;
	}
	// The regular standing probe reaches just 1.5 m below the feet.
	// Remember a lower floor for the gravity step even without path nodes.
	col::Hit h;
	if (p->near && dbg::opts.physics && col::available() &&
	    col::groundAt(p->x, p->y, p->z + .1f, p->z - 30.f, h) && h.z < p->z - .05f) {
		p->launchZ = h.z;
		p->mountDrop = true;
		p->vz = -20.f * DT;
	}
}

void freezeScriptPed(int idx, bool frozen) {
	if (Ped* p = s_pool.at(idx); p && p->scriptOwned) {
		p->scriptFrozen = frozen;
		if (frozen) {
			p->arrest = {};
			p->step = {};
			p->stepTicks = p->acc = 0;
		}
	}
}

// CTaskComplexSmartFleePed. Keep the chosen path between threat updates.
// The SCM host owns distance and time limits, including an unlimited duration.
void scriptFlee(int idx, float x, float y, bool smart) {
	Ped* p = pedAt(idx);
	if (!p || !p->scriptOwned || !alive(*p) || p->task >= TASK_HIT) return;
	if (p->task != TASK_FLEE || p->dur != INT32_MAX || p->smartFlee!=smart) fleeNow(*p, x, y, INT32_MAX, smart);
	else { p->thx = x; p->thy = y; }
}

void holdScriptPosition(int idx, bool hold) {
	if (Ped* p = s_pool.at(idx); p && p->scriptOwned) p->holdPosition = hold;
}

void setScriptMoney(int idx, uint16_t amount) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) p->money=amount;
}

void setScriptStay(int idx, bool stay) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) {
		p->stay = stay;
		if (p->actorState) p->actorState->stay = stay;
		if (stay && calm(*p) && !p->scriptedStand) setTask(*p, TASK_STAND, INT32_MAX);
		else if (!stay && p->task == TASK_STAND && p->dur == INT32_MAX && !p->scriptedStand) resumeWander(*p);
	}
}

void scriptWander(int idx) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) {
		p->stay = false;
		p->leader = -1;
		resumeWander(*p);
	}
}

// Preserve the node queue and animation phase between route refreshes.
void retargetScriptPed(int idx,float x,float y,float z,int mode,float radius) {
	if (Ped* p=pedAt(idx); p && p->scriptOwned && p->task==TASK_FOLLOW && p->leader<0) {
		p->tx=x; p->ty=y;
		p->goalMode=mode;
		p->route.goalZ=z;
		p->route.radius=radius;
	}
}

void setScriptPedGoal(int idx, float x, float y, float z, int mode, bool path, float radius) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) {
		p->stay = false;
		if (p->actorState) p->actorState->stay = false;
		p->avoidCars = path;
		p->missingRootTicks = 0;
		const float dx=x-p->x, dy=y-p->y;
		if (path && dx*dx+dy*dy<=64.f && fabsf(z-p->z)<2.f) {
			const float start[]={p->x,p->y,p->z+1.f}, end[]={x,y,z+1.f};
			col::Hit wall{};
			path=col::castSegment(start,end,wall);
		}
		p->route.begin(path,z,radius);
		p->avoidT=0;
		p->goalMode = (uint8_t)mode;
		p->leader = -1;
		p->tx = x; p->ty = y;
		setTask(*p, TASK_FOLLOW, 600);
	}
}

bool shooting(int idx) {
	const auto* p = pedAt(idx);
	return p && alive(*p) && p->shotFrame == s_frame + 1;
}

// CTaskSimpleUseGun. Keep the locomotion or seat pose while moving.
bool scriptAim(int idx,float x,float y,float z,bool fire,int target,bool* hit,int delay,bool crouch) {
	auto* p = pedAt(idx);
	if (!p || !p->scriptOwned || !alive(*p)) return false;
	if (!p->passengerCar && p->task!=TASK_STAND && !scriptWalking(idx)) return false;
	p->scriptAim = !p->passengerCar;
	p->scriptCrouch = crouch;
	if (!fire || p->attackCooldown > 0 || p->weapon < player::WEAPON_PISTOL || p->weapon > player::WEAPON_MINIGUN)
		return false;
	const float dx = x-p->x, dy = y-p->y;
	const int previous=p->target;
	p->target=target;
	fireAt(*p,x,y,z,hw_sqrtf(dx*dx+dy*dy),target==TARGET_NONE,hit);
	p->target=previous;
	p->attackCooldown = delay>0 ? delay : p->actorState ? p->actorState->combat.delay(60) : 60;
	return true;
}

void setScriptPedAttackPlayer(int idx) {
	if (Ped* p = pedAt(idx)) startAttack(*p, TARGET_PLAYER);
}

void clearScriptPedTasks(int idx, int ticks) {
	if (Ped* p = pedAt(idx); p && p->scriptOwned) {
		setTask(*p, TASK_STAND, ticks);
		p->scriptedStand = true;
	}
}

void explosion(float x, float y, float z, float radius, float dmg, bool byPlayer, bool fire, int sourceCar) {
	for (int i = 0; i < MAX; i++) {
		Ped* p = pedAt(i);
		if (!p || !alive(*p)) continue;
		const float dx = p->x - x, dy = p->y - y, dz = p->z - z, d = hw_sqrtf(dx * dx + dy * dy + dz * dz);
		if (d > radius) continue;
		const float k = 1.0f - d / radius;
		const float inv = 1.0f / (d + 0.3f);
		damage(*p, dmg * k, x, y, fire ? DMG_FIRE : DMG_EXPLOSION, 0,
		       byPlayer ? TARGET_PLAYER : TARGET_NONE, true, dx * inv * 8.0f * k, dy * inv * 8.0f * k, -1, sourceCar);
	}
	gunShotFrom(x, y, z, TARGET_NONE);
}

int findLockTarget(float x, float y, float z, float heading, bool fists,
                   float& tx, float& ty, float& tz, float& hpRatio, int previousPed) {
	const float maxDist = fists ? 6.f : 25.f;
	const float fx = -fsin(heading), fy = fcos(heading);
	int best = -1;
	float bestScore = 1e9f;
	for (int i = 0; i < MAX; i++) {
		const Ped* p = pedAt(i);
		if (!p || !alive(*p) || (p->rules.flags & scm::EntityRules::NoTarget)) continue;
		const float dx = p->x - x, dy = p->y - y, dz = p->z - z;
		if (fists && p->passengerCar) continue;
		if (fabsf(dz) > (fists ? 1.2f : 6.0f)) continue;
		const float d2 = dx * dx + dy * dy;
		if (d2 < 0.25f || d2 > maxDist * maxDist) continue;
		const float d = hw_sqrtf(d2);
		const float dot = (dx * fx + dy * fy) / d;
		// At arm's length a small sidestep can cross the acquisition cone.
		// Keep the selected pedestrian until they leave the forward half-plane.
		if (dot < (i == previousPed ? 0.f : 0.72f)) continue;
		const float score = d * (1.4f - dot) * (p->actorState && p->actorState->combat.priority ? .5f : 1.f);
		if (i == previousPed || score < bestScore) {
			bestScore = score;
			best = i;
			tx = p->x; ty = p->y; tz = p->z + 1.15f;
			hpRatio = scm::ActorState::healthRatio(p->health,p->actorState);
			if (i == previousPed) break;
		}
	}
	return best;
}

// --- debug ------------------------------------------------------------------
int count() { return s_pool.count(); }
bool trafficSeatAvailable() {
	return dbg::opts.peds && dbg::opts.pedDensity>0 && count()+2<s_pool.capacity();
}
void fleeTrafficCar(int idx,float x,float y) {
	if (auto* p=pedAt(idx); p && !p->scriptOwned && alive(*p) && p->task<TASK_HIT)
		startFlee(*p,x,y,480);
}

bool inDrivingLane(const veh::Vehicle& car) {
	const auto origin=agentXY(car.pos[0],car.pos[1]);
	auto inside = [&](float x, float y, float z) {
		if (!agentInBox(origin,x,y,64)) return false;
		const float dx = x - car.pos[0], dy = y - car.pos[1];
		const float ahead = dx * car.fwd[0] + dy * car.fwd[1];
		return ahead > 0 && ahead < 7.f && fabsf(z - car.pos[2]) < 2.f &&
		       fabsf(dx * car.right[0] + dy * car.right[1]) < 1.6f;
	};
	const auto& g = player::g;
	if (!g.inVehicle && g.health > 0 && inside(g.x, g.y, g.z)) return true;
	for (int i = 0; i < MAX; ++i) {
		const Ped* p = pedAt(i);
		if (p && !p->passengerCar && car.inArea(p->area) && alive(*p) && inside(p->x, p->y, p->z)) return true;
	}
	return false;
}

// CGangWars::CreateAttackWave. Recruit nearby rivals first, then fill
// one vacant spot per poll from streamed pedestrian paths and meshes.
bool gangOpposition(int gang,float,float) {
	const auto& rules=scm_host::rules();
	const auto& e=rules.war.local;
	const auto& g=player::g;
	const int needed=e.wave-e.defeated;
	int members=0;
	for (int pass=0;pass<2;++pass) for (int i=0;i<MAX;++i) {
		auto* p=pedAt(i);
		if (!p || p->waveMember!=(pass==0) || p->gang!=gang || !alive(*p) ||
		    p->scriptOwned || p->passengerCar || p->approaching || p->atDoor ||
		    p->dragged || p->groupSlot || p->responding || p->area) continue;
		const float dx=p->x-g.x,dy=p->y-g.y;
		if (dx*dx+dy*dy>35.f*35.f || fabsf(p->z-g.z)>5.f) {
			p->waveMember=false;
			continue;
		}
		if (calm(*p) || p->task==TASK_FLEE || (p->task==TASK_ATTACK && p->target!=TARGET_PLAYER))
			startAttack(*p,TARGET_PLAYER);
		if (!p->waveMember && p->task!=TASK_ATTACK) continue;
		p->waveMember=true;
		if (++members>=needed) return true;
	}
	if (!rules.streaming || !dbg::opts.peds || dbg::opts.pedDensity<=0) return members>0;
	int mi=residentModel(CAT_GANG,gang);
	if (mi<0) {
		const int pg=peddata::GROUP_BALLAS+gang;
		for (int k=0;k<peddata::groupSize(pg);++k) {
			mi=peddata::groupMember(pg,k);
			if (mi<0 || !pedmodel::inArchive(mi)) continue;
			if (pedmodel::find(mi)<0) {
				int h=pedmodel::request(mi);
				if (h<0 && freePopulationModel()) h=pedmodel::request(mi);
				if (h>=0) pedmodel::release(h);
			}
			break;
		}
		return members>0;
	}
	static constexpr int dirs[][2]={{16,0},{0,16},{-16,0},{0,-16}};
	for (int k=0;k<4;++k) {
		const auto& d=dirs[(k+members+e.wave)&3];
		const int n=peddata::nearestNode(g.x+d[0],g.y+d[1],g.z,14.f);
		if (n<0) continue;
		const auto* node=peddata::node(n);
		const float x=peddata::nodeX(node),y=peddata::nodeY(node),z=peddata::nodeZ(node);
		const float dx=g.x-x,dy=g.y-y;
		if (dx*dx+dy*dy<49.f || fabsf(g.z-z)>4.f) continue;
		bool occupied=false;
		for (int i=0;i<MAX;++i) if (auto* p=pedAt(i))
			if (alive(*p) && fabsf(p->x-x)<1.f && fabsf(p->y-y)<1.f) occupied=true;
		if (occupied || (s_pool.full() && !retireWalker())) continue;
		if (auto* p=addPed(mi,x,y,z,headingTo(dx,dy))) {
			p->waveMember=true;
			startAttack(*p,TARGET_PLAYER);
			return true;
		}
	}
	return members>0;
}

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMTURFTEST)
int debugWave() {
	int n=0;
	for (int i=0;i<MAX;++i) if (auto* p=pedAt(i); p && p->waveMember) ++n;
	if (n==scm_host::rules().war.local.wave)
		for (int i=0;i<MAX;++i) if (auto* p=pedAt(i); p && p->waveMember)
			damage(*p,500,player::g.x,player::g.y,DMG_MELEE,0,TARGET_PLAYER,false);
	return n;
}
#endif

bool canRunBrain(int i) {
	const auto* p = pedAt(i);
	return p && !p->waveMember && !p->scriptOwned && !p->responding && !p->area && alive(*p) &&
	       (p->task == TASK_WANDER || p->task == TASK_STAND);
}

bool info(int i, Info& out) {
	const Ped* p = pedAt(i);
	if (!p) { out = {}; return false; }
	const peddata::Model* pm = peddata::model(p->pedIndex);
	out = { true, p->task, p->pedType, (int16_t)(pm ? pm->modelId : -1), p->x, p->y, p->z, p->heading, p->health, p->target };
	return true;
}

int spawnNear(float x, float y, float z, int modelId) {
	int mi = modelId >= 0 ? peddata::findModel(modelId) : -1;
	if (mi >= 0 && !pedmodel::ready(pedmodel::find(mi))) {
		if (pedmodel::find(mi) >= 0) return -1; // already streaming
		for (int k = 0; k < pedmodel::MAX; k++) {
			if (s_held[k] >= 0) continue;
			s_held[k] = (int8_t)pedmodel::request(mi);
			s_heldFrame[k] = s_frame;
			break;
		}
		return -1;   // ask again once it streamed in
	}
	if (mi < 0) {
		for (int h = 0; h < pedmodel::MAX && mi < 0; h++)
			if (pedmodel::ready(h)) mi = pedmodel::get(h)->pedIndex;
	}
	const int n = peddata::nearestNode(x, y, z, 40.0f);
	if (mi < 0 || n < 0) return -1;
	const peddata::PathNode* nd = peddata::node(n);
	Ped* p = addPed(mi, peddata::nodeX(nd), peddata::nodeY(nd), peddata::nodeZ(nd), 0.0f);
	if (!p) return -1;
	p->lane = 0.0f;
	resumeWander(*p);
	return indexOf(*p);
}

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_TRAFFICTEST)
int debugImpact(const veh::Vehicle& v) {
	for (int i=0;i<MAX;++i) {
		auto* p=pedAt(i);
		if (!p || !calm(*p) || !alive(*p) || p->passengerCar || p->scriptOwned ||
		    p->atDoor || p->approaching || p->groupSlot || p->responding) continue;
		auto contact=[&] {
			p->x=v.pos[0]; p->y=v.pos[1]; p->z=v.pos[2]-1.f;
			vehicles(*p);
		};
		setTask(*p,TASK_ATTACK);
		p->attackCooldown=60;
		p->impactCooldown=0;
		const float hp=p->health;
		contact();
		int result=0;
		if (p->task==TASK_FALL && p->health<hp && p->health>0 && p->attackCooldown==60) result|=1;
		const float hitHP=p->health;
		setTask(*p,TASK_STAND);
		p->attackCooldown=0;
		contact();
		if (p->impactCooldown==30 && p->health==hitHP) result|=2;
		p->impactCooldown=0;
		contact();
		if (p->health<hitHP && p->task==TASK_FALL) result|=4;
		removePed(*p);
		return result;
	}
	return 0;
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMEVENTTEST)
unsigned debugCrime() {
	const auto& g=player::g;
	auto& policy=const_cast<scm::WorldRules&>(scm_host::rules());
	const bool ignore=policy.policeIgnore,crime=policy.ambientCrime;
	const int delay=s_crimeDelay;
	Ped* cop=pedAt(spawnNear(g.x,g.y,g.z,-1));
	Ped* a=pedAt(spawnNear(g.x,g.y,g.z,-1));
	Ped* b=pedAt(spawnNear(g.x,g.y,g.z,-1));
	unsigned result=0;
	if (cop && a && b) {
		for (auto* p:{cop,a,b}) {
			p->x=g.x;
			p->y=g.y+(p==cop ? 1.f : p==a ? 2.f : 4.f);
			p->z=g.z; p->heading=0.f; p->near=true;
			p->pedType=p==cop ? peddata::PT_COP : peddata::PT_CIVMALE;
			p->gang=p==a ? 1 : 0xff;
			p->weapon=0;
			setTask(*p,TASK_WANDER);
		}
		s_crimeDelay=0;
		policy.ambientCrime=false;
		if (!streetAssault(*a,*b)) result|=1;
		policy.ambientCrime=true;
		if (streetAssault(*a,*b)) result|=2;
		policy.policeIgnore=false;
		startAttack(*cop,TARGET_PLAYER);
		policy.policeIgnore=true;
		taskStep(*cop,1);
		if (cop->pursuingWanted && cop->target==indexOf(*a)) result|=4;
		for (int i=0;i<10;++i) taskStep(*cop,4);
		if (!a->detained && cop->arrest.ticks==41) result|=8;
		a->z+=2.f;
		taskStep(*cop,4);
		a->z-=2.f;
		if (!a->detained && !cop->arrest.ticks) result|=16;
		for (int i=0;i<12;++i) taskStep(*cop,4);
		if (a->detained && !a->crimeTicks && a->task==TASK_HANDSUP && !player::isBusted()) result|=32;
	}
	for (auto* p:{a,b}) if (p) removePed(*p);
	// An explicit 09B6 mark works with both ambient crime and CJ pursuit disabled.
	if (cop && result==63) {
		auto& h=scm_host::host();
		policy.ambientCrime=false;
		const int actor=h.createChar(4,-1,g.x,g.y+2,g.z);
		if (auto* flags=h.actorCombat(actor)) {
			auto mark=[&] {
				flags->wanted=true;
				cop->heading=0.f;
				cop->scanT=0;
				scan(*cop,indexOf(*cop));
			};
			mark();
			taskStep(*cop,10);
			if (cop->pursuingWanted && cop->arrest.ticks==10) result|=64;
			flags->wanted=false;
			taskStep(*cop,1);
			if (!cop->pursuingWanted && !cop->arrest.ticks && !h.arrested(actor)) result|=128;
			mark();
			for (int i=0;i<9;++i) taskStep(*cop,5);
			if (h.arrested(actor) && !flags->wanted) result|=256;
			h.deleteChar(actor);
		}
	}
	if (cop) removePed(*cop);
	policy.policeIgnore=ignore;
	policy.ambientCrime=crime;
	s_crimeDelay=delay;
	return result;
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPAIRTEST)
unsigned debugFriends(int stealth) {
	const auto& g=player::g;
	Ped* victim=pedAt(spawnNear(g.x,g.y,g.z,-1));
	Ped* far=pedAt(spawnNear(g.x,g.y,g.z,-1));
	Ped* near=pedAt(spawnNear(g.x,g.y,g.z,-1));
	if (!victim || !far || !near) return 0;
	scm::ActorState state{};
	scm::Attitudes neutral{};
	neutral.set(peddata::PT_PLAYER1,scm::Attitudes::Neutral);
	for (auto* p:{victim,far,near}) {
		p->x=g.x+(p==victim ? 0.f : p==far ? 5.f : 2.f);
		p->y=g.y; p->z=g.z; p->gang=42;
		p->attitudes=&neutral;
		setTask(*p,TASK_WANDER);
	}
	victim->actorState=&state;
	auto& c=state.combat;
	c.informCustom=true; c.informCount=1; c.informRadius=1;
	informFriends(*victim,TARGET_PLAYER,9,false);
	unsigned result=near->task==TASK_WANDER && far->task==TASK_WANDER;
	c.informRadius=8;
	informFriends(*victim,TARGET_PLAYER,9,false);
	if (near->task==TASK_ATTACK && far->task==TASK_WANDER && scriptEvent(indexOf(*near))==9) result|=2;
	near->event.advance(61);
	if (scriptEvent(indexOf(*near))==9) result|=4;
	setTask(*near,TASK_WANDER);
	if (scriptEvent(indexOf(*near))==-1) result|=8;
	c.informCount=0;
	informFriends(*victim,TARGET_PLAYER,9,false);
	if (near->task==TASK_WANDER && far->task==TASK_WANDER) result|=16;
	victim->scriptOwned=true;
	victim->decision=stealth;
	neutral.set(peddata::PT_PLAYER1,scm::Attitudes::Hate);
	victim->x=g.x+1.f;
	hearFootstep(3.f);
	if (scriptEvent(indexOf(*victim))==62) result|=32;
	victim->event.advance(60);
	victim->x=g.x;
	victim->y=g.y-6.f;
	victim->heading=0.f;
	victim->scanT=0;
	victim->near=false;
	const auto hour=player::g_clockH;
	player::g_clockH=23;
	scan(*victim,indexOf(*victim));
	player::g_clockH=hour;
	if (scriptEvent(indexOf(*victim))==63) result|=64;
	victim->scriptOwned=false;
	for (auto* p:{victim,far,near}) { p->attitudes=nullptr; p->actorState=nullptr; removePed(*p); }
	return result;
}

bool debugEncounter(bool start) {
	auto& e=s_encounter;
	if (!start) {
		if (!e.shaking || !e.first || !e.second) return false;
		Ped* a=e.first;
		Ped* b=e.second;
		a->scriptOwned=true;
		a->decision=65540; // R_Weak, direct threat
		respondToEvent(*a,31,TARGET_PLAYER,player::g.x,player::g.y);
		respondToEvent(*a,15,TARGET_PLAYER,player::g.x,player::g.y);
		a->scriptOwned=false;
		a->decision=0;
		return !e.first && !e.second && !a->script.state && !b->script.state &&
		       scriptEvent(indexOf(*a))==31 && a->task==TASK_HANDSUP && b->task==TASK_WANDER;
	}
	e.stop();
	const auto& g=player::g;
	Ped* a=pedAt(spawnNear(g.x,g.y,g.z,-1));
	Ped* b=pedAt(spawnNear(g.x,g.y,g.z,-1));
	if (!a || !b) return false;
	for (auto* p:{a,b}) {
		p->x=g.x+2; p->y=g.y+(p==a ? 0.f : 1.f); p->z=g.z;
		p->heading=p==a ? 0 : PI;
		p->pedType=peddata::PT_CIVMALE;
		p->weapon=0; p->gang=0xff; p->near=true;
		setTask(*p,TASK_WANDER);
		p->t=180;
	}
	e.cursor=indexOf(*a);
	e.delay=0;
	updateEncounter(1);
	if (e.first!=a || e.second!=b) return false;
	e.argument=false;
	animstore::requestGreeting();
	return true;
}
#endif

void removeAll() {
	for (int i = 0; i < MAX; i++)
		if (Ped* p = s_pool.at(i)) removePed(*p);
}

// Drop only the outgoing area's ambient population during a shop fade.
void suspendForShop() {
	for (int i=0;i<MAX;++i) {
		auto* p=pedAt(i);
		if (p && !p->scriptOwned && !p->groupSlot) removePed(*p);
	}
	for (auto& h:s_held) {
		if (h>=0) pedmodel::release(h);
		h=-1;
	}
	pedmodel::discardUnused();
}

void suspendForCutscene() {
	removeAll();
	for (int8_t& h : s_held) {
		if (h >= 0) pedmodel::release(h);
		h = -1;
	}
}

void debugPlace(int i, float x, float y, float z, float heading) {
	Ped* p = pedAt(i);
	if (!p) return;
	p->x = x; p->y = y; p->z = z;
	p->heading = heading;
	setTask(*p, TASK_STAND, 600);
}

void debugAttackPlayer(int i) {
	if (Ped* p = pedAt(i)) startAttack(*p, TARGET_PLAYER);
}

const Stats& stats() { return s_stats; }

}
