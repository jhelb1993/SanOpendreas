#pragma once

namespace vehicle_environment {
// CVehicle::GetVehicleLightsStatus. Derive a stable 15-bit seed from
// the pool slot without advancing the traffic or weather RNG.
constexpr unsigned lightSeed(unsigned slot) {
    return ((slot+1u)*2654435769u)>>17;
}

struct Lighting {
    unsigned hour, minute;
    unsigned visibilityThreshold;

    bool automatic(unsigned slot) const {
        const unsigned seed=lightSeed(slot);
        return hour>=21 || hour<6 || (hour==20 && minute>seed%64) ||
               (hour==6 && minute<seed%64) || visibilityThreshold>seed;
    }
};

inline Lighting lighting(unsigned hour,unsigned minute,float fog,float wet) {
    const float threshold=(fog>wet ? fog : wet)*50000.f;
    const unsigned whole=unsigned(threshold);
    return {hour,minute,whole+(threshold>float(whole))};
}

// CAutomobile::ProcessCarWheelPair, for adhesion groups beyond ROAD.
constexpr unsigned offroadPercent(unsigned group,unsigned flags) {
    return group<=2 ? 100 : flags&0x200000 ? 140 : flags&0x100000 ? 115 : 100;
}
}
