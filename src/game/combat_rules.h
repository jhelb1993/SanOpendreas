#pragma once

namespace combat_rules {
// CWeaponInfo standard skill, keyed by weapon ID. Durations use 60 Hz ticks.
struct Stats { int type,capacity,damage,range,interval,load; };
constexpr Stats stats(int type) {
    switch (type) {
    case 22: return {22,17,25,35,18,70};
    case 23: return {23,17,40,35,24,70};
    case 24: return {24,7,140,35,48,78};
    case 25: return {25,1,10,40,14,54};
    case 26: return {26,2,10,35,18,84};
    case 27: return {27,7,15,40,20,88};
    case 28: return {28,50,20,35,6,76};
    case 29: return {29,30,25,45,6,76};
    case 30: return {30,30,30,70,7,90};
    case 31: return {31,50,30,90,6,90};
    case 32: return {32,50,20,35,8,76};
    case 33: return {33,1,75,100,22,50};
    case 34: return {34,1,125,100,22,65};
    case 35: return {35,1,75,55,30,54};
    case 36: return {36,1,75,55,30,54};
    case 37: return {37,500,25,6,6,60};
    case 38: return {38,500,140,75,2,90};
    case 39: return {39,1,75,30,36,25};
    case 40: return {40,1,0,1,30,20};
    case 41: return {41,500,1,4,6,60};
    default: return {};
    }
}
constexpr int magazine(int total,int capacity) {
    return total<0 ? 0 : total<capacity ? total : capacity;
}
constexpr int reloadTicks(Stats gun,bool fast=false) {
    return gun.load/(fast ? 2 : 1);
}
constexpr bool assisted(bool online,bool manual) { return !online && !manual; }
constexpr bool trigger(bool attack,bool rolling,bool sprint,bool mounted,bool aim,bool allowed) {
    return attack && allowed && !rolling && !sprint && (!mounted || aim);
}
constexpr int pellets(int type) { return type==27 ? 4 : type==25 || type==26 ? 15 : 1; }
constexpr int damage(Stats gun,int hits) { return gun.damage*hits; }
constexpr int floorTicks=60, floorMs=floorTicks*1000/60;
constexpr bool floorReach(float along,float side,float range) {
    return (along>=0 || along*along+side*side<=.35f*.35f) &&
           along>=-range && along<=range && side>=-.9f && side<=.9f;
}
}
