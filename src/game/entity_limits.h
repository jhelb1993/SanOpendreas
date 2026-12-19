#pragma once

namespace entity_limits {
// The runtime, SCM handles and multiplayer vehicle slots share one index.
// Host::linked and the hoist flags are 32-bit masks.
#if defined(ARM9)
constexpr int Vehicles=12;
#elif defined(__3DS__)
constexpr int Vehicles=16, Players=40, Objects=320;
#elif defined(__vita__)
constexpr int Vehicles=20, Players=48, Objects=384;
#else
constexpr int Vehicles=24, Players=64, Objects=512;
#endif
static_assert(Vehicles<=32);
}
