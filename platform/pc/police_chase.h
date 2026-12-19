#pragma once
#include "platform/pc/car.h"

namespace pc_police {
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
}
