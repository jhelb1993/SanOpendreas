#pragma once
#include <math.h>

namespace pursuit {
// CCarAI::FindPoliceCarMissionForWantedLevel and eCarMission (SCM 00AF).
enum ChaseMission { RamFar=2, RamClose, BlockFar, BlockClose, HandbrakeStop };
inline bool pursuitMission(int mission) { return mission>=RamFar && mission<=HandbrakeStop; }
inline int chooseMission(int stars,unsigned roll) {
    const int block=stars<=1 ? 4 : stars==2 ? 3 : stars==3 ? 2 : 1;
    return int(roll%4)<block ? BlockFar : HandbrakeStop;
}
// CCarAI::FindPoliceCarSpeedForWantedLevel. AI units are game speed
// times 60. The desktop integration uses metres per second (times 50).
inline float cruiseSpeed(int stars,float flat) {
    float factor=stars==3 ? .9f : stars==4 ? 1.2f : stars==5 ? 1.25f : 1.3f;
    int ai=stars<=1 ? 25 : stars==2 ? 34 : int(flat*60*factor);
    return fminf(40,ai*(50.f/60));
}
inline float chaseSpeed(float cruise,int stars,float distance,bool driving,float speed) {
    // CCarAI::MellowOutChaseSpeed
    if (stars<=2) {
        int ai=driving ? (distance<10 ? (stars==1 ? 15 : 27) : distance<20 ? (stars==1 ? 22 : 30) : 0)
                       : (distance<20 ? 5 : distance<40 ? (stars==1 ? 13 : 18) : 0);
        if (ai) cruise=fminf(cruise,ai*(50.f/60));
    }
    if (!driving && speed<3.5f && distance<=30) cruise=fminf(cruise,10*(50.f/60));
    return cruise;
}

// CCarAI::UpdateCarAI. Velocities in m/s, timers in 60 Hz simulation ticks.
constexpr int ConfirmStop=12;
inline int confirm(int previous,int ticks,bool driving,float speed,bool ram=false) {
    if (!driving || speed>=(ram ? 2.5f : 2.f)) return 0;
    return previous+ticks<ConfirmStop ? previous+ticks : ConfirmStop;
}
inline bool dismount(bool disabled,bool driving,bool inverted,int slow,int stuck,
                     float distance,float height,float speed) {
    return (disabled || !driving || inverted || slow>=ConfirmStop) &&
           (distance<=10 || (stuck>=24 && distance<25)) && fabsf(height)<3 && speed<2;
}
inline float roadLead(float speed) { return fminf(2.f,45.f/fmaxf(1,speed)); }
inline float intercept(float distance,float wanted,float speed,bool ram) {
    if (speed<2) return 0;
    return fminf(1.25f,distance/fmaxf(8,wanted+speed*.5f))+(ram ? 0 : 3.5f/speed);
}
inline float approachSpeed(float wanted,float cruise,float distance,bool driving,
                           bool direct,float forward,float traction) {
    if (direct && !driving && forward>.8f*distance)
        wanted=fmaxf(wanted,fminf(13.f,cruise));
    if (distance<=20 && !direct) return wanted;
    const float decel=direct ? 12.f : 8.f;
    return fminf(wanted,sqrtf(2*decel*fminf(1,traction)*fmaxf(0,distance-(driving ? 7.f : 5.f))));
}
struct Budget { float unseen,absolute; };
inline bool retire(Budget budget,float distance,int stuck,bool hidden) {
    return distance>budget.absolute || (hidden && (distance>budget.unseen || (stuck>480 && distance>30)));
}
}
