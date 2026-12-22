#pragma once
#include "platform/pc/car.h"

namespace pc_car {
bool looseBikeSurface(uint8_t surface);

// CBike::ProcessControlInputs (0x6BE310) supplies a signed square request.
// CBike::ProcessControl (0x6BAA88) caps the lock before applying that request.
// The original traction factor 10 / 50^2 cancels the speed conversion to m/s.
inline float bikeWheelAngle(const Model& m,float raw,float forward,float roll,
                            bool grounded,uint8_t surface) {
    float lock=m.handling.steering_lock*handling::Rad;
    if (grounded && forward>.01f*handling::Hz) {
        float grip=tyreGrip(1,0)*m.handling.traction_mult*m.special[7];
        if (looseBikeSurface(surface)) grip*=m.special[8];
        float cap=asinf(fminf(1,10*grip/(forward*forward)));
        // Positive roll leans right, positive steering turns left.
        if (raw*roll>0) cap*=2;
        lock=fminf(lock,cap);
    }
    return lock*raw*fabsf(raw);
}
}
