#pragma once
#include <stdint.h>

namespace entity_limits {
// The runtime, SCM handles and multiplayer vehicle slots share one index.
#if defined(ARM9)
constexpr int Vehicles=12;
#elif defined(__3DS__)
constexpr int Vehicles=16, Players=40, Objects=320;
#elif defined(__vita__)
constexpr int Vehicles=20, Players=48, Objects=384;
#elif defined(PC_DEFAULT_LOWEND)
constexpr int Vehicles=32, Players=96, Objects=640;
#else
constexpr int Vehicles=64, Players=128, Objects=768;
#endif

template<bool Wide> struct Mask { using Type=uint32_t; };
template<> struct Mask<true> { using Type=uint64_t; };
using VehicleMask=Mask<(Vehicles>32)>::Type;
static_assert(Vehicles<=sizeof(VehicleMask)*8);
constexpr VehicleMask vehicleBit(unsigned index) { return VehicleMask{1}<<index; }
inline int firstVehicle(VehicleMask bits) {
    if constexpr (sizeof(VehicleMask)>4) return __builtin_ctzll(bits);
    return __builtin_ctz(bits);
}
}
