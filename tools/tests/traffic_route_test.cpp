// g++ -std=c++17 -O2 -ffp-contract=off -Isrc tools/tests/traffic_route_test.cpp -o /tmp/traffic-test
#include "game/traffic_route.h"
#include "game/dispatch.h"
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

static void dispatchTiming() {
	for (unsigned dt : {1u,2u,3u,4u,6u}) {
		veh::Dispatch d{};
		for (unsigned elapsed=0;elapsed<=1200;elapsed+=dt) {
			for (int units=0;units<4;++units)
				assert(d.patrol(units)==(elapsed>=360u+180u*units));
			assert(d.flight()==(elapsed>=720));
			d.update(dt,true,true);
		}
		d.update(dt,true,false);
		assert(d.patrol(0) && !d.flight());
		d.update(dt,false,false);
		assert(!d.patrol(0));
	}
	veh::Dispatch d{};
	d.now=0xffffff00u;
	assert(!d.ready(1));
	d.update(479,false,false);
	assert(!d.ready(1));
	d.update(1,false,false);
	assert(d.ready(1) && !d.ready(-1));
	d.update(599,false,false);
	assert(!d.ready(-1) && !d.ready(-2));
	d.update(1,false,false);
	assert(!d.ready(-2) && !d.ready(0));
	d.update(600,false,false);
	assert(!d.ready(-2));
	d.update(600,false,false);
	assert(d.ready(-2));
	puts("Dispatch timing, incident changes, cancellation and clock wrap passed");
}

int main() {
	dispatchTiming();
	using namespace veh;
	// 25 cycles realign the 60 Hz simulation and the millisecond clock.
	for (unsigned t=0;t<49152;++t) {
		const auto a=trafficPhase(t,false),b=trafficPhase(t,true);
		const unsigned ms=(t*1000/60)%32768;
		const auto flashing=(ms/1024)%2 ? Light::Off : Light::Amber;
		assert(visiblePhase(t,false,true)==flashing && visiblePhase(t,true,true)==flashing);
		assert(visiblePhase(t,false,false)==a && visiblePhase(t,true,false)==b);
		assert(a==(ms<10000 ? Light::Green : ms<12000 ? Light::Amber : Light::Red));
		assert(b==(ms<12000 ? Light::Red : ms<22000 ? Light::Green : ms<24000 ? Light::Amber : Light::Red));
		assert(trafficPhase(t+49152,false)==a && trafficPhase(t+49152,true)==b);
	}
	assert(riotTraffic(true,1620,-2178,950) && riotTraffic(true,157,-1192,0));
	assert(!riotTraffic(true,1620,-2178,951) && !riotTraffic(false,2500,-1664,10));
	assert(!riotTraffic(true,100,-1500,0) && !riotTraffic(true,200,-2100,0));
	assert(crossingPriority(24,0,1,false,false,false));
	assert(!crossingPriority(25,0,1,true,true,true));
	assert(crossingPriority(81,0,-1,false,true,false));
	assert(crossingPriority(81,0,-1,false,false,true));
	assert(crossingPriority(81,0,-1,true,false,false));
	assert(!crossingPriority(81,0,-1,false,false,false));
	assert(!crossingPriority(122,0,-1,true,true,true));
	assert(!crossingPriority(16,-1,-1,true,true,true));
	assert(stopForLight(Light::Red) && stopForLight(Light::Amber));
	assert(!stopForLight(Light::Green));
	assert(approachSpeed(49.f)==0 && approachSpeed(64.f)<approachSpeed(100.f));
	assert(passWindow(7.f,1024.f,0,false));
	assert(slowPass(2,12,2500,.04f,false));
	assert(!slowPass(2,12,2500,.04f,true));
	assert(!slowPass(2,12,1600,.04f,false));
	assert(!slowPass(0,12,2500,.04f,false));
	assert(!slowPass(1,12,2500,.09f,false));
	assert(streetSpeed(2)>streetSpeed(1) && streetSpeed(1)>streetSpeed(0));
	for (int style=0;style<=6;++style) {
		QueueWait wait{};
		int honks=0;
		for (int i=0;i<600;++i) { wait.step(true); honks+=wait.horn(style); }
		assert(honks==15 && wait.ticks==255);
		wait.step(false);
		assert(!wait.ticks && !wait.horn(style));
	}
	assert(!passWindow(7.f,1024.f,0,true));
	assert(!passWindow(7.f,1024.f,.05f,false));
	assert(!passWindow(7.f,400.f,0,false));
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
