#pragma once
#include "game/collision_types.h"
#include "game/road_props.h"
#include "game/world.h"
#include <cmath>
#include <cstring>

namespace roadside {
struct Debris {
    world::Instance *placement;
    int id, age;
    float x, y, distance, pivot, side;
    bool loose;
};
inline Debris debris[64];
inline int debrisCount;
inline bool crate(int id) {
    // Additional standalone objects from generic/dynamic2.ide.
    return (id >= 1355 && id <= 1357) || id == 1421 || id == 1431 || id == 1438 || id == 1440 ||
           id == 1441 || (id >= 1448 && id <= 1450) || id == 1558;
}

inline bool breaks(const roadprops::Impact &hit, int limit, int dx, int dy, int dz) {
    return debrisCount < 64 && (dx || dy) && limit &&
           hit.breaks(limit, dx, dy, int(sqrtf(float(dx) * dx + float(dy) * dy + float(dz) * dz)));
}

inline bool retire(world::Instance &in, int id, int limit, const col::Near &n, roadprops::Impact &hit,
                   int dx, int dy) {
    if (in.area)
        return true;
    float speed = hypotf(hit.vx, hit.vy);
    if (!speed)
        return false;
    in.area = UINT16_MAX; // Retire just this exterior placement from subsequent gathers.
    auto &item = debris[debrisCount++];
    item = {&in,
            id,
            0,
            hit.vx / speed,
            hit.vy / speed,
            fminf(5, speed * .003f),
            (n.pos[2] / 32.f - n.lo[2]) / 128.f,
            hit.vy * dx > hit.vx * dy ? 1.f : -1.f,
            limit == 100};
    if (hit.resistance < limit)
        hit.resistance = limit;
    return true;
}

inline void step(float x, float y) {
    for (int i = debrisCount - 1; i >= 0; i--) {
        auto &d = debris[i];
        const auto *p = d.placement->pos;
        if (++d.age < 60 * 20 || hypotf(p[0] / 4096.f - x, p[1] / 4096.f - y) < 110)
            continue;
        d.placement->area = 0;
        d = debris[--debrisCount];
    }
}
inline bool pose(int id, double x, double y, double z, float *pose) {
    for (int i = 0; i < debrisCount; i++) {
        const auto &d = debris[i];
        if (id != d.id)
            continue;
        auto *p = d.placement->pos;
        if (lround(x * 4096) != p[0] || lround(y * 4096) != p[1] || lround(z * 4096) != p[2])
            continue;
        float t = fminf(1, d.age / 48.f);
        float travel = d.loose ? d.distance * t * (2 - t) : 0;
        // Deflect loose objects away from the centre of the bonnet.
        float side = d.loose ? fminf(2, travel * .65f) * d.side : 0;
        pose[0] = d.x * travel - d.y * side;
        pose[1] = d.y * travel + d.x * side;
        pose[2] = d.loose ? 3 * t * (1 - t) : 0;
        pose[3] = d.loose ? 360 * t : 90 * t * t;
        pose[4] = -d.y;
        pose[5] = -d.x;
        pose[6] = d.loose ? 0 : d.pivot;
        return 1;
    }
    return 0;
}
} // namespace roadside
