#include "platform/3ds/visibility.h"
#include <cassert>

int main() {
    ctr::Frustum f{};
    vita::Camera camera{100, 5, -200, 0, 0};
    f.begin(camera, .600861f);
    assert(f.distanceSquared(100, 210, 5, 1) == 100);
    assert(f.distanceSquared(100, 190, 5, 1) < 0);
    assert(f.distanceSquared(112, 210, 5, 2) > 0);
    assert(f.distanceSquared(114, 210, 5, 2) < 0);
    assert(f.distanceSquared(100, 210, 12, 1) > 0);
    assert(f.distanceSquared(100, 210, 13, 1) < 0);
    assert(f.distanceSquared(100, 200, 5, 1) == 0);
    // The same model can leave the viewport while zooming or when
    // switching to a server camera. Keep spheres crossing the edge.
    assert(f.distanceSquared(109.5f, 210, 5, .1f) > 0);
    f.begin(camera, .525156f);
    assert(f.distanceSquared(109.5f, 210, 5, .1f) < 0);
    assert(f.distanceSquared(109.5f, 210, 5, 1) > 0);
    f.begin(camera, .20027f);
    assert(f.distanceSquared(106, 210, 5, 1) < 0);
    assert(f.distanceSquared(103, 210, 5, 1) > 0);
    camera.yaw = 1.57079633f;
    f.begin(camera, .600861f);
    assert(f.distanceSquared(110, 200, 5, 1) == 100);
    assert(f.distanceSquared(100, 210, 5, 1) < 0);
    camera.pitch = .78539816f;
    f.begin(camera, .600861f);
    assert(f.distanceSquared(110, 200, 15, 1) == 200);
    assert(f.distanceSquared(110, 200, 5, 1) < 0);
}
