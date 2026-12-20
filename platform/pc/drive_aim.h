#pragma once
#include "src/multiplayer/hit.h"

namespace pc_weapons {
struct DriveAim { float yaw,pitch; };

// Convert the world firing ray to the same Z-X-Y frame as the car mesh,
// then undo the extra seat rotation used by side-facing van passengers.
inline DriveAim seatAim(const mp::HitFrame& car,float seatDegrees,float heading,float pitch) {
    float ray[]={-sinf(heading)*cosf(pitch),cosf(heading)*cosf(pitch),-sinf(pitch)};
    car.local(ray);
    const float horizontal=hypotf(ray[0],ray[1]);
    const float yaw=horizontal>.00001f ? atan2f(-ray[0],ray[1]) : 0.f;
    return {remainderf(yaw-seatDegrees*.01745329252f,6.2831853f),atan2f(-ray[2],horizontal)};
}
DriveAim localDriveAim();
int driveReloadAge();
}
