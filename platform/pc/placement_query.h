#pragma once
#include "game/world.h"
#include "game/scm_vm.h"

namespace roadside {
// 0716 compares the closest placement with the closest SCM object.
// 07F0 skips intact objects, even if one obscures a broken neighbour.
struct Query {
    float x,y,z,best;
    bool smashedOnly;
    int state;
    bool visit(const world::Instance& in) {
        // retire() preserves an exterior object's original position.
        const bool broken=in.area==UINT16_MAX;
        if (broken ? world::area()!=0 : (smashedOnly || !world::visibleInArea(in.area,world::area()))) return false;
        float dx=x-in.pos[0]/4096.f,dy=y-in.pos[1]/4096.f,dz=z-in.pos[2]/4096.f;
        float d=dx*dx+dy*dy+dz*dz;
        if (d>best) return false;
        state=broken ? scm::Host::Smashed | scm::Host::Damaged : 0;
        best=d;
        return smashedOnly;
    }
};
}
