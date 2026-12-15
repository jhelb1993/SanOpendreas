// g++ -std=c++17 -O2 -ffp-contract=off -Isrc tools/tests/traffic_route_test.cpp -o /tmp/traffic-test
#include "game/traffic_route.h"
#include <algorithm>
#include <cassert>
#include <cstdio>

using Node = peddata::PathNode;
static veh::TrafficRoute route{};
static unsigned checks;

// Reference equations from driveTraffic before caching. Reuse one cache
// across changes of segment, look-ahead node and graph availability.
static void check(Node a, Node b, const Node* next) {
	const float sx = b.x * 0.125f - a.x * 0.125f, sy = b.y * 0.125f - a.y * 0.125f;
	const float length = sqrtf(sx * sx + sy * sy);
	assert(route.segment(a, b) == (length >= 1.0f));
	if (length < 1.0f) return;
	const float lx = sy * 1.35f / length, ly = -sx * 1.35f / length;
	assert(route.targetX == b.x * 0.125f + lx && route.targetY == b.y * 0.125f + ly);
	for (float x : {3.0f, 3.001f, 6.0f, 11.999f, 12.0f, 14.0f, 48.0f}) {
		float tx = x, ty = 0, corner = 0;
		if (next) {
			const float nx = next->x * 0.125f - b.x * 0.125f, ny = next->y * 0.125f - b.y * 0.125f;
			const float nl = sqrtf(nx * nx + ny * ny);
			if (nl > 1.0f) {
				corner = std::clamp(1.0f - (sx * nx + sy * ny) / (length * nl), 0.0f, 2.0f);
				const float blend = std::clamp((12.0f - sqrtf(tx * tx + ty * ty)) / 9.0f, 0.0f, 1.0f);
				tx += ((nx * 4.0f + ny * 1.35f) / nl - lx) * blend;
				ty += ((ny * 4.0f - nx * 1.35f) / nl - ly) * blend;
			}
		}
		float ox = x, oy = 0;
		const float turn = route.lookAhead(next, ox * ox + oy * oy, ox, oy);
		assert(turn == corner && ox == tx && oy == ty);
		++checks;
	}
}

int main() {
	Node a{}, b{}, n{};
	b.x = 8;
	n.x = 16;
	check(a, b, &n);
	check(b, b, &n);
	uint32_t seed = 42;
	auto coord = [&]() { seed = seed * 1664525u + 1013904223u; return int16_t(seed >> 16); };
	for (int i = 0; i < 1024; ++i) {
		a.x = coord(); a.y = coord(); b.x = coord(); b.y = coord();
		n.x = coord(); n.y = coord();
		check(a, b, &n);
		check(a, b, nullptr);
		check(a, b, &b);
		check(a, b, &n);
		check(b, a, &n);
	}
	// Ascending diagonal, parallel lane offsets, clamped endpoints and
	// a paged-in bridge at identical XY with different elevations.
	a.x = -80; a.y = 80; a.z = -8;
	b.x = -56; b.y = 112; b.z = 24;
	assert(route.segment(a, b));
	assert(route.height(a, b, -10.f, 10.f) == -1.f);
	assert(route.height(a, b, -8.5f, 12.f) == 1.f);
	assert(route.height(a, b, -4.5f, 9.f) == 1.f);
	assert(route.height(a, b, -4.f, 18.f) == 3.f);
	assert(route.height(a, b, -13.f, 6.f) == -1.f);
	a.z = 112; b.z = 80;
	assert(route.segment(a, b));
	assert(route.height(a, b, -8.5f, 12.f) == 12.f);
	b.z = a.z;
	assert(route.height(a, b, -8.5f, 12.f) == 14.f);
	assert(!route.segment(a, a));
	assert(route.height(a, a, -10.f, 10.f) == 14.f);
	printf("%u traffic steering targets matched\n", checks);
}
