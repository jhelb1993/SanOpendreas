#include "game/road_props.h"
#include <cassert>

int main() {
	using namespace roadprops;
	assert(!limit("airport_front") && !limit("lamppost1_lod") && !limit("des_ghotfenc11"));
	assert(limit("des_ghotfenc09")==1500 && limit("des_ghotfenc10")==1500);
	Impact car{800,0,1500.f};
	assert(car.breaks(limit("lamppost2"),-10,0,10));
	assert(!car.breaks(limit("lamppost2"),10,0,10));
	assert(!car.breaks(limit("lamppost2"),0,10,10));
	assert(!car.breaks(limit("cxreffence"),-10,0,10));
	car.vx=1600;
	assert(car.breaks(limit("cxreffence"),-10,0,10));
	Impact truck{800,0,6000.f};
	assert(truck.breaks(limit("cxreffence"),-10,0,10));
	truck.vx=100;
	assert(!truck.breaks(limit("bussign1"),-10,0,10));

	Fallen pole{};
	pole.x=4096;
	int x=0,y=0,z=4096;
	pole.rotate(x,y,z,4096,0);
	assert(x==0 && y==0 && z==4096);
	pole.rotate(x,y,z,0,4096);
	assert(x==4096 && y==0 && z==0);
	pole.x=0; pole.y=-4096;
	x=0; y=0; z=4096;
	pole.rotate(x,y,z,0,4096);
	assert(x==0 && y==-4096 && z==0);
}
