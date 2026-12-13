// g++ -std=c++17 -O2 -Wall -Wextra -ffunction-sections -fdata-sections -Wl,--gc-sections -DGL_TEXTURE_TYPE_ENUM=int -Itools/hosthud -I. -Isrc -Iplatform/nds tools/tests/scm_load_test.cpp src/game/{missions,scm_vm}.cpp platform/nds/platform/scripts.cpp -o /tmp/gtasands-load-test
// Run from the repo root. The test creates isolated game: and fat: paths.
#include "game/missions.h"
#include "game/player.h"
#include "game/vehicle.h"
#include "game/hud/chud.h"
#include "game/scm_host.h"
#include "platform/nds/platform/save.cpp" // Write legacy fixtures using the real record layouts.
#include <cassert>
#include <filesystem>
#include <cstdlib>

namespace scm_host {
int starts;
bool ready() { return vm().ready(); }
bool startCampaign() { ++starts; return vm().startThread(vm().header().mainEntry) >= 0; }
scm::Vm& vm() { static scm::Vm instance; return instance; }
bool resetForLoad(bool saved) { return vm().resetForLoad(saved); }
}
namespace player {
State g{};
unsigned g_clockH, g_clockM, g_clockDay, g_clockMonth;
void teleport(float x, float y, float z, float h) { g.x = x; g.y = y; g.z = z; g.heading = h; }
void setClock(unsigned h, unsigned m) { g_clockH = h; g_clockM = m; }
void setWantedLevel(int level) { g.wantedLevel = level; }
void importWeapons(const int16_t*, const int16_t*, uint8_t) {}
void exportWeapons(int16_t*, int16_t*, uint8_t&) {}
bool driving() { return g.inVehicle; }
int vehicleId() { return driving() ? 1 : -1; }
void respawn() {}
void placeOnGround() {}
void leaveVehicleNow() { g.inVehicle = false; }
}
namespace world {
bool preloadAreaStep(float, float, float) { return true; }
static int current;
void setArea(int a) { current = a; }
int area() { return current; }
}
namespace entryexits {
void importSaveState(int16_t, const uint8_t*, const uint8_t*) {}
void exportSaveState(int16_t&, uint8_t*, uint8_t*) {}
}
namespace radar {
void clearBlip(int) {}
void setBlip(int, float, float, const char*, uint8_t, uint8_t, uint8_t) {}
}
namespace hud { void log(const char*, ...) {} }
namespace veh {
static Vehicle bike;
void remove(int) { bike.status = STATUS_FREE; }
int spawn(int, float, float, float, float, int, const char*) { bike.status = STATUS_PHYSICS; return 1; }
Vehicle* get(int id) { return id == 1 && bike.status ? &bike : nullptr; }
}
namespace vehdata {
bool ready() { return true; }
int findModel(int) { return 1; }
}
namespace timing { uint32_t vblanks() { return 0; } }
namespace col {
void resetScene() {}
bool preloadAreaStep(float, float, float) { return true; }
}
namespace cutscene { void triggerChain(const char*, const char*) {} }
namespace chud { void showBanner(BannerKind, const char*, const char*, int, int, uint32_t) {} }
namespace aestream { bool play(uint32_t, float, bool, bool, uint32_t) { return true; } }
namespace sfx { void select_() {} }

static void completePrologue() {
	player::g.health = 100;
	player::g.x = 2495.33f;
	player::g.y = -1689.183f;
	missions::update(); // reach the house
	missions::update(); // enter
	missions::update(); // finish streaming
	player::g.inVehicle = true;
	missions::update(); // mount the BMX
	for (auto xy : {std::pair{1644.f, -1051.f}, {1891.f, -1348.f}, {2494.f, -1670.f}}) {
		player::g.x = xy.first;
		player::g.y = xy.second;
		missions::update();
	}
	missions::update();
	assert(missions::completed() == 2 && scm_host::starts == 1 && player::g.money == 600);
	assert(missions::loadSlot(0) && !scm_host::vm().thread(0)->active);
	assert(scm_host::starts == 1 && player::g.money == 600);
}

static void checkRestored() {
	auto& vm = scm_host::vm();
	assert(vm.stats().activeThreads == 0 && !vm.thread(0)->active);
	assert(vm.globalInt(0x664) == 1 && vm.globalInt(0x720) == -77 && !vm.globalInt(0x724));
	assert(missions::entryAllowed("carls", 0, 0) && missions::completed() == 2);
	assert(player::g.money == 4567 && player::g.x == 2495 && player::g.y == -1670);
	assert(player::g.z == 13.5f && player::g.heading == 1.25f);
	assert(player::g_clockH == 17 && player::g_clockM == 23);
}

int main(int argc, char** argv) {
	namespace fs = std::filesystem;
	auto root = fs::current_path();
	char temp[] = "/tmp/gtasands-load-XXXXXX";
	if (!mkdtemp(temp)) return 1;
	fs::current_path(temp);
	fs::create_directory("fat:");
	fs::create_directory_symlink(root / "nitrofs", "game:");
	auto& vm = scm_host::vm();
	assert(vm.openFile("game:/data/script/main.scm"));
	missions::init();
	assert(missions::newGame() && !vm.globalSpace() && player::g.money == 350);

	completePrologue();
	assert(vm.openFile("game:/data/script/main.scm") && !vm.globalSpace());
	save::Progress p{};
	p.missionsPassed = 2; p.money = 4567; p.hasState = true;
	p.x = 2495; p.y = -1670; p.z = 13.5f; p.heading = 1.25f;
	p.clockH = 17; p.clockM = 23; p.health = 100; p.outsideEntry = -1;
	p.numGlobals = 2; p.globals[0] = {0x664, 1}; p.globals[1] = {0x720, -77};
	assert(save::write(p, 0) && save::write(p, 8));
	p.missionsPassed = 1; p.money = 8765; p.x = 2450; p.clockH = 14;
	p.numGlobals = 1; p.globals[0] = {0x724, 99};
	assert(save::write(p, 7));
	missions::init();
	checkRestored();
	assert(vm.startThread(vm.header().mainEntry) >= 0);
	assert(missions::loadSlot(7));
	assert(!vm.thread(0)->active && !vm.globalInt(0x664) && !vm.globalInt(0x720));
	assert(vm.globalInt(0x724) == 99 && player::g.money == 8765 && player::g.x == 2450);
	assert(!missions::entryAllowed("carls", 0, 0));
	for (int i = 0; i < 2; ++i) {
		assert(missions::loadSlot(8));
		vm.update(33);
		checkRestored();
	}
	p.globals[0] = {0xffff, 42};
	assert(save::write(p, 6) && !missions::loadSlot(6));
	checkRestored();

	save::RecordV2 v2{};
	v2.magic = save::MAGIC; v2.version = 2; v2.money = 320;
	v2.check = save::checksumV2(v2);
	save::RecordV3 v3{};
	v3.magic = save::MAGIC; v3.version = 3; v3.money = 330;
	v3.crc = save::crc32(&v3, sizeof v3 - sizeof v3.crc);
	auto legacy = [&](const auto& record) {
		FILE* f = save::openSlot(5, "wb");
		assert(f && fwrite(&record, sizeof record, 1, f) == 1);
		fclose(f);
		assert(missions::loadSlot(5) && player::g.money == record.money);
		assert(!vm.globalInt(0x664) && !vm.globalInt(0x720));
		assert(missions::loadSlot(8));
		checkRestored();
	};
	legacy(v2);
	legacy(v3);
	assert(vm.openFile("game:/data/script/main.scm") && !vm.globalSpace());
	missions::setPendingLoadSlot(8);
	missions::init();
	checkRestored();
	assert(scm_host::starts == 1);
	for (int i = 0; i < save::MAX_SAVED_GLOBALS + 8; ++i) vm.setGlobalInt(8 + 4 * i, i + 1);
	assert(missions::saveSlot(4));
	save::Progress full{};
	assert(save::read(full, 4) == save::ReadStatus::OK);
	assert(full.numGlobals == save::MAX_SAVED_GLOBALS && full.globals[0].offset == 0x664);
	assert(full.globals[1].offset == 8 && full.globals[1].value == 1);
	vm.shutdown();
	fs::remove("game:"); // local symlink only
	missions::init();
	assert(!missions::newGame() && !missions::completed() && scm_host::starts == 1);
	fs::current_path(root);
	if (argc == 2 && std::string(argv[1]) == "--fixtures") printf("%s/fat:\n", temp);
	else fs::remove_all(temp);
	puts("SCM cold boot, slot switching, invalid globals and legacy saves passed");
}
