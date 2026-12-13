// g++ -std=c++17 -O2 -Wall -Wextra -ffunction-sections -fdata-sections -Wl,--gc-sections -I. -Isrc tools/tests/entry_access_test.cpp src/game/entryexits.cpp -o /tmp/gtasands-entry-test
#include "game/entryexits.h"
#include "game/player.h"
#include "platform/entry_source.h"
#include <cassert>
#include <cstring>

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
bool load(entryexits::Entry*& out, uint16_t& count) {
	static entryexits::Entry rows[3]{};
	for (int i = 0; i < 3; ++i) {
		auto& e = rows[i];
		strcpy(e.name, "fdpiza");
		e.entrance[0] = i * 100.f;
		e.sourceArea = i == 2 ? 5 : 0;
		e.link = i == 2 ? 0 : 2;
		e.timeOn = 20;
		e.timeOff = 6;
	}
	out = rows;
	count = 3;
	return true;
}
}

int main() {
	using namespace entryexits;
	Marker m;
	assert(init());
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
}
