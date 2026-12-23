#pragma once
#include "game/anim.h"

namespace pc_ped {
struct State;
void snapshotTransition(int slot,anim::Player& pose,const State& state,anim::Local* out);
bool movingCycle(unsigned id);
float nativeAnimation(int op,const char* name,float value);

// Carry sub-tick time across clips of different lengths. A seek to the
// very end of a looping stride is equivalent to the next left foot start.
inline float stridePhase(const anim::Player& p,float fraction) {
    return p.duration>0 && p.time<p.duration ? (p.time+fraction)/p.duration : 0.f;
}
inline float resumeStride(anim::Player& p,float phase) {
    const float time=phase*p.duration;
    anim::setTime(p,int(time));
    return time-int(time);
}
}
