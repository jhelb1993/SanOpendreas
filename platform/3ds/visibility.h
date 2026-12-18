#pragma once
#include "platform/vita/runtime.h"
#include <cmath>

namespace ctr {
// Camera space is (east, up, -north). Planes include a small margin
// around the 62 degree vertical FOV and 400:240 aspect ratio.
struct Frustum {
    float x, y, z, cy, sy, cp, sp;
    unsigned frame;
    void begin(const vita::Camera &c) {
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
        return f < -r || fabsf(cy * dx + sy * dz) > 1.01f * f + 1.43f * r ||
               fabsf(cp * dy - sp * ahead) > .61f * f + 1.18f * r;
    }
    // Game coordinates are (east, north, up). Negative means culled.
    float distanceSquared(float east, float north, float up, float radius) const {
        float dx = east - x, dy = up - y, dz = -north - z;
        return outside(dx, dy, dz, radius) ? -1.f : dx * dx + dy * dy + dz * dz;
    }
};
inline Frustum frustum{};
} // namespace ctr
