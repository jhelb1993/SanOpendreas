#pragma once
#include "game/scm_objects.h"

namespace mp_game {
// CLocalPlayer::ApplySurfingPhysics and CRemotePlayer::ApplySurfingMatrix.
// Packet 207 carries the ped centre in the support's orthonormal basis.
inline void supportOffset(const scm::ObjectPose& pose,float x,float y,float z,float (&offset)[3]) {
    for (int k=0;k<3;k++) {
        const auto& row=pose.basis[k];
        offset[k]=(x-pose.pos[0])*row[0]+(y-pose.pos[1])*row[1]+(z-pose.pos[2])*row[2];
    }
}
inline void supportPoint(const scm::ObjectPose& pose,const float (&offset)[3],float& x,float& y,float& z) {
    auto component=[&](int k) {
        return pose.pos[k]+offset[0]*pose.basis[0][k]+offset[1]*pose.basis[1][k]+offset[2]*pose.basis[2][k];
    };
    x=component(0); y=component(1); z=component(2);
}
}
