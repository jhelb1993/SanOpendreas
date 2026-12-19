#pragma once
#include <stdint.h>

namespace pc_street {
// CCrime::ReportCrime / CWanted::ReportCrimeNow. Keys below Officer+Capacity
// identify pedestrians. Vehicle keys use the negative local car handle.
enum class Crime : uint8_t {
    None, Assault, AssaultCop, Shooting, ShootCop, Stab, StabCop,
    HitAndRun, RunOverCop, Burn, BurnCop, Explosion, Wreck, Theft, Aim, FireWeapon
};
constexpr int points(Crime c) {
    constexpr int value[]={0,5,45,30,80,35,100,18,80,20,80,25,70,15,2,0};
    return value[int(c)];
}
constexpr float radius(Crime c) { return c==Crime::Explosion ? 60 : c==Crime::Wreck ? 30 : 14; }
constexpr int minimum(Crime c) {
    return c==Crime::ShootCop || c==Crime::StabCop ? 2 : c==Crime::AssaultCop ? 1 : 0;
}
struct Report {
    uint32_t time;
    int victim;
    Crime type;
    bool reduced,reported;
};
void report(Crime type,int victim,bool reduced=false);
void gunshot(int shooter,int weapon,float x,float y,float z);
void aimAt(int actor);
void vehicleContacts();
}
