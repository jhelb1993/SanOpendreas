#pragma once

namespace vehicle_action {
// Manual road vehicle tasks only. Script/server warps bypass door tasks.
enum class Stage { Free, Approach, Open, Pull, Enter, Shut, Shuffle, Leave, Close, JumpOut };
enum class Seat { Keep, Take, Release, Reject };
struct Transition { Stage next; Seat seat=Seat::Keep; };

// CTaskComplexEnterCarAsDriver / CTaskComplexLeaveCar. Recheck the driver
// after the pull and before claiming the seat. Passengers never displace it.
constexpr Transition finish(Stage stage,bool driverPresent,bool direct,bool shuffle,bool exiting=false) {
    switch (stage) {
    case Stage::Approach: return {direct ? Stage::Enter : Stage::Open};
    case Stage::Open: return {driverPresent ? Stage::Pull : Stage::Enter};
    case Stage::Pull: return driverPresent ? Transition{Stage::Free,Seat::Reject} : Transition{Stage::Enter};
    case Stage::Enter:
        if (!driverPresent && !direct) return {Stage::Shut};
        break;
    case Stage::Shut:
        if (!driverPresent && shuffle) return {Stage::Shuffle};
        break;
    case Stage::Shuffle:
        if (exiting) return {Stage::Leave};
        break;
    case Stage::Leave: return {direct ? Stage::Free : Stage::Close,Seat::Release};
    case Stage::JumpOut: return {Stage::Free,Seat::Release};
    default: return {Stage::Free};
    }
    return {Stage::Free,driverPresent ? Seat::Reject : Seat::Take};
}

// CVehicle::CanPedJumpOutCar. Squared horizontal velocity in m²/s²,
// converted from the original 50 Hz thresholds of .07, .10 and .50.
constexpr bool canRoll(float forward,float side,bool bike,bool rearBlocksDriver=false) {
    const float v2=forward*forward+side*side;
    return bike ? !rearBlocksDriver && v2>=175.f : v2>=250.f && v2<=1250.f;
}
constexpr int releaseTicks(bool saddle) { return saddle ? 22 : 5; }
constexpr float releaseTime(bool saddle) { return saddle ? .35f : .07f; }
constexpr float smooth(float t,float start,float end) {
    const float x=(t-start)/(end-start);
    return x<=0 ? 0 : x>=1 ? 1 : x*x*(3-2*x);
}
constexpr float hinge(Stage stage,float t,float current) {
    switch (stage) {
    case Stage::Open: return smooth(t,.2f,.65f);
    case Stage::Shut: return 1-smooth(t,.15f,.6f);
    case Stage::Leave: return smooth(t,0,.3f);
    case Stage::Close: return 1-smooth(t,.25f,.65f);
    default: return current;
    }
}

// CDamageManager. Emit effects only when a component changes state.
// Each backend maps its own DFF parts and tyre order into the mask.
template<class T> inline bool mark(T& mask,unsigned bits) {
    const T fresh=T(bits & ~mask);
    mask|=fresh;
    return fresh!=0;
}
template<class T> inline bool puncture(T& mask,unsigned bits,bool protectedTyres=false) {
    return !protectedTyres && mark(mask,bits&15u);
}
template<class Health> constexpr Health afterHit(Health hp,int loss) {
    return !hp || loss<=0 ? hp : loss>=hp ? Health(1) : hp-loss;
}

// CAutomobile::ProcessCarOnFireAndExplode. Keep one HP during the fuse.
constexpr int FireThreshold=250, FuseSeconds=5, WreckSeconds=20;
constexpr float BlastRadius=9.f;
constexpr float blastPower(float distance,float radius=BlastRadius) {
    return distance>=radius ? 0.f : 140.f*(1-distance/radius);
}
constexpr int blastDamage(float power) { return int(power*9); }
constexpr int occupantDamage(int hp,int armour,bool online=false) { return online ? 200 : hp+armour; }
template<class T> inline bool advanceFire(T& timer,T elapsed,T limit) {
    if (timer>=limit) return false;
    timer+=elapsed;
    return timer>=limit;
}
}
