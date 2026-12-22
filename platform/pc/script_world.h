#pragma once
namespace scm { struct FireRegion; }
namespace pc_ped {
void clearAmbient(const scm::FireRegion& region);
bool wanderBlocked(float x,float y,float z);
}
namespace pc_car { bool sendUnit(int model,float x,float y,float z); }
namespace pc_heavy { bool projectileIn(const scm::FireRegion& box); }
namespace pc_scm {
int suspendedStars(bool blink=false);
bool entranceEnabled(float x,float y);
int audioZone(float x,float y,float z);
int placementState(int model,float x,float y,float z,float best,bool smashedOnly,int state);
}
