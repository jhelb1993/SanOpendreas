#pragma once
#include <stdint.h>

namespace pc_jetpack {
bool active();
bool canShoot(int type);
void dropPickup();
float climbRate();
void controls(uint32_t held,bool drop);
}
