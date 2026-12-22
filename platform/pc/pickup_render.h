#pragma once
#include "platform/pc/online_world.h"
#include <cmath>
#include <cstdint>

namespace pc_pickup {
// Weapon DFFs live in the equipment pool. Other pickups use the same
// streaming path as map objects, without adding collision or material IDs.
bool weapon(int model);
bool weaponResident(int model);
void drawWeapon(int model,float x,float y,float z,uint32_t time);
inline float lift(uint32_t time) {
    return .08f*sinf(float(time%2000)*.00314159265f);
}
inline void place(mp_placement& p,int model,float x,float y,float z,uint32_t time) {
    p={};
    p.model=model;
    p.distance=90;
    const float a=float(time%4000)*.00157079633f;
    auto m=p.matrix;
    m[0]=m[10]=cosf(a);
    m[2]=-sinf(a); m[8]=-m[2];
    m[5]=m[15]=1;
    m[12]=x; m[13]=z+lift(time); m[14]=-y;
}
int offline(mp_placement* out,int capacity);
}
