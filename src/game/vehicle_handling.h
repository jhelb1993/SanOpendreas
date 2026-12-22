#pragma once
#include <math.h>

namespace handling {
// GTA speed and acceleration are per 50 Hz tick. Floating-point solvers
// use metres, seconds and radians. The DS keeps Q8.24 in game units.
constexpr float Hz=50.f, Rad=.01745329252f;
constexpr float speed(float v) { return v*Hz; }
constexpr float acceleration(float a) { return a*Hz*Hz; }
constexpr double Up=.6667, Down=.42, ReverseGate=.01, DriveScale=.4;
constexpr int gearFactor(unsigned flags) { return flags&1 ? 5 : flags&2 ? 4 : 3; }
constexpr float ContactGrip=2.5f;
constexpr float axleForce(float force,float bias,bool front) {
    return force*2*(front ? bias : 1-bias);
}
struct Gear { float down,up,accel; };

// cTransmission::InitGearRatios and CalculateDriveAcceleration.
// Gear zero is reverse. The overlap between adjacent ratios prevents hunting.
inline void transmission(Gear (&gears)[7],int n,float top,float reverse,float accel,unsigned flags) {
    const float half=top/(2*n),base=accel*float(DriveScale);
    float prev=0,down=-speed(ReverseGate);
    gears[0]={reverse,down,base*(n>1 ? 4.5f : 1.f)};
    for (int i=1;i<=n;i++) {
        const float end=half+(top-half)*i/n;
        const float ratio=n>1 ? float(n-i)/(n-1) : 0;
        gears[i]={down,i==n ? top : prev+float(Up)*(end-prev),base*(1+gearFactor(flags)*ratio*ratio)};
        down=prev+float(Down)*(end-prev);
        prev=end;
    }
}
inline int shift(const Gear (&gears)[7],int n,int current,float gas,float v) {
    if (current>n) current=n;
    while (current<n && v>gears[current].up && (current || gas>0)) ++current;
    while (current>0 && v<gears[current].down && (current>1 || gas<0)) --current;
    return current;
}
constexpr bool braking(float pedal,float forward) {
    // CAutomobile::ProcessControlInputs checks speed before pedal magnitude.
    return (pedal<0 && forward>=speed(ReverseGate)) || (pedal>0 && forward<=-speed(ReverseGate)); }

// CAutomobile::ProcessControlInputs and ProcessControl
inline float steer(float raw,float input,float dt) {
    input=fminf(1,fmaxf(-1,input));
    raw+=(input-raw)*fminf(1,Hz*dt/5);
    return fminf(1.f,fmaxf(-1.f,raw));
}
inline float wheelAngle(float raw,float lock,float forward,float side,float grip,
                        bool hand,bool supported,bool bike=false) {
    const bool counter=raw*side<0 && fabsf(side)>2.5f;
    if (bike || (supported && forward>.5f && !hand && !counter))
        lock=fminf(lock,asinf(fminf(1,40*grip/fmaxf(.01f,forward*forward))));
    return lock*raw*fabsf(raw);
}

// Reduced CBike::ProcessControl for the two floating-point backends.
// Pitch is positive on the rear axle. The solver owns ground contacts.
struct Bike { float wheelie,stoppie,rearStability,frontStability,top; };
struct Balance { float steering,brake; bool fell; };
inline Balance balance(const Bike& bike,float& pitch,float& rate,float v,float gas,
                       float pull,float side,bool hand,float brake,float dt) {
    auto smooth=[](float x,float lo,float hi) {
        float t=fminf(1,fmaxf(0,(x-lo)/(hi-lo)));
        return t*t*(3-2*t);
    };
    const bool front=pitch<0 || (!pitch && gas<0);
    const float sign=front ? -1.f : 1.f;
    const float limit=front ? bike.stoppie : bike.wheelie;
    const float stability=front ? bike.frontStability : bike.rearStability;
    // Opposing input lowers the raised wheel before the other axle lifts.
    const float load=gas*pull>0 && !hand ? sign*pull : 0;
    float speed=smooth(v,front ? 2.f : 1.5f,front ? 6.f : 4.f);
    if (!front) speed*=1-smooth(v,.76f*bike.top,bike.top);
    const float lift=load*speed-.65f-.42f*fabsf(side);
    float authority=1,decel=0;
    if (pitch || lift>0) {
        rate+=(sign*lift*4.35f*limit-rate)*(dt*9/(.5f+stability));
        pitch+=rate*dt;
        if (pitch*sign<=0) pitch=rate=0;
        authority-=.65f*fminf(1,fabsf(pitch)/limit);
    }
    if (pull<-.18f && gas<0 && !hand && v>=0)
        decel=brake+(2.7f+6*fmaxf(0,-pull-.65f)-brake)*speed;
    return {authority,decel,pitch>bike.wheelie || pitch<-bike.stoppie};
}
}
