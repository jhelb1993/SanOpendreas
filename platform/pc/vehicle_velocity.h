#pragma once
#include <cmath>
#include "platform/pc/car.h"

namespace pc_car {
// CVehicle::SetRotation uses SCM 0175. Change the vehicle basis without
// redirecting its world-space velocity or moving it to an old snapshot.
inline void setWorldHeading(Car& c,float degrees) {
    if (!std::isfinite(degrees)) return;
    const float angle=remainderf(degrees,360.f)*.01745329252f;
    const float delta=angle-c.heading;
    if (delta!=0) {
        const float co=cosf(delta),si=sinf(delta);
        const float speed=c.speed;
        c.speed=speed*co-c.lateral*si;
        c.lateral=c.lateral*co+speed*si;
        c.heading=angle;
    }
}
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
