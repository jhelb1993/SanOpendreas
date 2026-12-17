#pragma once
#include <stdint.h>
#include <time.h>
#include "platform/frame_clock.h"
using u32=uint32_t;
namespace timing {
using frame_clock::vblanks;
inline uint32_t ticks() {
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC,&now);
    return uint32_t(now.tv_sec)*1000000u+uint32_t(now.tv_nsec/1000);
}
inline uint32_t usSince(uint32_t start) { return ticks()-start; }
}
