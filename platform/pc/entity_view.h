#pragma once

#ifdef __cplusplus
#include <cmath>
#include "src/game/entity_limits.h"
namespace pc_visibility {
// World coordinates are east, north, up. Match world_view.c's rotated
// modelview, including camera shake, fixed cameras and weapon zoom.
struct View {
    float x{},y{},z{},sx{},cx{},sp{},cp{},w{},h{},rx{},ry{},farPlane{};
    float lod=48,sr=0,cr=1;
    void begin(float east,float north,float up,float yaw,float pitch,float halfHeight,
               float aspect,float farDistance,bool lowEnd,float roll=0) {
        sr=sinf(roll*.01745329252f); cr=cosf(roll*.01745329252f);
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
        const float right=cx*dx-sx*dy,upward=sp*ahead+cp*dz;
        if (depth < -radius || depth>farPlane+radius ||
            fabsf(cr*right-sr*upward)>w*depth+rx*radius ||
            fabsf(sr*right+cr*upward)>h*depth+ry*radius) return -1;
        return dx*dx+dy*dy+dz*dz;
    }
};
inline View camera;
struct CrowdCounts { unsigned detailed{},distant{},skinned{},reused{},tags{},suppressed{},saved{}; };
inline CrowdCounts crowd;
struct TagRect {
    float left,top,right,bottom;
    bool overlaps(const TagRect& b) const {
        return left<b.right && right>b.left && top<b.bottom && bottom>b.top;
    }
};
struct VehicleCounts { unsigned full{},low{},culled{}; };
inline VehicleCounts vehicles;
inline bool occupants[entity_limits::Vehicles]{};
}
extern "C"
#endif
void pc_entity_view(float x,float y,float z,float yaw,float pitch,float halfHeight,
                    float aspect,float farDistance,int lowEnd,float roll);

#ifdef __cplusplus
extern "C"
#endif
int pc_map_visible(float east,float north,float up,float radius);
