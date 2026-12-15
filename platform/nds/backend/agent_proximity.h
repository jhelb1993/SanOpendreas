#pragma once
#include <stdint.h>

// Conservative XY filters. Distances are rounded up to eighths of a metre.
extern "C" uint32_t agentXY(float x, float y);
extern "C" bool agentInBox(uint32_t origin, float x, float y, unsigned reach8);
extern "C" unsigned agentNearMask(const uint32_t* xy, unsigned count, uint32_t origin, unsigned reach8);
// Reject only cars behind us or outside both lane widths in scm::inLane.
extern "C" bool trafficLaneCandidate(const float* pos, const float* forward,
                                     const float* right, const float* other);
// Consecutive float triplets for pos/right/fwd and bmin/bmax.
extern "C" bool pedVehicleCandidate(const float* pos, const float* bmin,
                                    const float* point, float radius);

// Low word +1 inside, -1 outside, 0 for a float retry. Only an inside
// result carries packed Q6 deltas in the high word.
extern "C" uint64_t agentRangeXY(const float* from, const float* to, float radius);
// 1, 2 or 4 ticks at 13 and 25 metres. Zero requests an exact test.
extern "C" unsigned agentThinkPeriod(const float* from, const float* to);
extern "C" int agentFacing(uint32_t delta, int sine, int cosine);
extern "C" bool pedThreatCandidate(const float* pos, const float* velocity, const float* ped);

inline bool agentWithin(const float* from, const float* to, float radius) {
	const int32_t result = int32_t(agentRangeXY(from, to, radius));
	if (result) return result > 0;
	const float dx = to[0] - from[0], dy = to[1] - from[1];
	return dx * dx + dy * dy < radius * radius;
}
