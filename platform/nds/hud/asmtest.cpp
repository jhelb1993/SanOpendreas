#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_ASMTEST)
#include <nds.h>
#include <math.h>
#include <initializer_list>
#include "platform/fs.h"
#include "render/renderer.h"
#include <stdio.h>
#include <string.h>

#include "backend/agent_proximity.h"
#include "backend/ped_render.h"
#include "platform/video.h"
#include "game/scm_traffic.h"
#include "backend/palette.h"
#include "backend/vehicle_motion.h"
#include "backend/radar_row.h"
#include "game/anim.h"
#include "game/cj.h"
#include "game/collision.h"
#include "game/collision_internal.h"
#include "game/fx.h"
#include "game/hud/subfb.h"
#include "game/hud/radar.h"
#include "game/world.h"
#include "game/cutscene.h"
#include "game/peds.h"
#include "game/pedroute.h"
#include "game/player.h"
#include "game/vehicle.h"
#include "game/vehicledata.h"
#include "mem/mem.h"
#include "platform/input.h"
#include "platform/timing.h"

namespace anim { void matMulCpp(const s32*, const s32*, s32*); }
extern "C" void animMatMul(const s32*, const s32*, s32*);

namespace anim { void normalizeTest(s32*); }
extern "C" void animRotationCpp(const s32*, s32*);
extern "C" void animRotation(const s32*, s32*);

template<class Fn>
static u32 ticks128(Fn fn) {
	u32 best = ~0u;
	for (int trial = 0; trial < 8; ++trial) {
		u32 start = timing::ticks();
		for (int i = 0; i < 128; ++i) fn();
		u32 ticks = timing::ticks() - start;
		if (ticks < best) best = ticks;
	}
	return best;
}

// Time matching spring, grip and pre-slip work for a single contact.
// Keep both kernels in ITCM and pass the contact count at runtime.
struct WheelSample {
	fx::V down, normal, forward, right, velocity;
	veh::AxleGrip axle;
	fx::q stress, force, bias, surface, drive, brake;
	unsigned burst, contacts;
};
struct WheelResult {
	fx::V impulse;
	fx::q limit, grip, speed, forward, right;
	unsigned locked;
};

template<bool arm>
static ITCM_CODE __attribute__((noipa)) void wheelKernel(const WheelSample& s, WheelResult& out) {
	using namespace fx;
	constexpr q step = F(50.0/60.0);
	if constexpr (arm) {
		out.limit = veh::vehSpringImpulse(&s.down, &s.normal, s.stress, s.force, s.bias, &out.impulse);
		out.grip = veh::vehTyreGrip(&s.axle, s.surface, s.stress, s.burst);
		veh::WheelDemand d{s.drive, s.brake, out.grip, s.contacts, 0, 0, 0};
		out.locked = veh::vehWheelDemand(&s.forward, &s.right, &s.velocity, &d);
		out.speed = d.speed;
		out.forward = d.forward;
		out.right = d.right;
	} else {
		out.limit = mul(mul(mul(mul(s.stress, step), s.force), s.bias), F(.016));
		out.impulse = (dot(s.down, s.normal) > 0 ? -s.normal : s.normal) * out.limit;
		q grip = mul(s.surface, s.axle.traction);
		grip = mul(grip, fx::min(mul(s.axle.springLoad, s.stress), 2*ONE));
		if (s.burst) grip = mul(grip, F(.4));
		out.grip = mul(mul(grip, s.axle.bias), step);
		out.speed = dot(s.forward, s.velocity);
		const q side = dot(s.right, s.velocity);
		const int on = s.contacts ? s.contacts : 1;
		out.right = side ? -(side / on) : 0;
		out.forward = s.drive;
		out.locked = 0;
		if (s.drive) out.right = clamp(out.right, -out.grip, out.grip);
		else if (out.speed) {
			out.forward = -(out.speed / on);
			if (s.brake > out.grip) out.locked = fx::abs(out.speed) > F(.005);
			else out.forward = clamp(out.forward, -s.brake, s.brake);
		}
	}
}

static void wheelTest(FILE* out) {
	using fx::F;
	using fx::ONE;
	WheelSample s{{0,0,-ONE}, {0,0,ONE}, {0,ONE,0}, {ONE,0,0}, {F(-.03),F(.18),0},
	              {F(.03),F(2.2),F(.9)}, F(.45),F(1.2),F(.54),F(.8), 0,F(.008),0,4};
	WheelResult ref{}, test{};
	unsigned errors = 0;
	for (int i = 0; i < 120; ++i) {
		s.contacts = i % 5;
		s.burst = (i/5) & 1;
		s.drive = i % 3 == 0 ? F(.04) : 0;
		s.velocity.y = (i-60)*F(.004);
		s.normal.z = (i & 1) ? ONE : -ONE;
		wheelKernel<false>(s, ref);
		wheelKernel<true>(s, test);
		errors += memcmp(&ref, &test, sizeof ref) != 0;
	}
	s.burst = 0;
	s.normal.z = ONE;
	for (unsigned n : {3u, 4u}) {
		s.contacts = n;
		const auto cpp = ticks128([&] { wheelKernel<false>(s, ref); });
		const auto arm = ticks128([&] { wheelKernel<true>(s, test); });
		fprintf(out, "wheel%u ticks128=%lu/%lu errors=%u/120\n", n, cpp, arm, errors);
	}
}

template<bool Filter>
__attribute__((noipa)) static unsigned proximityScan(const float (*p)[3], int count, bool traffic) {
	unsigned hits = 0;
	const float forward[] = {0,1}, right[] = {1,0};
	uint32_t xy[12];
	if (Filter && !traffic)
		for (int i = 0; i < count; ++i) xy[i] = agentXY(p[i][0], p[i][1]);
	for (int i = 0; i < count - 1; ++i) {
		float gap = 100, side = 0;
		if (Filter && !traffic) {
			unsigned mask = agentNearMask(xy+i+1, count-i-1, xy[i], 6);
			while (mask) {
				int j = i + 1 + __builtin_ctz(mask);
				mask &= mask - 1;
				const float dx = p[j][0]-p[i][0], dy = p[j][1]-p[i][1];
				if (fabsf(dx) < .7f && dx*dx+dy*dy < .7f*.7f) ++hits;
			}
			continue;
		}
		for (int j = i + 1; j < count; ++j) {
			if (traffic) {
				bool opposing;
				if ((!Filter || trafficLaneCandidate(p[i],forward,right,p[j])) &&
				    scm::inLane(p[i],forward,right,p[j],forward,gap,side,opposing)) ++hits;
			} else {
				const float dx = p[j][0]-p[i][0], dy = p[j][1]-p[i][1];
				if (fabsf(dx) < .7f && dx*dx+dy*dy < .7f*.7f) ++hits;
			}
		}
	}
	return hits;
}

template<bool Filter>
__attribute__((noipa)) static unsigned contactScan(const veh::Vehicle& v, const float (*points)[3]) {
	const float box[] = {-1,-2,-1,1,2,1};
	unsigned hits = 0;
	for (int i = 0; i < 12; ++i) {
		if (Filter && !pedVehicleCandidate(v.pos, box, points[i], .35f)) continue;
		float l[3];
		veh::toLocal(v, points[i], l);
		if (fabsf(l[0]) < 1.35f && fabsf(l[1]) < 2.35f && l[2] >= -1.3f && l[2] <= 1.2f)
			hits |= 1u << i;
	}
	return hits;
}

template<bool Filter>
__attribute__((noipa)) static bool queueSearch(const uint16_t* queue, int n, unsigned id) {
	if (Filter) return pedroute::pedRouteSeen(queue, n, id);
	for (int i = 0; i < n; ++i)
		if (queue[i] == id) return true;
	return false;
}

template<bool Filter>
__attribute__((noipa)) static unsigned perceptionScan(const float (*p)[3], const float (*vel)[2],
                                                     int mode, int sn, int cs) {
	unsigned mask = 0;
	for (int i = 1; i < 12; ++i) {
		if (mode == 2) {
			if (Filter && !pedThreatCandidate(p[0], vel[i], p[i])) continue;
			const float mx = vel[i][0], my = vel[i][1];
			const float speed = hw_sqrtf(mx*mx + my*my);
			if (speed < .12f) continue;
			const float ux = mx/speed, uy = my/speed;
			const float dx = p[i][0]-p[0][0], dy = p[i][1]-p[0][1];
			const float along = dx*ux + dy*uy;
			if (along < 0 || along > 4 + speed*50 || fabsf(dx*uy - dy*ux) > 1.8f) continue;
		} else {
			if (Filter) {
				const uint64_t result = agentRangeXY(p[0], p[i], 10.f);
				if (int32_t(result) < 0) continue;
				if (int32_t(result) > 0) {
					const int side = mode ? agentFacing(result >> 32, sn, cs) : 1;
					if (side < 0) continue;
					if (side > 0) { mask |= 1u << i; continue; }
				}
			}
			const float dx = p[i][0]-p[0][0], dy = p[i][1]-p[0][1];
			const float d2 = dx*dx + dy*dy;
			if (mode ? d2 > 100 || -sn*(1.f/4096)*dx + cs*(1.f/4096)*dy <= 0 : d2 >= 100) continue;
		}
		mask |= 1u << i;
	}
	return mask;
}

template<bool Filter>
__attribute__((noipa)) static unsigned cameraScan(const float (*points)[3], const float* axes, float r) {
	int16_t packed[9];
	if (Filter) pedCameraAxes(axes, packed);
	unsigned mask = 0;
	for (int i = 1; i < 12; ++i) {
		const int result = Filter ? pedCull(points[0], packed, r, points[i]) : 0;
		if (result < 0) continue;
		if (!result) {
			const float x = points[i][0]-points[0][0], y = points[i][1]-points[0][1], z = points[i][2]-points[0][2];
			const float depth = x*axes[0] + y*axes[1] + z*axes[2];
			if (depth < -r || fabsf(x*axes[3]+y*axes[4]) > depth*video::TAN_HALF_FOV_X+r*1.27f ||
			    fabsf(x*axes[6]+y*axes[7]+z*axes[8]) > depth*video::TAN_HALF_FOV_Y+r*1.16f) continue;
		}
		mask |= 1u << i;
	}
	return mask;
}

template<bool Filter>
__attribute__((noipa)) static unsigned sortPeds(peds::Visible::Entry* entries, const float* distances) {
	for (int i = 0; i < 12; ++i) {
		if (Filter) pedVisibleInsert(entries, i, i, distances[i]);
		else {
			int k = i;
			while (k && entries[k-1].distanceSquared > distances[i]) {
				entries[k] = entries[k-1];
				--k;
			}
			entries[k] = {i, distances[i]};
		}
	}
	unsigned rates = 0;
	for (int i = 0; i < 12; ++i) {
		const float d = entries[i].distanceSquared;
		rates += Filter ? pedPoseRateSquared(d) : d < 100 ? 1 : d < 400 ? 2 : d < 900 ? 3 : 4;
	}
	return rates;
}

__attribute__((noipa)) static void referenceRay(const float* a, const float* b, int32_t* wa, int32_t* wb) {
	for (int i = 0; i < 3; ++i) {
		wa[i] = int32_t(a[i] * 128.f);
		wb[i] = int32_t(b[i] * 128.f);
	}
}

__attribute__((noipa)) static unsigned referenceNear(const col::Near* pool, const int32_t* lo, const int32_t* hi) {
	unsigned mask = 0;
	for (int i = 0; i < 32; ++i)
		if (colOverlap32(pool[i].lo, pool[i].hi, lo, hi)) mask |= 1u << i;
	return mask;
}

template<bool Fast>
__attribute__((noipa)) static unsigned leafScan(const col::Node* nodes, const int32_t* lo, const int32_t* hi) {
	unsigned hash = 0;
	ColLeafStack stack;
	stack.count = 1;
	stack.pending[0] = 0;
	while (stack.count) {
		if (Fast) {
			const unsigned leaf = colNextLeaf(nodes, lo, hi, &stack);
			if (!leaf) break;
			hash = hash * 33 + (leaf & 65535);
		} else {
			const auto& node = nodes[stack.pending[--stack.count]];
			if (!colOverlap16(node.min, node.max, lo, hi)) continue;
			if (node.b & 0x8000) hash = hash * 33 + node.a;
			else if (stack.count <= 46) {
				stack.pending[stack.count++] = node.b;
				stack.pending[stack.count++] = node.a;
			}
		}
	}
	return hash;
}

static void groundTest(FILE* out) {
	const float a[] = {2495.123f, -1664.47f, 15.5f}, b[] = {a[0], a[1], -6.2f};
	int32_t ref[6], fast[6];
	auto cpp = ticks128([&] { referenceRay(a,b,ref,ref+3); });
	auto arm = ticks128([&] { colRayCu(a,b,fast,fast+3); });
	fprintf(out, "rayCu ticks128=%lu/%lu match=%d\n", cpp, arm, memcmp(ref,fast,sizeof ref) == 0);
	mem::Scratch scratch;
	auto* pool = (col::Near*)scratch.alloc(32*sizeof(col::Near));
	auto* nodes = (col::Node*)scratch.alloc(31*sizeof(col::Node));
	if (!pool || !nodes) return;
	const int32_t lo[] = {0,0,-800}, hi[] = {0,0,240};
	for (int i = 0; i < 32; ++i) {
		for (int j = 0; j < 3; ++j) {
			pool[i].lo[j] = i%7 == 0 ? -100 : (j == i%3 ? 300 : -20);
			pool[i].hi[j] = 400;
		}
		if (i == 31) break;
		auto& node = nodes[i];
		for (int j = 0; j < 3; ++j) {
			node.min[j] = i%5 == 4 ? 300 : -100;
			node.max[j] = 400;
		}
		node.a = i < 15 ? 2*i+1 : i;
		node.b = i < 15 ? 2*i+2 : 0x8001;
	}
	volatile unsigned x = 0, y = 0;
	cpp = ticks128([&] { x = referenceNear(pool,lo,hi); });
	arm = ticks128([&] { y = colNearMask(pool,32,lo,hi); });
	fprintf(out, "near32 ticks128=%lu/%lu match=%d\n", cpp, arm, x == y);
	cpp = ticks128([&] { x = leafScan<false>(nodes,lo,hi); });
	arm = ticks128([&] { y = leafScan<true>(nodes,lo,hi); });
	fprintf(out, "leaf31 ticks128=%lu/%lu match=%d\n", cpp, arm, x == y);
}

static void proximityTest(FILE* out) {
	const float p[12][3] = {{0,0,0},{.4f,.2f,0},{10,-5,0},{1,7,0},{-8,12,0},{-4,5,0},
	                        {3,14,0},{10,0,0},{5,10,0},{3,14.5f,0},{13,9,0},{-9,0,0}};
	veh::Vehicle v{};
	v.right[0] = v.fwd[1] = v.up[2] = 1;
	volatile unsigned ref = 0, test = 0;
	auto cppTime = ticks128([&] { ref = contactScan<false>(v, p); });
	auto armTime = ticks128([&] { test = contactScan<true>(v, p); });
	fprintf(out, "pedCar ticks128=%lu/%lu mask=%u/%u\n", cppTime, armTime, ref, test);
	alignas(4) uint16_t queue[64];
	for (int i = 0; i < 64; ++i) queue[i] = i;
	cppTime = ticks128([&] { ref = queueSearch<false>(queue, 64, 63); });
	armTime = ticks128([&] { test = queueSearch<true>(queue, 64, 63); });
	fprintf(out, "routeSeen ticks128=%lu/%lu found=%u/%u\n", cppTime, armTime, ref, test);
	const float axes[] = {-.6f,.8f,0,.8f,.6f,0,0,0,1};
	cppTime = ticks128([&] { ref = cameraScan<false>(p, axes, 1.2f); });
	armTime = ticks128([&] { test = cameraScan<true>(p, axes, 1.2f); });
	fprintf(out, "pedCull ticks128=%lu/%lu mask=%u/%u\n", cppTime, armTime, ref, test);
	const float distances[] = {1024,100,16,81,9,49,900,81,400,9,0,225};
	peds::Visible::Entry a[12], b[12];
	cppTime = ticks128([&] { ref = sortPeds<false>(a, distances); });
	armTime = ticks128([&] { test = sortPeds<true>(b, distances); });
	fprintf(out, "pedSort ticks128=%lu/%lu errors=%d\n", cppTime, armTime,
	        int(ref != test || memcmp(a,b,sizeof a) != 0));
	const float vel[12][2] = {{0,0},{0,0},{.1f,0},{0,.2f},{.2f,.1f},{0,-.2f},
	                          {0,.12f},{.15f,0},{.1f,.2f},{0,0},{-.1f,0},{-.3f,0}};
	for (int mode = 0; mode < 3; ++mode) {
		cppTime = ticks128([&] { ref = perceptionScan<false>(p, vel, mode, 2458, 3277); });
		armTime = ticks128([&] { test = perceptionScan<true>(p, vel, mode, 2458, 3277); });
		fprintf(out, "%s ticks128=%lu/%lu mask=%u/%u\n", mode == 0 ? "radius" :
		        mode == 1 ? "facing" : "dive", cppTime, armTime, ref, test);
	}
	for (bool traffic : {false,true}) {
		volatile unsigned a = 0, b = 0;
		const auto cpp = ticks128([&] { a = proximityScan<false>(p,12,traffic); });
		const auto arm = ticks128([&] { b = proximityScan<true>(p,12,traffic); });
		fprintf(out, "%s ticks128=%lu/%lu hits=%u/%u\n", traffic ? "lane" : "pedPairs", cpp, arm, a, b);
	}
}

// Compare whole suspension segments and the second vehicle's sphere set
// with the same fixed-point operations issued one point at a time.
static void vehicleMotionTest(FILE* out) {
	using fx::F;
	using fx::V;
	const V axes[] = {{F(.8),F(.6),0}, {-F(.6),F(.8),0}, {0,0,fx::ONE}};
	const fx::wp pos[] = {2495LL*fx::ONE-7, -1664LL*fx::ONE+3, 12LL*fx::ONE-1};
	const V start = {F(-.82),F(1.3),F(.35)}, end = {start.x,start.y,F(-.64)};
	veh::WheelRay ref, test;
	const u32 split = ticks128([&] {
		veh::vehRotate(axes, &start, &ref.a);
		veh::vehRotate(axes, &end, &ref.b);
		veh::vehPositionCu(pos, &ref.a, ref.wa);
		veh::vehPositionCu(pos, &ref.b, ref.wb);
	});
	const u32 combined = ticks128([&] { veh::vehWheelRay(axes, pos, &start, end.z, &test); });
	V local[8], single[8], batch[8];
	for (int i = 0; i < 8; ++i)
		local[i] = {i & 1 ? F(.46) : F(-.46), (i/2-2)*F(.8), F(.24)};
	const u32 one = ticks128([&] {
		for (int i = 0; i < 8; ++i) veh::vehRotate(axes, &local[i], &single[i]);
	});
	const u32 many = ticks128([&] { veh::vehRotateMany(axes, local, batch, 8); });
	fprintf(out, "motion ticks128 wheel=%lu/%lu spheres8=%lu/%lu match=%d\n",
	        split, combined, one, many, !memcmp(&ref, &test, sizeof ref) && !memcmp(single, batch, sizeof single));
}

static __attribute__((noinline)) void paletteReference(u16* dst, const u16* src, unsigned count) {
	for (unsigned i = 0; i < count; ++i) dst[i] = src[i] | 0x8000;
}

static void paletteTest(FILE* out) {
	alignas(4) u16 src[258], dst[260], ref[260];
	for (unsigned i = 0; i < 258; ++i) src[i] = (u16)(i * 31337u);
	unsigned errors = 0;
	for (unsigned n = 0; n <= 256; ++n) {
		for (unsigned offset = 0; offset < 4; ++offset) {
			memset(dst, 0x55, sizeof dst);
			memset(ref, 0x55, sizeof ref);
			const unsigned at = 1 + (offset & 1);
			paletteReference(ref + at, src + (offset >> 1), n);
			tex::opaquePalette(dst + at, src + (offset >> 1), n);
			errors += memcmp(dst, ref, sizeof ref) != 0;
		}
	}
	const u32 scalar = ticks128([&]() { paletteReference(dst, src, 256); });
	const u32 arm = ticks128([&]() { tex::opaquePalette(dst, src, 256); });
	fprintf(out, "palette errors=%u/1028 ticks128=%lu/%lu\n", errors, scalar, arm);
}

extern "C" fx::q testVectorDot(const fx::V*, const fx::V*);
extern "C" void testVectorCross(const fx::V*, const fx::V*, fx::V*);

// Give both variants the same call boundary and memory accesses. noipa
// prevents GCC from folding repeated calls or specializing the inputs.
template<bool arm>
__attribute__((noipa)) static fx::q vectorDot(const fx::V& a, const fx::V& b) {
	if constexpr (!arm) return fx::dot(a, b);
	return testVectorDot(&a, &b);
}

template<bool arm>
__attribute__((noipa)) static fx::V vectorCross(const fx::V& a, const fx::V& b) {
	if constexpr (!arm) return fx::cross(a, b);
	fx::V result;
	testVectorCross(&a, &b, &result);
	return result;
}

static void vectorTest(FILE* out) {
	static_assert(fx::SH == 24);
	u32 seed = 19, dotErrors = 0, crossErrors = 0, cases = 0;
	auto random = [&]() { seed = seed * 1664525u + 1013904223u; return (fx::q)seed; };
	auto check = [&](const fx::V& a, const fx::V& b) {
		dotErrors += vectorDot<false>(a, b) != vectorDot<true>(a, b);
		const auto c = vectorCross<false>(a, b), d = vectorCross<true>(a, b);
		crossErrors += c.x != d.x || c.y != d.y || c.z != d.z;
		++cases;
	};
	constexpr fx::V edges[] = {{}, {fx::ONE, 0, 0}, {0, -fx::ONE, 0}, {0, 0, 1},
	                            {INT32_MIN, 1, -1}, {INT32_MAX, -1, 1}};
	for (auto a : edges) for (auto b : edges) check(a, b);
	for (int i = 0; i < 4096; ++i) {
		// Bound one operand so even the sum of three products fits int64.
		const int shift = i & 1 ? 6 : 0;
		const fx::V a = {random() >> shift, random() >> shift, random() >> shift};
		const fx::V b = {random() >> 2, random() >> 2, random() >> 2};
		check(a, b);
	}
	const fx::V a = {fx::F(-0.7), fx::F(0.36), fx::F(0.03)};
	const fx::V b = {fx::F(0.45), fx::F(-0.02), fx::F(0.9)};
	fx::V v{};
	const u32 dc = ticks128([&] { v.x = vectorDot<false>(a, b); });
	const u32 da = ticks128([&] { v.x = vectorDot<true>(a, b); });
	const u32 cc = ticks128([&] { v = vectorCross<false>(a, b); });
	const u32 ca = ticks128([&] { v = vectorCross<true>(a, b); });
	crossErrors += v.x != fx::cross(a, b).x;
	fprintf(out, "dot errors=%lu/%lu cpp=%lu arm=%lu ticks/128\n", dotErrors, cases, dc, da);
	fprintf(out, "cross errors=%lu/%lu cpp=%lu arm=%lu ticks/128\n", crossErrors, cases, cc, ca);
}

namespace anim {
void lerpKeysCpp(const int16_t*, const int16_t*, int32_t, s32*);
void lerpKeysArm(const int16_t*, const int16_t*, int32_t, s32*);
}

static void lerpTest(FILE* out) {
	alignas(4) int16_t keys[16] = {4096, 0, 0, 0, 0, 0, 4096, 0, 0, 4096};
	s32 ref[4], arm[4];
	u32 errors = 0, cases = 0, seed = 72;
	auto check = [&](int stride, int t) {
		anim::lerpKeysCpp(keys, keys + stride, t, ref);
		anim::lerpKeysArm(keys, keys + stride, t, arm);
		errors += memcmp(ref, arm, sizeof ref) != 0;
		++cases;
	};
	// Orthogonal keys exercise the dot == 0 tie at every Q12 fraction.
	for (int t = 0; t <= 4096; ++t) check(5, t);
	auto random = [&]() { seed = seed * 1664525u + 1013904223u; return int(seed >> 16); };
	for (int i = 0; i < 4096; ++i) {
		const int stride = i & 1 ? 5 : 8;
		for (int k = 0; k < 4; ++k) {
			keys[k] = random() % 8193 - 4096;
			keys[stride + k] = random() % 8193 - 4096;
		}
		keys[4] = 5;
		keys[stride + 4] = random() % 64;
		check(stride, random() % 72);
	}
	keys[4] = 0;
	keys[9] = 7;
	u32 cpp = ticks128([&] { anim::lerpKeysCpp(keys, keys + 5, 3, ref); });
	u32 assembly = ticks128([&] { anim::lerpKeysArm(keys, keys + 5, 3, arm); });
	fprintf(out, "lerp errors=%lu/%lu cpp=%lu arm=%lu ticks/128\n", errors, cases, cpp, assembly);
}

static void rotationTest(FILE* out) {
	u32 seed = 17, errors = 0, cases = 0;
	s32 ref[12] = {}, arm[12] = {};
	auto check = [&](const s32* q) {
		animRotationCpp(q, ref);
		animRotation(q, arm);
		if (memcmp(ref, arm, sizeof ref)) ++errors;
		++cases;
	};
	// Squared lengths 3277, 3278, 5119 and 5120 straddle the Newton path.
	constexpr s32 edges[][4] = {
		{0, 3664, 0, 0}, {-64, 3664, 0, 0}, {-64, 4579, 0, 0}, {-91, 4579, 0, 0}, {}
	};
	for (const auto& q : edges) check(q);
	for (int n = 0; n < 2048; ++n) {
		s32 q[4];
		for (s32& v : q) {
			seed = seed * 1664525u + 1013904223u;
			v = (s32)seed >> (n & 1 ? 21 : 19);
		}
		if (n & 1) q[3] = -4000;
		else if (n % 8 == 0) q[(n / 8) % 4] += 65536;
		check(q);
	}
	const s32 q[] = { -501, 813, -1412, 3711 };
	u32 norm = ticks128([&] { memcpy(ref, q, sizeof q); anim::normalizeTest(ref); });
	u32 convert = ticks128([&] { anim::quatToMat(q, ref); });
	u32 cpp = ticks128([&] { animRotationCpp(q, ref); });
	u32 assembly = ticks128([&] { animRotation(q, arm); });
	fprintf(out, "rotation errors=%lu/%lu normalizeCopy=%lu convert=%lu cpp=%lu arm=%lu ticks/128\n",
	        errors, cases, norm, convert, cpp, assembly);
}

#ifdef SANOPENDREAS_PREDICTTEST
namespace renderer { extern u32 skyUs, playerUs, reserveUs; }
#endif
namespace world {
bool textureStateValid();
#ifdef SANOPENDREAS_PREDICTTEST
extern bool disablePrediction, legacyLod;
extern u32 storePeak, storeCalls, storeYields, storeOverrun, storeFailures;
extern u32 patchFrames, roadSamples, roadGaps, roadMissing;
extern u32 textureUploadTotal, textureUploadPeak;
extern u32 textureHits, textureReuses, textureEvictions, textureRetries, textureFailures;
extern u32 lodSamples, lodMissing, lodGaps, lodDraws, lodOverflow;
#endif
void frustumTest(FILE*);
void atomicPosTest(FILE*);
void cacheTest(FILE*);
extern u32 extraUs, extraDone, extraFailed;
extern u32 slowestCompileUs, slowestModel, compileCount, compileFailures, compileSlices;
extern u32 cacheHits, cacheMisses, cacheChecks, cacheErrors, cacheInvalidations;
}
namespace radar { extern u32 mapUs, mapDraws; }
namespace video { extern u32 waitTicks, presentTicks, presentVBlanks; }

// Independent per-pixel reference. Include null tiles, map edges,
// partial rows and signed steps crossing several tile boundaries.
static void radarTest(FILE* out) {
	mem::Scratch scratch;
	constexpr int cells = 12 * 12;
	auto* pixels = (u16*)scratch.alloc((4096 + cells) * sizeof(u16));
	if (!pixels) {
		fprintf(out, "radar test allocation failed\n");
		return;
	}
	const u16* tiles[cells];
	u32 seed = 271, errors = 0;
	auto random = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
	for (int i = 0; i < 4096 + cells; ++i) pixels[i] = (u16)random();
	for (int i = 0; i < cells; ++i) tiles[i] = i % 7 ? pixels + i : nullptr;
	for (int n = 0; n < 1024; ++n) {
		const int shift = 5 + (n & 1), bits = shift + 12, mask = (1 << shift) - 1;
		const int count = n % 102;
		int u = (int)(random() % (14 << bits)) - (1 << bits);
		int v = (int)(random() % (14 << bits)) - (1 << bits);
		const int du = (int)(random() % 16385) - 8192;
		const int dv = (int)(random() % 16385) - 8192;
		if (n % 4 < 2) u &= ~((1 << bits) - 1);
		u16 row[103] = {};
		row[0] = row[count + 1] = 0x1234;
		(shift == 5 ? radarRow32 : radarRow64)(row + 1, count, u, v, du, dv, tiles, 0xabcd);
		bool failed = row[0] != 0x1234 || row[count + 1] != 0x1234;
		for (int i = 0; i < count; ++i, u += du, v += dv) {
			unsigned tx = u >> bits, ty = v >> bits;
			const u16* tile = tx < 12 && ty < 12 ? tiles[ty * 12 + tx] : nullptr;
			const int index = (((v >> 12) & mask) << shift) | ((u >> 12) & mask);
			if (row[i + 1] != (tile ? tile[index] : 0xabcd)) failed = true;
		}
		errors += failed;
	}
	fprintf(out, "radar errors=%lu/1024 rows\n", errors);
}

static void matrixTest() {
	s32 a[12], b[12], ref[12], arm[12];
	u32 seed = 42, errors = 0;
	auto sample = [&](int bits) {
		seed = seed * 1664525u + 1013904223u;
		return (s32)seed >> (32 - bits);
	};
	for (int n = 0; n < 1024; ++n) {
		for (int i = 0; i < 12; ++i) {
			// Include negative fractions and products wider than 32 bits.
			a[i] = sample(n & 1 ? 21 : 14);
			b[i] = sample(n & 1 ? 21 : 14);
		}
		anim::matMulCpp(a, b, ref);
		animMatMul(a, b, arm);
		if (memcmp(ref, arm, sizeof ref)) ++errors;
	}
	// Best of short batches to avoid including an unrelated VBlank IRQ.
	u32 cpp = ticks128([&] { anim::matMulCpp(a, b, ref); });
	u32 assembly = ticks128([&] { animMatMul(a, b, arm); });
	if (FILE* out = fopen("fat:/sanopendreas_matrix.txt", "w")) {
		fprintf(out, "matrix errors=%lu/1024 cpp=%lu arm=%lu ticks/128\n", errors, cpp, assembly);
		fclose(out);
	}
}

// The HUD callback runs before frameEnd and the VBlank wait. Snapshot live
// counters now, then complete the row with the latched timings on the next call.
namespace chud { extern u32 statsUs, missionUs; }
struct DriveFrame {
	u32 frameUs, blanks, cpuUs, waitUs, renderUs, simUs, hudUs, audioUs;
	u32 worldUs, scanUs, updateUs, sectorsUs, compileUs, reads, bytes, readUs, seeks, seekUs;
	u32 steps, physicsUs, trafficUs, poses, poseUs, radarUs, uploadUs, uploadBytes;
	u32 traffic, models, polys, inCar, colUs, playerUs, pedUs, statsUs, missionUs;
	u32 compileCount, failures, slowestModel, slowestUs, evictions, reloads, slices, failReason, failBytes, largestFree;
	u32 pedModelUs, pedPopUs, pedSpawnUs, pedTaskUs, pedPhysUs, pedLive, missing, missingNear;
};
static constexpr int firstDrive = 630, endDrive = 690;
static DriveFrame driveFrames[endDrive - firstDrive];

static void profileDrive(int f, int car) {
	if (f < firstDrive - 1 || f > endDrive) return;
	static u32 tick, blank, hudTicks, hudBytes, mapUs, steps, physics, traffic, evictions, reloads;
	if (f > firstDrive) {
		auto& last = driveFrames[f - firstDrive - 1];
		last.frameUs = timerTicks2usec(video::presentTicks - tick);
		last.blanks = video::presentVBlanks - blank;
		last.cpuUs = timing::frameUs();
		last.updateUs += world::extraUs;
		last.compileUs += world::extraUs;
		last.compileCount += world::extraDone;
		last.failures += world::extraFailed;
		last.slices += world::extraUs != 0;
		last.waitUs = timerTicks2usec(video::waitTicks);
		last.hudUs = timing::sectionUs(timing::SEC_HUD);
	}
	if (f == endDrive) return;
	const auto& v = veh::stats();
	const auto& hud = subfb::uploads;
	const auto& w = world::stats();
	if (f >= firstDrive) {
		auto& row = driveFrames[f - firstDrive];
		const auto& p = peds::stats();
		row.renderUs = timing::sectionUs(timing::SEC_3D);
		row.simUs = timing::sectionUs(timing::SEC_SIM);
		row.audioUs = timing::sectionUs(timing::SEC_AUDIO);
		row.worldUs = w.drawUs;
		row.scanUs = w.scanUs;
		row.updateUs = w.updateUs;
		row.sectorsUs = w.sectorUs;
		row.compileUs = w.compileUs;
		row.compileCount = world::compileCount;
		row.failures = world::compileFailures;
		row.slices = world::compileSlices;
		row.failReason = row.failures ? w.compileFailReason : 0;
		row.failBytes = row.failures ? w.compileFailBytes : 0;
		row.largestFree = mem::stats(mem::REGION_STREAM).largestFree;
		row.slowestModel = world::slowestModel;
		row.slowestUs = world::slowestCompileUs;
		row.evictions = w.evictions - evictions;
		row.reloads = w.reloads - reloads;
		row.reads = fs::profile.reads;
		row.bytes = fs::profile.bytes;
		row.readUs = timerTicks2usec(fs::profile.readTicks);
		row.seeks = fs::profile.seeks;
		row.seekUs = timerTicks2usec(fs::profile.seekTicks);
		row.steps = v.steps - steps;
		row.physicsUs = v.totalStepUs - physics;
		row.trafficUs = timerTicks2usec(v.trafficTicks - traffic);
		row.poses = p.posed;
		row.poseUs = p.poseUs;
		row.radarUs = radar::mapUs - mapUs;
		// The previous HUD transfer occurs at the start of this interval.
		row.uploadUs = timerTicks2usec(hud.ticks - hudTicks);
		row.uploadBytes = hud.bytes - hudBytes;
		row.colUs = col::stats().updateUs;
		row.playerUs = timing::sectionUs(timing::SEC_PLAYER);
		row.pedUs = p.updateUs;
		row.pedModelUs = p.modelUs;
		row.pedPopUs = p.populationUs;
		row.pedSpawnUs = p.spawnUs;
		row.pedTaskUs = p.taskUs;
		row.pedPhysUs = p.physUs;
		row.pedLive = p.live;
		row.statsUs = chud::statsUs;
		row.missionUs = chud::missionUs;
		row.traffic = v.traffic;
		row.models = w.drawn;
		row.missing = w.missing;
		row.missingNear = w.missingNear;
		row.polys = renderer::polyCount();
		row.inCar = car >= 0 && player::vehicleId() == car;
	}
	fs::profile = {};
	fs::profile.active = f < endDrive - 1;
	tick = video::presentTicks;
	blank = video::presentVBlanks;
	hudTicks = hud.ticks;
	hudBytes = hud.bytes;
	mapUs = radar::mapUs;
	steps = v.steps;
	physics = v.totalStepUs;
	traffic = v.trafficTicks;
	evictions = w.evictions;
	reloads = w.reloads;
}

static void writeDriveProfile() {
	FILE* out = fopen("fat:/sanopendreas_drive.csv", "w");
	if (!out) return;
	fprintf(out, "frame,frameUs,blanks,cpuUs,waitUs,renderUs,simUs,hudUs,audioUs,worldUs,scanUs,updateUs,sectorsUs,compileUs,"
	             "reads,bytes,readUs,seeks,seekUs,steps,physicsUs,trafficUs,poses,poseUs,radarUs,uploadUs,uploadBytes,traffic,models,polys,inCar,colUs,playerUs,pedUs,statsUs,missionUs,compileCount,failures,slowestModel,slowestUs,evictions,reloads,slices,failReason,failBytes,largestFree,pedModelUs,pedPopUs,pedSpawnUs,pedTaskUs,pedPhysUs,pedLive,missing,missingNear\n");
	int f = firstDrive;
	for (const auto& r : driveFrames) {
		fprintf(out, "%d", f++);
		for (u32 value : {r.frameUs, r.blanks, r.cpuUs, r.waitUs, r.renderUs, r.simUs, r.hudUs, r.audioUs,
		                  r.worldUs, r.scanUs, r.updateUs, r.sectorsUs, r.compileUs, r.reads, r.bytes, r.readUs,
		                  r.seeks, r.seekUs, r.steps, r.physicsUs, r.trafficUs, r.poses, r.poseUs, r.radarUs,
		                  r.uploadUs, r.uploadBytes, r.traffic, r.models, r.polys, r.inCar,
		                  r.colUs, r.playerUs, r.pedUs, r.statsUs, r.missionUs, r.compileCount, r.failures,
		                  r.slowestModel, r.slowestUs, r.evictions, r.reloads, r.slices, r.failReason, r.failBytes, r.largestFree,
		                  r.pedModelUs, r.pedPopUs, r.pedSpawnUs, r.pedTaskUs, r.pedPhysUs, r.pedLive, r.missing, r.missingNear})
			fprintf(out, ",%lu", value);
		fputc('\n', out);
	}
	fclose(out);
}

// Same scripted inputs for both builds. Keep SD writes outside the sample windows.
void asmTest(int f) {
	static int car = -1;
	static bool bike;
#ifdef SANOPENDREAS_PREDICTTEST
	static bool occupied;
#else
	static int entered;
	static float driveX, driveY;
#endif
	static u32 hits, misses;
	if (f == 1) {
		cutscene::stop();
		player::debugSetView(0, 0.3f);
	}
	if (f == 140) input::debugHold(KEY_UP);
	if (f == 211) {
		input::debugHold(0);
		player::respawn();
		player::debugSetView(0, 0.3f);
		peds::removeAll();
		for (int i = 0; i < 8; ++i) {
			int id = peds::spawnNear(player::g.x, player::g.y, player::g.z);
			if (id >= 0) peds::debugPlace(id, player::g.x + (i % 4 - 1.5f) * 1.2f,
			                              player::g.y + 4 + (i / 4) * 2, player::g.z, 3.1416f);
		}
	}
	if (f == 331) {
		peds::removeAll();
		veh::removeAll();
		player::respawn();
		player::g.heading = 0;
		player::debugSetView(0, 0.3f);
#ifdef SANOPENDREAS_PREDICTTEST
		if (FILE* flag = fopen("fat:/sanopendreas_bike.txt", "r")) {
			bike = true;
			fclose(flag);
		} else if (FILE* flag = fopen("fat:/sanopendreas_carjack.txt", "r")) {
			occupied = true;
			fclose(flag);
		}
		// Free the visible set for the test vehicle before measuring the rebuilt street.
		if (bike || occupied) world::suspend();
#else
		// The model data is loaded asynchronously after spawnInFront returns.
		world::suspend();
		entered = 0;
#endif
		car = veh::spawnInFront(vehdata::findModel(bike ? 522 : 492));
	}
#ifdef SANOPENDREAS_PREDICTTEST
	static int candidate = -1, cleared, fallen, drivingAt, pulling;
	static float startX, startY;
	if (f == 420 && occupied && veh::get(car)) {
		peds::draggedDraws = 0;
		veh::Vehicle* v = veh::get(car);
		v->npcDriver = true;
		startX = v->pos[0];
		startY = v->pos[1];
		// Start within Y range even when spawnInFront chose a distant clear spot.
		player::g.x = startX - v->right[0] * 2.f;
		player::g.y = startY - v->right[1] * 2.f;
		player::g.z = v->pos[2];
		player::placeOnGround();
		candidate = veh::findEnterable(player::g.x, player::g.y, player::g.z, 5.f);
		veh::setControls(car, { 0.4f, 1.0f, 0, 0, 0, false, false });
	}
	if (occupied && f > 420 && f <= 890 && veh::get(car)) {
		const auto& v = *veh::get(car);
		if (cj::clipPhase("CAR_pullout_LHS") >= 0 || cj::clipPhase("CAR_pulloutL_LHS") >= 0) ++pulling;
		if (!cleared && !v.npcDriver) cleared = f;
		if (!drivingAt && player::driving() && player::vehicleId() == car) drivingAt = f;
		if (cleared && !fallen && !drivingAt) {
			peds::Info p;
			for (int i = 0; i < peds::MAX; ++i)
				if (peds::info(i, p) && p.task == peds::TASK_FALL &&
				    fabsf(p.x - v.pos[0]) < 4 && fabsf(p.y - v.pos[1]) < 4) fallen = f;
		}
	}
	if (f == 420) {
		if (bike) player::enterVehicleNow(car);
		else input::debugHold(KEY_Y);
	}
	if (f == 423) input::debugHold(0);
#else
	if (f >= 420 && f < 610 && !entered) {
		const auto* v = veh::get(car);
		if (v && v->modelId == 492 && !veh::waitingForCollision(car)) {
			player::enterVehicleNow(car);
			if (player::driving() && player::vehicleId() == car) entered = f;
		}
	}
	if (f == 610 && entered) {
		driveX = player::g.x;
		driveY = player::g.y;
	}
#endif
	if (f == 610) input::debugHold(KEY_UP);
#ifdef SANOPENDREAS_PREDICTTEST
	if (f == 1) {
		if (FILE* flag = fopen("fat:/sanopendreas_legacy_lod.txt", "r")) {
			world::legacyLod = true;
			fclose(flag);
		}
		if (FILE* flag = fopen("fat:/sanopendreas_no_prediction.txt", "r")) {
			world::disablePrediction = true;
			fclose(flag);
		}
	}
	const int finish = bike ? 1110 : 890;
	if (f == finish) input::debugHold(0);
	if (f >= 610 && f <= finish) {
		static u32 missing, near, frames, peak, driving, initial, cpuTotal;
		static u32 render, sky, cj, vehicles, reserve, map, scan, pedestrians, polygons, vertices, models, worst;
		static u32 loads, reloads, evictions, emptyFrames, sparseFrames;
		static u32 colMissing, colPending, colUs;
		static u32 uploadStart, textureReadTotal;
		const auto& w = world::stats();
		if (f == 610) {
			initial = timing::vblanks();
			uploadStart = w.uploads;
			world::textureUploadTotal = world::textureUploadPeak = 0;
			world::textureHits = world::textureReuses = world::textureEvictions = 0;
			world::textureRetries = world::textureFailures = 0;
			loads = w.loads;
			reloads = w.reloads;
			evictions = w.evictions;
			world::storePeak = world::storeCalls = world::storeYields = world::storeOverrun = world::storeFailures = 0;
			world::patchFrames = world::roadSamples = world::roadGaps = world::roadMissing = 0;
			world::lodSamples = world::lodMissing = world::lodGaps = world::lodDraws = world::lodOverflow = 0;
		}
		if (f > 610) {
			const u32 elapsed = timing::sectionUs(timing::SEC_3D);
			render += elapsed;
			if (elapsed > worst) worst = elapsed;
			sky += renderer::skyUs;
			cj += renderer::playerUs;
			vehicles += veh::stats().drawUs;
			reserve += renderer::reserveUs;
			map += w.drawUs;
			scan += w.scanUs;
			pedestrians += peds::stats().drawUs;
			polygons += renderer::polyCount();
			vertices += renderer::vertCount();
			models += w.drawn;
			emptyFrames += w.drawn == 0;
			sparseFrames += w.drawn < 10;
			textureReadTotal += w.texReadUs;
			missing += w.missing;
			colMissing += col::stats().missing != 0;
			colPending += col::stats().wants != 0;
			colUs += col::stats().updateUs;
			near += w.missingNear;
			if (w.updateUs > peak) peak = w.updateUs;
			driving += car >= 0 && player::driving() && player::vehicleId() == car;
			cpuTotal += timing::frameUs();
			++frames;
		}
		if (f == finish) {
			if (FILE* out = fopen("fat:/sanopendreas_prediction.txt", "w")) {
				if (occupied && veh::get(car)) {
					const auto& v = *veh::get(car);
					fprintf(out, "inReach=%d pullFrames=%d driverDraws=%u\n", candidate == car, pulling, peds::draggedDraws);
					fprintf(out, "cleared=%d fallen=%d drivingAt=%d player=%d npc=%d gas=%.2f dx=%.2f dy=%.2f\n",
					        cleared, fallen, drivingAt, v.status == veh::STATUS_PLAYER, v.npcDriver,
					        v.gas, v.pos[0] - startX, v.pos[1] - startY);
				}
				fprintf(out, "textureState=%d ", world::textureStateValid());
				fprintf(out, "textures uploads=%lu hits=%lu reused=%lu evicted=%lu retries=%lu failures=%lu uploadUs=%lu peakUs=%lu readUs=%lu\n",
				        (u32)(w.uploads - uploadStart), world::textureHits, world::textureReuses,
				        world::textureEvictions, world::textureRetries, world::textureFailures,
				        world::textureUploadTotal, world::textureUploadPeak, textureReadTotal);
				fprintf(out, "colMissing=%lu colPending=%lu colUs=%lu\n", colMissing, colPending, colUs / frames);
				fprintf(out, "empty=%lu sparse=%lu patches=%lu\n", emptyFrames, sparseFrames, world::patchFrames);
				fprintf(out, "roads=%lu gaps=%lu missing=%lu\n", world::roadSamples, world::roadGaps, world::roadMissing);
				fprintf(out, "loads=%lu reloads=%lu evictions=%lu readyModels=%u freeBlock=%lu\n",
				        w.loads - loads, w.reloads - reloads, w.evictions - evictions, w.modelsReady,
				        (u32)mem::stats(mem::REGION_STREAM).largestFree);
				fprintf(out, "render=%lu worst=%lu sky=%lu cj=%lu vehicles=%lu reserve=%lu map=%lu scan=%lu peds=%lu polys=%lu verts=%lu models=%lu\n",
				        render / frames, worst, sky / frames, cj / frames, vehicles / frames, reserve / frames,
				        map / frames, scan / frames, pedestrians / frames, polygons / frames, vertices / frames, models / frames);
				fprintf(out, "storePeak=%lu calls=%lu yields=%lu overrun=%lu failures=%lu\n",
				        world::storePeak, world::storeCalls, world::storeYields, world::storeOverrun, world::storeFailures);
				fprintf(out, "legacy=%d samples=%lu missingBoth=%lu gaps=%lu lodDraws=%lu overflow=%lu\n",
				        world::legacyLod, world::lodSamples, world::lodMissing, world::lodGaps, world::lodDraws, world::lodOverflow);
				fprintf(out, "enabled=%d ", !world::disablePrediction);
				fprintf(out, "frames=%lu driving=%lu vblanks=%lu cpu=%lu peak=%lu missing=%lu near=%lu "
				        "starts=%lu used=%lu ready=%lu bytes=%lu pos=%.1f,%.1f heap=%d\n",
				        frames, driving, timing::vblanks() - initial, cpuTotal / frames, peak, missing, near,
				        w.predicted, w.predictedUsed, w.predictedReady, w.predictedBytes, player::g.x, player::g.y, (int)mem::check());
				world::atomicPosTest(out);
				paletteTest(out);
				fclose(out);
			}
		}
	}
	if (f >= 610) return;
#else
	if (f == 690) input::debugHold(0);
#endif
	profileDrive(f, car);

	static u32 start, cpu, drawn, poses, poseUs, driving, inView, readyInView;
	static u32 lastTick, lastVBlank, wait, peak, peakCpu, late, extra;
#ifdef SANOPENDREAS_RADAR_BG2
	static u32 frames, copies, ticksBG, deferred, overruns;
#endif
	static veh::Stats before;
	static subfb::UploadStats hud;
	static u32 scan, draw, models, candidates, culled, radarUs, maps;
	constexpr int ends[] = {210, 330, 690};
	for (int end : ends) {
		if (f == end - 60) {
			start = lastTick = video::presentTicks;
			lastVBlank = video::presentVBlanks;
			wait = peak = peakCpu = late = extra = 0;
			cpu = drawn = poses = poseUs = driving = inView = readyInView = 0;
#ifdef SANOPENDREAS_RADAR_BG2
			frames = radar::bgFrames;
			copies = radar::bgCopies;
			ticksBG = radar::bgTicks;
			deferred = radar::bgDeferred;
			overruns = radar::bgOverruns;
#endif
			hits = world::cacheHits;
			misses = world::cacheMisses;
			before = veh::stats();
			hud = subfb::uploads;
			scan = draw = models = candidates = culled = 0;
			radarUs = radar::mapUs;
			maps = radar::mapDraws;
		}
		if (f <= end - 60 || f > end) continue;
		// Compare consecutive returns from swiWaitForVBlank. At 30 FPS
		// each frame has a two-refresh budget, including the previous uploads.
		const u32 ticks = video::presentTicks - lastTick;
		const u32 blanks = video::presentVBlanks - lastVBlank;
		lastTick = video::presentTicks;
		lastVBlank = video::presentVBlanks;
		wait += video::waitTicks;
		if (ticks > peak) peak = ticks;
		if (timing::frameUs() > peakCpu) peakCpu = timing::frameUs();
		if (blanks > 2) { ++late; extra += blanks - 2; }
		cpu += timing::frameUs();
		const auto& ws = world::stats();
		scan += ws.scanUs;
		draw += ws.drawUs;
		models += ws.drawn;
		candidates += ws.candidates;
		culled += ws.culledFrustum;
		inView += peds::stats().inView;
		readyInView += peds::stats().readyInView;
		drawn += peds::stats().drawn;
		poses += peds::stats().posed;
		poseUs += peds::stats().poseUs;
		if (car >= 0 && player::driving() && player::vehicleId() == car) ++driving;
		if (f != end) return;
		u32 elapsed = timerTicks2usec(lastTick - start);
		const auto& vs = veh::stats();
		const u32 steps = vs.steps - before.steps;
		const u32 count = steps ? steps : 1;
		FILE* out = fopen("fat:/sanopendreas_asm.txt", end == 210 ? "w" : "a");
		if (!out) return;
		fprintf(out, "%s frame=%luus cpu=%luus drawn=%lu/60 poses=%lu poseUs=%lu steps=%lu awake=%lu step=%luus query=%luus pair=%luus inCar=%lu heap=%d\n",
		        end == 210 ? "walk" : end == 330 ? "crowd" : "drive",
		        elapsed / 60, cpu / 60, drawn, poses, poseUs, steps, vs.totalAwake - before.totalAwake,
		        (vs.totalStepUs - before.totalStepUs) / count, (vs.totalQueryUs - before.totalQueryUs) / count,
		        (vs.totalPairUs - before.totalPairUs) / count, driving, (int)mem::check());
#ifndef SANOPENDREAS_PREDICTTEST
		if (end == 690) {
			const float dx = player::g.x - driveX, dy = player::g.y - driveY;
			const auto* v = veh::get(car);
			fprintf(out, "vehicle slot=%d model=%d entered=%d movedCm=%d\n",
			        car, v ? v->modelId : -1, entered, entered && driving == 60 ? (int)(100 * sqrtf(dx*dx + dy*dy)) : -1);
		}
#endif
		fprintf(out, "textureState=%d\n", (int)world::textureStateValid());
		fprintf(out, "predict started=%lu used=%lu ready=%lu\n",
		        ws.predicted, ws.predictedUsed, ws.predictedReady);
		fprintf(out, "pedestrians inView=%lu ready=%lu drawn=%lu\n", inView, readyInView, drawn);
		fprintf(out, "pacing wait=%luus peak=%luus peakCpu=%luus late=%lu/60 extraVBlanks=%lu\n",
		        timerTicks2usec(wait) / 60, timerTicks2usec(peak), peakCpu, late, extra);
		const auto& up = subfb::uploads;
		fprintf(out, "hud uploads=%lu bytes=%lu us=%lu overruns=%lu\n",
		        up.count - hud.count, up.bytes - hud.bytes, timerTicks2usec(up.ticks - hud.ticks),
		        up.overruns - hud.overruns);
		const u32 redraws = radar::mapDraws - maps;
		fprintf(out, "render scan=%lu draw=%lu models=%lu candidates=%lu culled=%lu lists=%lu radar=%lu redraws=%lu\n",
		        scan / 60, draw / 60, models, candidates, culled, ws.listBytes,
		        redraws ? (radar::mapUs - radarUs) / redraws : 0, redraws);
#ifdef SANOPENDREAS_RADAR_BG2
		fprintf(out, "bg2 frames=%lu copies=%lu us=%lu deferred=%lu overruns=%lu\n",
		        radar::bgFrames - frames, radar::bgCopies - copies, timerTicks2usec(radar::bgTicks - ticksBG),
		        radar::bgDeferred - deferred, radar::bgOverruns - overruns);
#endif
		fprintf(out, "cache hits=%lu misses=%lu checksTotal=%lu errorsTotal=%lu invalidationsTotal=%lu\n",
		        world::cacheHits - hits, world::cacheMisses - misses,
		        world::cacheChecks, world::cacheErrors, world::cacheInvalidations);
		fprintf(out, "traffic calls=%lu physics=%lu us=%lu\n",
		        vs.trafficCalls - before.trafficCalls, vs.trafficPhysics - before.trafficPhysics,
		        timerTicks2usec(vs.trafficTicks - before.trafficTicks));
		fclose(out);
		if (end == 690) {
			writeDriveProfile();
			matrixTest();
			if (FILE* matrix = fopen("fat:/sanopendreas_matrix.txt", "a")) {
				rotationTest(matrix);
				lerpTest(matrix);
				vectorTest(matrix);
				vehicleMotionTest(matrix);
				proximityTest(matrix);
				groundTest(matrix);
				wheelTest(matrix);
				radarTest(matrix);
				world::frustumTest(matrix);
				world::atomicPosTest(matrix);
				paletteTest(matrix);
				world::cacheTest(matrix);
				fclose(matrix);
			}
		}
	}
}
#endif
