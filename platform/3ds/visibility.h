#pragma once
#include "platform/vita/runtime.h"
#include <cmath>

namespace ctr {
// Camera space is (east, up, -north). Match the active projection
// including weapon zoom and fixed multiplayer cameras.
struct Frustum {
    float x, y, z, cy, sy, cp, sp;
    float w,h,rx,ry;
    unsigned frame;
    void begin(const vita::Camera &c,float halfHeight) {
        h = halfHeight + .01f;
        w = halfHeight * (400.f/240) + .01f;
        rx = sqrtf(1+w*w);
        ry = sqrtf(1+h*h);
        x = c.x;
        y = c.y;
        z = c.z;
        cy = cosf(c.yaw);
        sy = sinf(c.yaw);
        cp = cosf(c.pitch);
        sp = sinf(c.pitch);
        ++frame;
    }
    bool outside(float dx, float dy, float dz, float r) const {
        float ahead = sy * dx - cy * dz, f = cp * ahead + sp * dy;
        return f < -r || fabsf(cy * dx + sy * dz) > w * f + rx * r ||
               fabsf(cp * dy - sp * ahead) > h * f + ry * r;
    }
    // Game coordinates are (east, north, up). Negative means culled.
    float distanceSquared(float east, float north, float up, float radius) const {
        float dx = east - x, dy = up - y, dz = -north - z;
        return outside(dx, dy, dz, radius) ? -1.f : dx * dx + dy * dy + dz * dz;
    }
};
inline Frustum frustum{};
} // namespace ctr
