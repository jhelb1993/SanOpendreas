#pragma once

#ifdef __cplusplus
#include <cmath>
#include "game/entity_limits.h"
namespace pc_visibility {
// World coordinates are east, north, up. Match world_view.c's rotated
// modelview, including camera shake, fixed cameras and weapon zoom.
struct View {
    float x{},y{},z{},sx{},cx{},sp{},cp{},w{},h{},rx{},ry{},farPlane{};
    float lod=48;
    void begin(float east,float north,float up,float yaw,float pitch,float halfHeight,
               float aspect,float farDistance,bool lowEnd) {
        x=east; y=north; z=up;
        sx=sinf(yaw); cx=cosf(yaw); sp=sinf(pitch); cp=cosf(pitch);
        h=halfHeight; w=h*aspect;
        rx=sqrtf(1+w*w); ry=sqrtf(1+h*h);
        farPlane=farDistance;
        lod=(lowEnd ? 32.f : 42.f)*fmaxf(1.f,.7f/h);
    }
    float distanceSquared(float east,float north,float up,float radius) const {
        if (!farPlane) return 0;
        float dx=east-x,dy=north-y,dz=up-z;
        float ahead=sx*dx+cx*dy,depth=cp*ahead-sp*dz;
        if (depth < -radius || depth>farPlane+radius ||
            fabsf(cx*dx-sx*dy)>w*depth+rx*radius ||
            fabsf(sp*ahead+cp*dz)>h*depth+ry*radius) return -1;
        return dx*dx+dy*dy+dz*dz;
    }
};
inline View camera;
struct VehicleCounts { unsigned full{},low{},culled{}; };
inline VehicleCounts vehicles;
inline bool occupants[entity_limits::Vehicles]{};
}
extern "C"
#endif
void pc_entity_view(float x,float y,float z,float yaw,float pitch,float halfHeight,
                    float aspect,float farDistance,int lowEnd);
