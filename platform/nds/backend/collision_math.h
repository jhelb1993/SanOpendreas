#pragma once
#include <stdint.h>

struct ColLeafStack {
	uint32_t count;
	uint16_t pending[48];
};

extern "C" {
uint64_t colNextInRange(const void* first, unsigned count, const void* models, const int32_t* focus);
void colBuildNear(void* near, const void* instance, const void* model);
int32_t colBoxExit(const void* box, const int32_t* centre, int32_t* direction);
void colSegmentBounds(const int32_t*, const int32_t*, int32_t*, int32_t*);
int colSkipBoxes(const void*, int, const int32_t*, const int32_t*);
int colSkipSpheres(const void*, int, const int32_t*, const int32_t*);
int colSkipFocus(const void*, int, const int32_t*, const int32_t*);
int colSkipBuildings(const void*, int, const int32_t*, const int32_t*);
uint32_t colNearMask(const void* near, unsigned count, const int32_t* lo, const int32_t* hi);
uint32_t colNextLeaf(const void* nodes, const int32_t* lo, const int32_t* hi, ColLeafStack* stack);
void colRayCu(const float* a, const float* b, int32_t* wa, int32_t* wb);
void gxGroundFace(volatile uint32_t* port, const int16_t* const* tri);
void colLocal(const void* near, const int32_t* world, int32_t* local);
void colLocalPair(const void* near, const int32_t* a, int32_t* outA, const int32_t* b, int32_t* outB);
void colWorldDir(const void* near, const int32_t* local, int32_t* world);
int colOverlap16(const int16_t*, const int16_t*, const int32_t*, const int32_t*);
int colOverlap32(const int32_t*, const int32_t*, const int32_t*, const int32_t*);
int colSphereNear(const void* near, int count, const int32_t* centre, int32_t radius);
int colSphereFocus(const void* slots, int count, const int32_t* centre, int32_t radius);
int colRayPlane(const int32_t* start, const int32_t* end, const int16_t* vertex, const int16_t* normal, int64_t* planes);
int colFaceBounds(const int16_t* const*, const int32_t*, const int32_t*);
int colClampBox(const int16_t*, const int16_t*, const int32_t*, int32_t*);
int64_t colPlane(const int32_t* point, const int16_t* vertex, const int16_t* normal);
void colLerp16(const int16_t*, const int16_t*, int32_t t, int32_t* out);
void colLerp32(const int32_t*, const int32_t*, int32_t t, int32_t* out);
void colProject(const int16_t*, const int16_t*, const int32_t*, int64_t* terms);
int colInside(const int16_t* const*, const int16_t* normal, const int32_t* hit);
void modelBounds16(const int16_t (*xyz)[3], unsigned count, int32_t* lo, int32_t* hi);
}
