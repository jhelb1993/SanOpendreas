#include "game/contact_log.h"
#include "game/road_props.h"
#include "game/collision.h"
#ifndef ARM9
#include "game/server_collision.h"
#endif

#include <math.h>
#include <string.h>

#include "backend/math.h"
#include "backend/perf.h"
#include "engine/types.h"
#include "game/collision_internal.h"
#include "game/collision_types.h"
#include "game/player.h"
#include "game/world.h"
#include "game/scm_host.h"
#include "mem/mem.h"
#include "platform/collision_source.h"
#include "platform/frame_clock.h"
#include "platform/log.h"

namespace col {

using namespace mem::budget;
using namespace internal;

// cu = collision units, 1/128 m (the record vertices); positions here are
// SA world or model space in cu, int32.
static constexpr int32_t GATHER_M = 14;      // near list: volumes within this of the player
static constexpr int32_t STREAM_M = 48;      // records streamed within this
static constexpr int MAX_WANTS = 8;
static constexpr u32 UPDATE_US = 1500;       // streaming per in-game frame
static constexpr u32 PRELOAD_US = 8000;      // per loading-screen slice
static constexpr u32 PRELOAD_MAX_VBLANKS = 300;
static constexpr uint32_t GATHER_FRAMES = 8; // near list rebuild period

struct Ref { Model* data; uint32_t lastUse; };

static inline bool aabbHit(const Near& n, const int32_t lo[3], const int32_t hi[3]) {
#ifdef ARM9
	return colOverlap32(n.lo, n.hi, lo, hi);
#else
	return lo[0] <= n.hi[0] && hi[0] >= n.lo[0] && lo[1] <= n.hi[1] && hi[1] >= n.lo[1] && lo[2] <= n.hi[2] &&
	       hi[2] >= n.lo[2];
#endif
}

struct Want { uint16_t model; int32_t key; };

static ModelIndex* s_index;
static Ref* s_refs;
static int s_numModels;
static uint16_t s_resident = UINT16_MAX;
static bool s_drivingWindow;
static Near s_near[COL_NEAR_MAX];
static int s_numNear;
static Want s_want[MAX_WANTS];
static int s_numWant;
static uint32_t s_frame, s_bytes;
enum class Preload { Pending, Streaming, Done };
static Preload s_preload = Preload::Pending;
static u32 s_preloadT0;
static u32 s_queryUs, s_pushUs, s_faceTests;
static uint32_t s_gatherFrame;
static float s_gatherX, s_gatherY, s_gatherZ;
static bool s_nearDirty = true;
static Stats s_stats;
static world::SectorView s_sv[WORLD_SECTOR_SLOTS + scm::ObjectPool::Capacity];

const Stats& stats() { return s_stats; }
const Model* residentModel(uint16_t model) {
	return s_refs && model < s_numModels ? s_refs[model].data : nullptr;
}
const Near* nearInstances(int& count) {
	count = s_numNear;
	return s_index ? s_near : nullptr;
}
void debugFaceCount(uint16_t count) { s_stats.debugFaces = count; }
bool available() { return s_index != nullptr; }
bool pending() { return s_stats.missing != 0 || world::sectorsPending(); }
void invalidateObjects() { s_nearDirty = true; }
bool nearPending() { return s_stats.missing != 0 || world::nearSectorsPending() || s_nearDirty; }

bool inWindow(float x, float y) {
	const float dx = x - s_gatherX, dy = y - s_gatherY;
	return dx * dx + dy * dy < GATHER_M * GATHER_M;
}

bool pendingAt(float x, float y) {
	return available() && nearPending() && inWindow(x,y);
}

bool entityPending(float x, float y, float z, uint16_t& ticket) {
	if (!available()) return false;
	if (!inWindow(x,y)) return world::entityCollisionPending(x,y,z,ticket);
	ticket = 0;
	return nearPending();
}

static inline int32_t iabs(int32_t v) { return v < 0 ? -v : v; }
// 16.16 fraction num / den for 0 <= num <= den, on the hardware divider
// (libgcc's 64-bit division costs ~1000 cycles on the ARM9)
static inline int32_t frac16(int64_t num, int64_t den) {
	while (den > 0x3FFFFFFF) {
		den >>= 1;
		num >>= 1;
	}
	return den > 0 ? math_backend::divide64(num << 16, (s32)den) : 0;
}

// (num << 16) / den clamped to +-2^30 (slab entry/exit parameters)
static inline int32_t slab16(int32_t num, int32_t den) {
	const int64_t n = (int64_t)num << 16;
	const int64_t lim = (int64_t)(den < 0 ? -den : den) << 30;
	if (n >= lim || -n >= lim) return (n < 0) != (den < 0) ? -(1 << 30) : (1 << 30);
	return math_backend::divide64(n, den);
}

// soft float: one multiply + convert (truncation, < 1 cu off)
static inline int32_t cu(float m) { return (int32_t)(m * 128.0f); }

bool buildingInBox(const float* lo,const float* hi) {
	int32_t a[3],b[3];
	for (int i=0;i<3;++i) {
		if (!(lo[i]<=16384 && hi[i]>=-16384)) return false;
		a[i]=cu(lo[i]<-16384 ? -16384 : lo[i]);
		b[i]=cu(hi[i]>16384 ? 16384 : hi[i]);
	}
#ifdef ARM9
	static_assert(sizeof(Near) == 64 && offsetof(Near, object) == 38 && offsetof(Near, lo) == 40);
	return colSkipBuildings(s_near, s_numNear, a, b) < s_numNear;
#else
	for (int i=0;i<s_numNear;++i)
		if (!s_near[i].object && aabbHit(s_near[i],a,b)) return true;
	return false;
#endif
}

// Point h on the plane of CCW triangle (v0, v1, v2) with normal n: inside
// every edge, with ~1 cu of slack so shared edges never leak.
static PERF_HOT_CODE bool inside(const int16_t* const v[3], const int16_t n[3], const int32_t h[3]) {
#ifdef ARM9
	return colInside(v, n, h);
#else
	for (int e = 0; e < 3; e++) {
		const int16_t* p = v[e];
		const int16_t* q = v[e == 2 ? 0 : e + 1];
		const int32_t ex = q[0] - p[0], ey = q[1] - p[1], ez = q[2] - p[2];
		const int32_t hx = h[0] - p[0], hy = h[1] - p[1], hz = h[2] - p[2];
		const int64_t cx = (int64_t)ey * hz - (int64_t)ez * hy;
		const int64_t cy = (int64_t)ez * hx - (int64_t)ex * hz;
		const int64_t cz = (int64_t)ex * hy - (int64_t)ey * hx;
		int32_t len = iabs(ex);
		if (iabs(ey) > len) len = iabs(ey);
		if (iabs(ez) > len) len = iabs(ez);
		if (cx * n[0] + cy * n[1] + cz * n[2] < -(int64_t)len * 4096) return false;
	}
	return true;
#endif
}

// ----------------------------------------------------------------------------
// Segment cast (CCollision::ProcessLineOfSight: ProcessLineTriangle /
// ProcessLineBox / ProcessLineSphere), model space. best = 16.16 fraction.
// ----------------------------------------------------------------------------
struct LocalHit { int32_t t; int16_t n[3]; uint8_t surface, light; };

static inline int64_t planeNumerator(const int32_t* point, const int16_t* a, const int16_t* normal) {
#ifdef ARM9
	return colPlane(point, a, normal);
#else
	return (int64_t)(point[0] - a[0]) * normal[0] + (int64_t)(point[1] - a[1]) * normal[1] +
	       (int64_t)(point[2] - a[2]) * normal[2];
#endif
}

static PERF_HOT_CODE void castLocal(const Model* c, const int32_t O[3], const int32_t E[3], LocalHit& best) {
	int32_t lo[3], hi[3];
#ifdef ARM9
	colSegmentBounds(O, E, lo, hi);
#else
	for (int k = 0; k < 3; k++) {
		lo[k] = O[k] < E[k] ? O[k] : E[k];
		hi[k] = O[k] < E[k] ? E[k] : O[k];
	}
#endif
	if (!overlaps(c->bmin, c->bmax, lo, hi)) return;
	const View v = view(c);
	const int32_t D[3] = { E[0] - O[0], E[1] - O[1], E[2] - O[2] };
	forFaces(c, v, lo, hi, [&](const Face& f, const int16_t* const tri[3]) {
		const int16_t* a = tri[0];
#ifdef ARM9
		int64_t planes[2];
		if (!colRayPlane(O, E, a, f.n, planes)) return;
		const int64_t s0 = planes[0], s1 = planes[1];
#else
		const int64_t s0 = planeNumerator(O, a, f.n);
		if (s0 <= 0) return;
		const int64_t s1 = planeNumerator(E, a, f.n);
		if (s1 > 0) return;
#endif
		const int32_t t = frac16(s0, s0 - s1);
		if (t >= best.t) return;
#ifdef ARM9
		int32_t h[3];
		colLerp32(O, E, t, h);
#else
		const int32_t h[3] = { O[0] + (int32_t)(((int64_t)D[0] * t) >> 16), O[1] + (int32_t)(((int64_t)D[1] * t) >> 16),
		                       O[2] + (int32_t)(((int64_t)D[2] * t) >> 16) };
#endif
		if (!inside(tri, f.n, h)) return;
		best = { t, { f.n[0], f.n[1], f.n[2] }, f.surface, f.light };
	}, &s_faceTests);
	for (int bi = 0; bi < c->numBoxes; bi++) {
#ifdef ARM9
		static_assert(sizeof(Box) == 16);
		bi += colSkipBoxes(v.box + bi, c->numBoxes - bi, lo, hi);
		if (bi == c->numBoxes) break;
		const Box& b = v.box[bi];
#else
		const Box& b = v.box[bi];
		if (!overlaps(b.min, b.max, lo, hi)) continue;
#endif
		int32_t tin = INT32_MIN, tout = 1 << 16;
		int axis = -1;
		bool miss = false;
		for (int k = 0; k < 3 && !miss; k++) {
			if (!D[k]) {
				miss = O[k] < b.min[k] || O[k] > b.max[k];
				continue;
			}
			int32_t t0 = slab16(b.min[k] - O[k], D[k]);
			int32_t t1 = slab16(b.max[k] - O[k], D[k]);
			if (t0 > t1) { const int32_t s = t0; t0 = t1; t1 = s; }
			if (t0 > tin) { tin = t0; axis = k; }
			if (t1 < tout) tout = t1;
		}
		// starting inside the box is not a hit (single sided)
		if (miss || axis < 0 || tin > tout || tin < 0 || tin >= best.t) continue;
		LocalHit h = { tin, { 0, 0, 0 }, b.surface, b.light };
		h.n[axis] = D[axis] > 0 ? -4096 : 4096;
		best = h;
	}
	for (int si = 0; si < c->numSpheres; si++) {
#ifdef ARM9
		static_assert(sizeof(Sphere) == 12);
		si += colSkipSpheres(v.sph + si, c->numSpheres - si, lo, hi);
		if (si == c->numSpheres) break;
		const Sphere& s = v.sph[si];
#else
		const Sphere& s = v.sph[si];
		if (lo[0] > s.c[0] + s.r || hi[0] < s.c[0] - s.r || lo[1] > s.c[1] + s.r || hi[1] < s.c[1] - s.r ||
		    lo[2] > s.c[2] + s.r || hi[2] < s.c[2] - s.r)
			continue;
#endif
		const float ox = (float)(O[0] - s.c[0]), oy = (float)(O[1] - s.c[1]), oz = (float)(O[2] - s.c[2]);
		const float dx = (float)D[0], dy = (float)D[1], dz = (float)D[2], r = (float)s.r;
		const float qa = dx * dx + dy * dy + dz * dz, qb = 2.0f * (dx * ox + dy * oy + dz * oz);
		const float qc = ox * ox + oy * oy + oz * oz - r * r;
		const float disc = qb * qb - 4.0f * qa * qc;
		if (qc <= 0.0f || qa <= 0.0f || disc < 0.0f) continue;
		const float t = (-qb - sqrtf(disc)) / (2.0f * qa);
		if (t < 0.0f || t >= 1.0f || (int32_t)(t * 65536.0f) >= best.t) continue;
		const float inv = 4096.0f / r;
		best = { (int32_t)(t * 65536.0f),
		         { (int16_t)((ox + dx * t) * inv), (int16_t)((oy + dy * t) * inv), (int16_t)((oz + dz * t) * inv) },
		         s.surface, s.light };
	}
}

// Near instances the queries walk: all of them, or the subset picked by
// focus() (a vehicle's swept box: 1-5 instead of up to COL_NEAR_MAX).
// The near array is stable until unfocus(). Cache direct pointers so wheel
// and body queries need no index-to-address conversion for each candidate.
static PERF_HOT_BSS const Near* s_sub[COL_NEAR_MAX];
static int s_numSub = -1;

// The query box must remain fixed during the walk. Sphere push-out
// changes its centre on each contact and keeps the per-instance test.
template<class F>
static inline void forNearBox(const int32_t* lo, const int32_t* hi, F&& fn) {
#ifdef ARM9
	for (int base = 0; base < s_numNear; base += 32) {
		const int left = s_numNear - base;
		unsigned mask = colNearMask(s_near + base, left < 32 ? left : 32, lo, hi);
		while (mask) {
			fn(s_near[base + __builtin_ctz(mask)]);
			mask &= mask - 1;
		}
	}
#else
	for (int i = 0; i < s_numNear; ++i)
		if (aabbHit(s_near[i], lo, hi)) fn(s_near[i]);
#endif
}

void focus(const int32_t lo[3], const int32_t hi[3], int vehicle) {
	s_numSub = 0;
	forNearBox(lo, hi, [&](const Near& n) {
		if (n.object && vehicle >= 0 && scm_host::objectIgnoresVehicle(n.object, vehicle)) return;
		s_sub[s_numSub++] = &n;
	});
}
void unfocus() { s_numSub = -1; }

template <class F>
static inline void forSphere(const int32_t* w, int32_t rc, F&& fn) {
	const bool focused = s_numSub >= 0;
	const int count = focused ? s_numSub : s_numNear;
	for (int i = 0; i < count; ++i) {
#ifdef ARM9
		// Each contact can move w. Only skip misses up to the next candidate.
		i += focused ? colSphereFocus(s_sub + i, count - i, w, rc)
		             : colSphereNear(s_near + i, count - i, w, rc);
		if (i == count) break;
#else
		const int32_t lo[3] = { w[0] - rc, w[1] - rc, w[2] - rc };
		const int32_t hi[3] = { w[0] + rc, w[1] + rc, w[2] + rc };
		if (!aabbHit(focused ? *s_sub[i] : s_near[i], lo, hi)) continue;
#endif
		fn(focused ? *s_sub[i] : s_near[i]);
	}
}

float modelDepth(const Model* model,const float from[3],const float to[3]) {
	const int32_t a[]={cu(from[0]),cu(from[1]),cu(from[2])};
	const int32_t b[]={cu(to[0]),cu(to[1]),cu(to[2])};
	LocalHit hit={1<<16,{0,0,0},0,0};
	castLocal(model,a,b,hit);
	return hit.t/65536.f;
}

static bool segmentCu(const int32_t wa[3], const int32_t wb[3], HitCu& hit, bool buildings, bool objects, int ignoredObject, [[maybe_unused]] bool camera, uint16_t ignoredObjects=0) {
	const perf::Tick t0 = perf::ticks();
	LocalHit best = { 1 << 16, { 0, 0, 0 }, 0, 0 };
	const Near* bestN = nullptr;
	int32_t lo[3], hi[3];
#ifdef ARM9
	colSegmentBounds(wa, wb, lo, hi);
#else
	for (int k = 0; k < 3; k++) {
		lo[k] = wa[k] < wb[k] ? wa[k] : wb[k];
		hi[k] = wa[k] < wb[k] ? wb[k] : wa[k];
	}
#endif
	auto test = [&](const Near& n) {
#ifndef ARM9
		if (camera && n.noCamera) return;
        const bool online=n.onlineSlot!=0;
#else
        constexpr bool online=false;
#endif
        // The cached near list can outlive a script collision change.
        if (online) {
            if (!objects) return;
        } else if (n.object ? (!objects || n.object==ignoredObject || (ignoredObjects & contacts::Log::bit(n.object)) || !scm_host::objectSolid(n.object)) : !buildings) return;
		int32_t O[3], E[3];
#ifdef ARM9
		colLocalPair(&n, wa, O, wb, E);
#else
		toLocal(n, wa, O);
		toLocal(n, wb, E);
#endif
		const int32_t before = best.t;
		castLocal(n.c, O, E, best);
		if (best.t != before) bestN = &n;
	};
	if (s_numSub < 0) forNearBox(lo, hi, test);
	else if (s_numSub == 1) {
		if (aabbHit(*s_sub[0], lo, hi)) test(*s_sub[0]);
	}
	else for (int k = 0; k < s_numSub; ++k) {
#ifdef ARM9
		k += colSkipFocus(s_sub + k, s_numSub - k, lo, hi);
		if (k == s_numSub) break;
		test(*s_sub[k]);
#else
		const Near& n = *s_sub[k];
		if (aabbHit(n, lo, hi)) test(n);
#endif
	}
	s_queryUs += perf::usSince(t0);
	if (!bestN) return false;
	hit.t = best.t;
#ifdef ARM9
	colLerp32(wa, wb, best.t, hit.p);
#else
	for (int k = 0; k < 3; k++) hit.p[k] = wa[k] + (int32_t)(((int64_t)(wb[k] - wa[k]) * best.t) >> 16);
#endif
	const int32_t nl[3] = { best.n[0], best.n[1], best.n[2] };
	toWorldDir(*bestN, nl, hit.n);
	hit.surface = best.surface;
	hit.light = best.light;
	hit.model = bestN->model;
	hit.object = bestN->object;
#ifndef ARM9
	hit.onlineSlot = bestN->onlineSlot;
#endif
	return true;
}

bool castSegmentCu(const int32_t wa[3], const int32_t wb[3], HitCu& hit, bool buildings, bool objects, int ignoredObject) {
	return segmentCu(wa,wb,hit,buildings,objects,ignoredObject,false);
}

static bool segment(const float a[3], const float b[3], Hit& hit, bool buildings, bool objects, int ignoredObject, bool camera, uint16_t ignoredObjects=0) {
#ifdef ARM9
	int32_t wa[3], wb[3];
	colRayCu(a, b, wa, wb);
#else
	const int32_t wa[3] = { cu(a[0]), cu(a[1]), cu(a[2]) }, wb[3] = { cu(b[0]), cu(b[1]), cu(b[2]) };
#endif
	HitCu h;
	if (!segmentCu(wa, wb, h, buildings, objects, ignoredObject, camera, ignoredObjects)) return false;
	const float t = (float)h.t * (1.0f / 65536.0f);
	hit.t = t;
	hit.x = a[0] + (b[0] - a[0]) * t;
	hit.y = a[1] + (b[1] - a[1]) * t;
	hit.z = a[2] + (b[2] - a[2]) * t;
	hit.nx = (float)h.n[0] * (1.0f / 4096.0f);
	hit.ny = (float)h.n[1] * (1.0f / 4096.0f);
	hit.nz = (float)h.n[2] * (1.0f / 4096.0f);
	hit.surface = h.surface;
	hit.light = h.light;
	hit.model = h.model;
	hit.object = h.object;
#ifndef ARM9
	hit.onlineSlot = h.onlineSlot;
#endif
	return true;
}

bool castSegment(const float a[3], const float b[3], Hit& hit, bool buildings, bool objects, int ignoredObject, uint16_t ignoredObjects) {
	return segment(a,b,hit,buildings,objects,ignoredObject,false,ignoredObjects);
}

bool castCamera(const float a[3], const float b[3], Hit& hit) {
	return segment(a,b,hit,true,true,0,true);
}

bool groundAt(float x, float y, float zTop, float zBottom, Hit& hit, int ignoredObject) {
	const float a[3] = { x, y, zTop }, b[3] = { x, y, zBottom };
	return castSegment(a, b, hit, true, true, ignoredObject);
}

// ----------------------------------------------------------------------------
// Sphere push-out (CCollision::ProcessSphereTriangle / SphereBox / SphereSphere
// response, horizontal only: the feet are handled by groundAt)
// ----------------------------------------------------------------------------
#ifdef ARM9
extern "C" int64_t colDeltaSquared(const int32_t*, const int32_t*, int32_t*);
extern "C" void colPlanePoint(const int32_t*, const int16_t*, int32_t, int32_t*);
#endif

static void closestOnSegment(const int16_t* p, const int16_t* q, const int32_t c[3], int32_t out[3]) {
#ifdef ARM9
	int64_t terms[2];
	colProject(p, q, c, terms);
	const int64_t num = terms[0], den = terms[1];
#else
	const int32_t e[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] };
	const int64_t num = (int64_t)(c[0] - p[0]) * e[0] + (int64_t)(c[1] - p[1]) * e[1] + (int64_t)(c[2] - p[2]) * e[2];
	const int64_t den = (int64_t)e[0] * e[0] + (int64_t)e[1] * e[1] + (int64_t)e[2] * e[2];
#endif
	if (num <= 0 || den <= 0) {
		for (int k = 0; k < 3; k++) out[k] = p[k];
	} else if (num >= den) {
		for (int k = 0; k < 3; k++) out[k] = q[k];
	} else {
		const int32_t t = frac16(num, den);
#ifdef ARM9
		colLerp16(p, q, t, out);
#else
		for (int k = 0; k < 3; k++) out[k] = p[k] + (int32_t)(((int64_t)e[k] * t) >> 16);
#endif
	}
}

static void retirePlacement(Near& n) {
	// Focused queries borrow this entry until the end of the physics step.
	n.lo[0]=1<<26;
	n.hi[0]=-(1<<26);
	invalidateObjects();
}

void blastProps(float x,float y,float z,float radius,float strength) {
	if (!(radius>0 && strength>0) || world::area()) return;
	const int32_t origin[]={cu(x),cu(y),cu(z)};
	const int range=cu(fminf(radius,32.f));
	if (!range) return;
	for (int i=0;i<s_numNear;++i) {
		auto& n=s_near[i];
		if (n.object || n.lo[0]>n.hi[0]) continue;
		int32_t d[3];
		for (int j=0;j<3;++j)
			d[j]=origin[j]<n.lo[j] ? n.lo[j]-origin[j] : origin[j]>n.hi[j] ? n.hi[j]-origin[j] : 0;
		if (iabs(d[0])>=range || iabs(d[1])>=range || iabs(d[2])>=range) continue;
		const int dist=math_backend::squareRoot32(distanceSquared(d[0],d[1],d[2]));
		if (dist>=range) continue;
		if (!d[0] && !d[1]) d[0]=1;
		const int length=math_backend::squareRoot32(d[0]*d[0]+d[1]*d[1]);
		const int kick=math_backend::divide32(int(fminf(strength,200.f)*14)*(range-dist),range);
		roadprops::Impact hit{math_backend::divide32(kick*d[0],length),
		                      math_backend::divide32(kick*d[1],length),1500.f};
		if (world::uproot(n,hit,-d[0],-d[1],0)) retirePlacement(n);
	}
}

// walls: faces with |n.z| < 0.6 only and a horizontal push (CJ, the floor is
// groundAt's); otherwise every face, pushed along the contact normal (cars).
static bool sphereCore(int32_t w[3], int32_t rc, bool walls, uint8_t* surface, int ignoredObject=0, int body=-1, roadprops::Impact* impact=nullptr) {
	bool touched = false;
	forSphere(w, rc, [&](const Near& n) {
		if (n.object && (n.object==ignoredObject || !scm_host::objectSolid(n.object))) return;
		const Model* c = n.c;
		int32_t C[3];
		toLocal(n, w, C);
		const int32_t lo[3] = { C[0] - rc, C[1] - rc, C[2] - rc }, hi[3] = { C[0] + rc, C[1] + rc, C[2] + rc };
		if (!overlaps(c->bmin, c->bmax, lo, hi)) return;
		const View v = view(c);
		const int32_t before[3]={w[0],w[1],w[2]};
		const bool prior=touched;
		const uint8_t priorSurface=surface ? *surface : 0;
		// moves the sphere along `dir` (model space, any length) by `amount` cu,
		// horizontally in the world
		auto push = [&](const int32_t dir[3], int32_t len, int32_t amount) {
			if (len <= 0 || amount <= 0) return;
			// |dir| <= 4096 and amount < 2^15 here: fits the 32-bit hardware divide
			const int32_t pl[3] = { math_backend::divide32(dir[0] * amount, len),
			                        math_backend::divide32(dir[1] * amount, len),
			                        math_backend::divide32(dir[2] * amount, len) };
			int32_t pw[3];
			toWorldDir(n, pl, pw);
			w[0] += pw[0];
			w[1] += pw[1];
			if (!walls) w[2] += pw[2];
			toLocal(n, w, C);
			touched = true;
		};
		auto pushFrom = [&](const int32_t q[3], int32_t reach) {
#ifdef ARM9
			int32_t d[3];
			const int64_t d2 = colDeltaSquared(C, q, d);
#else
			const int32_t d[3] = { C[0] - q[0], C[1] - q[1], C[2] - q[2] };
			const int64_t d2 = (int64_t)d[0] * d[0] + (int64_t)d[1] * d[1] + (int64_t)d[2] * d[2];
#endif
			if (d2 >= (int64_t)reach * reach || d2 == 0) return;
			const int32_t len = (int32_t)math_backend::squareRoot64(d2);
			push(d, len, reach - len);
		};
		forFaces(c, v, lo, hi, [&](const Face& f, const int16_t* const tri[3]) {
			if (walls) {
				const int32_t nz = worldNz(n, f.n);
				if (nz > WALL_NZ || nz < -WALL_NZ) return;
			}
			const int16_t* a = tri[0];
			const int32_t s = (int32_t)(planeNumerator(C, a, f.n) >> 12);
			if (s < 0 || s >= rc) return;
#ifdef ARM9
			int32_t q[3];
			colPlanePoint(C, f.n, s, q);
#else
			const int32_t q[3] = { C[0] - ((f.n[0] * s) >> 12), C[1] - ((f.n[1] * s) >> 12), C[2] - ((f.n[2] * s) >> 12) };
#endif
			if (surface) *surface = f.surface;
			if (inside(tri, f.n, q)) {
				const int32_t nd[3] = { f.n[0], f.n[1], f.n[2] };
				push(nd, 4096, rc - s);
				return;
			}
			int32_t best[3]{}, e[3];
			int64_t bd = INT64_MAX;
			for (int k = 0; k < 3; k++) {
				closestOnSegment(tri[k], tri[k == 2 ? 0 : k + 1], C, e);
#ifdef ARM9
				const int64_t d2 = colDeltaSquared(C, e, nullptr);
#else
				const int64_t d2 = (int64_t)(C[0] - e[0]) * (C[0] - e[0]) + (int64_t)(C[1] - e[1]) * (C[1] - e[1]) +
				                   (int64_t)(C[2] - e[2]) * (C[2] - e[2]);
#endif
				if (d2 < bd) { bd = d2; memcpy(best, e, sizeof best); }
			}
			pushFrom(best, rc);
		}, &s_faceTests);
		for (int bi = 0; bi < c->numBoxes; bi++) {
#ifdef ARM9
			static_assert(sizeof(Box) == 16);
			bi += colSkipBoxes(v.box + bi, c->numBoxes - bi, lo, hi);
			if (bi == c->numBoxes) break;
			const Box& b = v.box[bi];
#else
			const Box& b = v.box[bi];
			if (!overlaps(b.min, b.max, lo, hi)) continue;
#endif
			int32_t q[3];
#ifdef ARM9
			const bool in = colClampBox(b.min, b.max, C, q);
#else
			bool in = true;
			for (int k = 0; k < 3; k++) {
				q[k] = C[k] < b.min[k] ? b.min[k] : C[k] > b.max[k] ? b.max[k] : C[k];
				in &= q[k] == C[k];
			}
#endif
			if (!in) {
				pushFrom(q, rc);
				continue;
			}
			// centre inside: out through the nearest side face
#ifdef ARM9
			int32_t d[3];
			const int32_t pen = colBoxExit(&b, C, d);
#else
			int axis = 0, sign = 1;
			int32_t pen = INT32_MAX;
			for (int k = 0; k < 3; k++) {
				if (C[k] - b.min[k] < pen) { pen = C[k] - b.min[k]; axis = k; sign = -1; }
				if (b.max[k] - C[k] < pen) { pen = b.max[k] - C[k]; axis = k; sign = 1; }
			}
			int32_t d[3] = { 0, 0, 0 };
			d[axis] = sign;
#endif
			push(d, 1, pen + rc);
		}
		for (int si = 0; si < c->numSpheres; si++) {
#ifdef ARM9
			static_assert(sizeof(Sphere) == 12);
			si += colSkipSpheres(v.sph + si, c->numSpheres - si, lo, hi);
			if (si == c->numSpheres) break;
			const Sphere& s = v.sph[si];
#else
			const Sphere& s = v.sph[si];
			if (lo[0] > s.c[0] + s.r || hi[0] < s.c[0] - s.r || lo[1] > s.c[1] + s.r || hi[1] < s.c[1] - s.r ||
			    lo[2] > s.c[2] + s.r || hi[2] < s.c[2] - s.r)
				continue;
#endif
			const int32_t q[3] = { s.c[0], s.c[1], s.c[2] };
			pushFrom(q, rc + s.r);
		}
		if (!n.object && !impact) return;
		const int dx=w[0]-before[0],dy=w[1]-before[1],dz=w[2]-before[2];
		if (!(dx || dy || dz)) return;
		bool broken=false;
		if (n.object) {
			float speed=0;
			const unsigned bit=contacts::Log::bit(n.object);
			if (impact && !(impact->contacted & bit)) {
				const int approach=-(impact->vx*dx+impact->vy*dy);
				if (approach>0) {
					const int depth=math_backend::squareRoot32(dx*dx+dy*dy+dz*dz);
					speed=math_backend::divide32(approach,depth)*(50.f/4096.f);
					if (speed>5) impact->contacted|=bit;
				}
			}
			broken=scm_host::objectContact(n.object,body,speed,impact ? impact->vx : 0,impact ? impact->vy : 0);
		} else broken=world::uproot(n,*impact,dx,dy,dz);
		if (broken) {
			// Undo only this placement's push. Other walls in this query still block.
			memcpy(w,before,sizeof before);
			touched=prior;
			*surface=priorSurface;
			retirePlacement(s_near[&n-s_near]);
		}
	});
	return touched;
}

bool pushSphere(float& x, float& y, float z, float r, int ignoredObject, int body) {
	if (!s_numNear) return false;
	const perf::Tick t0 = perf::ticks();
	int32_t w[3] = { cu(x), cu(y), cu(z) };
	const bool touched = sphereCore(w, (int32_t)(r * 128.0f), true, nullptr, ignoredObject, body);
	x = (float)w[0] * (1.0f / 128.0f);
	y = (float)w[1] * (1.0f / 128.0f);
	const u32 us = perf::usSince(t0);
	s_queryUs += us;
	s_pushUs += us;
	return touched;
}

bool sphereContactCu(const int32_t c[3], int32_t rc, int32_t out[3], uint8_t& surface, int body, roadprops::Impact* impact) {
	if (!s_numNear || !s_numSub) return false;
	const perf::Tick t0 = perf::ticks();
	int32_t w[3] = { c[0], c[1], c[2] };
	surface = 0;
	const bool touched = sphereCore(w, rc, false, &surface, 0, body, impact);
	for (int k = 0; k < 3; k++) out[k] = w[k] - c[k];
	const u32 us = perf::usSince(t0);
	s_queryUs += us;
	s_pushUs += us;
	return touched && (out[0] || out[1] || out[2]);
}

bool sphereContact(const float c[3], float r, float out[3], uint8_t& surface) {
	const int32_t w0[3] = { cu(c[0]), cu(c[1]), cu(c[2]) };
	int32_t d[3];
	if (!sphereContactCu(w0, (int32_t)(r * 128.0f), d, surface)) return false;
	for (int k = 0; k < 3; k++) out[k] = (float)d[k] * (1.0f / 128.0f);
	return true;
}

// ----------------------------------------------------------------------------
// Streaming (CColStore, per model instead of per area)
// ----------------------------------------------------------------------------
#ifdef ARM9
static_assert(MAX_WANTS == 8 && sizeof(Want) == 8 && offsetof(Want, key) == 4);
extern "C" int streamWant(void*, int, unsigned, int32_t);
#endif
static void addWant(uint16_t model, int32_t key) {
#ifdef ARM9
	s_numWant = streamWant(s_want, s_numWant, model, key);
#else
	int pos = 0;
	while (pos < s_numWant && s_want[pos].model != model) ++pos;
	if (pos < s_numWant) {
		// A nearer instance of a shared model must move ahead of prefetches.
		if (key >= s_want[pos].key) return;
	} else if (pos == MAX_WANTS) {
		if (key >= s_want[MAX_WANTS - 1].key) return;
		pos = MAX_WANTS - 1;
	} else {
		s_numWant++;
	}
	while (pos > 0 && s_want[pos - 1].key > key) {
		s_want[pos] = s_want[pos - 1];
		pos--;
	}
	s_want[pos] = { model, key };
#endif
}

static bool evictOne(bool urgent, bool entity = false) {
	// Only linked records can be evicted. Keep the link to the oldest
	// eligible entry so removal does not require a second traversal.
	uint16_t* victim = nullptr;
	// The current near list may span several frames. Never evict its records.
	uint32_t oldest = urgent ? s_frame - s_gatherFrame : 2 * GATHER_FRAMES;
	for (uint16_t* link = &s_resident; *link != UINT16_MAX; link = &s_index[*link].nextResident) {
		if (entity && world::entityCollisionModel(*link)) continue;
		const uint32_t age = s_frame - s_refs[*link].lastUse;
		if (age > oldest) {
			victim = link;
			oldest = age;
		}
	}
	// The wider speculative ring also refreshes lastUse. Only a scripted
	// entity may displace that ring, never records referenced by live physics.
	if (!victim && entity) {
		uint32_t largest = 0;
		for (uint16_t* link = &s_resident; *link != UINT16_MAX; link = &s_index[*link].nextResident) {
			if (s_index[*link].size <= largest || world::entityCollisionModel(*link)) continue;
			int i = 0;
			while (i < s_numNear && s_near[i].model != *link) ++i;
			if (i < s_numNear) continue;
			largest = s_index[*link].size;
			victim = link;
		}
	}
	if (!victim) return false;
	const uint16_t best = *victim;
	*victim = s_index[best].nextResident;
	s_nearDirty = true;
	s_bytes -= s_index[best].size;
	mem::free(s_refs[best].data);
	s_refs[best].data = nullptr;
	s_stats.models--;
	return true;
}

static bool load(uint16_t model, bool close, bool entity = false) {
	const ModelIndex& ix = s_index[model];
	if (s_refs[model].data || !ix.offset) return true;
	while (s_bytes + ix.size > COL_CACHE_BYTES)
		if (!evictOne(close,entity)) return false;
	Model* c = (Model*)mem::alloc(ix.size, mem::TAG_COL);
	// Reclaim stale collision data before displacing visible geometry.
	while (!c && evictOne(close,entity)) {
		c = (Model*)mem::alloc(ix.size, mem::TAG_COL);
		if (!close) break;
	}
	// collision under CJ matters more than a far map model
	if (!c && world::releaseRam(ix.size, close, entity)) c = (Model*)mem::alloc(ix.size, mem::TAG_COL);
	if (!c) {
		logging::message("\x1b[33mcol: no RAM for model %u (%luB)\x1b[39m", model, (unsigned long)ix.size);
		return false;
	}
	if (!collision_source::model(ix, c)) {
		mem::free(c);
		s_index[model].offset = 0;   // broken record: never ask again
		return true;
	}
	s_index[model].nextResident = s_resident;
	s_resident = model;
	s_refs[model] = { c, s_frame };
	s_nearDirty = true;
	s_bytes += ix.size;
	s_stats.models++;
	s_stats.loads++;
	return true;
}

bool hasRecord(uint16_t model) {
	return s_index && s_refs && model < s_numModels && s_index[model].offset;
}

// Same 3D broad phase as gather(), in sixteenths of a metre.
int nearbyRadius(uint16_t model, const int32_t* pos, int x, int y, int z) {
	if (!hasRecord(model)) return -1;
	const int radius = s_index[model].radius;
	const int reach = GATHER_M * 16 + radius;
	const int dx = (pos[0] >> 8) - x, dy = (pos[1] >> 8) - y, dz = (pos[2] >> 8) - z;
	if (reach > 0x6000 || iabs(dx) > reach || iabs(dy) > reach || iabs(dz) > reach ||
	    distanceSquared(dx,dy,dz) >= reach * reach) return -1;
	return (radius + 15) >> 4;
}

bool prefetchModel(uint16_t model, bool entity) {
	if (!hasRecord(model)) return true;
	if (s_refs[model].data) {
		s_refs[model].lastUse = s_frame;
		return true;
	}
	return load(model, false, entity);
}

static void gather(float x, float y, float z) {
	const int32_t p[3] = { (int32_t)(x * 16.0f), (int32_t)(y * 16.0f), (int32_t)(z * 16.0f) };
	s_numNear = 0;
	s_numWant = 0;
	uint16_t missing = 0;
	// The car already leads the window by up to ten metres. Keep a
	// tighter ring of speculative records on DS when travelling.
	const int streamRange = s_drivingWindow ? 32 : STREAM_M;
#ifdef ARM9
	static_assert(sizeof(world::Instance) == 40 && offsetof(world::Instance, model) == 30 &&
	              offsetof(world::Instance, pos) == 0 && offsetof(world::Instance, m) == 12);
	static_assert(sizeof(ModelIndex) == 12 && offsetof(ModelIndex, offset) == 0 && offsetof(ModelIndex, radius) == 8);
	static_assert(offsetof(Model, bmin) == 0 && offsetof(Model, bmax) == 6 &&
	              offsetof(Box, min) == 0 && offsetof(Box, max) == 6);
	const int32_t focusQ4[] = {p[0], p[1], p[2], streamRange * 16};
	const int ns = world::sectors(s_sv, WORLD_SECTOR_SLOTS + scm::ObjectPool::Capacity);
#else
	const int ns = world::sectorsAt(s_sv, WORLD_SECTOR_SLOTS + scm::ObjectPool::Capacity, x, y);
#endif
	for (int si = 0; si < ns; si++) {
		const world::SectorView& sv = s_sv[si];
		const int32_t dx = sv.c[0] - p[0], dy = sv.c[1] - p[1];
#ifdef ARM9
		const int32_t dz = sv.c[2] - p[2];
#else
		// Keep the column below a falling actor available to SCM 0819
		// and the landing solver even when the floor is outside the sphere.
		const int32_t dz = sv.c[2] < p[2] ? 0 : sv.c[2] - p[2];
#endif
#ifndef ARM9
		// The shared online sector has no geographic centre. During RPC 13
		// the player can still be thousands of metres from the query.
		if (!sv.onlineSlots)
#endif
		{
			if (iabs(dx) > 0x4000 || iabs(dy) > 0x4000 || iabs(dz) > 0x4000) continue;
			const int32_t limit = sv.reach + (streamRange + 32) * 16 + 1;
			if (limit < 0x7000 && distanceSquared(dx, dy, dz) >= limit * limit) continue;
		}
		for (int i = 0; i < sv.count; i++) {
#ifdef ARM9
			const uint64_t match = colNextInRange(sv.inst + i, sv.count - i, s_index, focusQ4);
			i += int(match);
			if (i == sv.count) break;
			const int32_t d2 = match >> 32;
			const world::Instance& in = sv.inst[i];
			const ModelIndex& ix = s_index[in.model];
			if (!world::detailVisible(in.model) || (!sv.object && !world::collisionEnabled(in))) continue;
#else
			const world::Instance& in = sv.inst[i];
			const ModelIndex& ix = s_index[in.model];
			if (!ix.offset || !world::detailVisible(in.model)) continue;
			const int32_t ex = (in.pos[0] >> 8) - p[0], ey = (in.pos[1] >> 8) - p[1];
			const int32_t ez = (in.pos[2] >> 8) < p[2] ? 0 : (in.pos[2] >> 8) - p[2];
			const int32_t reach = streamRange * 16 + ix.radius;
			if (iabs(ex) > reach || iabs(ey) > reach || iabs(ez) > reach || reach > 0x6000) continue;
			const int32_t d2 = distanceSquared(ex, ey, ez);
			if (d2 >= reach * reach || (!sv.object && !world::collisionEnabled(in))) continue;
#endif
			Ref& rf = s_refs[in.model];
			const int32_t nearReach = GATHER_M * 16 + ix.radius;
			const bool close = d2 < nearReach * nearReach;
			if (rf.data) {
				rf.lastUse = s_frame;
				if (!close || s_numNear >= COL_NEAR_MAX) continue;
			}
			const int32_t d = (int32_t)math_backend::squareRoot32(d2) - ix.radius;
			if (!rf.data) {
				addWant(in.model, d);
				missing += close;
				continue;
			}
			Near& n = s_near[s_numNear++];
			n.model = in.model;
			n.object = sv.object;
			n.c = rf.data;
			n.dist = d;
#ifdef ARM9
			colBuildNear(&n, &in, rf.data);
#else
			n.onlineSlot=sv.onlineSlots ? sv.onlineSlots[i] : 0;
			n.noCamera=sv.noCamera && sv.noCamera[i];
			memcpy(n.pos, in.pos, sizeof n.pos);
			for (int k = 0; k < 3; k++) {     // GL rows (x, z, -y) -> SA rows
				n.r[k * 3] = in.m[k * 3];
				n.r[k * 3 + 1] = (int16_t)-in.m[k * 3 + 2];
				n.r[k * 3 + 2] = in.m[k * 3 + 1];
			}
			// world AABB of the model-space bbox: centre + |R|^T * half extents
			const Model* c = rf.data;
			int32_t cl[3], el[3], cw[3];
			for (int k = 0; k < 3; k++) {
				cl[k] = (c->bmin[k] + c->bmax[k]) / 2;
				el[k] = (c->bmax[k] - c->bmin[k]) / 2 + 2;
			}
			toWorldDir(n, cl, cw);
			for (int j = 0; j < 3; j++) {
				const int32_t e = (el[0] * iabs(n.r[j]) + el[1] * iabs(n.r[3 + j]) + el[2] * iabs(n.r[6 + j])) / 4096 + 1;
				n.lo[j] = (n.pos[j] >> 5) + cw[j] - e;
				n.hi[j] = (n.pos[j] >> 5) + cw[j] + e;
			}
#endif
		}
	}
	s_stats.missing = missing;
	s_stats.wants = (uint16_t)s_numWant;
}

static void stream(u32 budgetUs) {
	const perf::Tick t0 = perf::ticks();
	for (int i = 0; i < s_numWant; i++) {
		// anything the player can touch right now loads even past the budget
		const bool close = s_want[i].key < GATHER_M * 16;
		if (!close && (perf::usSince(t0) >= budgetUs ||
		               (s_drivingWindow && s_bytes >= 128 * 1024))) break;
		if (!load(s_want[i].model, close)) break;
	}
	s_stats.wants = (uint16_t)s_numWant;
}

static void step(float x, float y, float z, u32 budgetUs, bool drivingWindow = false) {
	const perf::Tick t0 = perf::ticks();
	if (s_drivingWindow != drivingWindow) {
		s_drivingWindow = drivingWindow;
		s_nearDirty = true;
	}
	s_frame++;
	s_stats.queryUs = (uint16_t)(s_queryUs > 0xFFFF ? 0xFFFF : s_queryUs);
	s_stats.pushUs = (uint16_t)(s_pushUs > 0xFFFF ? 0xFFFF : s_pushUs);
	s_stats.faceTests = s_faceTests;
	s_queryUs = s_pushUs = s_faceTests = 0;
	// the near list has GATHER_M of slack: rebuilt every few frames or after
	// a couple of metres, and whenever the cache changed under it
	const float mx = x - s_gatherX, my = y - s_gatherY, mz = z - s_gatherZ;
	if (s_frame - s_gatherFrame >= GATHER_FRAMES || mx * mx + my * my + mz * mz > 4.0f) s_nearDirty = true;
	static uint8_t lastDetailFilter = 0xFF;
	const uint8_t detail = world::detailFilter();
	if (detail != lastDetailFilter) { lastDetailFilter = detail; s_nearDirty = true; }
	// a sector that just streamed in may hold the floor / walls around CJ
	static uint32_t s_worldSig;
	const uint32_t ws = (uint32_t)world::stats().sectors << 16 | world::stats().instances;
	if (ws != s_worldSig) {
		s_worldSig = ws;
		s_nearDirty = true;
	}
	if (s_nearDirty) {
		gather(x, y, z);
		s_gatherFrame = s_frame;
		s_gatherX = x;
		s_gatherY = y;
		s_gatherZ = z;
		s_nearDirty = false;
	}
	if (s_numWant) {
		stream(budgetUs);
		s_numWant = 0;
		if (s_nearDirty) gather(x, y, z);   // picks up what just arrived (and drops what left)
		s_nearDirty = false;
	}
	s_stats.nearCount = (uint16_t)s_numNear;
	s_stats.bytes = s_bytes;
	s_stats.updateUs = (uint16_t)perf::usSince(t0);
}

void update(float x, float y, float z) {
	if (!s_index) return;
#if defined(ARM9) && !defined(SANOPENDREAS_DSI)
	step(x, y, z, UPDATE_US, player::driving());
#else
	step(x, y, z, UPDATE_US);
#endif
}

void resetScene() {
	contacts::recent = {};
	s_numNear = s_numWant = 0;
	s_numSub = -1;
	s_nearDirty = true;
	s_stats.missing = 1;
}

#ifndef ARM9
int bindServerModel(unsigned slot,void* record,uint16_t radius) {
    if (!s_index || slot>=ServerSlots || s_numModels<int(ServerSlots)) return -1;
    const int id=s_numModels-int(ServerSlots)+int(slot);
    if (s_refs[id].data) {
        // A streaming tick can replace an object before the next gather.
        // Drop borrowed pointers before the old allocation is released.
        s_numSub=-1;
        for (int i=0;i<s_numNear;)
            if (s_near[i].model==id) s_near[i]=s_near[--s_numNear];
            else ++i;
    }
    s_refs[id]={static_cast<Model*>(record),s_frame};
    s_index[id]={record ? 1u : 0u,0,radius,UINT16_MAX};
    invalidateObjects();
    return record ? id : -1;
}
#endif

void resetForNewGame() {
	while (s_resident != UINT16_MAX) {
		const uint16_t i = s_resident;
		s_resident = s_index[i].nextResident;
		mem::free(s_refs[i].data);
		s_refs[i] = {};
	}
	s_stats = {};
	s_bytes = 0;
	resetScene();
	s_preload = Preload::Pending;
}

void shutdown() {
	resetForNewGame();
	mem::free(s_refs);
	mem::free(s_index);
	s_refs = nullptr;
	s_index = nullptr;
	s_numModels = 0;
}

bool preloadAreaStep(float x, float y, float z) {
	if (!s_index) return false;
	step(x, y, z, PRELOAD_US);
	return !s_stats.missing && !s_stats.wants && !world::sectorsPending();
}

bool initIndex() {
	if (s_index) return true;
	const int nm = world::numModels();
	if (!collision_source::available() || !nm) {
		logging::message("\x1b[33mcol: no collision data\x1b[39m");
		return true;
	}
	int slots=nm;
#ifndef ARM9
    if (nm>int(UINT16_MAX-ServerSlots)) return false;
    slots+=ServerSlots;
#endif
	s_index = (ModelIndex*)mem::alloc(sizeof(ModelIndex) * slots, mem::TAG_COL);
	s_refs = (Ref*)mem::zalloc(sizeof(Ref) * slots, mem::TAG_COL);
	if (!s_index || !s_refs || !collision_source::index(s_index, nm)) {
		logging::message("\x1b[31mcol: index %s failed\x1b[39m", !s_index || !s_refs ? "allocation" : "read");
		mem::free(s_index);
		mem::free(s_refs);
		s_index = nullptr;
		s_refs = nullptr;
		return true;
	}
#ifndef ARM9
    memset(s_index+nm,0,sizeof(ModelIndex)*ServerSlots);
#endif
	s_numModels = slots;
	return true;
}

bool initStep() {
	if (!s_index || s_preload == Preload::Done) return true;
	if (s_preload == Preload::Pending) {
		s_preloadT0 = frame_clock::vblanks();
		s_preload = Preload::Streaming;
	}
	// CColStore::LoadCollision around the player before the first frame
	s_nearDirty = true;
	s_stats.wants = 0;
	step(player::g.x, player::g.y, player::g.z, PRELOAD_US);
	if (!s_stats.wants || frame_clock::vblanks() - s_preloadT0 > PRELOAD_MAX_VBLANKS) {
		logging::message("col preload: %u models %uK, near %u", s_stats.models, (unsigned)(s_bytes >> 10), s_stats.nearCount);
		s_preload = Preload::Done;
		return true;
	}
	return false;
}

}
