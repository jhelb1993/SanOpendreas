// Vehicle physics in fixed point (fx::q = Q8.24, positions Q24 in s64).
// Ported from CPhysical / CAutomobile / CVehicle (ProcessWheel, FlyingControl,
// ProcessBoatControl) / cTransmission in gta-reversed, with every force kept
// per unit mass (ApplyMoveForce(f) -> move += f / m, so the f = x * m terms of
// the original lose their m; ApplyTurnForce divides by m_fTurnMass, which
// becomes `kTurn` = m / turnMass on a per-mass impulse). Floats only at the
// edges: spawn, publish() for the rest of the game, damage bookkeeping.
#include "game/contact_log.h"
#include "game/vehicle_handling.h"
#include <stddef.h>
#include <initializer_list>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "backend/vehicle_motion.h"
#include "game/collision.h"
#include "game/road_props.h"
#include "game/scm_host.h"
#include "game/taxi.h"
#include "game/skidmarks.h"
#include "game/vehicledata.h"
#include "game/vehicleint.h"
#include "game/vehiclemodel.h"
#include "game/waterlevel.h"
#include "game/weather.h"
#include "hud/hud.h"
#include "mem/mem.h"
#include "platform/timing.h"

namespace veh {

using fx::F;
using fx::ONE;
using fx::mul;
using fx::div;
using fx::dot;
using fx::cross;
using fx::normalise;

static constexpr q ELASTICITY = F(0.05);                // CAutomobile::m_fElasticity
static constexpr q FRICTION = F(0.25);                  // body vs map sliding friction
static constexpr q WS_TRAC_FRAC_LIMIT = F(0.3);
static constexpr q WS_ALREADY_SPINNING_LOSS = F(0.2);
static constexpr q DAMPING_LIMIT_OF_SPRING_FORCE = F(0.999);
static_assert(F(.85) == 14260634 && F(.10) == 1677722 && F(.20) == 3355443 &&
              F(.6) == 10066330 && F(.8) == 13421773);
static constexpr q BIKE_HALF_TRACK = F(0.22);           // the two line pairs of a bike
static constexpr q HELI_ROTOR_FULL = F(0.22);           // CHeli rotor speed at take-off
static constexpr int32_t CEILING_M = 800;               // CVehicle::HeightAboveCeiling (planes / helis)
enum WheelState : uint8_t { WHEEL_NORMAL, WHEEL_SPINNING, WHEEL_SKIDDING, WHEEL_FIXED };

u32 g_colTicks;
static q s_adhesion[6];             // tyre (RUBBER) vs adhesion group
static bool s_tables;

// ---- conversions ----------------------------------------------------------------
static inline fx::wp wpOf(float x) { return (fx::wp)(x * 16777216.0f); }
static inline float floatOf(fx::wp w) { return (float)(int32_t)(w >> 12) * (1.0f / 4096.0f); }
// world cu (1/128 m) of pos + rel
void fullRotor(int id) {
	auto* v = get(id);
	if (!v || (v->cls!=CLS_HELI && v->cls!=CLS_PLANE) || v->status==STATUS_WRECKED) return;
	g_cars[id].rotorSpeed = v->cls==CLS_PLANE ? F(0.3) : HELI_ROTOR_FULL;
	v->rotor = 1.f;
	v->engineOn = !v->mods.engineBroken;
	v->asleep = false;
}

static_assert(TS == 13981013 && F(.016) == 268435 && F(.4) == 6710886 && F(.005) == 83886);
static_assert(fx::SH == 24 && sizeof(V) == 12);
static_assert(offsetof(Car, fwd) == offsetof(Car, right) + 12 &&
              offsetof(Car, up) == offsetof(Car, right) + 24 &&
              offsetof(Car, turn) == offsetof(Car, move) + 12);
extern "C" {
void vehSweptBounds(const fx::wp*, const V*, q, int32_t*);
q vehPlaneLiftScale(q speed,q incidence);
void vehBodyCorrection(fx::wp*, const V*, const V*, q, const V*, V*, V*);
bool vehPairBounds(const fx::wp*, const fx::wp*, q, V*, q);
void vehPairSeparate(fx::wp*, fx::wp*, V*, const V*, q, q);
bool vehPairDelta(const fx::wp*, const fx::wp*, q, V*);
int vehSphereTouch(const V*, q, const V*, const q*, int);
int vehSphereOverlap(const V*, q, const V*, const q*, int);
bool vehWheelPlane(const int32_t*, const int32_t*, const int32_t*, const int16_t*, int64_t*);
void vehWheelContact(const V*, const V*, int32_t, V*);
void vehUnrotate(const V*, const V*, V*);
void vehSpeedAt(const V*, const V*, V*);
void vehApplyForce(V*, const V*, const V*, q);
void vehApplyTurn(V*, const V*, const V*, q);
void vehApplyTurnRaw(V*, const V*, const V*);
void vehTurnAxes(V*, const V*);
void vehSpinAxes(V*, const V*, q);
void vehMovePosition(fx::wp*, const V*, const V*, q);
int vehBelowLimits(const V*, q, q);
}

static inline void cuOf(const Car& c, const V& rel, int32_t out[3]) {
	vehPositionCu(c.pos, &rel, out);
}
static inline q fromCu(int32_t v) { return v << 17; }

// ---- CPhysical ------------------------------------------------------------------
static inline V rot(const Car& c, const V& l) {
	V result;
	vehRotate(&c.right, &l, &result);
	return result;
}
static inline V unrot(const Car& c, const V& w) {
	V result;
	vehUnrotate(&c.right, &w, &result);
	return result;
}
// CPhysical::GetSpeed at a contact relative to the centre of mass.
static inline V speedAt(const Car& c, V p, V cw) {
	const V arm = p - cw;
	V result;
	vehSpeedAt(&c.move, &arm, &result);
	return result;
}

// CPhysical::GetMass(pos, dir) / m_fMass = 1 / (|p x dir|^2 m / turnMass + 1)
static ITCM_CODE q massRel(const Car& c, V p, V dir) {
	const V cr = cross(p, dir);
	const int64_t s = fx::dot48(cr, cr) >> fx::SH;
	int64_t t = ((s * c.k.kTurn) >> fx::SH) + ONE;
	int64_t n = 1LL << 48;
	while (t >= (1LL << 31)) { t >>= 1; n >>= 1; }
	return div64(n, (s32)t);
}

static inline void applyMove(Car& c, V u) { c.move += u; }
// ApplyTurnForce of a per-mass force u at p
static inline void applyTurn(Car& c, const V& u, V p, V cw) {
	const V arm = p - cw;
	vehApplyTurn(&c.turn, &arm, &u, c.k.kTurn);
}
// FlyingControl's torques come per turn mass.
static inline void applyTurnRaw(Car& c, const V& a, V p, V cw) {
	const V arm = p - cw;
	vehApplyTurnRaw(&c.turn, &arm, &a);
}
static inline void applyForce(Car& c, const V& u, V p, V cw) {
	const V arm = p - cw;
	vehApplyForce(&c.move, &arm, &u, c.k.kTurn);
}

static void reorthogonalise(Car& c) {
	normalise(c.fwd);
	c.right = cross(c.fwd, c.up);
	normalise(c.right);
	c.up = cross(c.right, c.fwd);
	normalise(c.up);
}

static void buildTables() {
	if (s_tables) return;
	s_tables = true;
	for (int g = 0; g < 6; g++) s_adhesion[g] = fx::fromFloat(vehdata::groupAdhesion(g));
}

// SurfaceInfos_c::GetAdhesiveLimit * GetWetMultiplier
static q tyreAdhesion(uint8_t surface) {
	const q a = s_adhesion[vehdata::surfaceGroup(surface)];
	const int wet = vehdata::wetGrip(surface);
	if (!wet) return a;
	const q wr = fx::fromFloat(weather::g.wetRoads);
	return mul(a, ONE + mul(wr, wet * (ONE / 100)));
}

// ---- cTransmission ------------------------------------------------------------------
static void initGears(Car& c) {
	const int n = c.k.numGears;
	memset(c.gears, 0, sizeof c.gears);
	const q maxV = c.k.maxVel, avgHalf = maxV / (2 * n), maxGear = maxV - avgHalf;
	for (int i = 1; i <= n; i++) {
		Gear& g = c.gears[i];
		g.maxVel = (q)((int64_t)i * maxGear / n) + avgHalf;
		const q diff = g.maxVel - c.gears[i - 1].maxVel;
		if (i >= n) g.up = maxV;
		else {
			c.gears[i + 1].down = mul(F(handling::Down), diff) + c.gears[i - 1].maxVel;
			g.up = mul(F(handling::Up), diff) + c.gears[i - 1].maxVel;
		}
	}
	c.gears[0].maxVel = c.k.maxRev;
	c.gears[0].up = -F(handling::ReverseGate);
	c.gears[0].down = c.k.maxRev;
	c.gears[1].down = -F(handling::ReverseGate);

	// The multiplier is constant for each gear. Keep both Q24 rounding
	// steps here so the hot path only needs gas and the inertia filter.
	c.maxChange = maxV / (3 * n);
	const int factor = handling::gearFactor(c.k.hflags);
	for (int i = 0; i <= n; ++i) {
		q mult = ONE;
		if (n > 1 && i == 0) mult = F(4.5);
		else if (n > 1) {
			const q gn = ONE - (i - 1) * ONE / (n - 1);
			mult += mul(gn, gn) * factor;
		}
		c.gears[i].acceleration = mul(mul(mult, c.k.engineAccel), F(handling::DriveScale));
	}
}

// cTransmission::CalculateDriveAcceleration (no cheats / nitro)
static_assert(sizeof(Gear) == 16 && offsetof(Gear, up) == 4 && offsetof(Gear, down) == 8);
static_assert(offsetof(Car, inertia2) == offsetof(Car, inertia1) + sizeof(q));
static q driveAccel(Car& c, q gas, q vel) {
	const Hand& k = c.k;
	if (vel < k.maxRev || vel > k.maxVel) return 0;
	const unsigned selected = vehSelectGear(c.gears, c.gear, gas, vel, k.numGears);
	c.gear = (uint8_t)selected;
	if (selected & 256) return 0;
	const Gear& g = c.gears[c.gear];
	q ratio = 0;
	if (c.driveOnGround) {
		q cur, span;
		if (c.gear == 0) { cur = c.maxChange - vel; span = c.maxChange - g.down; }
		else if (c.gear == 1) { cur = c.maxChange + vel; span = c.maxChange + g.up; }
		else { cur = vel - g.down; span = g.up - g.down; }
		if (span) ratio = div(cur, span);
	}
	return vehDriveAcceleration(g.acceleration, gas, ratio, c.driveOnGround ? &c.inertia1 : nullptr, k.engineInertia);
}

// ---- train tracks (CTrain::ReadAndInterpretTrackFile, loaded by jobTracks) ----
static vehdata::TrackInfo* s_tracks;
static vehdata::TrackNode* s_nodes;
static int s_numTracks;
static bool s_tracksTried;

bool loadTracks() {
	if (s_tracksTried) return s_tracks != nullptr;
	s_tracksTried = true;
	const int trackCount = vehdata::trackCount(), nodeCount = vehdata::trackNodeCount();
	if (!trackCount || !nodeCount) return false;
	s_tracks = (vehdata::TrackInfo*)mem::alloc(sizeof(vehdata::TrackInfo) * trackCount, mem::TAG_WORLD);
	s_nodes = (vehdata::TrackNode*)mem::alloc(sizeof(vehdata::TrackNode) * nodeCount, mem::TAG_WORLD);
	if (!s_tracks || !s_nodes || !vehdata::readTracks(s_tracks, s_nodes)) {
		mem::free(s_tracks);
		mem::free(s_nodes);
		s_tracks = nullptr;
		return false;
	}
	s_numTracks = trackCount;
	hud::log("tracks: %d loops %d nodes", s_numTracks, nodeCount);
	return true;
}

static_assert(sizeof(vehdata::TrackNode)==8 && offsetof(vehdata::TrackNode,dist)==6);
extern "C" unsigned vehRailSegment(const vehdata::TrackNode*,unsigned,unsigned);
extern "C" void vehRailLerp(const vehdata::TrackNode*,const vehdata::TrackNode*,unsigned,int32_t*);

static float wrapRail(float d,float length) {
	if (d>=0 && d<length) return d;
	d=fmodf(d,length);
	return d<0 ? d+length : d;
}

// point at distance d (m) along track t
static void trackPoint(int t, float d, float out[3]) {
	const vehdata::TrackInfo& ti = s_tracks[t];
	if (ti.length <= 0.0f || !ti.count) { out[0] = out[1] = out[2] = 0.0f; return; }
	d=wrapRail(d,ti.length);
	const auto* n=s_nodes+ti.first;
	const int lo=vehRailSegment(n,ti.count,unsigned(d*2.f));
	const vehdata::TrackNode& a = n[lo];
	const vehdata::TrackNode& b = n[lo + 1 < ti.count ? lo + 1 : 0];
	const float da = (float)a.dist * 0.5f;
	const float db = lo + 1 < ti.count ? (float)b.dist * 0.5f : ti.length;
	const float f = db > da ? (d - da) / (db - da) : 0.0f;
	int32_t point[3];
	vehRailLerp(&a,&b,unsigned(f*65536.f),point);
	for (int j=0;j<3;++j) out[j]=point[j]*(1.f/524288.f);
}

// CTrain::UpdateTrains. Sample a bounded slice of the resident loops per frame.
bool trainApproach(float x, float y, float z, int& track, float& dist, float pos[3]) {
	static int loop, node;
	if (!s_numTracks) return false;
	const int px = (int)(x * 8), py = (int)(y * 8), pz = (int)(z * 8);
	for (int n = 0; n < 32; ++n) {
		const auto& t = s_tracks[loop];
		if (node >= t.count) {
			node = 0;
			loop = (loop + 1) % s_numTracks;
			continue;
		}
		const auto& point = s_nodes[t.first + node++];
		const int dx = point.x - px, dy = point.y - py, dz = point.z - pz;
		if (dx < -144 || dx > 144 || dy < -144 || dy > 144 || dz < -64 || dz > 64 ||
		    dx * dx + dy * dy > 144 * 144 || t.length < 120.f) continue;
		track = loop;
		dist = point.dist * 0.5f - 58.f;
		trackPoint(track, dist, pos);
		const float sx = pos[0] - x, sy = pos[1] - y;
		if (sx * sx + sy * sy >= 40.f * 40.f) return true;
	}
	return false;
}

static bool nearestTrack(float x, float y, int& track, float& dist, const float* z = nullptr) {
	if (!loadTracks()) return false;
	if (!isfinite(x) || !isfinite(y) || (z && !isfinite(*z)) ||
	    fabsf(x)>8192 || fabsf(y)>8192 || (z && fabsf(*z)>8192)) return false;
	// Project onto segments instead of snapping to the nearest node.
	// Long straight sections can exceed 200 m. Cull in packed coordinates.
	const int px=int(x*8),py=int(y*8);
	int reach=INT32_MAX;
	float best=1.e12f;
	for (int t=0;t<s_numTracks;++t) {
		const auto& line=s_tracks[t];
		const auto* nodes=s_nodes+line.first;
		if (line.length<=0) continue;
		for (int i=0;i<line.count;++i) {
			const auto& a=nodes[i];
			const auto& b=nodes[i+1<line.count ? i+1 : 0];
			if ((a.x-px>reach && b.x-px>reach) || (px-a.x>reach && px-b.x>reach) ||
			    (a.y-py>reach && b.y-py>reach) || (py-a.y>reach && py-b.y>reach)) continue;
			const float dx=x*8-a.x,dy=y*8-a.y,dz=z ? *z*8-a.z : 0;
			const float u=b.x-a.x,v=b.y-a.y,w=z ? b.z-a.z : 0;
			const float len=u*u+v*v+w*w;
			const float f=len>0 ? fminf(1.f,fmaxf(0.f,(dx*u+dy*v+dz*w)/len)) : 0.f;
			const float ex=dx-u*f,ey=dy-v*f,ez=dz-w*f;
			const float error=ex*ex+ey*ey+ez*ez;
			if (error>=best) continue;
			best=error;
			reach=int(sqrtf(best))+2;
			track=t;
			const float end=i+1<line.count ? b.dist*.5f : line.length;
			dist=a.dist*.5f+f*(end-a.dist*.5f);
		}
	}
	return best<1.e12f;
}

bool spawnPoint(int vehIndex, float x, float y, float& ox, float& oy, float& oz) {
	const uint8_t t = vehdata::type(vehIndex);
	if (t == vehdata::VEH_TRAIN) {
		int track;
		float d, p[3];
		if (!nearestTrack(x, y, track, d)) return false;
		trackPoint(track, d, p);
		ox = p[0]; oy = p[1]; oz = p[2] + 1.0f;
		return true;
	}
	vehdata::Info h;
	if (t == vehdata::VEH_BOAT ||
	    (t == vehdata::VEH_PLANE && vehdata::read(vehIndex, h) && h.extKind == vehdata::EXT_BOAT)) {
		float wz;
		if (water::levelAt(x, y, wz)) { ox = x; oy = y; oz = wz; return true; }
		return water::nearest(x, y, ox, oy, oz);
	}
	return false;
}

// CTrain on rails: position / axes from the track under the bogies
int carriageModel(int id,int number) {
	return get(id) ? scm::trainModel(g_cars[id].trainType,number) : -1;
}

void missionTrain(int id, bool forward, int type) {
	auto* v = get(id);
	if (!v || v->cls != CLS_TRAIN) return;
	g_cars[id].train.reverse = !forward;
	g_cars[id].trainType=type;
	v->engineOn = !v->mods.engineBroken;
	v->handbrake = false;
	v->asleep = false;
}

void setTrainSpeed(int id, float speed, bool cruise) {
	auto* v = get(id);
	if (!v || v->cls != CLS_TRAIN || v->status == STATUS_WRECKED) return;
	auto& c = g_cars[id];
	if (c.derailed || !isfinite(speed)) return;
	c.ambientTrain=false;
	c.train.cruising=cruise;
	c.train.target=fminf(1.f,fmaxf(-1.f,speed*.02f));
	if (!cruise) {
		if (speed!=0) c.stationWait=0;
		for (auto& part:g_cars) {
			if (&part!=&c && (part.v.status==STATUS_FREE || part.locomotive!=id+1)) continue;
			part.trackSpeed=c.train.target;
			part.speedFwd=fx::fromFloat(c.train.target);
			part.move=part.fwd*part.speedFwd;
			part.v.speedFwd=c.train.target;
			fx::toFloat3(part.move,part.v.moveSpeed);
		}
	}
	v->engineOn = !v->mods.engineBroken;
	v->asleep = false;
}

static float coachOffset(const Car& c) {
	if (!c.locomotive) return 0;
	const auto& head=g_cars[c.locomotive-1];
	// Accumulate coupler spacing from model bounds, with a streaming fallback.
	float gap=0;
	const Car* prev=&head;
	for (int n=1;n<=c.carriageNumber;++n) {
		const int id=findCarriage(c.locomotive-1,n);
		const auto* car=id<0 ? nullptr : &g_cars[id];
		gap+=prev && car && prev->placed && car->placed ?
			fx::toFloat(car->bmax.y-prev->bmin.y)+.35f : 19.f;
		prev=car;
	}
	return head.train.reverse ? gap : -gap;
}

static void trainPose(Car& c) {
	const float half = (fx::toFloat(c.bmax.y) - fx::toFloat(c.bmin.y)) * (c.train.reverse ? -0.35f : 0.35f);
	float p[3], f[3], b[3];
	c.trackDist=wrapRail(c.trackDist,s_tracks[c.track].length);
	trackPoint(c.track, c.trackDist + half, f);
	trackPoint(c.track, c.trackDist - half, b);
	// The centre follows the chord between both bogies, including grades.
	for (int i=0;i<3;++i) p[i]=(f[i]+b[i])*.5f;
	float d[3] = { f[0] - b[0], f[1] - b[1], f[2] - b[2] };
	const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	if (l > 1e-3f) for (float& x : d) x /= l;
	else { d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f; }
	c.fwd = fx::fromFloat3(d);
	c.up = { 0, 0, ONE };
	reorthogonalise(c);
	// rails under the wheel bottoms: wheel z = line start - suspension upper
	const float lift = fx::toFloat(c.wheelR[0]) - (fx::toFloat(c.lineStart[0].z) - fx::toFloat(c.k.suspUpper));
	c.pos[0] = wpOf(p[0]);
	c.pos[1] = wpOf(p[1]);
	c.pos[2] = wpOf(p[2] + lift);
}

bool trainClockwise(int id) {
	if (id<0) return false;
	const auto& c=g_cars[id];
	return c.train.reverse==((c.trackSpeed==0 && c.train.cruising ? c.train.target : c.trackSpeed)<0);
}

bool trainDerailed(int id) {
	return get(id) && g_cars[id].derailed;
}

void trainStops(int id,bool on) {
	if (id<0) return;
	auto& c=g_cars[id];
	c.stationStops=on;
	if (!on) c.stationWait=0;
}

// CTrain::FindNextStation. Zero-based flagged nodes in stock tracks.dat.
// The packed track retains node order but omits station flags.
static float nextStation(float from,bool forward,int cities,bool skip,bool& allowed) {
	struct Stop { uint16_t node; uint8_t cities; };
	static constexpr Stop stops[]={{58,2},{106,2},{330,0},{370,0},{596,1},{822,2}};
	allowed=false;
	if (!s_numTracks || s_tracks[0].count!=926) return -1;
	const auto& t=s_tracks[0];
	if (t.length<=0) return -1;
	float best=t.length+1, result=-1;
	from=wrapRail(from,t.length);
	for (auto s : stops) {
		const bool open=cities>=s.cities;
		if (skip && !open) continue;
		const float d=s_nodes[t.first+s.node].dist*.5f;
		float delta=forward ? d-from : from-d;
		if (delta<=.01f) delta+=t.length;
		if (delta<best) { best=delta; result=d; allowed=open; }
	}
	return result;
}

static void moveTrain(int id,int track,float d,bool stop) {
	auto& c=g_cars[id];
	for (auto& car : g_cars) {
		if (&car!=&c && (car.v.status==STATUS_FREE || car.locomotive!=id+1)) continue;
		car.track=track;
		car.trackDist=d+coachOffset(car);
		car.derailed=false;
		car.curveTicks=0;
		car.v.asleep=false;
		car.turn={};
		car.trackSpeed=stop ? 0.f : c.trackSpeed;
		if (car.placed) {
			trainPose(car);
			car.speedFwd=fx::fromFloat(car.trackSpeed);
			car.move=car.fwd*car.speedFwd;
			car.numContact=4;
			publish(car);
		} else trackPoint(track,car.trackDist,car.v.pos);
	}
}

void setTrainPos(int id,float x,float y,float z) {
	int track;
	float dist;
	if (id<0 || !nearestTrack(x,y,track,dist,&z)) return;
	moveTrain(id,track,dist,false);
	g_cars[id].stationWait=0;
}

bool trainStation(int id,int cities,bool skip) {
	if (id<0) return false;
	auto& c=g_cars[id];
	int track=c.track;
	float from=c.trackDist;
	if (c.derailed) return false;
	if (track<0 && !nearestTrack(c.v.pos[0],c.v.pos[1],track,from,&c.v.pos[2])) return false;
	if (track!=0) return false;
	bool allowed;
	const float d=nextStation(from,trainClockwise(id),cities,skip,allowed);
	if (!skip || !allowed) return allowed;
	moveTrain(id,0,d,true);
	c.stationWait=c.stationStops ? 120 : 0;
	return true;
}

// ---- setup ------------------------------------------------------------------------
static void convertHandling(Car& c) {
	const vehdata::Info& h = c.h;
	Hand& k = c.k;
	const q turnRatio=k.kTurn;
	k = {};
	k.kTurn=turnRatio;
	k.traction = fx::fromFloat(h.tractionMult / 250.0f * 0.25f);
	k.tractionLoss = fx::fromFloat(h.tractionLoss);
	k.tractionBias = fx::fromFloat(h.tractionBias);
	k.maxVel = fx::fromFloat(h.maxVelocity);
	k.maxRev = fx::fromFloat(h.maxReverseVelocity);
	k.engineAccel = fx::fromFloat(h.engineAccel);
	k.engineInertia = fx::fromFloat(h.engineInertia);
	k.brakeDecel = fx::fromFloat(h.brakeDecel);
	k.brakeBias = fx::fromFloat(h.brakeBias);
	k.steerLock = fx::fromFloat(h.steeringLock * (3.14159265f / 180.0f));
	k.suspForce = fx::fromFloat(h.suspForce);
	k.suspDamp = fx::fromFloat(h.suspDamping);
	k.suspUpper = fx::fromFloat(h.suspUpper);
	k.suspLower = fx::fromFloat(h.suspLower);
	k.suspBias = fx::fromFloat(h.suspBias);
	k.antiDive = fx::fromFloat(h.suspAntiDive);
	k.idleBrake = fx::fromFloat(0.9f / h.mass * (h.mass < 500.0f ? 0.1f : 1.0f));
	k.airRes = fx::fromFloat(h.dragMult <= 0.01f ? h.dragMult : h.dragMult / 1000.0f / 2.0f);
	k.numGears = (uint8_t)(h.numGears < 1 ? 1 : h.numGears > 6 ? 6 : h.numGears);
	k.drive = (char)h.driveType;
	k.hflags = h.handlingFlags;
	k.mflags = h.modelFlags;
	if (h.extKind == vehdata::EXT_BIKE) {
		k.maxLean = fx::fromFloat(asinf(fminf(h.ext[4], 0.99f)));
		k.wheelieSin = fx::fromFloat(fminf(.72f,fmaxf(.30f,h.ext[10])));
		k.speedSteer = fx::fromFloat(h.ext[7]);
		k.stoppieSin = fx::fromFloat(fminf(-.30f,fmaxf(-.68f,h.ext[11])));
	} else if (h.extKind == vehdata::EXT_BOAT) {
		k.thrustY = fx::fromFloat(h.ext[0]);
		k.thrustZ = fx::fromFloat(h.ext[1]);
		k.thrustAppZ = fx::fromFloat(h.ext[2]);
		k.aqForce = fx::fromFloat(h.ext[3]);
		k.aqLimit = fx::fromFloat(h.ext[4]);
		k.aqOffset = fx::fromFloat(h.ext[5]);
		for (int i = 0; i < 3; i++) {
			k.boatMoveRes[i] = fx::fromFloat(powf(h.ext[7 + i], 50.0f / 60.0f));
			k.boatTurnRes[i] = fx::fromFloat(powf(h.ext[10 + i], 50.0f / 60.0f));
		}
	}
	if (h.hasFlying) {
		const float* f = h.fly;
		k.fly = true;
		k.thrust = fx::fromFloat(f[0]);
		k.thrustFallOff = fx::fromFloat(f[1]);
		k.yaw = fx::fromFloat(f[2]);
		k.yawStab = fx::fromFloat(f[3]);
		k.sideSlip = fx::fromFloat(f[4]);
		k.roll = fx::fromFloat(f[5]);
		k.rollStab = fx::fromFloat(f[6]);
		k.pitch = fx::fromFloat(f[7]);
		k.pitchStab = fx::fromFloat(f[8]);
		k.formLift = fx::fromFloat(f[9]);
		k.attackLift = fx::fromFloat(f[10]);
		k.gearDownL = fx::fromFloat(f[12]);
		k.windMult = fx::fromFloat(f[13]);
		k.moveResTS = fx::fromFloat(powf(f[14], 50.0f / 60.0f));
		for (int i = 0; i < 3; i++) {
			k.lnTurnRes[i] = fx::fromFloat(logf(fmaxf(f[15 + i], 1e-4f)) * (50.0f / 60.0f));
			k.speedRes[i] = fx::fromFloat(fminf(f[18 + i], 120.0f));
		}
	}
}

void physSetup(Car& c) {
	buildTables();
	Vehicle& v = c.v;
	const vehmdl::Model* m = vehmdl::get(v.model);
	convertHandling(c);
	initGears(c);
	c.bmin = fx::fromFloat3(m->bmin);
	c.bmax = fx::fromFloat3(m->bmax);
	c.wheelR[0] = fx::fromFloat(m->wheelRadius[0]);
	c.wheelR[1] = fx::fromFloat(m->wheelRadius[1]);
	c.com = fx::fromFloat3(c.h.com);
	// CAutomobile::SetupSuspensionLines (bikes: two narrow pairs)
	for (int i = 0; i < 4; i++) {
		const bool front = i == vehmdl::WHEEL_FL || i == vehmdl::WHEEL_FR;
		const q r = c.wheelR[front ? 0 : 1];
		V w = fx::fromFloat3(m->wheelPos[i]);
		if (v.cls == CLS_BIKE) w.x = i == vehmdl::WHEEL_FL || i == vehmdl::WHEEL_RL ? -BIKE_HALF_TRACK : BIKE_HALF_TRACK;
		c.lineStart[i] = c.lineEnd[i] = w;
		c.lineStart[i].z = w.z + c.k.suspUpper;
		c.lineEnd[i].z = w.z + c.k.suspLower - r;
		c.lineLen[i] = c.lineStart[i].z - c.lineEnd[i].z;
		c.susp[i] = c.frac[i] = ONE;
		c.skidMark[i] = -1;
	}
	c.springLen = c.k.suspUpper - c.k.suspLower;
	// CAutomobile::CalculateHeightAboveRoad at static spring load.
	const float extension = c.h.suspForce > .25f ? 1.f - .25f / c.h.suspForce : 0.f;
	c.rideHeight = extension * fx::toFloat(c.springLen) +
		fx::toFloat(c.wheelR[0] - c.lineStart[vehmdl::WHEEL_FL].z);
	// body spheres: two rows along the length + the cabin
	const float W = m->bmax[0] - m->bmin[0], L = m->bmax[1] - m->bmin[1], H = m->bmax[2] - m->bmin[2];
	float r = fminf(W * 0.42f, H * 0.45f);
	r = r < 0.3f ? 0.3f : r > 1.4f ? 1.4f : r;
	const float xo = W * 0.5f - r > 0.1f ? W * 0.5f - r : 0.0f;
	const float belly = m->bmin[2] + (v.cls == CLS_BOAT ? 0.0f : 0.2f);
	const float zLow = belly + r;
	// long vehicles (buses, planes, trains) get more rows
	const int rows = L > 9.0f ? 4 : 3;
	c.numSph = 0;
	for (int k = 0; k < rows; k++) {
		const float y = m->bmin[1] + r + (L - 2.0f * r) * (float)k / (float)(rows - 1);
		for (int s = 0; s < (xo > 0.0f ? 2 : 1) && c.numSph < NUM_SPH; s++) {
			const float sp[3] = { s ? xo : -xo, y, zLow };
			c.sph[c.numSph] = fx::fromFloat3(sp);
			c.sphR[c.numSph++] = fx::fromFloat(r);
		}
	}
	// Cabin spheres touch the roof. On wide, low cars (Fortune) a
	// width-only diameter extends below the tyres and lifts all four wheels.
	float rt = fminf(fmaxf(W * 0.35f, 0.3f), 0.9f);
	if (v.cls == CLS_AUTOMOBILE) rt = fminf(rt, (m->bmax[2] - belly) * 0.5f);
	for (int k = 0; k < 2 && rt > 0.0f && L > 2.5f && c.numSph < NUM_SPH && v.cls != CLS_BIKE; k++) {
		const float sp[3] = { 0.0f, (m->bmin[1] + m->bmax[1]) * 0.5f + (k ? -0.15f : 0.15f) * L, m->bmax[2] - rt };
		c.sph[c.numSph] = fx::fromFloat3(sp);
		c.sphR[c.numSph++] = fx::fromFloat(rt);
	}
	float rad = 0.0f;
	for (int k = 0; k < 3; k++) rad += fmaxf(m->bmax[k] * m->bmax[k], m->bmin[k] * m->bmin[k]);
	c.radius = fx::fromFloat(sqrtf(rad) + 0.5f);
	// boats: per-sample buoyancy so the hull floats at percentSubmerged of its height
	if (v.cls == CLS_BOAT) {
		const float sub = c.h.percentSubmerged > 5 ? c.h.percentSubmerged / 100.0f : 0.5f;
		const float hull = fmaxf(H * 0.6f, 0.4f);
		c.k.buoy = fx::fromFloat(0.008f * (50.0f / 60.0f) / (6.0f * sub * hull));
	}
	if (!v.linked && !v.scriptFlight && (v.cls==CLS_TRAIN || (!v.frozen && !v.exactPlacement && !v.noCollision))) physPlace(c);
	v.exactPlacement=false;
}

static void restWheels(Car& c) {
	const q height = fx::fromFloat(c.rideHeight);
	for (int i = 0; i < 4; ++i) {
		const q travel = height + c.lineStart[i].z;
		const q radius = c.lineLen[i] - c.springLen;
		if (c.lineLen[i] > 0) c.frac[i] = fx::clamp(div(travel, c.lineLen[i]), 0, ONE);
		if (c.springLen > 0) c.susp[i] = fx::clamp(div(travel - radius, c.springLen), 0, ONE);
		c.wheelPlaneValid[i] = 0;
	}
}

void physPlace(Car& c) {
	Vehicle& v = c.v;
	if (v.cls == CLS_TRAIN) {
		if (c.track>=0) {
			if (c.locomotive) c.trackDist=g_cars[c.locomotive-1].trackDist+coachOffset(c);
			trainPose(c);
			return;
		}
		float dist = 0.0f;
		int track = 0;
		if (nearestTrack(v.pos[0], v.pos[1], track, dist,&v.pos[2])) {
			c.track = (int8_t)track;
			c.trackDist = dist;
			if (c.locomotive) {
				const auto& head = g_cars[c.locomotive-1];
				if (head.placed && head.track >= 0) {
					c.track = head.track;
					c.trackDist = head.trackDist+coachOffset(c);
				}
			}
			trainPose(c);
		} else {
			c.track = -1;
		}
		return;
	}
	float wz;
	if (v.cls == CLS_BOAT && water::levelAt(v.pos[0], v.pos[1], wz) && wz > v.pos[2] - 6.0f) {
		col::Hit hit;
		// on the water unless the ground under it is higher
		if (!col::groundAt(v.pos[0], v.pos[1], v.pos[2] + 3.0f, v.pos[2] - 20.0f, hit) || hit.z < wz) {
			c.pos[2] = wpOf(wz - fx::toFloat(c.bmin.z) * 0.6f);
			return;
		}
	}
	// Traffic starts at the road node, often beyond resident collision.
	// Don't drop it onto another deck while the intended road streams in.
	if (v.npcDriver && c.roadFrom >= 0 && c.roadTo >= 0 && !c.placed) {
		c.pos[2] = wpOf(v.pos[2] + TrafficRoute::surfaceOffset + c.rideHeight);
		c.roadPose = true;
		restWheels(c);
		return;
	}
	// from just above the requested point first: a probe from 3 m up put
	// spawns on top of bus shelters, fences and awnings next to the street
	col::Hit hit;
	if (col::groundAt(v.pos[0], v.pos[1], v.pos[2] + 1.0f, v.pos[2] - 20.0f, hit) ||
	    col::groundAt(v.pos[0], v.pos[1], v.pos[2] + 3.0f, v.pos[2] - 20.0f, hit)) {
		c.pos[2] = wpOf(hit.z + (v.cls == CLS_BOAT ? -fx::toFloat(c.bmin.z) : c.rideHeight));
		if (v.cls == CLS_AUTOMOBILE || v.cls == CLS_BIKE) restWheels(c);
	}
}

void pull(Car& c) {
	const Vehicle& v = c.v;
	static_assert(offsetof(Vehicle, right) == offsetof(Vehicle, pos) + 12 &&
	              offsetof(Vehicle, fwd) == offsetof(Vehicle, pos) + 24 &&
	              offsetof(Vehicle, up) == offsetof(Vehicle, pos) + 36 &&
	              offsetof(Vehicle, moveSpeed) == offsetof(Vehicle, pos) + 48 &&
	              offsetof(Car, move) == offsetof(Car, right) + 36);
	if (!vehImportMotion(v.pos, c.pos, &c.right)) {
		for (int k = 0; k < 3; k++) c.pos[k] = wpOf(v.pos[k]);
		c.right = fx::fromFloat3(v.right);
		c.fwd = fx::fromFloat3(v.fwd);
		c.up = fx::fromFloat3(v.up);
		c.move = fx::fromFloat3(v.moveSpeed);
	}
	reorthogonalise(c);
}

void publish(Car& c) {
	Vehicle& v = c.v;
	for (int k = 0; k < 3; k++) v.pos[k] = floatOf(c.pos[k]);
	fx::toFloat3(c.right, v.right);
	fx::toFloat3(c.fwd, v.fwd);
	fx::toFloat3(c.up, v.up);
	fx::toFloat3(c.move, v.moveSpeed);
	for (int i = 0; i < 4; i++) v.susp[i] = fx::toFloat(c.susp[i]);
	v.steer = fx::toFloat(c.steer);
	v.rawSteer = fx::toFloat(c.rawSteer);
	v.gas = fx::toFloat(c.gas);
	v.brake = fx::toFloat(c.brake);
	v.gear = c.gear;
	v.numContact = c.numContact;
	v.speedFwd = fx::toFloat(c.speedFwd);
	v.lean = fx::toFloat(c.lean);
	if (c.impactJ > 0) {
		c.damageIntensity = fx::toFloat(c.impactJ) * c.h.mass;
		V p = c.impactRel;
		for (int k = 0; k < 3; k++) c.impactPos[k] = v.pos[k] + fx::toFloat(p[k]);
	}
}

// ---- CAutomobile::ProcessControlInputs ------------------------------------------------
static inline bool playerCar(const Vehicle& v) {
	return v.status == STATUS_PLAYER && v.cls == CLS_AUTOMOBILE &&
	       (v.type == vehdata::VEH_CAR || v.type == vehdata::VEH_MTRUCK);
}

static void controlInputs(Car& c) {
	Vehicle& v = c.v;
	const Controls& p = c.pad;
	v.handbrake = p.handbrake;
	const q padSteer = fx::fromFloat(p.steer), padAccel = fx::fromFloat(p.accel), padBrake = fx::fromFloat(p.brake);
	const q fwd = dot(c.move, c.fwd);
	if (playerCar(v)) {
		// Low-speed D-pad ramp and model lock boost, returned in r0:r1.
		const uint64_t result = vehCarSteer(c.rawSteer, -padSteer, fwd, c.k.steerLock);
		c.rawSteer = (q)result;
		c.steer = (q)(result >> 32);
	} else {
		c.rawSteer += mul((-padSteer - c.rawSteer) / 5, TS);
		c.rawSteer = fx::clamp(c.rawSteer, -ONE, ONE);
		q lock = c.k.steerLock;
		// CBike: the lock shrinks with speed (tBikeHandlingData::m_fSpeedSteer)
		if (v.cls == CLS_BIKE && fwd > 0)
			lock = mul(lock, fx::clamp(ONE - mul(fwd, c.k.speedSteer), F(0.25), ONE));
		c.steer = mul(lock, mul(c.rawSteer, fx::abs(c.rawSteer)));
	}
	const q in = padAccel - padBrake;
	if (fx::abs(fwd) < F(0.01)) {
		if (padAccel > F(0.6) && padBrake > F(0.6)) { c.gas = padAccel; c.brake = padBrake; }
		else { c.gas = in; c.brake = 0; }
	} else if (fwd >= 0) {
		if (in < 0) { c.gas = 0; c.brake = -in; }
		else { c.gas = in; c.brake = 0; }
	} else if (in >= 0 && (c.gas <= F(0.5) || fwd <= -F(0.15))) {
		c.gas = 0;
		c.brake = in;
	} else {
		c.gas = in;
		c.brake = 0;
	}
	// A stoppie feathers the front brake and holds at rest. It must not
	// engage reverse while the player keeps holding B and Up.
	if (v.cls==CLS_BIKE && v.status==STATUS_PLAYER && p.pitch<0 && padBrake>0) {
		c.gas=0;
		c.brake=fwd>F(.03) ? F(.22) : ONE;
	}
	// APPLY_BRAKES_TO_PLAYERS_CAR bypasses the pedal's reverse-gear logic.
	if (v.status == STATUS_PLAYER && scm_host::rules().controls.brakeCar) {
		c.gas = 0;
		c.brake = ONE;
		v.handbrake = true;
	}
	v.horn = p.horn;
	v.pitchIn = p.pitch;
	v.yawIn = p.yaw;
	v.rollIn = p.steer;
}

void controlsIdle(Car& c) {
	Vehicle& v = c.v;
	c.gas = 0;
	c.brake = v.status == STATUS_WRECKED ? ONE : F(0.3);
	v.handbrake = v.cls != CLS_BOAT;
	v.horn = false;
	c.rawSteer = mul(c.rawSteer, F(0.95));
	c.steer = mul(c.k.steerLock, mul(c.rawSteer, fx::abs(c.rawSteer)));
	v.pitchIn = v.yawIn = v.rollIn = 0.0f;
}

// ---- CVehicle::ProcessWheel -----------------------------------------------------------
static void processWheel(Car& c, int i, V wf, V wr, V cs, V cp, V cw, q thrust, q brake, q adhesion) {
	const Vehicle& v = c.v;
	bool alreadySkidding = false;
	const bool braking = brake != 0;
	const bool driving = !braking && thrust != 0;
	uint8_t& state = c.wheelState[i];
	const bool player = v.status == STATUS_PLAYER;
	if (state != WHEEL_NORMAL) {
		alreadySkidding = true;
		adhesion = mul(adhesion, c.k.tractionLoss);
		if (state == WHEEL_SPINNING && player) adhesion = mul(adhesion, ONE - mul(fx::abs(c.gas), WS_ALREADY_SPINNING_LOSS));
	}
	if (!braking && !driving && fx::abs(c.gas) < F(0.01)) brake = c.k.idleBrake;
	WheelDemand demand{driving ? thrust : 0, brake, adhesion, c.numContact, 0, 0, 0};
	state = vehWheelDemand(&wf, &wr, &cs, &demand) ? WHEEL_FIXED : WHEEL_NORMAL;
	const q sFwd = demand.speed;
	q fwd = demand.forward, right = demand.right;
	const int64_t slipSq = (int64_t)right * right + (int64_t)fwd * fwd;
	c.slip[i] = 0;
	if (slipSq > (int64_t)adhesion * adhesion) {
		if (state != WHEEL_FIXED) {
			const q lim = sFwd > F(0.15) && (i == vehmdl::WHEEL_FL || i == vehmdl::WHEEL_FR) ? 2 * WS_TRAC_FRAC_LIMIT : WS_TRAC_FRAC_LIMIT;
			state = driving && mul(lim, adhesion) < fx::abs(fwd) ? WHEEL_SPINNING : WHEEL_SKIDDING;
		}
		q loss = ONE;
		if (!alreadySkidding && state == WHEEL_SPINNING && player)
			loss = mul(c.k.tractionLoss, ONE - mul(fx::abs(c.gas), WS_ALREADY_SPINNING_LOSS));
		const q sl = fx::sqrt48(slipSq);
		c.slip[i] = adhesion > 0 ? div(sl, adhesion) - ONE : 0;
		loss = mul(loss, div(adhesion, sl));
		fwd = mul(fwd, loss);
		right = mul(right, loss);
	} else if (state == WHEEL_FIXED) {
		c.slip[i] = ONE;
	}
	if (fwd || right) {
		V mv = wf * fwd + wr * right;
		V turn = mv;
		const bool sep = c.k.antiDive > 0 && (braking || driving);
		if (sep) turn = fx::madd(turn, wf, -mul(mul(braking ? ONE : F(0.5), c.k.antiDive), fwd));
		const q speed = normalise(mv);
		q tspeed = speed;
		if (sep) tspeed = normalise(turn);
		else turn = mv;
		applyMove(c, mv * speed);
		applyTurn(c, turn * mul(massRel(c, cp, turn), tspeed), cp, cw);
	}
}

// ---- CAutomobile::ProcessCarWheelPair ---------------------------------------------------
static ITCM_CODE void wheelPair(Car& c, int l, int r, q steer, const V* cs, const V* cp, V cw, q traction, q accel,
                      q brake, bool front) {
	const Vehicle& v = c.v;
	const char dt = c.k.drive;
	const bool drive = dt == '4' || (front ? dt == 'F' : dt == 'R');
	q bias = 2 * c.k.suspBias;
	if (!front) {
		bias = 2 * ONE - bias;
		if (v.handbrake && !(c.k.hflags & 0x40)) brake = fx::fromInt(100);
	}
	if (c.wheelCounts[l] <= 0 && c.wheelCounts[r] <= 0) return;
	const q ss = steer ? fx::sin(steer) : 0, sc = steer ? fx::cos(steer) : ONE;
	const q brakeBias = front ? 2 * c.k.brakeBias : 2 * ONE - 2 * c.k.brakeBias;
	const q tracBias = front ? 2 * c.k.tractionBias : 2 * ONE - 2 * c.k.tractionBias;
	// Front grip follows steering input. Fade the assist from 72 to 117 km/h
	// and keep the surface, suspension and burst-tyre multipliers.
	if (front && steer && playerCar(v)) {
		const q assist = mul(F(.8), fx::clamp(F(.65) - fx::abs(c.speedFwd), 0, F(.25)));
		traction += mul(traction, mul(fx::abs(c.rawSteer), assist));
	}
	const AxleGrip grip{traction, mul(bias, c.k.suspForce) * 4, tracBias};
	const q axleBrake = mul(brake, brakeBias);
	for (int w : { l, r }) {
		if (c.wheelCounts[w] <= 0) continue;
		const V n = c.contactN[w];
		V wf = fx::madd(c.fwd, n, -dot(c.fwd, n));
		normalise(wf);
		V wr = cross(wf, n);
		normalise(wr);
		if (steer) vehSteerAxes(&wf, &wr, ss, sc);
		const q adhesion = vehTyreGrip(&grip, tyreAdhesion(c.surf[w]), ONE - c.susp[w], v.burst & (1u << w));
		processWheel(c, w, wf, wr, cs[w], cp[w], cw, drive ? accel : 0, axleBrake, adhesion);
		if (drive && c.gas < 0 && c.wheelState[w] == WHEEL_SPINNING) c.wheelState[w] = WHEEL_NORMAL;
	}
}

// ---- suspension lines vs the map, springs ----------------------------------------------
static __attribute__((noinline)) void hydraulicStep(Car& c) {
	const auto& v=c.v;
	const bool fitted=v.mods.hydraulics();
	const unsigned manual=fitted && playerCar(v) && !v.scriptDisabled ? c.pad.hydraulics : 0;
	const bool hop=manual==15;
	const bool edge=hop && !c.hopHeld;
	c.hopHeld=hop;
	if (c.hopCooldown) --c.hopCooldown;
	static constexpr uint8_t lowered[4]={};
	c.hydraulicState=vehHydraulicStep(c.lift,fitted ? v.mods.lift : lowered,manual,hop ? 85 : 32);
	if (c.hydraulicState&0xf0) c.fakePhysics=0;
	// A single upward impulse needs support at both axles. Holding the
	// chord keeps the suspension extended without retriggering on landing.
	if (!edge || c.hopCooldown || c.up.z<F(.8) || v.inWater || v.status==STATUS_WRECKED) return;
	if ((c.susp[0]<ONE || c.susp[2]<ONE) && (c.susp[1]<ONE || c.susp[3]<ONE)) {
		c.move.z=fx::max(c.move.z,F(.057));
		c.hopCooldown=30;
	}
}

static ITCM_CODE void castWheels(Car& c) {
	if (c.v.gearTravel>=Vehicle::gearTicks/2) {
		for (int i=0; i<4; ++i) { c.susp[i]=c.frac[i]=ONE; c.wheelPlaneValid[i]=0; }
		return;
	}
	const bool flatVel = fx::abs(c.move.z) < F(0.05) && c.up.z > F(0.8);
	for (int i = 0; i < 4; i++) {
		const V& ls = c.lineStart[i];
		q endZ = c.lineEnd[i].z;
		// CAutomobile::HydraulicControl. Extend the wheel ray while keeping
		// spring travel constant. The extra length increases spring preload.
		if (c.v.cls==CLS_AUTOMOBILE) endZ -= q(c.lift[i]) << (fx::SH-10);
		if (c.v.burst & (1u << i)) endZ += mul(c.wheelR[i == vehmdl::WHEEL_FL || i == vehmdl::WHEEL_FR ? 0 : 1], F(0.4));
		WheelRay ray;
		vehWheelRay(&c.right, c.pos, &ls, endZ, &ray);
		const auto& wa = ray.wa;
		const auto& wb = ray.wb;
		col::HitCu h;
		bool gotHit = false;
		// Per-wheel ground plane cache: on alternating steps (30 Hz full BVH refresh per wheel),
		// analytically intersect the cached road plane when within 1.5 m on flat ground.
		if (flatVel && c.wheelPlaneValid[i] && ((c.sphTick + i) & 1) && c.wheelPlaneN[i][2] > 3700) {
			const int32_t* P = c.wheelPlaneP[i];
			const int16_t* N = c.wheelPlaneN[i];
			int64_t terms[2];
			if (vehWheelPlane(wa, wb, P, N, terms)) {
				const int64_t num = terms[0], den = terms[1];
				if (den < -16 && num <= 0 && num > den) {
					// The accepted fraction is in [0,1). Avoid a software 64/64
					// divide for ordinary suspension lines and keep the wide case exact.
					const int64_t scaled = num * 65536;
					h.t = den >= INT32_MIN ? math_backend::divide64(scaled, (int32_t)den)
					                       : (int32_t)(scaled / den);
					h.n[0] = N[0]; h.n[1] = N[1]; h.n[2] = N[2];
					h.surface = c.wheelPlaneSurf[i];
					gotHit = true;
				}
			}
		}
		if (!gotHit) {
			if (col::castSegmentCu(wa, wb, h) && h.n[2] > 410) {
				gotHit = true;
				if (h.object) scm_host::objectContact(h.object,contacts::car(int(&c-g_cars)),0);
				c.wheelPlaneValid[i] = !h.object;
				for (int k = 0; k < 3; k++) {
					c.wheelPlaneP[i][k] = h.p[k];
					c.wheelPlaneN[i][k] = (int16_t)h.n[k];
				}
				c.wheelPlaneSurf[i] = h.surface;
			} else {
				c.wheelPlaneValid[i] = 0;
			}
		}
		if (gotHit) {
			const q t = h.t << 8;
			c.frac[i] = t;
			vehWheelContact(&ray.a, &ray.b, h.t, &c.contactRel[i]);
			c.contactN[i] = { h.n[0] << 12, h.n[1] << 12, h.n[2] << 12 };
			c.surf[i] = h.surface;
			// CAutomobile::ProcessControl: line fraction -> spring compression
			const q len = endZ < ls.z ? ls.z - endZ : c.lineLen[i];
			const q wr = ONE - div(c.springLen, len);
			c.susp[i] = div(t - wr, ONE - wr);
		} else {
			c.frac[i] = ONE;
			c.susp[i] = ONE;
		}
	}
}

static ITCM_CODE void processSuspension(Car& c, V cw, V* cp) {
	V dir[4];
	q limit[4] = {};
	for (int i = 0; i < 4; i++) {
		dir[i] = -c.up;
		if (c.susp[i] >= ONE) continue;
		cp[i] = c.contactRel[i];
		// ApplySpringCollisionAlt
		const q bias = i == vehmdl::WHEEL_FL || i == vehmdl::WHEEL_FR ? c.k.suspBias : ONE - c.k.suspBias;
		V impulse;
		limit[i] = vehSpringImpulse(&dir[i], &c.contactN[i], ONE - c.susp[i], c.k.suspForce, bias, &impulse);
		applyForce(c, impulse, cp[i], cw);
	}
	const q dts = fx::clamp(mul(TS, c.k.suspDamp), -F(0.25), F(0.25));
	for (int i = 0; i < 4; i++) {
		if (c.susp[i] >= ONE) continue;
		const V cs = speedAt(c, cp[i], cw);
		if (c.contactN[i].z > F(0.35)) dir[i] = -c.contactN[i];
		// ApplySpringDampening
		const q a = dot(cs, dir[i]);
		const q ds = -mul(dts, a);
		q fd = mul(massRel(c, cp[i] - cw, dir[i]), ds);
		const q lim = mul(fx::abs(limit[i]), DAMPING_LIMIT_OF_SPRING_FORCE);
		if (fd > lim) fd = lim;
		applyForce(c, dir[i] * fd, cp[i], cw);
	}
}

// ---- body spheres vs the map (ApplyCollisionAlt, static entity) + push-out ------------
static void collideWorld(Car& c) {
	const int nSph = c.numSph;
	if (!nSph) return;
	V cw = rot(c, c.com);
	const bool slow = c.numContact >= 3 && c.up.z > F(0.7) &&
	                  vehBelowLimits(&c.move, F(0.015), F(0.008));
	const int rr0 = (c.sphTick * 2) % nSph;
	const int rr1 = (rr0 + 1) % nSph;
	c.sphTick++;
	roadprops::Impact impact{c.move.x>>12,c.move.y>>12,c.impactMass()};
	uint16_t tested = 0;
	bool hitAny = false;
	auto testSphere = [&](int s, const V& rel) {
		tested |= (uint16_t)(1u << s);
		int32_t wc[3], disp[3];
		cuOf(c, rel, wc);
		uint8_t surf;
		const bool blocked=col::sphereContactCu(wc,c.sphR[s]>>17,disp,surf,contacts::car(int(&c-g_cars)),&impact);
		if (impact.resistance) {
			const q loss=impact.resistance>=1000 ? F(0.12) : F(0.06);
			const q impulse=mul(loss,fx::max(fx::abs(c.move.x),fx::abs(c.move.y)));
			if (impulse>c.impactJ) { c.impactJ=impulse; c.impactRel=rel; }
			c.move.x=mul(c.move.x,ONE-loss);
			c.move.y=mul(c.move.y,ONE-loss);
			impact={c.move.x>>12,c.move.y>>12,c.impactMass(),0,impact.contacted};
		}
		if (!blocked) return;
		V n = { fromCu(disp[0]), fromCu(disp[1]), fromCu(disp[2]) };
		const V D = n;
		if (!normalise(n)) return;
		hitAny = true;
		// Roof and side landings can support a car without tyre contact.
		if (n.z>F(.35)) c.v.bodySupported=true;
		static_assert(F(0.9) == 15099494);
		V push, p;
		vehBodyCorrection(c.pos, &D, &n, c.sphR[s], &rel, &push, &p);
		const V vp = speedAt(c, p, cw);
		const q vn = dot(vp, n);
		if (vn >= 0) return;
		const V d = p - cw;
		const q j = mul(mul(-(ONE + ELASTICITY), vn), massRel(c, d, n));
		applyForce(c, n * j, p, cw);
		// friction along the surface
		V vt = vp - n * vn;
		const q tl = normalise(vt);
		if (tl > 0) {
			const q fj = fx::min(mul(FRICTION, j), mul(tl, massRel(c, d, vt)));
			applyForce(c, vt * -fj, p, cw);
		}
		if (j > c.impactJ) {
			c.impactJ = j;
			c.impactRel = p + push;
		}
	};
	for (int s = 0; s < nSph; s++) {
		const bool rr = s == rr0 || s == rr1;
		if (slow && !rr) continue;
		const V rel = rot(c, c.sph[s]);
		// A rotating roof or bumper may be approaching even when the
		// centre moves away. Check every sphere on a rollover or drop.
		if (!rr && c.up.z>F(.7) && c.move.z>-F(.1) && dot(rel,c.move)<-F(.05)) continue;
		testSphere(s, rel);
	}
	if (hitAny) {
		for (int s = 0; s < nSph; s++)
			if (!(tested & (1u << s))) testSphere(s, rot(c, c.sph[s]));
	}
}

// CBmx vs CAutomobile. Test the wheel centres and frame against the
// continuous flanks of the car. The usual body spheres leave gaps between
// axles, and a low wheel contacting a round bumper can be pushed underneath.
static bool bikeCarContact(const Car& bike, const Car& car, V delta, V& normal, q& depth, V& point) {
	if (bike.up.z < F(0.7) || car.up.z < F(0.7)) return false;
	const V centre = unrot(car, delta);
	const V axis = unrot(car, bike.fwd);
	const q front = bike.lineStart[vehmdl::WHEEL_FL].y;
	const q rear = bike.lineStart[vehmdl::WHEEL_RL].y;
	depth = 0;
	for (int i = 0; i < 3; ++i) {
		const q y = i == 0 ? (front + rear) / 2 : i == 1 ? front : rear;
		const q radius = i == 0 ? BIKE_HALF_TRACK : bike.wheelR[i - 1];
		const V p = centre + axis * y;
		// Keep roof landings and vehicles on different levels on the 3D path.
		if (p.z < car.bmin.z || p.z > car.bmax.z) continue;
		V n = {p.x - fx::clamp(p.x, car.bmin.x, car.bmax.x),
		       p.y - fx::clamp(p.y, car.bmin.y, car.bmax.y), 0};
		if (fx::dot48(n, n) >= (int64_t)radius * radius) continue;
		q distance = normalise(n);
		if (!distance) {
			// Already inside after a fast step. Separate along the closest face.
			const q left = p.x - car.bmin.x, right = car.bmax.x - p.x;
			const q back = p.y - car.bmin.y, nose = car.bmax.y - p.y;
			const q side = fx::min(left, right), end = fx::min(back, nose);
			n = side < end ? V{left < right ? -ONE : ONE, 0, 0} : V{0, back < nose ? -ONE : ONE, 0};
			distance = -fx::min(side, end);
		}
		if (radius - distance <= depth) continue;
		depth = radius - distance;
		normal = rot(car, n);
		point = bike.fwd * y - normal * radius;
	}
	return depth > 0;
}

// CPhysical::ApplyMoveForce / ApplyTurnForce. World-space offset from
// the centre of mass. Limit the impulse before Q8.24 conversion.
void applyScriptForce(int id,const float* force,const float* offset) {
	auto* v=get(id);
	if (!v || v->held() || v->linked || v->playback || v->cls==CLS_TRAIN) return;
	auto& c=g_cars[id];
	if (!(c.h.mass>0)) return;
	for (int i=0;i<3;++i) if (!isfinite(force[i]) || !isfinite(offset[i])) return;
	V impulse,arm;
	for (int i=0;i<3;++i) {
		impulse[i]=fx::fromFloat(fmaxf(-2.f,fminf(2.f,force[i]/c.h.mass)));
		arm[i]=fx::fromFloat(fmaxf(-12.f,fminf(12.f,offset[i])));
	}
	// Large lever arms can exceed the range of a Q8.24 intermediate.
	const V torque=cross(arm,impulse);
	for (int i=0;i<3;++i) {
		const int64_t spin=c.turn[i]+((int64_t(torque[i])*c.k.kTurn)>>fx::SH);
		c.turn[i]=spin>F(.5) ? F(.5) : spin<-F(.5) ? -F(.5) : q(spin);
		// Do not slow an already fast axis when the force acts on another.
		const q limit=fx::max(F(5),fx::abs(c.move[i]));
		c.move[i]=fx::clamp(c.move[i]+impulse[i],-limit,limit);
		v->moveSpeed[i]=fx::toFloat(c.move[i]);
	}
	c.speedFwd=dot(c.move,c.fwd);
	v->speedFwd=fx::toFloat(c.speedFwd);
	c.fakePhysics=0;
	v->asleep=false;
}

// CTrain stays on the rails. Its sparse body spheres leave gaps along
// coaches, so test the other vehicle against the full track-aligned hull.
struct RailContact { V normal, point; q depth; };

static bool railContact(const Car& car, const Car& train, V delta, q margin, RailContact& hit) {
	hit.depth = 0;
	for (int i = 0; i < car.numSph; ++i) {
		const V offset = rot(car, car.sph[i]);
		const V p = unrot(train, delta + offset);
		const q radius = car.sphR[i] + margin;
		V n;
		for (int k = 0; k < 3; ++k)
			n[k] = p[k] - fx::clamp(p[k], train.bmin[k], train.bmax[k]);
		if (fx::dot48(n, n) >= int64_t(radius) * radius) continue;
		q distance = normalise(n);
		if (!distance) {
			// A fast step put the centre inside. Escape through the nearest face.
			q nearest = F(64);
			for (int k = 0; k < 3; ++k) {
				const q lo = p[k] - train.bmin[k], hi = train.bmax[k] - p[k];
				if (fx::min(lo, hi) >= nearest) continue;
				nearest = fx::min(lo, hi);
				n = {};
				n[k] = lo < hi ? -ONE : ONE;
			}
			distance = -nearest;
		}
		if (radius - distance <= hit.depth) continue;
		hit.depth = radius - distance;
		hit.normal = rot(train, n);
		hit.point = offset - hit.normal * car.sphR[i];
	}
	return hit.depth > 0;
}

static void collideTrain(Car& car, const Car& train, V delta) {
	RailContact hit;
	if (!railContact(car, train, delta, 0, hit)) return;
	contacts::recent.record(contacts::car(int(&car-g_cars)),contacts::car(int(&train-g_cars)));
	if (car.v.frozen || car.anchored) return;
	const V correction = hit.normal * hit.depth;
	for (int k = 0; k < 3; ++k) car.pos[k] += correction[k];
	const V cw = rot(car, car.com);
	const q vn = dot(speedAt(car, hit.point, cw) - train.move, hit.normal);
	if (vn < 0) {
		const q dv = mul(mul(-F(1.1), vn), massRel(car, hit.point - cw, hit.normal));
		applyForce(car, hit.normal * dv, hit.point, cw);
		if (dv > car.impactJ) { car.impactJ = dv; car.impactRel = hit.point; }
	}
	car.v.asleep = false;
	car.fakePhysics = 0;
	car.speedFwd = dot(car.move, car.fwd);
	publish(car);
}

bool carsTouching(int first,int second) {
	if (first==second || !get(first) || !get(second)) return false;
	const auto& a=g_cars[first];
	const auto& b=g_cars[second];
	if (!a.placed || !b.placed || a.v.noCollision || b.v.noCollision ||
	    !world::shareArea(a.v.area,b.v.area)) return false;
	if (contacts::recent.hit(contacts::car(first),contacts::car(second))) return true;
	V delta;
	if (!vehPairDelta(a.pos, b.pos, F(32), &delta)) return false;
	RailContact hit;
	if (a.v.cls == CLS_TRAIN) return railContact(b, a, -delta, F(.04), hit);
	if (b.v.cls == CLS_TRAIN) return railContact(a, b, delta, F(.04), hit);
	if (!a.numSph || !b.numSph) return false;
	V centres[NUM_SPH];
	vehRotateMany(&b.right, b.sph, centres, b.numSph);
	for (int i = 0; i < a.numSph; ++i) {
		const V base = delta + rot(a, a.sph[i]);
		if (vehSphereTouch(&base, a.sphR[i] + F(.04), centres, b.sphR, b.numSph) < b.numSph) return true;
	}
	return false;
}

// CPhysical::ApplyCollision, shared by sphere pairs and bicycle contacts.
void physPair(Car& A, Car& B) {
	const bool lockedA=A.v.frozen || A.anchored,lockedB=B.v.frozen || B.anchored;
	if (lockedA && lockedB) return;
	const bool rail = A.v.cls == CLS_TRAIN || B.v.cls == CLS_TRAIN;
	const q reach = A.radius + B.radius;
	const q limit = rail ? reach : F(12);
	V dAB;
	if (!vehPairBounds(A.pos, B.pos, fx::min(limit, reach), &dAB, reach)) return;
	// Most traffic pairs are already disjoint. Query CJ's range only
	// for overlapping bounds, after any earlier pair moved either car.
	if ((A.v.asleep || !inRange(A.v)) && (B.v.asleep || !inRange(B.v))) return;
	if (rail) {
		if (A.v.cls != CLS_TRAIN) collideTrain(A, B, dAB);
		else if (B.v.cls != CLS_TRAIN) collideTrain(B, A, -dAB);
		return;
	}
	// Bounding spheres can overlap without any body contact. Delay the
	// soft-float mass ratios and centre transforms until the first response.
	bool prepared = false;
	q rAB = 0, rBA = 0, ta = 0;
	V cwA{}, cwB{};
	auto resolve = [&](V n, q depth, V pa) {
		if (!prepared) {
			contacts::recent.record(contacts::car(int(&A-g_cars)),contacts::car(int(&B-g_cars)));
			// SET_CAR_HEAVY affects contact response without changing handling.cfg.
			const float ma = A.impactMass();
			const float mb = B.impactMass();
			float rab = ma / mb;
			rab = rab < 1.0f / 64.0f ? 1.0f / 64.0f : rab > 64.0f ? 64.0f : rab;
			rAB = fx::fromFloat(rab);
			rBA = fx::fromFloat(1.0f / rab);
			ta = lockedA ? 0 : lockedB ? ONE : fx::fromFloat(mb / (ma + mb));
			cwA = rot(A, A.com);
			cwB = rot(B, B.com);
			prepared = true;
		}
		const q shareA = mul(depth, ta);
		vehPairSeparate(A.pos, B.pos, &dAB, &n, shareA, depth - shareA);
		const V pb = pa + dAB;
		const V va = speedAt(A, pa, cwA), vb = speedAt(B, pb, cwB);
		const q vn = dot(va - vb, n);
		if (vn >= 0) return;
		const q kA = massRel(A, pa - cwA, n), kB = massRel(B, pb - cwB, n);
		// j / m_a and j / m_b of j = -1.1 vn / (1 / (m_a kA) + 1 / (m_b kB))
		const q bounce = mul(-F(1.1), vn);
		// A frozen body has zero inverse mass. Keep the reaction impulse
		// for damage on both cars, but move only the free body.
		const auto reaction = [](q change, q ratio) {
			const int64_t scaled = (int64_t(change) * ratio) >> fx::SH;
			return scaled > INT32_MAX ? INT32_MAX : q(scaled);
		};
		q dvA, dvB;
		if (lockedA) {
			dvB = mul(bounce, kB);
			dvA = reaction(dvB, rBA);
		} else if (lockedB) {
			dvA = mul(bounce, kA);
			dvB = reaction(dvA, rAB);
		} else {
			dvA = div(bounce, fx::inv(kA) + div(rAB, kB));
			dvB = div(bounce, div(rBA, kA) + fx::inv(kB));
		}
		if (!lockedA) applyForce(A, n * dvA, pa, cwA);
		if (!lockedB) applyForce(B, n * -dvB, pb, cwB);
		// CPhysical::ApplyFriction. Resolve sliding at the same contact
		// after the normal impulse. Bound by both effective mass and grip.
		if (A.v.cls==CLS_AUTOMOBILE && B.v.cls==CLS_AUTOMOBILE && fx::abs(vn)>F(.025)) {
			const V slip=speedAt(A,pa,cwA)-speedAt(B,pb,cwB);
			V tangent=slip-n*dot(slip,n);
			const q speed=normalise(tangent);
			if (speed>F(.01)) {
				const q invA=lockedA ? 0 : fx::inv(massRel(A,pa-cwA,tangent));
				const q invB=lockedB ? 0 : fx::inv(massRel(B,pb-cwB,tangent));
				const int64_t denom=invA+((int64_t(invB)*rAB)>>fx::SH);
				if (denom>0 && denom<=INT32_MAX) {
					const q drag=fx::min(mul(dvA,FRICTION),div(speed,q(denom)));
					if (!lockedA) applyForce(A,tangent*(-drag),pa,cwA);
					if (!lockedB) applyForce(B,tangent*mul(drag,rAB),pb,cwB);
				}
			}
		}
		if (dvA > A.impactJ) { A.impactJ = dvA; A.impactRel = pa; }
		if (dvB > B.impactJ) { B.impactJ = dvB; B.impactRel = pb; }
		A.v.asleep = B.v.asleep = false;
		A.fakePhysics = B.fakePhysics = 0;
	};
	const bool bikeA = A.v.type == vehdata::VEH_BMX;
	const bool bikeB = B.v.type == vehdata::VEH_BMX;
	if ((bikeA && B.v.type == vehdata::VEH_CAR) || (bikeB && A.v.type == vehdata::VEH_CAR)) {
		V normal, point;
		q depth;
		if (bikeCarContact(bikeA ? A : B, bikeA ? B : A, bikeA ? dAB : -dAB, normal, depth, point)) {
			if (bikeA) resolve(normal, depth, point);
			else resolve(-normal, depth, point - dAB + normal * depth);
			// physStep has already published the pre-contact pose. CJ and the
			// camera read this view immediately after the pair loop.
			for (Car* c : {&A, &B}) {
				if (c->v.frozen || c->anchored) continue;
				c->speedFwd = dot(c->move, c->fwd);
				for (int i = 0; i < 3; ++i) c->v.pos[i] = floatOf(c->pos[i]);
				fx::toFloat3(c->move, c->v.moveSpeed);
				c->v.speedFwd = fx::toFloat(c->speedFwd);
			}
			return;
		}
	}
	if (!A.numSph || !B.numSph) return;
	// resolve changes dAB but leaves both orientation matrices intact.
	V centres[NUM_SPH];
	vehRotateMany(&B.right, B.sph, centres, B.numSph);
	for (int i = 0; i < A.numSph; i++) {
		const V wa = rot(A, A.sph[i]);
		for (int k = 0; k < B.numSph; k++) {
			const V base = dAB + wa;
			k += vehSphereOverlap(&base, A.sphR[i], centres + k, B.sphR + k, B.numSph - k);
			if (k == B.numSph) break;
			V n = base - centres[k];
			const q rr = A.sphR[i] + B.sphR[k];
			const q d = normalise(n);
			if (!d) continue;
			const q depth = rr - d;
			resolve(n, depth, wa - n * A.sphR[i]);
		}
	}
}

// ---- CBike: upright + the visual lean ---------------------------------------------------
static __attribute__((noinline)) void bikeStabilise(Car& c) {
	if (c.v.status == STATUS_WRECKED || c.up.z < F(0.3)) return;
	// roll about the forward axis: right.z -> 0 (a + rotation about fwd lowers right.z)
	const q roll = c.right.z;
	const q rate = dot(c.turn, c.fwd);
	const q kp = c.numContact ? F(0.03) : F(0.006), kd = c.numContact ? F(0.35) : F(0.08);
	c.turn += c.fwd * (mul(roll, kp) - mul(rate, kd));
	// lean into the turn: v^2 / r against gravity, capped by MaxLean
	const q spd = fx::clamp(div(c.speedFwd, F(0.35)), 0, ONE);
	const q target = fx::clamp(mul(mul(-c.rawSteer, c.k.maxLean), spd), -c.k.maxLean, c.k.maxLean);
	c.lean += mul(target - c.lean, F(0.12));

	// CBike::ProcessControl. Apply pitch torque relative to the road at
	// the supporting axle. Never fake a wheel contact or rotate the mesh.
	if (c.v.status!=STATUS_PLAYER || c.v.handbrake || c.v.inWater || !c.pad.pitch) return;
	const bool back=c.pad.pitch>0;
	if (back ? c.gas<=0 : c.brake<=0) return;
	const int left=back ? vehmdl::WHEEL_RL : vehmdl::WHEEL_FL;
	const int right=back ? vehmdl::WHEEL_RR : vehmdl::WHEEL_FR;
	const int wheel=c.susp[left]<c.susp[right] ? left : right;
	if (c.susp[wheel]>=ONE || c.contactN[wheel].z<F(.6)) return;
	const q pitch=dot(c.fwd,c.contactN[wheel]);
	const q limit=back ? c.k.wheelieSin : c.k.stoppieSin;
	const q lift=fx::clamp(mul(c.speedFwd-F(.03),F(16)),0,ONE);
	if (!lift) return;
	const q error=mul(limit,lift)-pitch;
	const q desired=fx::clamp(mul(error,F(.18)),-F(.048),F(.048));
	const q torque=fx::clamp(mul(desired-dot(c.turn,c.right),F(.82)),-F(.04),F(.04));
	c.turn+=c.right*torque;
}

// ---- CVehicle::FlyingControl --------------------------------------------------------------
static q heightAboveCeiling(const Car& c) {
	const int32_t z = (int32_t)(c.pos[2] >> fx::SH);
	return z > CEILING_M ? fx::fromInt(z - CEILING_M > 120 ? 120 : z - CEILING_M) : -ONE;
}

static __attribute__((noinline)) void flyingControl(Car& c, bool heli, bool supported) {
	const Hand& k = c.k;
	Vehicle& v = c.v;
	const bool player = v.status == STATUS_PLAYER || v.temporary.ticks;
	const bool scriptedThrust=!player && !heli && v.scriptThrottle>=0;
	const V cw = rot(c, c.com);
	const V wind = { fx::fromFloat(-weather::g.windDir[0]), fx::fromFloat(-weather::g.windDir[1]), 0 };
	const V air = c.move + wind * k.windMult;
	const q accel = player ? fx::fromFloat(c.pad.accel - c.pad.brake) :
	                !heli && v.scriptThrottle>=0 ? fx::fromFloat(v.scriptThrottle) : 0;
	const q upDown = player ? fx::fromFloat(c.pad.pitch) : 0;
	const q lr = player ? fx::fromFloat(c.pad.steer) : 0;
	const q skidIn = player ? fx::fromFloat(c.pad.yaw) : 0;
	const q g8 = mul(F(0.008), TS);
	if (!heli) {
		// FLIGHTMODEL_PLANE
		const q steeringUpDown = -upDown;
		const V tailOffset = c.fwd * c.bmin.y;
		const q fwdSpeed = dot(air, c.fwd);
		bool anyWheel = false;
		for (int i = 0; i < 4; i++) anyWheel |= c.susp[i] < ONE;
		q thrust = 0;
		if (accel <= 0 && anyWheel) {
			if (accel != 0 && dot(c.fwd, c.move) < F(0.02)) thrust = mul(fx::min(accel - mul(fwdSpeed, F(7.76)), 0), k.thrust);
		} else {
			thrust = scriptedThrust ? mul(accel,k.thrust) : mul(mul(ONE + accel, k.thrust), F(0.5));
			if (fwdSpeed > 0 && k.thrustFallOff < ONE) {
				const q fo = k.thrustFallOff;
				const q falloff = fo < 0 ? mul(mul(fwdSpeed + fo, fwdSpeed + fo), F(3.0)) : mul(mul(fwdSpeed - fo, fwdSpeed - fo), F(0.65));
				thrust = mul(thrust, fx::max(ONE - falloff, 0));
			}
		}
		applyMove(c, c.fwd * mul(thrust, g8));
		const q sideSpeed = -dot(air, c.right);
		applyMove(c, c.right * mul(mul(mul(sideSpeed, fx::abs(sideSpeed)), k.sideSlip), TS));
		const q tailSide = -dot(speedAt(c, tailOffset, cw), c.right);
		const q yawT = mul(mul(mul(tailSide, fx::abs(tailSide)), k.yawStab) + mul(mul(fwdSpeed, k.yaw), skidIn), TS);
		applyTurnRaw(c, c.right * yawT, tailOffset + cw, cw);
		// Ease the digital roll input as the bank approaches vertical.
		const q rollInput=mul(lr,ONE-mul(F(.45),fx::min(ONE,fx::abs(c.right.z))));
		const q rollT = mul(mul(mul(k.roll, fwdSpeed), rollInput), TS);
		applyTurnRaw(c, c.right * rollT, c.up + cw, cw);
		V horiz = cross(c.fwd, V{ 0, 0, ONE });
		if (c.up.z <= 0) horiz = -horiz;
		const q rollSide = c.right.z > 0 ? -ONE : ONE;
		q rst = mul(mul(ONE - fx::abs(c.fwd.z), ONE - dot(horiz, c.right)), rollSide);
		rst = mul(mul(mul(rst, k.rollStab), TS), F(0.5));
		applyTurnRaw(c, c.right * rst, c.up + cw, cw);
		const q tailUp = -dot(speedAt(c, tailOffset, cw), c.up);
		const q pitchT = mul(mul(mul(tailUp, fx::abs(tailUp)), k.pitchStab) + mul(mul(fwdSpeed, k.pitch), steeringUpDown), TS);
		applyTurnRaw(c, c.up * pitchT, tailOffset + cw, cw);
		const q airLen = fx::max(F(0.01), fx::len(air));
		const q attack = -fx::asin(fx::clamp(div(dot(air, c.up), airLen), -ONE, ONE));
		const q travel=fx::fromFloat(v.retraction());
		const q formLift = mul(k.formLift,k.gearDownL+mul(ONE-k.gearDownL,travel));
		q lift = mul(mul(mul(attack, k.attackLift) + formLift, TS), mul(fwdSpeed, fwdSpeed));
		if (!anyWheel && !supported && c.up.z>0) {
			const q scale=vehPlaneLiftScale(fwdSpeed,attack);
			if (lift>0) lift=mul(lift,scale);
			// A stalled upright aircraft pitches down and regains authority
			// progressively as airspeed returns. Avoid a nose-over on the runway.
			if (scale<ONE && c.fwd.z>-F(.5))
				c.turn-=c.right*mul(ONE-scale,F(.00035));
		}
		if (lift > g8) {
			const q hc = heightAboveCeiling(c);
			if (hc > 0) lift = mul(fx::max(0, ONE - mul(hc, F(0.02))), g8);
		}
		applyMove(c, c.up * lift);
	} else {
		// FLIGHTMODEL_HELI
		c.move *= k.moveResTS;
		const V thrustDir = c.up;
		q thrustAxis = dot(air, thrustDir);
		if (thrustAxis > 0) thrustAxis *= 2;
		applyMove(c, V{ 0, 0, mul(F(0.5) - c.move.z, g8) });   // hover compensation
		const q extra=accel>0 ? (accel*v.heliBoost)/100 : 0;
		q rotor = mul(accel+extra, k.thrust) + F(0.45) - mul(thrustAxis, k.thrustFallOff);
		const q hc = heightAboveCeiling(c);
		if (hc > 0) rotor = div(rotor * 10, hc + fx::fromInt(10));
		applyMove(c, thrustDir * mul(rotor, g8));
		q pitchLevel;
		if (c.up.z <= 0) {
			const q rr = c.right.z < 0 ? k.formLift : -k.formLift;
			applyTurnRaw(c, c.up * mul(mul(rr, k.attackLift), TS), c.right + cw, cw);
			pitchLevel = mul(c.fwd.z < 0 ? k.formLift : -k.formLift, k.attackLift);
		} else {
			V wtu = V{ 0, 0, ONE } + V{ fx::fromFloat(weather::g.windDir[0]), fx::fromFloat(weather::g.windDir[1]), 0 } * k.windMult;
			normalise(wtu);
			const q rollTilt = fx::clamp(dot(wtu, c.right), -k.formLift, k.formLift);
			applyTurnRaw(c, c.up * -mul(mul(rollTilt, k.attackLift), TS), c.right + cw, cw);
			const q pitchTilt = fx::clamp(dot(wtu, c.fwd), -k.formLift, k.formLift);
			pitchLevel = -mul(pitchTilt, k.attackLift);
		}
		applyTurnRaw(c, c.up * mul(pitchLevel, TS), c.fwd + cw, cw);
		const q pitchInput = v.heliStable ? upDown/3 : upDown;
		const q rollInput = v.heliStable ? lr/3 : lr;
		applyTurnRaw(c, c.up * mul(mul(pitchInput, k.pitch), TS), c.fwd + cw, cw);
		applyTurnRaw(c, c.up * mul(mul(-rollInput, k.roll), TS), c.right + cw, cw);
		if (v.heliStable && c.up.z>0) {
			c.turn.x-=c.turn.x/6;
			c.turn.y-=c.turn.y/6;
		}
		const q sideSpeed = -dot(air, c.right);
		applyMove(c, c.right * mul(mul(mul(sideSpeed, fx::abs(sideSpeed)), k.sideSlip), TS));
		const q yawStabT = mul(mul(mul(sideSpeed, fx::abs(sideSpeed)), k.yawStab) + mul(skidIn, k.yaw), TS);
		applyTurnRaw(c, c.right * yawStabT, -c.fwd + cw, cw);
		applyTurnRaw(c, c.fwd * mul(mul(skidIn, k.yaw), TS), c.right + cw, cw);
	}
	// resistance
	V local = unrot(c, c.turn);
	const q moveLen = fx::len(c.move);
	const q dampExp = heli ? moveLen + ONE : moveLen * 2;
	V dampDelta = { 0, 0, 0 };
	for (int i = 0; i < 3; i++) {
		if (k.speedRes[i] <= 0) {
			local[i] = mul(local[i], fx::exp(mul(dampExp, k.lnTurnRes[i])));
		} else {
			const q base = ONE + mul(mul(local[i], local[i]), k.speedRes[i]);
			const q e = fx::exp(k.lnTurnRes[i] - mul(TS, fx::ln(base)));
			dampDelta[i] = mul(e, local[i]) - local[i];
		}
	}
	c.turn = rot(c, local);
	dampDelta *= dampExp;
	if (dampDelta.x) applyTurnRaw(c, c.fwd * -dampDelta.x, c.up + cw, cw);
	if (dampDelta.y) applyTurnRaw(c, c.up * -dampDelta.y, c.right + cw, cw);
	if (dampDelta.z) applyTurnRaw(c, c.right * -dampDelta.z, c.fwd + cw, cw);
	const q ms = fx::len(c.move);
	if (ms > F(1.5)) c.move *= div(F(1.5), ms);
	const q ts = fx::len(c.turn);
	if (ts > F(0.2)) c.turn *= div(F(0.2), ts);
}

// ---- CBoat: mod_Buoyancy + CVehicle::ProcessBoatControl (reduced) -----------------------
static __attribute__((noinline)) void boatControl(Car& c) {
	Vehicle& v = c.v;
	const Hand& k = c.k;
	V cw = rot(c, c.com);
	const q W = mul(c.bmax.x - c.bmin.x, F(0.35));
	const q y0 = mul(c.bmin.y, F(0.75)), y1 = mul(c.bmax.y, F(0.75));
	const q zk = c.bmin.z + F(0.1);
	const q hull = fx::max(mul(c.bmax.z - c.bmin.z, F(0.6)), F(0.4));
	const V samples[6] = { { -W, y0, zk }, { W, y0, zk }, { -W, 0, zk }, { W, 0, zk }, { -W, y1, zk }, { W, y1, zk } };
	q total = 0;
	V turnPoint = { 0, 0, 0 };
	int wet = 0;
	for (const V& s : samples) {
		const V rel = rot(c, s);
		int32_t w[3];
		cuOf(c, rel, w);
		int32_t wz;
		if (!water::levelCu(w[0], w[1], wz)) continue;
		const q depth = fx::clamp(fromCu(wz - w[2]), 0, hull);
		if (depth <= 0) continue;
		const q b = mul(depth, k.buoy);
		applyForce(c, V{ 0, 0, b }, rel, cw);
		total += b;
		turnPoint += rel;
		wet++;
	}
	c.immersion = wet * ONE / 6;
	v.inWater = wet > 0;
	if (!wet) return;
	turnPoint = turnPoint * (ONE / wet);
	const q imm = c.immersion;
	// water resistance (tBoatHandlingData MoveRes / TurnRes, the keel against sideways drift)
	V lv = unrot(c, c.move);
	lv.x = mul(lv.x, ONE - mul(F(0.08), imm));
	lv.y = mul(lv.y, ONE - mul(ONE - k.boatMoveRes[1], imm));
	lv.y -= mul(mul(mul(lv.y, fx::abs(lv.y)), F(0.004)), imm);
	lv.z = mul(lv.z, ONE - mul(F(0.06), imm));
	c.move = rot(c, lv);
	V lt = unrot(c, c.turn);
	for (int i = 0; i < 3; i++) lt[i] = mul(lt[i], ONE - mul(ONE - k.boatTurnRes[i], imm * 2) - mul(F(0.02), imm));
	c.turn = rot(c, lt);
	const bool onWater = total > mul(F(0.0008), TS);
	// aquaplane: the hull lifts at speed
	if (onWater && c.up.z > 0 && c.gas > F(0.05)) {
		q f = mul(mul(mul(fx::len2(c.move), k.aqForce), TS), mul(total, F(0.5)));
		f = mul(f, c.gas);
		f = fx::min(f, mul(mul(TS, k.aqLimit), F(1.0 / 125.0)));
		const V u = c.up * f;
		applyMove(c, u);
		applyTurn(c, u, turnPoint - c.fwd * k.aqOffset, cw);
	}
	if (c.up.z <= -F(0.6)) return;
	// thrust / rudder at the propeller
	q traction = ONE;
	if (v.status == STATUS_PLAYER) {
		q tl = mul(dot(c.move, c.fwd), k.tractionBias);
		if (v.handbrake) tl = mul(tl, F(0.5));
		traction = fx::clamp(ONE - tl, 0, ONE);
	}
	const q steerChange = -mul(traction, c.steer);
	const q ss = fx::sin(steerChange), sc = fx::cos(steerChange);
	const V tpl = { 0, mul(c.bmin.y, k.thrustY), mul(c.bmin.z, k.thrustZ) };
	const V tp = rot(c, tpl);
	int32_t tw[3], twz;
	cuOf(c, tp, tw);
	if (!water::levelCu(tw[0], tw[1], twz)) return;
	const q tz = fromCu(tw[2]) - F(0.5), wz = fromCu(twz);
	if (tz >= wz) return;
	// (the reduced hull floats higher than mod_Buoyancy's: keep the prop's bite)
	const q thrustDepth = fx::clamp(mul(wz - tz, wz - tz), F(0.6), ONE);
	const q gasAbs = fx::abs(c.gas);
	const bool slowing = gasAbs < F(0.5);
	if (gasAbs >= F(0.01)) {
		V f = rot(c, V{ -ss, sc, -fx::abs(c.steer) }) * mul(mul(mul(thrustDepth, c.gas), F(40.0)), k.engineAccel);
		if (f.z > F(0.2)) f.z = mul(F(1.2) - f.z, F(1.2) - f.z) + F(0.2);
		f *= TS;
		applyMove(c, f);
		applyTurn(c, f, tp - c.up * k.thrustAppZ, cw);
		const q side = mul(-dot(f, c.right), fx::fromFloat(c.h.tractionMult));
		applyTurn(c, c.right * side, c.up, cw);
	}
	if (slowing) {
		// fTractionLoss is a force in the original (ApplyMoveForce divides it by the mass)
		q tl = mul(mul(dot(c.move, c.fwd), k.tractionLoss), fx::fromFloat(1.0f / c.h.mass));
		tl = fx::min(tl, div(F(0.01), k.kTurn));
		if (gasAbs > F(0.01)) tl = mul(mul(tl, F(0.55) - gasAbs), v.status == STATUS_PLAYER ? F(2.6) : F(5.0));
		if ((c.gas < 0 && tl > 0) || (c.gas > 0 && tl < 0)) tl = -tl;
		const V u = rot(c, V{ -ss, 0, 0 }) * mul(mul(tl, thrustDepth), TS);
		applyMove(c, u);
		applyTurn(c, u, tp, cw);
		const V t = c.right * mul(mul(div(TS, fx::max(traction, F(0.05))), mul(tl, ss)), -F(0.75));
		applyTurn(c, t, c.up, cw);
	}
}

// ---- step -------------------------------------------------------------------------------
// CTrain::ProcessControl. A sustained lateral overload sends the consist
// off the rails. Compare v^2 * curvature using a 30 m chord to suppress
// quantisation noise on straight track.
static void checkCurve(Car& c) {
	if (fabsf(c.trackSpeed)<.44f) { c.curveTicks=0; return; }
	float a[3],b[3],p[3];
	trackPoint(c.track,c.trackDist-15.f,a);
	trackPoint(c.track,c.trackDist+15.f,b);
	trackPoint(c.track,c.trackDist,p);
	const float bend=(a[0]+b[0]-2*p[0])*fx::toFloat(c.right.x)+
	                 (a[1]+b[1]-2*p[1])*fx::toFloat(c.right.y);
	if (fabsf(bend)*c.trackSpeed*c.trackSpeed*2500.f<6.f*225.f) { c.curveTicks=0; return; }
	if (++c.curveTicks<4) return;
	const int head=int(&c-g_cars);
	for (auto& part:g_cars) {
		if (&part!=&c && (part.v.status==STATUS_FREE || part.locomotive!=head+1)) continue;
		part.derailed=true;
		part.stationWait=0;
		part.train.cruising=false;
		part.v.engineOn=false;
		part.v.asleep=false;
		part.numContact=0;
		part.speedFwd=fx::fromFloat(c.trackSpeed);
		part.move=part.fwd*part.speedFwd+part.right*(bend>0 ? -F(.065) : F(.065));
		part.turn=part.fwd*(bend>0 ? -F(.025) : F(.025));
		part.trackSpeed=0;
	}
}

static void slideTrain(Car& c) {
	// Each coach preserves its own tangent, then slides and rolls to rest.
	// Never integrate a blind fall when the ground sector is absent.
	const V step=c.turn*TS;
	vehTurnAxes(&c.right,&step);
	reorthogonalise(c);
	c.move*=F(.967);
	c.turn*=F(.96);
	c.move.z=0;
	c.numContact=0;
	const V zero{};
	vehMovePosition(c.pos,&c.move,&zero,TS);
	if (inRange(c.v) && col::available()) {
		col::Hit hit{};
		const float z=floatOf(c.pos[2]);
		if (col::groundAt(floatOf(c.pos[0]),floatOf(c.pos[1]),z+1,z-5,hit)) {
			const q bottom=fx::min(mul(c.bmin.x,c.right.z),mul(c.bmax.x,c.right.z))+
			               fx::min(mul(c.bmin.z,c.up.z),mul(c.bmax.z,c.up.z));
			c.pos[2]=wpOf(hit.z-fx::toFloat(bottom));
			c.numContact=2;
		}
	}
	c.speedFwd=dot(c.move,c.fwd);
	if (vehBelowLimits(&c.move,F(.003),F(.001))) {
		c.speedFwd=0;
		c.move=c.turn={};
		c.v.asleep=true;
	}
}

static __attribute__((noinline)) void trainStep(Car& c) {
	if (c.track<0) return;
	if (c.derailed) { slideTrain(c); return; }
	Vehicle& v=c.v;
	if (c.locomotive) {
		const auto& head=g_cars[c.locomotive-1];
		if (head.track<0 || !head.placed) return;
		c.track=head.track;
		c.trackSpeed=head.trackSpeed;
		c.trackDist=head.trackDist+coachOffset(c);
	} else {
		const float accel=fminf(.003f,fmaxf(.0005f,c.h.engineAccel*2.5f));
		if (c.stationWait) {
			--c.stationWait;
			c.trackSpeed=0;
		} else {
			if (v.status==STATUS_PLAYER && v.engineOn)
				c.trackSpeed+=(c.pad.accel-c.pad.brake)*accel;
			else if (c.ambientTrain && v.engineOn)
				c.trackSpeed+=fmaxf(-accel,fminf(accel,.28f-c.trackSpeed));
			else if (c.train.cruising && v.engineOn)
				c.trackSpeed=c.train.step(c.trackSpeed,accel);
			else c.trackSpeed*=fmaxf(0.f,1.f-.003f*scm_host::rules().railResistance);
			const float maxV=fminf(1.f,fmaxf(c.h.maxVelocity,.3f));
			c.trackSpeed=fminf(maxV,fmaxf(-maxV,c.trackSpeed));
			const bool forward=c.train.reverse==(c.trackSpeed<0);
			if (c.stationStops && !c.track && c.trackSpeed!=0) {
				bool allowed;
				const int cities=c.ambientTrain ? 2 : scm_host::host().getIntStat(181);
				const float d=nextStation(c.trackDist,forward,cities,true,allowed);
				if (allowed) {
					const float gap=wrapRail(forward ? d-c.trackDist : c.trackDist-d,s_tracks[0].length);
					c.trackSpeed=scm::TrainControl::approach(c.trackSpeed,gap);
					if (gap<=fabsf(c.trackSpeed)*(50.f/60.f)+.011f) {
						c.trackDist=d;
						c.trackSpeed=0;
						c.stationWait=120;
					}
				}
			}
			c.trackDist+=(c.train.reverse ? -c.trackSpeed : c.trackSpeed)*(50.f/60.f);
		}
	}
	trainPose(c);
	c.speedFwd=fx::fromFloat(c.trackSpeed);
	c.move=c.fwd*c.speedFwd;
	c.gas = fx::fromFloat(c.pad.accel);
	c.brake = fx::fromFloat(c.pad.brake);
	c.numContact = 4;
	if (!c.locomotive) checkCurve(c);
	for (int i = 0; i < 4; i++) {
		c.wheelSpin[i] = div(c.speedFwd, c.wheelR[0] ? c.wheelR[0] : F(0.5));
		c.wheelRot[i] += mul(c.wheelSpin[i], TS);
	}
}

static __attribute__((noinline)) void integrateSpin(Car& c, V cw, V w) {
	// CPhysical::ApplyTurnSpeed. Rotate about the actual centre of mass.
	// Bound pathological multi-contact impulses before the Q24 square.
	for (int i=0;i<3;++i) w[i]=fx::clamp(w[i],-ONE,ONE);
	const q scale=fx::inv(ONE+(dot(w,w)>>2));
	vehSpinAxes(&c.right,&w,scale);
	reorthogonalise(c);
	const V correction=cw-rot(c,c.com);
	vehMovePosition(c.pos,&c.move,&correction,TS);
}

static inline void integrateMotion(Car& c, V cw) {
	// ApplyMoveSpeed + ApplyTurnSpeed
	const V w = c.turn * TS;
	if (fx::abs(w.x)>F(.04) || fx::abs(w.y)>F(.04) || fx::abs(w.z)>F(.04)) {
		integrateSpin(c,cw,w);
		return;
	}
	const V correction = cross(w, -cw);
	vehMovePosition(c.pos, &c.move, &correction, TS);
	vehTurnAxes(&c.right, &w);
	reorthogonalise(c);
}

// Keep train, aircraft and boat helpers out of the common ITCM path.
ITCM_CODE void physStep(Car& c) {
	Vehicle& v = c.v;
	c.impactJ = 0;
	if (v.mods.engineBroken) v.engineOn=false;
	const bool supported=v.bodySupported;
	v.bodySupported=false;
	if (v.cls == CLS_TRAIN) {
		if (v.status == STATUS_PLAYER || v.npcDriver || v.scriptDriver) controlInputs(c);
		trainStep(c);
		publish(c);
		return;
	}
	// Collision-free scripted motion retains momentum but skips gravity and contacts.
	if (v.noCollision) {
		c.numContact=c.driveOnGround=0;
		for (auto& count:c.wheelCounts) count=0;
		v.inWater=false;
		integrateMotion(c,rot(c,c.com));
		c.speedFwd=dot(c.move,c.fwd);
		publish(c);
		return;
	}
	if (v.status == STATUS_PLAYER || v.npcDriver || v.scriptDriver) controlInputs(c);
	else controlsIdle(c);
	if (v.cls==CLS_PLANE && v.status==STATUS_PHYSICS && v.scriptThrottle>=0 && v.engineOn) {
		c.gas=fx::fromFloat(v.scriptThrottle);
		c.brake=0;
		v.handbrake=false;
	}
	if (!v.engineOn) c.gas = 0;
	// broad phase once for the whole step: the box swept by the body this step
	{
		int32_t bounds[6];
		vehSweptBounds(c.pos, &c.move, c.radius, bounds);
		col::focus(bounds, bounds + 3, int(&c - g_cars));
	}
	// CPhysical::ApplyGravity
	c.move.z -= mul(GRAVITY, TS);
	const bool wheels = v.cls != CLS_BOAT;
	V cw = rot(c, c.com);
	V cp[4], cs[4];
	c.numContact = 0;
	c.driveOnGround = 0;
	c.speedFwd = dot(c.move, c.fwd);
	if (wheels) {
		const u32 tq = timing::ticks();
		if (v.cls==CLS_AUTOMOBILE && (v.mods.hydraulics() || c.hydraulicState || c.hopHeld || c.hopCooldown))
			hydraulicStep(c);
		castWheels(c);
		g_colTicks += timing::ticks() - tq;
		processSuspension(c, cw, cp);
		// contact points / speeds for the tyres
		for (int i = 0; i < 4; i++) {
			if (c.susp[i] >= ONE) cp[i] = rot(c, c.lineEnd[i]);
			cs[i] = speedAt(c, cp[i], cw);
		}
		c.speedFwd = dot(c.move, c.fwd);
		const q brake = mul(mul(c.k.brakeDecel, c.brake), TS);
		const char dt = c.k.drive;
		for (int i = 0; i < 4; i++) {
			if (c.susp[i] >= ONE) {
				c.wheelCounts[i] = fx::max(c.wheelCounts[i] - TS, 0);
				if (c.wheelCounts[i] <= 0) continue;
			} else {
				c.wheelCounts[i] = fx::fromInt(4);
			}
			c.numContact++;
			const bool front = i == vehmdl::WHEEL_FL || i == vehmdl::WHEEL_FR;
			if (dt == '4' || (dt == 'F' && front) || (dt == 'R' && !front)) c.driveOnGround++;
		}
		// aircraft wheels roll free: thrust comes from the props / rotor
		const bool driven = v.cls == CLS_AUTOMOBILE || v.cls == CLS_BIKE;
		q accel = v.engineOn && driven ? driveAccel(c, c.gas, c.speedFwd) : 0;
		// AI throttle is normally 0.35. A taxi bonus preserves installed charges.
		if (accel>0 && c.speedFwd>F(.05) && c.gas>(v.status==STATUS_PLAYER ? F(.95) : F(.25))) {
			const bool taxi=scm::CarMods::taxi(v.modelId) && (scm_host::rules().taxiNitro || taxi::fares() >= 50);
			if (v.mods.boost(taxi)) accel+=accel/3;
		}
		const q traction = (v.npcDriver || v.scriptDriver) && v.status != STATUS_PLAYER
		                 ? mul(c.k.traction, c.aiTraction) : c.k.traction;
		q steerAngle = ONE;
		if (c.steer && c.speedFwd > F(0.01) && v.status == STATUS_PLAYER && v.cls != CLS_BIKE &&
		    (c.wheelCounts[vehmdl::WHEEL_FL] > 0 || c.wheelCounts[vehmdl::WHEEL_RL] > 0)) {
			const q sr = dot(c.move, c.right);
			q sa = fx::min(div(mul(F(4.5 * 16.0), traction), mul(c.speedFwd, c.speedFwd)), ONE);
			sa = div(fx::asin(sa), c.k.steerLock);
			if ((c.steer < 0 && sr > F(0.05)) || (c.steer > 0 && sr < -F(0.05)) || v.handbrake || sa > ONE) sa = ONE;
			steerAngle = sa;
		}
		q steer = mul(c.steer, steerAngle);
		if (v.cls==CLS_AUTOMOBILE && v.burst && c.numContact && fx::abs(c.speedFwd)>F(.02)) {
			// Only loaded flats drag. Opposite front flats cancel the steering pull.
			int flats=0, pull=0;
			for (int i=0;i<4;++i) if ((v.burst & (1<<i)) && c.wheelCounts[i]>0) {
				++flats;
				pull+=(i==vehmdl::WHEEL_FL)-(i==vehmdl::WHEEL_FR);
			}
			steer+=pull*F(.025);
			const q drag=mul(c.speedFwd,flats*F(.003));
			c.move.x-=mul(c.fwd.x,drag);
			c.move.y-=mul(c.fwd.y,drag);
		}
		wheelPair(c, vehmdl::WHEEL_FL, vehmdl::WHEEL_FR, steer, cs, cp, cw, traction, accel, brake, true);
		wheelPair(c, vehmdl::WHEEL_RL, vehmdl::WHEEL_RR, 0, cs, cp, cw, traction, accel, brake, false);
		// wheel spin (drawing + audio) and the skidmarks
		v.skid = 0.0f;
		const q sideSpeed = fx::abs(dot(c.move, c.right));
		for (int i = 0; i < 4; i++) {
			const bool front = i == vehmdl::WHEEL_FL || i == vehmdl::WHEEL_FR;
			const q r = c.wheelR[front ? 0 : 1] > F(0.05) ? c.wheelR[front ? 0 : 1] : F(0.35);
			const bool driveW = driven && (dt == '4' || (dt == 'F' && front) || (dt == 'R' && !front));
			if (c.wheelState[i] == WHEEL_FIXED) c.wheelSpin[i] = 0;
			else if (c.wheelState[i] == WHEEL_SPINNING || (c.wheelCounts[i] <= 0 && driveW && c.gas != 0))
				c.wheelSpin[i] += mul(mul(c.gas, F(0.6)) - c.wheelSpin[i], F(0.1));
			else if (c.wheelCounts[i] > 0) c.wheelSpin[i] = div(dot(cs[i], c.fwd), r);
			else c.wheelSpin[i] = mul(c.wheelSpin[i], F(0.95));
			c.wheelRot[i] += mul(c.wheelSpin[i], TS);
			if (c.wheelRot[i] > F(6.2831853)) c.wheelRot[i] -= F(6.2831853);
			if (c.wheelRot[i] < -F(6.2831853)) c.wheelRot[i] += F(6.2831853);
			const bool skidding = c.susp[i] < ONE && c.wheelState[i] != WHEEL_NORMAL;
			const bool audible = skidding &&
			    ((c.wheelState[i] == WHEEL_FIXED && (c.brake > F(0.3) || v.handbrake)) ||
			     (c.slip[i] > F(0.2) && sideSpeed > F(0.08)) ||
			     (c.wheelState[i] == WHEEL_SPINNING && fx::abs(c.speedFwd) < F(0.03) && c.gas > F(0.5)));
			if (audible && (v.status == STATUS_PLAYER || fx::abs(c.speedFwd) > F(0.03)))
				v.skid += fminf(fx::toFloat(c.slip[i]) + 0.3f, 1.5f);
			// CVehicle::AddSingleWheelParticles -> CSkidmarks::RegisterOne
			// A sideways drift can leave a trail even at zero forward speed.
			// Forced marks do not trigger tyre squeal or paint airborne wheels.
			const bool drift=skidding && sideSpeed>F(.06) && c.slip[i]>F(.12);
			const q speed=fx::max(fx::abs(c.speedFwd),sideSpeed);
			if (c.susp[i]<ONE && ((v.mods.forceSkids && speed>F(.003)) ||
			    ((drift || audible) && speed>F(.03)))) {
				const int vid = (int)(&c - g_cars);
				const float x = floatOf(c.pos[0] + c.contactRel[i].x), y = floatOf(c.pos[1] + c.contactRel[i].y),
				            z = floatOf(c.pos[2] + c.contactRel[i].z);
				const uint8_t sk = vehdata::skidmark(c.surf[i]);
				skid::registerOne((uint32_t)(vid * 4 + i), x, y, z, fx::toFloat(c.fwd.x), fx::toFloat(c.fwd.y),
				                  v.cls == CLS_BIKE ? 0.18f : fx::toFloat(r) * 0.6f, (skid::Type)(sk < 3 ? sk : 0));
			}
		}
	}
	if (v.cls == CLS_BOAT) {
		boatControl(c);
		c.speedFwd = dot(c.move, c.fwd);
		for (int i = 0; i < 4; i++) c.susp[i] = ONE;
	}
	// CHeli rotor / CPlane propeller
	if (v.cls == CLS_HELI || v.cls == CLS_PLANE || (v.cls == CLS_BOAT && c.k.fly)) {   // + the Skimmer
		const bool heli = v.cls == CLS_HELI;
		const q full = heli ? HELI_ROTOR_FULL : F(0.3);
		const q want = v.engineOn ? (heli ? full : mul(full, F(0.6) + mul(F(0.4), fx::clamp(c.gas, 0, ONE)))) : 0;
		c.rotorSpeed += fx::clamp(want - c.rotorSpeed, -F(0.0008), F(heli ? 0.0012 : 0.004));
		c.rotorAngle += mul(c.rotorSpeed, F(heli ? 6.0 : 9.0));
		if (c.rotorAngle > F(6.2831853)) c.rotorAngle -= F(6.2831853);
		v.rotor = fx::toFloat(div(c.rotorSpeed, full));
		if (c.k.fly && v.status != STATUS_WRECKED && (heli ? c.rotorSpeed >= mul(full, F(0.95)) : v.engineOn))
			flyingControl(c, heli, supported);
	}
	// CPhysical::ApplyAirResistance (boats: the water handles it)
	if (v.cls != CLS_BOAT || !v.inWater) {
		q sp = mul(fx::len(c.move), c.k.airRes);
		if (v.mods.dragDelta) sp=mul(sp,(256+v.mods.dragDelta) << (fx::SH-8));
		c.move *= ONE - fx::min(ONE,mul(sp, TS));
	}
	c.turn *= F(0.99);
	if (v.cls == CLS_BIKE) bikeStabilise(c);
	integrateMotion(c,cw);
	{
		const u32 tq = timing::ticks();
		collideWorld(c);
		if (v.cls==CLS_PLANE && v.bodySupported && v.gearTravel>=Vehicle::gearTicks/2 &&
		    c.up.z>F(.5) && !v.bellyCooldown) {
			const q skid=fx::abs(dot(c.move,c.fwd));
			if (skid>F(.1) || c.impactJ>F(.03)) {
				// Feed the usual proof, collision damage and event pipeline.
				if (!c.impactJ) c.impactRel=c.up*c.bmin.z;
				c.impactJ+=fx::min(F(.09),F(.02)+mul(skid,F(.08)));
				c.move*=F(.92);
				v.bellyCooldown=45;
			}
		}
		g_colTicks += timing::ticks() - tq;
	}
	col::unfocus();
	// cars in deep water drown (no buoyancy): they sink, slow down and stall
	if (v.cls != CLS_BOAT) {
		int32_t pc[3], wz;
		cuOf(c, rot(c, c.com), pc);
		v.inWater = water::levelCu(pc[0], pc[1], wz) && wz > pc[2] + 64;
		if (v.inWater) {
			c.move *= F(0.95);
			c.turn *= F(0.95);
			c.move.z += mul(GRAVITY, F(0.6));
			if (v.cls != CLS_HELI && v.cls != CLS_PLANE && !(v.rules.flags & scm::EntityRules::Watertight)) v.engineOn = false;
		}
	}
	// fake physics: a resting vehicle without a driver stops being simulated
	const bool resting = v.cls == CLS_BOAT ? v.inWater : c.numContact >= 3;
	if (v.status != STATUS_PLAYER && !v.npcDriver && !v.scriptDriver && resting &&
	    c.impactJ <= 0 && c.rotorSpeed <= 0 && vehBelowLimits(&c.move, F(0.005), F(0.0015))) {
		if (++c.fakePhysics > 10 && v.cls != CLS_BOAT) {
			v.asleep = true;
			c.move = c.turn = V{ 0, 0, 0 };
		}
	} else {
		c.fakePhysics = 0;
	}
	publish(c);
	// upside down: CVehicle damage drain, then the fire
	if (v.up[2] < 0.3f && fx::dot48(c.move, c.move) < (int64_t)F(0.02) * F(0.02) && v.status != STATUS_WRECKED && v.cls != CLS_BIKE &&
	    (v.status == STATUS_PLAYER || !(v.rules.flags & scm::EntityRules::NoRolloverDamage)) &&
	    scm_host::rules().allowsCar(v.rules, scm::EntityRules::Collision))
		v.health -= 4.0f * (50.0f / 60.0f);
	vehicleDamage(c);
}

}
