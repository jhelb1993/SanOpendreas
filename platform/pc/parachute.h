#pragma once
extern "C" {
#include "platform/pc/gameplay.h"
}

namespace pc_chute {
// On-foot animation indices in the SA:MP animation table.
constexpr unsigned animations[]={958,959,961,962,971,965,963,976,978,967};
static_assert(sizeof animations/sizeof *animations==PC_MOTION_COUNT-PC_SKYDIVE);
inline unsigned animation(int motion) {
    return motion>=PC_SKYDIVE && motion<PC_MOTION_COUNT ? animations[motion-PC_SKYDIVE] : 0;
}
inline bool canopy(unsigned id) {
    return id==971 || id==965 || id==963 || id==976 || id==978;
}
void draw(float x,float y,float z,float heading,unsigned id,float phase);
void bail(float x,float y,float z,float heading,float speed,float vz);
float verticalSpeed();
bool airborne();
}
