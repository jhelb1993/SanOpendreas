#include "game/entryexits.h"

#include <math.h>
#include <string.h>

#include "game/cj.h"
#include "game/collision.h"
#include "game/missions.h"
#include "game/pad.h"
#include "game/peds.h"
#include "game/scm_host.h"
#include "game/scm_rules.h"
#include "game/player.h"
#include "game/world.h"
#include "platform/entry_source.h"
#include "platform/frame_clock.h"
#include "platform/input.h"
#include "platform/log.h"

namespace entryexits {

static Entry* s_entries;
static uint16_t s_count;
static bool s_unlocked;
enum Phase : uint8_t { IDLE, ENTER, FADE_OUT, PRELOAD, FADE_IN };
static Phase s_phase;
static int s_outside = -1, s_wait;
static int s_missionDoor = -1;
static bool s_armed = true;
static bool s_reverting;
static uint8_t s_failed[128];
static int s_target = -1;
static bool s_disabled;
enum : unsigned { DisableFoot = 128, WarpGroup = 256, FoodDate = 512,
                  DisableExit = 2048, Burglary = 4096, Enabled = 16384 };

static void setBit(uint8_t* bits, int index, bool enable) {
	const uint8_t bit = 1u << (index & 7);
	if (enable) bits[index >> 3] |= bit;
	else bits[index >> 3] &= ~bit;
}
static bool s_groupPending;
static uint8_t s_scriptOn[128];
static uint8_t s_scriptOff[128];
static bool s_anyScriptOn;
static bool s_virtual;
static float s_backPos[3], s_backDest[4];
static int s_backArea, s_virtualArea;
static uint32_t s_lastVbl;
static float s_dst[4];
static float s_src[4];
static float s_rearmPos[3];
static int s_dstArea, s_srcArea, s_prevOutside, s_from;
static bool s_hasDoor;
static float s_enterHeading;
static constexpr int FADE_FRAMES = 18;
static constexpr int WALK_TICKS = 12, ENTER_TICKS = 40;

static float wrap(float angle) {
	while (angle > 3.14159265f) angle -= 6.2831853f;
	while (angle < -3.14159265f) angle += 6.2831853f;
	return angle;
}

static bool inRange(const Entry& e, float x, float y, float z) {
	const float dx = x - e.entrance[0], dy = y - e.entrance[1];
	if (fabsf(dx) > 5.0f || fabsf(dy) > 5.0f || fabsf(z - e.entrance[2]) >= 1.0f) return false;
	const float c = cosf(e.entranceAngle), s = sinf(e.entranceAngle);
	const float u = dx * c + dy * s, v = dy * c - dx * s;
	return fabsf(u) <= e.range[0] * 0.5f && fabsf(v) <= e.range[1] * 0.5f;
}

static bool scriptAllows(int i, const Entry& e) {
	// Shared interiors must still let CJ leave if scripts lock the store.
	if (s_outside >= 0 && s_entries[s_outside].link == i && e.sourceArea) return true;
	if (!e.sourceArea && e.timeOn != e.timeOff) {
		const unsigned hour = player::g_clockH;
		if (e.timeOn < e.timeOff ? (hour < e.timeOn || hour >= e.timeOff)
		                         : (hour < e.timeOn && hour >= e.timeOff)) return false;
	}
	if (i == s_missionDoor) return true;
	if (i >= 0 && i < 1024) {
		if (s_scriptOff[i >> 3] & (1u << (i & 7))) return false;
		if (s_scriptOn[i >> 3] & (1u << (i & 7))) return true;
	}
	if (!e.sourceArea && (e.runtimeFlags & Burglary)) return scm_host::rules().burglary;
	return missions::entryAllowed(e.name, e.entrance[0], e.entrance[1]);
}

bool usableOnFoot(int index) {
	if (s_disabled || index<0 || index>=s_count || (s_failed[index>>3] & (1u<<(index&7)))) return false;
	const Entry& e=s_entries[index];
	return e.sourceArea==world::area() && !(e.runtimeFlags & (DisableFoot|DisableExit)) &&
	       (s_unlocked || scriptAllows(index,e));
}

static int closest(float x, float y, float z, bool inside) {
	if (s_disabled) return -1;
	int best = -1;
	float dist = inside ? 625.0f : 36.0f;
	for (int i = 0; i < s_count; i++) {
		const Entry& e = s_entries[i];
		if (e.sourceArea != world::area() || (s_failed[i >> 3] & (1u << (i & 7)))) continue;
		if (!s_unlocked && !scriptAllows(i, e)) continue;
		if (!inside && ((e.runtimeFlags & (DisableFoot | DisableExit)) || !inRange(e, x, y, z))) continue;
		const float dx = x - e.entrance[0], dy = y - e.entrance[1], dz = z - e.entrance[2];
		const float d = dx * dx + dy * dy + dz * dz;
		if (d < dist) { dist = d; best = i; }
	}
	if (s_virtual && world::area() == s_virtualArea) {
		const float dx = x - s_backPos[0], dy = y - s_backPos[1], dz = z - s_backPos[2];
		const float d = dx * dx + dy * dy + dz * dz;
		if (fabsf(dz) < 1.0f && d < dist && (inside || (fabsf(dx) < 1.0f && fabsf(dy) < 1.0f)))
			best = s_count;
	}
	return best;
}

static void setPose(const char* clip, bool restart, int ticks) {
	const cj::Clip pose{ clip, 1.0f, false, false, false, restart, 0.0f };
	cj::pose(&pose, 1);
	cj::advance(ticks > 0 ? ticks : 1);
}

static void start(int i) {
	s_src[0] = player::g.x; s_src[1] = player::g.y; s_src[2] = player::g.z; s_src[3] = player::g.heading;
	s_srcArea = world::area();
	s_prevOutside = s_outside;
	s_reverting = false;
	if (i == s_count) {
		s_from = s_target = -1;
		s_dstArea = s_backArea;
		memcpy(s_dst, s_backDest, sizeof s_dst);
		memcpy(s_rearmPos, s_dst, sizeof s_rearmPos);
		s_hasDoor = false;
		s_virtual = false;
		s_phase = ENTER;
		s_wait = 0;
		s_lastVbl = frame_clock::vblanks();
		s_armed = false;
		return;
	}
	const Entry& e = s_entries[i];
	s_from = i;
	int link = e.link < s_count ? e.link : i;
	if (e.sourceArea != 0 && s_outside >= 0 &&
	    s_entries[s_outside].link == i)
		link = s_outside;
	s_target = link;
	const Entry& target = s_entries[link];
	s_dstArea = target.area;
	s_dst[0] = target.exit[0];
	s_dst[1] = target.exit[1];
	s_dst[2] = target.exit[2];
	s_dst[3] = target.exitAngle * (3.14159265f / 180.0f);
	memcpy(s_rearmPos, s_dst, sizeof s_rearmPos);
	s_virtual = link == i && (s_dstArea != s_srcArea ||
	            fabsf(s_dst[0] - e.entrance[0]) + fabsf(s_dst[1] - e.entrance[1]) +
	            fabsf(s_dst[2] - e.entrance[2]) > 6.0f);
	if (s_virtual) {
		memcpy(s_backPos, s_dst, sizeof s_backPos);
		memcpy(s_backDest, s_src, sizeof s_backDest);
		s_virtualArea = s_dstArea;
		s_backArea = s_srcArea;
	}
	if (e.sourceArea == 0 && s_dstArea != 0) s_outside = i;
	// CEntryExit::TransitionStarted skips the door task on food dates.
	if (e.runtimeFlags & FoodDate) {
		s_hasDoor = false;
		s_phase = FADE_OUT;
		s_wait = 0;
		s_lastVbl = frame_clock::vblanks();
		s_armed = false;
		return;
	}
	s_hasDoor = world::animateDoorNear(e.entrance[0], e.entrance[1], e.entrance[2], 0.0f);
	float tx, ty;
	if (s_hasDoor && world::doorTarget(tx, ty)) {
		s_enterHeading = atan2f(player::g.x - tx, ty - player::g.y);
		// Keep the eye on the approach side while CJ turns to the handle.
		const float dx = e.exit[0] - e.entrance[0], dy = e.exit[1] - e.entrance[1];
		player::positionEntryCamera(dx * dx + dy * dy > 0.25f ? atan2f(dx, -dy) : s_enterHeading);
	}
	s_phase = ENTER;
	s_wait = 0;
	s_lastVbl = frame_clock::vblanks();
	s_armed = false;
}

void clearGroupWarps() {
	for (int i = 0; i < s_count; ++i) s_entries[i].runtimeFlags &= ~WarpGroup;
	s_groupPending = false;
}

bool groupWarpEnabled(int index) {
	return index >= 0 && index < s_count && (s_entries[index].runtimeFlags & WarpGroup);
}

void setGroupWarp(float x, float y, float radius, bool enable) {
	setFlag(nearest(x, y, radius), WarpGroup, enable);
}

bool takeGroupWarp(int& sourceArea) {
	if (!s_groupPending) return false;
	s_groupPending = false;
	sourceArea = s_srcArea;
	return true;
}

void disableAll(bool disabled) { s_disabled = disabled; }

// CEntryExitManager::FindNearestEntryExit uses XY. Script lookups must
// also find locked doors and doors outside the current streaming area.
int nearest(float x, float y, float radius) {
	if (!isfinite(x) || !isfinite(y) || !isfinite(radius) || radius < 0) return -1;
	int best = -1;
	float limit = radius * radius;
	for (int i = 0; i < s_count; ++i) {
		const auto& e = s_entries[i];
		const float dx = x - e.entrance[0], dy = y - e.entrance[1];
		const float d = dx * dx + dy * dy;
		if (d < limit || (best < 0 && d == limit)) { best = i; limit = d; }
	}
	return best;
}

static const Entry* destination(int index) {
	if (index < 0 || index >= s_count) return nullptr;
	const auto& e = s_entries[index];
	return e.link < s_count ? &s_entries[e.link] : &e;
}

int destinationArea(int index) {
	const auto* e = destination(index);
	return e ? e->area : -1;
}

int playerEntry() { return s_outside; }

// Market's recessed doorway has a visible shutter with no camera collision.
// Keep the eye on the street side until CJ walks away from the exit.
float limitExitCamera(float distance) {
	if (s_armed || !s_srcArea || s_dstArea || s_reverting || s_prevOutside<0 || s_prevOutside>=s_count ||
	    (s_phase!=IDLE && s_phase!=PRELOAD && s_phase!=FADE_IN)) return distance;
	const auto& door=s_entries[s_prevOutside];
	if (strncmp(door.name,"ammun",5)) return distance;
	const float dx=player::g.x-door.entrance[0], dy=player::g.y-door.entrance[1];
	return fminf(distance,fmaxf(.8f,sqrtf(dx*dx+dy*dy)-.65f));
}
void setPlayerEntry(int index) {
	if (index >= 0 && index == s_outside) return;
	s_outside = index >= 0 && index < s_count ? index : -1;
	s_virtual = false;
	// A scripted arrival at the exit marker must not immediately send CJ back.
	if (s_outside >= 0) {
		const auto* target = destination(s_outside);
		memcpy(s_rearmPos, target->exit, sizeof s_rearmPos);
		s_armed = false;
		// Single-ended IPL doors need a return marker even without start().
		if (target == &s_entries[s_outside] && target->area != target->sourceArea) {
			s_virtual = true;
			memcpy(s_backPos, target->exit, sizeof s_backPos);
			memcpy(s_backDest, target->entrance, sizeof target->entrance);
			s_backDest[3] = target->entranceAngle;
			s_virtualArea = target->area;
			s_backArea = target->sourceArea;
		}
	} else s_armed = true;
}

int skyColour() {
	const auto* e = destination(s_outside);
	return e && e->area && e->area == world::area() ? e->sky : 0;
}

// A blip can be created outside before the target interior is streamed.
// The caller supplies the original coordinates for use inside the right branch.
bool blipPosition(int index, int area, float& x, float& y) {
	if (index < 0 || index >= s_count) return false;
	const auto& e = s_entries[index];
	if (area == e.sourceArea) {
		x = e.entrance[0];
		y = e.entrance[1];
		return true;
	}
	if (area != destinationArea(index)) return false;
	return !area || s_outside < 0 || s_outside == index;
}

void describe(int index, char name[8], float pos[4]) {
	if (index < 0 || index >= s_count) {
		memset(name, 0, 8);
		memset(pos, 0, 4 * sizeof(float));
		return;
	}
	const auto& e = s_entries[index];
	memcpy(name, e.name, 8);
	memcpy(pos, e.entrance, sizeof e.entrance);
	pos[3] = e.entranceAngle * (180.f / 3.14159265f);
}

void resetScriptFlags() {
	s_disabled = false;
	s_groupPending = false;
	for (int i = 0; i < s_count; ++i) s_entries[i].runtimeFlags = s_entries[i].flags;
}

bool init() {
	s_missionDoor = -1;
	s_unlocked = false;
	s_phase = IDLE;
	s_outside = -1;
	s_armed = true;
	s_virtual = false;
	memset(s_failed, 0, sizeof s_failed);
	memset(s_scriptOn, 0, sizeof s_scriptOn);
	memset(s_scriptOff, 0, sizeof s_scriptOff);
	s_anyScriptOn = false;
	if (!s_entries && !entry_source::load(s_entries, s_count)) return false;
	resetScriptFlags();
	return true;
}

void reset() {
	resetScriptFlags();
	s_missionDoor = -1;
	s_unlocked = false;
	s_phase = IDLE;
	s_armed = true;
	s_virtual = false;
	s_outside = -1;
	memset(s_failed, 0, sizeof s_failed);
	memset(s_scriptOn, 0, sizeof s_scriptOn);
	memset(s_scriptOff, 0, sizeof s_scriptOff);
	s_anyScriptOn = false;
	world::clearDoorAnimation();
}
bool unlockAll() {
	if (!s_entries || !world::ready() || !col::available() || !entry_source::interiorsOpen()) return false;
	s_unlocked = true;
	return true;
}
bool unlocked() { return s_unlocked; }
void exportSaveState(int16_t& outsideIdx, uint8_t on[64], uint8_t off[64]) {
	outsideIdx = (int16_t)s_outside;
	memcpy(on, s_scriptOn, 64);
	memcpy(off, s_scriptOff, 64);
}
void importSaveState(int16_t outsideIdx, const uint8_t on[64], const uint8_t off[64]) {
	s_missionDoor = -1;
	s_armed = true;
	s_outside = outsideIdx >= 0 && outsideIdx < (int)s_count ? outsideIdx : -1;
	resetScriptFlags();
	memset(s_scriptOn, 0, sizeof s_scriptOn);
	memset(s_scriptOff, 0, sizeof s_scriptOff);
	memcpy(s_scriptOn, on, 64);
	memcpy(s_scriptOff, off, 64);
	s_anyScriptOn = false;
	for (uint8_t b : s_scriptOn) if (b) { s_anyScriptOn = true; break; }
}
// Scoped override for one storefront. Never serialize it with SCM 07FB flags.
void setMissionEntrance(const char* name, float x, float y) {
	s_missionDoor = -1;
	if (!name) return;
	for (int i = 0; i < s_count; ++i) {
		const Entry& e = s_entries[i];
		if (e.sourceArea || strncmp(e.name, name, 8) || fabsf(e.entrance[0] - x) > 0.5f ||
		    fabsf(e.entrance[1] - y) > 0.5f) continue;
		s_missionDoor = i;
		s_failed[i >> 3] &= ~(1u << (i & 7));
		break;
	}
}
bool insideMissionEntrance() {
	return s_missionDoor >= 0 && s_outside == s_missionDoor && world::area() != 0 && s_phase == IDLE;
}

void setFlag(int index, int mask, bool enable) {
	if (index < 0 || index >= s_count) return;
	auto& flags = s_entries[index].runtimeFlags;
	if (enable) flags |= uint16_t(mask);
	else flags &= ~uint16_t(mask);
	if (!(mask & Enabled)) return;
	if (enable) {
		setBit(s_failed, index, false);
		s_anyScriptOn = true;
	}
	setBit(s_scriptOn, index, enable);
	setBit(s_scriptOff, index, !enable);
}

void setNamedFlag(const char* name, int mask, bool enable) {
	if (!name || !*name) return;
	for (int i = 0; i < s_count; ++i) {
		bool match = true;
		for (int k = 0; k < 8; ++k) {
			char a = s_entries[i].name[k], b = name[k];
			if (a >= 'A' && a <= 'Z') a += 32;
			if (b >= 'A' && b <= 'Z') b += 32;
			if (a != b) { match = false; break; }
			if (!a) break;
		}
		if (match) setFlag(i, mask, enable);
	}
}

void setScriptEnabled(const char* name, bool enable) {
	setNamedFlag(name, Enabled, enable);
}
int count() { return s_count; }
int exteriorCount() {
	int n = 0;
	for (int i = 0; i < s_count; i++) n += s_entries[i].sourceArea == 0;
	return n;
}

bool busy() { return s_phase != IDLE; }

static bool barberDoor() {
	return s_outside>=0 && !strncmp(s_entries[s_outside].name,"barber",6);
}

bool update() {
	if (s_phase == IDLE) {
		if (!world::ready() || (!s_unlocked && !scm_host::rules().burglary && !s_anyScriptOn && s_missionDoor < 0 && s_outside < 0 && !missions::completed())) return true;
		const player::State& p = player::g;
		if (!s_armed) {
			const float dx = p.x - s_rearmPos[0], dy = p.y - s_rearmPos[1];
			// In Idlewood the chair is only 3 m from the arrival point.
			const float distance = s_missionDoor >= 0 || barberDoor() ? 0.75f : 3.5f;
			s_armed = dx * dx + dy * dy >= distance * distance || fabsf(p.z - s_rearmPos[2]) >= 2.5f;
			if (!s_armed) return true;
		}
		const int i = closest(p.x, p.y, p.z, false);
		if (i >= 0 && player::vehicleId() < 0 && !p.inVehicle && p.health > 0.0f) start(i);
		return s_phase == IDLE;
	}
	input::consumeEdges();
	pad::consumeEdges();
	const uint32_t now = frame_clock::vblanks();
	const int elapsed = (int)(now - s_lastVbl);
	s_lastVbl = now;
	if (s_phase == ENTER) {
		const int ticks = elapsed > 4 ? 4 : elapsed;
		if (s_hasDoor && s_wait < WALK_TICKS) {
			const float t = ticks < WALK_TICKS - s_wait ? (float)ticks / (float)(WALK_TICKS - s_wait) : 1.0f;
			player::faceEntry(player::g.heading + wrap(s_enterHeading - player::g.heading) * t);
		}
		setPose(s_wait < WALK_TICKS ? cj::motion().walk : "Walk_DoorPartial", s_wait == 0, ticks);
		if (s_hasDoor) {
			const int open = s_wait - WALK_TICKS;
			world::animateDoorNear(0.0f, 0.0f, 0.0f, open <= 0 ? 0.0f : open >= 28 ? 90.0f : open * (90.0f / 28.0f));
		}
		s_wait += ticks;
		if (s_wait >= ENTER_TICKS) { s_phase = FADE_OUT; s_wait = 0; }
	} else if (s_phase == FADE_OUT) {
		s_wait += elapsed > 4 ? 4 : elapsed;
		if (s_wait >= FADE_FRAMES) {
			world::clearDoorAnimation();
			// The exterior population and interior preloads compete for the
			// same STREAM blocks. Release before changing area, while faded.
			const char* name=s_outside>=0 ? s_entries[s_outside].name : "";
			if (barberDoor() || !strncmp(name,"ammun",5) || !strncmp(name,"fdpiza",8) || !strncmp(name,"fdchick",8) ||
			    !strncmp(name,"fdburg",8)) {
				scm_host::vm().leaveServices();
				peds::suspendForShop();
			}
			world::setArea(s_dstArea);
			col::resetScene();
			player::teleport(s_dst[0], s_dst[1], s_dst[2], s_dst[3]);
			s_phase = PRELOAD;
			s_wait = 0;
		}
	} else if (s_phase == PRELOAD) {
		const player::State& p = player::g;
		// Fall back to ordinary preload readiness if optional detail cannot fit.
		const bool exteriorExit = !s_reverting && !s_dstArea && s_srcArea && s_wait < 150;
		const bool worldReady = world::preloadAreaStep(p.x, p.y, p.z, exteriorExit);
		const bool colReady = col::preloadAreaStep(p.x, p.y, p.z);
		s_wait += elapsed > 4 ? 4 : elapsed;
		col::Hit hit;
		const bool floorReady = worldReady && colReady &&
		                        col::groundAt(p.x, p.y, p.z + 4.0f, p.z - 30.0f, hit);
		if (floorReady || (s_reverting && worldReady && colReady)) {
			if (floorReady && !world::area()) world::setExitFloor(hit.model);
			if (floorReady) player::placeOnGround();
			// Commit only after a successful preload. Bring indoor followers back
			// even when the script disabled the marker during the visit.
			const bool date = s_from >= 0 && (s_entries[s_from].runtimeFlags & FoodDate);
			s_groupPending = !s_reverting && ((s_srcArea && !s_dstArea) ||
			                 (!date && (groupWarpEnabled(s_from) || groupWarpEnabled(s_target))));
			player::positionEntryCamera(player::camYaw());
			s_phase = FADE_IN;
			s_wait = FADE_FRAMES;
		} else if (s_wait > 600 && !s_reverting) {
			logging::message("Entry %d: area %d not ready; returning", s_from, s_dstArea);
			if (s_from >= 0 && s_srcArea == 0 && s_from != s_missionDoor) s_failed[s_from >> 3] |= 1u << (s_from & 7);
			s_outside = s_prevOutside;
			memcpy(s_rearmPos, s_src, sizeof s_rearmPos);
			s_virtual = s_from < 0;
			s_reverting = true;
			world::setArea(s_srcArea);
			col::resetScene();
			player::teleport(s_src[0], s_src[1], s_src[2], s_src[3]);
			s_wait = 0;
		}
	} else {
		s_wait -= elapsed > 4 ? 4 : elapsed;
		if (s_wait <= 0) {
			s_phase = IDLE;
			s_wait = 0;
			if (world::area() == 0) s_outside = -1;
		}
	}
	return false;
}

bool marker(Marker& out) {
	if ((!s_unlocked && !scm_host::rules().burglary && !s_anyScriptOn && s_missionDoor < 0 && s_outside < 0 && !missions::completed()) || s_phase != IDLE || !s_armed) return false;
	const player::State& p = player::g;
	const int i = closest(p.x, p.y, p.z, true);
	if (i < 0) return false;
	const float* pos = i == s_count ? s_backPos : s_entries[i].entrance;
	out = { pos[0], pos[1], pos[2] };
	return true;
}

int fadeAlpha() {
	if (s_phase != FADE_OUT && s_phase != PRELOAD && s_phase != FADE_IN) return -1;
	return s_phase == PRELOAD ? 31 : s_wait * 31 / FADE_FRAMES;
}


}
