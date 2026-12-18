// g++ -std=c++17 -O2 -Wall -Wextra -ffunction-sections -fdata-sections -Wl,--gc-sections -I. -Isrc tools/tests/entry_access_test.cpp src/game/entryexits.cpp -o /tmp/sanopendreas-entry-test
#include "game/entryexits.h"
#include "game/player.h"
#include "game/scm_rules.h"
#include "platform/entry_source.h"
#include <cassert>
#include <cstring>
#include <cmath>

namespace scm_host {
const scm::WorldRules& rules() { static const scm::WorldRules defaults{}; return defaults; }
}
namespace player {
State g{};
unsigned g_clockH;
}
namespace world {
int current;
int area() { return current; }
}
namespace missions {
int completed() { return 2; }
bool entryAllowed(const char*, float, float) { return false; }
}
namespace entry_source {
static entryexits::Entry rows[5]{};
bool load(entryexits::Entry*& out, uint16_t& count) {
	memset(rows, 0, sizeof rows);
	for (int i = 0; i < 3; ++i) {
		auto& e = rows[i];
		strcpy(e.name, "fdpiza");
		e.entrance[0] = i * 100.f;
		e.sourceArea = i == 2 ? 5 : 0;
		e.link = i == 2 ? 0 : 2;
		e.area = i == 2 ? 5 : 0;
		e.sky = i == 2 ? 13 : 0;
		e.entranceAngle = 1.57079633f;
		e.timeOn = 20;
		e.timeOff = 6;
	}
	for (int i=3;i<5;++i) {
		auto& e=rows[i];
		strcpy(e.name,"barbers");
		e.sourceArea=i==3 ? 0 : 2;
		e.area=e.sourceArea;
		e.link=i==3 ? 4 : 3;
		e.entrance[0]=i==3 ? 2070.86f : 411.626f;
		e.entrance[1]=i==3 ? -1793.84f : -23.3333f;
	}
	out = rows;
	count = 5;
	return true;
}
}

int main() {
	using namespace entryexits;
	Marker m;
	assert(init());
	assert(nearest(50, 0, 50) == 0 && nearest(51, 0, 50) == 1);
	assert(nearest(0, 0, -1) == -1 && nearest(0, 5, 4) == -1);
	assert(nearest(NAN, 0, 10) == -1 && nearest(0, 0, INFINITY) == -1);
	assert(destinationArea(1) == 5 && destinationArea(2) == 0 && destinationArea(-1) == -1);
	char name[8];
	float pos[4];
	describe(1, name, pos);
	assert(!memcmp(name, "fdpiza", 7) && pos[0] == 100 && pos[3] > 89.99f && pos[3] < 90.01f);
	describe(-1, name, pos);
	assert(!*name && !pos[0] && !pos[3]);
	setFlag(nearest(95, 0, 5), 16384, true);
	assert(!marker(m));
	player::g.x = 100;
	assert(marker(m));
	disableAll(true);
	assert(!marker(m));
	disableAll(false);
	assert(marker(m));
	setNamedFlag("FdPiZa", 256, true);
	assert(groupWarpEnabled(0) && groupWarpEnabled(1));
	setFlag(1, 256, false);
	assert(groupWarpEnabled(0) && !groupWarpEnabled(1));
	setFlag(1, 16384, false);
	assert(!marker(m));
	setPlayerEntry(1);
	assert(playerEntry() == 1 && !skyColour());
	world::current = 5;
	assert(skyColour() == 13);
	float x = 211, y = 12;
	assert(blipPosition(1, 5, x, y) && x == 211 && y == 12);
	assert(!blipPosition(0, 5, x, y)); // same interior, different shop
	assert(!blipPosition(1, 2, x, y) && !blipPosition(-1, 0, x, y));
	assert(blipPosition(1, 0, x, y) && x == 100 && y == 0);
	setPlayerEntry(0);
	describe(playerEntry(), name, pos);
	assert(pos[0] == 0 && blipPosition(0, 5, x, y) && !blipPosition(1, 5, x, y));
	world::current = 0;
	setPlayerEntry(-1);
	player::g.x = 0;
	clearGroupWarps();
	setGroupWarp(2.f, 0.f, 2.f, true);
	assert(groupWarpEnabled(0) && !groupWarpEnabled(1) && !groupWarpEnabled(2));
	setGroupWarp(150.f, 0.f, 50.f, true);
	assert(groupWarpEnabled(1) && !groupWarpEnabled(2)); // tie picks one
	setGroupWarp(152.f, 0.f, 60.f, true);
	assert(groupWarpEnabled(2));
	setGroupWarp(100.f, 0.f, 1.f, false);
	assert(groupWarpEnabled(0) && !groupWarpEnabled(1) && groupWarpEnabled(2));
	assert(!groupWarpEnabled(-1) && !groupWarpEnabled(3));
	clearGroupWarps();
	assert(!groupWarpEnabled(0) && !groupWarpEnabled(2));
	setNamedFlag("FdPiZa", 256 | 512, true);
	assert(groupWarpEnabled(1));
	assert((entry_source::rows[1].runtimeFlags & 768) == 768);
	setFlag(1, 512, false);
	assert(!(entry_source::rows[1].runtimeFlags & 512));
	assert(groupWarpEnabled(1));
	resetScriptFlags();
	assert(!groupWarpEnabled(1) && !entry_source::rows[1].runtimeFlags);
	setScriptEnabled("FDPIZA", false);
	setMissionEntrance("fdpiza", 100.f, 0);
	assert(!marker(m));
	player::g.x = 100;
	assert(marker(m) && m.x == 100);
	player::g_clockH = 6;
	assert(!marker(m));
	player::g_clockH = 20;
	assert(marker(m));
	uint8_t on[64], off[64];
	int16_t origin;
	exportSaveState(origin, on, off);
	assert(origin == -1 && !on[0] && off[0] == 7);
	importSaveState(origin, on, off);
	assert(!marker(m));
	setScriptEnabled("FDPIZA", true);
	assert(marker(m));
	setScriptEnabled("FDPIZA", false);
	world::current = 5;
	player::g.x = 200;
	importSaveState(1, on, off);
	assert(marker(m) && m.x == 200);
	setMissionEntrance("fdpiza", 0, 0);
	assert(!insideMissionEntrance());
	setMissionEntrance("fdpiza", 100, 0);
	assert(insideMissionEntrance());
	assert(init());
	world::current=0;
	player::g.x=2070.86f;
	player::g.y=-1793.84f;
	assert(!marker(m));
	setMissionEntrance("barbers",player::g.x,player::g.y);
	assert(marker(m) && destinationArea(3)==2);
	world::current=2;
	setPlayerEntry(3);
	assert(insideMissionEntrance());
	setMissionEntrance(nullptr,0,0);
	assert(!insideMissionEntrance());
	describe(playerEntry(),name,pos);
	assert(!strcmp(name,"barbers"));
	world::current=0;
	setPlayerEntry(-1);
	setScriptEnabled("BARBERS",true);
	assert(marker(m));
}
