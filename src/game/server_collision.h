#pragma once
#include <stdint.h>

namespace col {
// The streaming cache owns the packed records outside the world LRU.
#if defined(__3DS__)
constexpr unsigned ServerSlots=16, ServerBytes=512*1024;
#elif defined(__vita__)
constexpr unsigned ServerSlots=32, ServerBytes=1024*1024;
#elif defined(PC_DEFAULT_LOWEND) || defined(__ANDROID__) || defined(__SWITCH__)
constexpr unsigned ServerSlots=64, ServerBytes=2*1024*1024;
#else
constexpr unsigned ServerSlots=128, ServerBytes=4*1024*1024;
#endif
int bindServerModel(unsigned slot,void* record,uint16_t radius);
}
