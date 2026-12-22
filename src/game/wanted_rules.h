#pragma once
#include <stdint.h>

namespace wanted_rules {
// CCrime::ReportCrime and CWanted::ReportCrimeNow. Backends supply witnesses,
// victim tracking and time. These rules never access the active player.
enum class Crime : uint8_t {
    None, Assault, AssaultCop, Shooting, ShootCop, Stab, StabCop,
    HitAndRun, RunOverCop, Burn, BurnCop, Explosion, Wreck, Theft, Aim, FireWeapon, AircraftWreck
};
constexpr unsigned points(Crime c) {
    constexpr uint16_t value[]={0,5,45,30,80,35,100,18,80,20,80,25,70,15,2,0,400};
    static_assert(sizeof(value)/sizeof(*value)==unsigned(Crime::AircraftWreck)+1);
    return value[unsigned(c)];
}
// CVehicle::InflictDamage and CCrime::FindImmediateDetectionRange.
// RC Baron, Raider and Goblin use the ordinary wreck penalty.
constexpr Crime wreck(int model,bool aircraft) {
    return aircraft && model!=464 && model!=465 && model!=501 ? Crime::AircraftWreck : Crime::Wreck;
}
constexpr int radius(Crime c) {
    return c==Crime::Explosion || c==Crime::AircraftWreck ? 60 : c==Crime::Wreck ? 30 : 14;
}
constexpr int minimum(Crime c,bool witnessed) {
    if (c==Crime::ShootCop || c==Crime::StabCop) return 2;
    return c==Crime::AssaultCop || witnessed ? 1 : 0;
}
constexpr Crime damage(bool cop,int weapon,bool vehicle=false) {
    if (vehicle) return cop ? Crime::RunOverCop : Crime::HitAndRun;
    if (weapon==4) return cop ? Crime::StabCop : Crime::Stab;
    if (weapon==37 || weapon==18) return cop ? Crime::BurnCop : Crime::Burn;
    if (weapon<=9) return cop ? Crime::AssaultCop : Crime::Assault;
    return cop ? Crime::ShootCop : Crime::Shooting;
}

// CWanted::UpdateWantedLevel / SetWantedLevel. A script sets a preset
// above the threshold so the first tick of decay preserves the new star.
constexpr int clampLevel(int level) { return level<0 ? 0 : level>6 ? 6 : level; }
constexpr int stars(uint32_t chaos) {
    constexpr uint16_t threshold[]={50,180,550,1200,2400,4600};
    int level=0;
    while (level<6 && chaos>=threshold[level]) ++level;
    return level;
}
constexpr uint32_t limit(int cap) {
    constexpr uint16_t maximum[]={0,115,365,875,1800,3500,6900};
    return maximum[clampLevel(cap)];
}
constexpr uint32_t preset(int level,int cap=6) {
    constexpr uint16_t values[]={0,70,200,570,1220,2420,4620};
    return values[clampLevel(level>cap ? cap : level)];
}
constexpr uint32_t score(uint32_t chaos,Crime crime,float multiplier=1,bool reduced=false,int cap=6) {
    const uint32_t max=limit(cap);
    if (chaos>=max) return max;
    if (!(multiplier>0)) return chaos;
    const float amount=(reduced ? multiplier/3.f : multiplier)*points(crime);
    return amount>=max-chaos ? max : chaos+uint32_t(amount);
}
constexpr uint32_t detect(uint32_t chaos,Crime crime,bool witnessed,int cap=6) {
    const int floor=minimum(crime,witnessed);
    return stars(chaos)<floor && stars(chaos)<cap ? preset(floor,cap) : chaos;
}

// CWanted::Update. The location and police presence come from the world.
constexpr uint32_t decay(uint32_t chaos,unsigned seconds,bool remote=false,bool exposed=false) {
    if (remote && exposed && stars(chaos)>1) return chaos;
    if (seconds>=chaos) return 0;
    const auto loss=seconds*(remote ? 2u : 1u);
    return loss>=chaos ? 0 : chaos-loss;
}

struct Report {
    uint32_t time;
    int victim;
    Crime type;
    bool reduced,reported;
};

// CWanted::AddCrimeToQ / UpdateCrimesQ. Use native clock units to keep
// DS vblanks exact and unsigned differences to survive clock wraparound.
template<unsigned Hz=1000> struct Queue {
    Report entries[16]{};
    void forget(int victim) {
        for (auto& e:entries) if (e.victim==victim) e.victim=0;
    }
    template<class Apply>
    void update(uint32_t now,Apply apply) {
        for (auto& e:entries) if (e.type!=Crime::None) {
            const uint32_t age=now-e.time;
            if (!e.reported && age>Hz/2) {
                e.reported=true;
                apply(e);
            }
            if (age>10*Hz) e={};
        }
    }
    template<class Apply>
    void add(uint32_t now,Crime type,int victim,bool reduced,bool witnessed,Apply apply) {
        if (type==Crime::None || (!witnessed && (type==Crime::Theft || type==Crime::FireWeapon))) return;
        Report* slot=nullptr;
        for (auto& e:entries) {
            if (e.type==type && e.victim==victim) { slot=&e; break; }
            if (!slot && e.type==Crime::None) slot=&e;
        }
        Report transient{};
        if (!slot) slot=&transient;
        if (slot->type==Crime::None) *slot={now,victim,type,reduced,false};
        if (witnessed && !slot->reported) {
            slot->reported=true;
            apply(*slot);
        }
    }
};
}
