#if defined(GTASADS_DEBUG) && defined(GTASADS_ASMTEST)
#include <nds.h>
#include <initializer_list>
#include "platform/fs.h"
#include "render/renderer.h"
#include <stdio.h>
#include <string.h>

#include "backend/palette.h"
#include "backend/radar_row.h"
#include "game/anim.h"
#include "game/cj.h"
#include "game/collision.h"
#include "game/fx.h"
#include "game/hud/subfb.h"
#include "game/hud/radar.h"
#include "game/world.h"
#include "game/cutscene.h"
#include "game/peds.h"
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

// Give both variants the same call boundary and memory accesses. noipa
// prevents GCC from folding repeated calls or specializing the inputs.
template<bool arm>
__attribute__((noipa)) static fx::q vectorDot(const fx::V& a, const fx::V& b) {
	if constexpr (!arm) return fx::dot(a, b);
	uint32_t lo, hi;
	asm("smull %0, %1, %2, %3\n\t"
	    "smlal %0, %1, %4, %5\n\t"
	    "smlal %0, %1, %6, %7"
	    : "=&r"(lo), "=&r"(hi)
	    : "r"(a.x), "r"(b.x), "r"(a.y), "r"(b.y), "r"(a.z), "r"(b.z));
	return (fx::q)((lo >> 24) | (hi << 8));
}

static inline fx::q determinant(fx::q a, fx::q b, fx::q c, fx::q d) {
	uint32_t lo, hi, subLo, subHi;
	asm("smull %0, %1, %4, %5\n\t"
	    "smull %2, %3, %6, %7\n\t"
	    "subs %0, %0, %2\n\t"
	    "sbc %1, %1, %3"
	    : "=&r"(lo), "=&r"(hi), "=&r"(subLo), "=&r"(subHi)
	    : "r"(a), "r"(b), "r"(c), "r"(d) : "cc");
	return (fx::q)((lo >> 24) | (hi << 8));
}

template<bool arm>
__attribute__((noipa)) static fx::V vectorCross(const fx::V& a, const fx::V& b) {
	if constexpr (!arm) return fx::cross(a, b);
	return {determinant(a.y, b.z, a.z, b.y), determinant(a.z, b.x, a.x, b.z),
	        determinant(a.x, b.y, a.y, b.x)};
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
	asm volatile("" : : "m"(v));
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

#ifdef GTASADS_PREDICTTEST
namespace renderer { extern u32 skyUs, playerUs, reserveUs; }
#endif
namespace world {
#ifdef GTASADS_PREDICTTEST
extern bool disablePrediction, legacyLod;
extern u32 storePeak, storeCalls, storeYields, storeOverrun, storeFailures;
extern u32 patchFrames, roadSamples, roadGaps, roadMissing;
bool textureStateValid();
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
	if (FILE* out = fopen("fat:/gtasads_matrix.txt", "w")) {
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
	FILE* out = fopen("fat:/gtasads_drive.csv", "w");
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
#ifdef GTASADS_PREDICTTEST
	static bool occupied;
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
#ifdef GTASADS_PREDICTTEST
		if (FILE* flag = fopen("fat:/gtasads_bike.txt", "r")) {
			bike = true;
			fclose(flag);
		} else if (FILE* flag = fopen("fat:/gtasads_carjack.txt", "r")) {
			occupied = true;
			fclose(flag);
		}
		// Free the visible set for the test vehicle before measuring the rebuilt street.
		if (bike || occupied) world::suspend();
#endif
		car = veh::spawnInFront(vehdata::findModel(bike ? 522 : 492));
	}
#ifdef GTASADS_PREDICTTEST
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
#endif
	if (f == 420) {
		if (bike) player::enterVehicleNow(car);
		else input::debugHold(KEY_Y);
	}
	if (f == 423) input::debugHold(0);
	if (f == 610) input::debugHold(KEY_UP);
#ifdef GTASADS_PREDICTTEST
	if (f == 1) {
		if (FILE* flag = fopen("fat:/gtasads_legacy_lod.txt", "r")) {
			world::legacyLod = true;
			fclose(flag);
		}
		if (FILE* flag = fopen("fat:/gtasads_no_prediction.txt", "r")) {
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
			if (FILE* out = fopen("fat:/gtasads_prediction.txt", "w")) {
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
#ifdef GTASADS_RADAR_BG2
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
#ifdef GTASADS_RADAR_BG2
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
		if (car >= 0 && player::vehicleId() == car) ++driving;
		if (f != end) return;
		u32 elapsed = timerTicks2usec(lastTick - start);
		const auto& vs = veh::stats();
		const u32 steps = vs.steps - before.steps;
		const u32 count = steps ? steps : 1;
		FILE* out = fopen("fat:/gtasads_asm.txt", end == 210 ? "w" : "a");
		if (!out) return;
		fprintf(out, "%s frame=%luus cpu=%luus drawn=%lu/60 poses=%lu poseUs=%lu steps=%lu awake=%lu step=%luus query=%luus pair=%luus inCar=%lu heap=%d\n",
		        end == 210 ? "walk" : end == 330 ? "crowd" : "drive",
		        elapsed / 60, cpu / 60, drawn, poses, poseUs, steps, vs.totalAwake - before.totalAwake,
		        (vs.totalStepUs - before.totalStepUs) / count, (vs.totalQueryUs - before.totalQueryUs) / count,
		        (vs.totalPairUs - before.totalPairUs) / count, driving, (int)mem::check());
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
#ifdef GTASADS_RADAR_BG2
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
			if (FILE* matrix = fopen("fat:/gtasads_matrix.txt", "a")) {
				rotationTest(matrix);
				lerpTest(matrix);
				vectorTest(matrix);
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
