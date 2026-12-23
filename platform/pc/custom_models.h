#pragma once
#include "platform/pc/online_world.h"
#include "src/multiplayer/session.h"

namespace mp_game {
const mp::Session& modelSession();
constexpr int HiddenModel=-2; // -1 selects the base collision instead.
int customCollision(int id);
unsigned customTriangles(int id,float distance);
struct CollisionUpdate { bool changed{},pending{}; };
CollisionUpdate streamCollision(const mp_placement*,int,float,float,float,int,float,float,bool destination);
bool streamObjects(const mp_placement*,int,float,float,float,int);
void clearObjects();
inline unsigned baseSkin(unsigned id) {
    if (id<312) return id;
    if (id<20001 || id>30000) return 0;
    int base=modelSession().downloads.base(int(id));
    return base>=0 ? unsigned(base) : 0;
}
}
