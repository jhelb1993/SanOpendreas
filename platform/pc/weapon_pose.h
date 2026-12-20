#pragma once
#include <cmath>

namespace pc_weapons {
// CWeaponInfo::LoadWeaponData stores loop markers in 30 Hz frames.
// The shared animation sampler advances in 60 Hz ticks.
struct FireLoop {
    int start,end,fire;
    int sample(int age) const {
        if (start<0 || end<=start || end>300 || fire<start || fire>end)
            return 12;
        if (age<0 || age>=2*(end-fire)) return 2*start;
        return 2*fire+age;
    }
};

// A render-only displacement. AimSync, bullet trajectories and ammo
// continue to use the unmodified simulation state.
inline float recoil(int type,int age,bool duck) {
    if (age<0 || age>=12) return 0;
    static constexpr float kick[]={.014f,.009f,.034f,.043f,.052f,.031f,.009f,
                                   .008f,.018f,.013f,.009f,.029f,.038f};
    const float peak=type==38 ? .006f : type>=22 && type<=34 ? kick[type-22] : 0;
    const float t=age<2 ? (age+1)*.5f : (12-age)*.1f;
    return peak*t*t*(3-2*t)*(duck ? .65f : 1.f);
}

inline float reloadBlend(int age,int length) {
    if (age<=0 || age>=length) return 0;
    const float fade=fminf(7.f,length*.2f);
    const float t=fminf(1.f,fminf(age,length-age)/fade);
    return t*t*(3-2*t);
}
float reloadWeight(int type,int age,bool local);
}
