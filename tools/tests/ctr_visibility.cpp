#include "platform/3ds/visibility.h"
#include <cassert>

int main() {
    ctr::Frustum f{};
    vita::Camera camera{100, 5, -200, 0, 0};
    f.begin(camera);
    assert(f.distanceSquared(100, 210, 5, 1) == 100);
    assert(f.distanceSquared(100, 190, 5, 1) < 0);
    assert(f.distanceSquared(112, 210, 5, 2) > 0);
    assert(f.distanceSquared(114, 210, 5, 2) < 0);
    assert(f.distanceSquared(100, 210, 12, 1) > 0);
    assert(f.distanceSquared(100, 210, 13, 1) < 0);
    assert(f.distanceSquared(100, 200, 5, 1) == 0);
    camera.yaw = 1.57079633f;
    f.begin(camera);
    assert(f.distanceSquared(110, 200, 5, 1) == 100);
    assert(f.distanceSquared(100, 210, 5, 1) < 0);
    camera.pitch = .78539816f;
    f.begin(camera);
    assert(f.distanceSquared(110, 200, 15, 1) == 200);
    assert(f.distanceSquared(110, 200, 5, 1) < 0);
}
