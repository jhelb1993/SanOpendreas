#pragma once
#include "game/collision.h"

namespace pc_ground {
// Values 1..6 match eShadowTextureType used by DRAW_SHADOW.
enum Mask { Car=1, Ped, Explosion, Heli, Headlights, Blood, Bike, Single };
unsigned texture(Mask mask);
// Project onto the tangent plane of a ground hit. Heading is in radians.
bool stamp(Mask mask,const col::Hit& floor,float heading,float width,float length,
           float r,float g,float b,float opacity);
}
