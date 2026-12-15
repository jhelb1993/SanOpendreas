#pragma once

#include <stddef.h>
#include <stdint.h>
#include "assets/ds_formats.h"

static_assert(offsetof(ds::GeometryHeader, numVerts) == 0 && offsetof(ds::GeometryHeader, posExp) == 9 &&
              offsetof(ds::GeometryHeader, offset) == 12);
extern "C" {
int skinCollectSlots(uint8_t*, uint8_t*, const uint8_t*, unsigned, unsigned, unsigned);
void skinCopyBinds(int32_t (*)[12], const int32_t*, const uint8_t*, unsigned);
void skinSortTriangles(const uint16_t*, const uint8_t*, unsigned, unsigned, uint16_t*);
uint64_t skinPosition(const int16_t*, const ds::GeometryHeader*);
void vehiclePosition(const int16_t*, const ds::GeometryHeader*, unsigned, int32_t*);
int32_t skinLowestZ(const int16_t (*)[3], const ds::GeometryHeader*, const uint8_t*, const int32_t*, int32_t, unsigned);
int32_t skinBindLowestZ(const int16_t (*)[3], const ds::GeometryHeader*, int32_t);
uint32_t skinTexcoord(const int16_t*, int, int, int);
}
