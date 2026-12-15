#pragma once
#include <stdint.h>

// Camera axes are forward, right and up in signed Q12. Cull returns
// +1 inside, -1 outside or 0 to retry the original float plane tests.
extern "C" void pedCameraAxes(const float* axes, int16_t* out);
extern "C" int pedCull(const float* eye, const int16_t* axes, float radius, const float* point);
extern "C" void pedVisibleInsert(void* entries, unsigned count, int index, float distanceSquared);
extern "C" int pedPoseRateSquared(float distanceSquared);
extern "C" uint64_t pedAnimWeights(const float* first, unsigned stride, int32_t* weights);
extern "C" void gxPedMatrix(volatile int32_t* port, int32_t sine, int32_t cosine, const int32_t* translation);
