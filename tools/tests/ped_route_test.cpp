// g++ -std=c++17 -O2 -Wall -Wextra -Isrc tools/tests/ped_route_test.cpp -o /tmp/ped-route-test
#include "game/pedroute.h"

#include <cassert>
#include <cstdio>

namespace peddata {
static PathNode nodes[70]{};
static int links[70][3]{};
static int unloaded = -1;
static int lookups;
int nearestNode(float x,float,float,float,bool) {
	++lookups;
	return node(int(x)) ? int(x) : -1;
}
const PathNode* node(int i) { return i >= 0 && i < 70 && i != unloaded ? &nodes[i] : nullptr; }
int link(const PathNode* n, int k) { return links[n - nodes][k]; }
static void edge(int a, int b) { links[a][nodes[a].numLinks++] = b; }
}

int main() {
	using namespace peddata;
	for (int i = 0; i < 70; ++i) nodes[i].x = i * 8;
	edge(0, 1); edge(0, 2); edge(1, 4); edge(2, 0); edge(2, 3); edge(3, 4);
	nodes[1].flags = PATHNODE_SWITCHED_OFF;
	pedroute::Route route{};
	assert(route.plan(0, 4) && route.count == 4);
	float dx = 0, dy = 0;
	assert(route.target(0, 0, dx, dy) && dx == 2 && dy == 0);
	assert(route.target(2, 0, dx, dy) && dx == 1);
	unloaded = 3;
	dx = 42;
	assert(!route.target(2, 0, dx, dy) && !route.count && dx == 42);
	assert(!route.plan(0, 4));
	unloaded = -1;
	nodes[1].flags = 0;
	assert(route.plan(0, 4) && route.count == 3);
	assert(route.target(0, 0, dx, dy) && dx == 1);
	assert(route.target(1, 0, dx, dy) && dx == 3);
	assert(!route.target(4, 0, dx, dy));
	assert(!route.plan(-1, 2) && !route.plan(0, 0));
	for (int i = 5; i < 69; ++i) edge(i, i + 1);
	assert(route.plan(5, 28) && route.count == 24);
	assert(!route.plan(5, 29) && !route.count);
	assert(!route.plan(5, 69));
	assert(route.plan(5,69,true) && route.partial && route.count==24);
	assert(route.target(5,0,dx,dy) && dx==1);
	route.begin(true,0,.4f);
	for (int i=5;i<69;++i) {
		assert(route.steer(i,0,0,69,0,false,2,dx,dy));
		assert(dx>0 && !dy);
	}
	assert(!route.steer(69,0,0,69,0,false,2,dx,dy));
	route.begin(true,0,1.5f);
	assert(!route.steer(3,0,0,4,0,false,2,dx,dy));
	route.begin(false,0,.1f);
	lookups=0;
	assert(route.steer(3.8f,0,0,4,0,false,2,dx,dy) && !lookups);
	assert(!route.steer(3.95f,0,0,4,0,false,2,dx,dy));
	route.begin(true,0,.4f);
	unloaded=4;
	assert(route.steer(0,0,0,4,0,false,1,dx,dy) && dx==4 && lookups==2);
	unloaded=-1;
	assert(route.steer(0,0,0,4,0,false,10,dx,dy) && lookups==2);
	assert(route.steer(0,0,0,4,0,false,20,dx,dy) && dx==1 && lookups==4);
	nodes[1].flags=PATHNODE_SWITCHED_OFF;
	assert(route.steer(0,0,0,4,0,false,1,dx,dy));
	assert(route.steer(0,0,0,4,0,false,1,dx,dy) && dx==2);
	puts("Ped routes passed (detour, cycle, page reload, multi-stage paths and arrival radius)");
}
