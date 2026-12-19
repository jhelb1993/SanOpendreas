#pragma once
#include "platform/vita/world_pack.h"

// CTR3 stores raw meshes and tiled RGBA4. The directory CRC covers
// one model-space bounding sphere per record and the model catalog.
constexpr uint32_t CTR_WORLD_MAGIC = 0x33525443;
struct CtrBounds {
    float x, y, z, radius;
};
inline bool ctrDimension(unsigned n) { return n >= 8 && n <= VW_SIDE && !(n & (n - 1)); }

namespace vita {
const vw_place *worldPlaces(unsigned &count);
}
