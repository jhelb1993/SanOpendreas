#pragma once

#include "platform/timing.h"

#define PERF_HOT_CODE ITCM_CODE
#define PERF_HOT_BSS DTCM_BSS

namespace perf {

using Tick = u32;
inline Tick ticks() { return timing::ticks(); }
inline u32 usSince(Tick start) { return timing::usSince(start); }

}
