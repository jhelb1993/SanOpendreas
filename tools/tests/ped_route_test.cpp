// g++ -std=c++17 -O2 -Wall -Wextra -Isrc tools/tests/ped_route_test.cpp -o /tmp/ped-route-test
#include "game/pedroute.h"
#include "game/scm_follow.h"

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

static void testFollow() {
	scm::FootFollow f{};
	float x=0,y=0,z=10;
	f.next(-4,0,10,false,x,y,z);
	f.record(.1f,.1f,10);
	assert(f.count==1);
	f.record(0,2,10);
	x=2; y=2;
	f.next(-2,0,10,false,x,y,z);
	assert(x==0 && y==0 && f.count==3);
	x=2; y=2;
	f.next(0,0,10,false,x,y,z);
	assert(x==0 && y==2 && f.count==2);
	x=2;
	f.next(0,2,5,false,x,y,z);
	assert(x==0 && y==2 && f.count==2);
	x=2;
	f.next(0,2,5,true,x,y,z);
	assert(x==2 && f.count==1);
	for (int i=3;i<=25;++i) f.record(i,2,10);
	assert(f.count==f.Capacity && f.trail[f.head].x==18*8);
	f.record(-100,0,10);
	assert(f.count==1 && f.trail[f.head].x==-800);
	assert(f.speed(2,1,true)==4 && f.speed(2,3,true)==6 && f.speed(2,5,true)==7);
	f.pace=6;
	assert(f.speed(10,0,false)==6 && f.speed(1,0,false)==4);
	const float lo[]={-1,-2,-1},hi[]={1,2,1};
	x=-6; y=.5f;
	scm::carApproach(x,y,lo,hi);
	assert(x==-1.65f && y==.5f);
	x=.3f; y=8;
	scm::carApproach(x,y,lo,hi);
	assert(x==.3f && y==2.65f);
	x=.9f; y=.1f;
	scm::carApproach(x,y,lo,hi);
	assert(x==1.65f && y==.1f);
}

int main() {
	testFollow();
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
