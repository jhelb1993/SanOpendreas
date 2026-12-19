#pragma once
#include "platform/pc/car.h"

namespace pc_car {
// The chassis solver stores pitch and roll around heading-relative axes.
// Bound the 50 Hz angular increment to half a radian as in veh::setTurnSpeed.
inline void setWorldTurn(Car& c,float x,float y,float z,bool add) {
    float co=cosf(c.heading),si=sinf(c.heading);
    auto set=[add](float& rate,float value) {
        rate=fmaxf(-25.f,fminf(25.f,(add ? rate : 0.f)+value));
    };
    set(c.pitchRate,x*co+y*si);
    set(c.rollRate,y*co-x*si);
    set(c.yawRate,z);
}
}
