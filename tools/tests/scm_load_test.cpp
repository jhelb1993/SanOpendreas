// g++ -std=c++17 -O2 -Wall -Wextra -ffunction-sections -fdata-sections -Wl,--gc-sections -DGL_TEXTURE_TYPE_ENUM=int -Itools/hosthud -I. -Isrc -Iplatform/nds tools/tests/scm_load_test.cpp src/game/{missions,scm_vm}.cpp platform/nds/platform/scripts.cpp -o /tmp/sanopendreas-load-test
// Run from the repo root. The test creates isolated game: and fat: paths.
#include "game/missions.h"
#include "game/collision.h"
#include "game/taxi.h"
#include "game/vigilante.h"
#include "game/player.h"
#include "game/melee.h"
#include "game/vehicle.h"
#include "game/hud/chud.h"
#include "game/scm_host.h"
#include "platform/nds/platform/save.cpp" // Write legacy fixtures using the real record layouts.
#include <cassert>
#include <filesystem>
#include <cstdlib>

namespace scm_host {
scm::Garages& garages() { static scm::Garages bays; return bays; }
int starts;
struct StoryHost : scm::Host {
	peddata::Zone turf[2]{};
	peddata::Zone* gangZones(int& n) override { n=2; return turf; }
	int reps=0,foodModel=0,stick=0,button=0;
	float spent=0;
	bool marked=false;
	int addSphere(float, float, float, float) override {
		if (!foodModel) return 0;
		assert(!marked);
		marked=true;
		return 123;
	}
	void removeSphere(int h) override {
		assert(h==123 && marked);
		marked=false;
	}
	bool isButtonPressed(int,int id) override { return button==id; }
	int amount=0,horizontal=0;
	bool reject=false;
	void readSticks(int,int32_t& x,int32_t& y,int32_t&,int32_t&) override { x=horizontal; y=stick; }
	int getCharWeaponAmmo(int,int) override { return amount; }
	bool grantShopItem(int,int count) override { if (reject) return false; amount+=count; return true; }
	int charArmour(int) override { return int(player::g.armour); }
	int playerMaxArmour() override { return 100; }
	void addArmour(int,int n) override { player::g.armour+=n; }
	int getPlayerHealth() override { return int(player::g.health); }
	void setPlayerHealth(int hp) override { player::g.health=hp; }
	void eatShopMeal(int hp,bool calories) override {
		player::eatMeal(hp);
		if (calories) setFloatStat(21,player::g.fat+hp);
	}
	bool hasModelLoaded(int) override { return true; }
	bool animationLoaded(const char*) override { return true; }
	void playAnimation(int h,const scm::Animation& a) override {
		if (!strcmp(a.block,"food")) { assert(h==1 && a.name[0]); return; }
		assert(h==1 && a.ms==800 && a.name[0] && a.block[0]);
		++reps;
	}
	float getFloatStat(int id) override {
		return id==20 ? spent : id==21 ? player::g.fat : id==22 ? player::g.fitness.stamina : id==23 ? player::g.muscle : 0;
	}
	void setFloatStat(int id,float v) override {
		if (id==20) spent=v;
		if (id<21 || id>23) return;
		(id==21 ? player::g.fat : id==22 ? player::g.fitness.stamina : player::g.muscle)=v<0 ? 0 : v;
	}
	bool control = true, car = false, rider = false, boarded = false, driving = false;
	int cleanups = 0, lines = 0, exits = 0;
	int modelPolls = -1;
	int barber=0, builds=0;
	bool modelReady=true;
	bool prepareVendor(int) override { return modelReady; }
	int createVendor(int, int model, float x, float y, float z) override {
		if (model==179) {
			assert(!foodModel && x>285 && x<315 && y>-170 && y<-39 && z>998 && z<1001);
			foodModel=model;
			return 102;
		}
		if (model==155 || model==167 || model==205) {
			assert(!foodModel && x>370 && x<380 && y>-120 && y<0 && z>1000 && z<1001);
			foodModel=model;
			return 102;
		}
		assert(!barber && x>414 && x<422 && y<-17 && y>-80 && z>1000 && z<1001);
		barber=model;
		return 101;
	}
	bool highFade() override { return player::g.highFade; }
	int getMoney() override { return player::g.money; }
	void addMoney(int n) override { player::g.money+=n; }
	void buildClothes(const scm::Clothes& c) override {
		++builds;
		player::g.highFade=c.parts[1].texture==scm::Clothes::key("highfade");
	}
	void loadSpecialCharacter(int slot, const char* name) override {
		assert(slot == 1 && !strcmp(name, "RYDER2"));
		modelPolls = 0;
	}
	bool specialLoaded(int slot) override {
		assert(slot == 1 && modelPolls >= 0);
		return ++modelPolls >= 2;
	}
	void unloadSpecialCharacter(int slot) override {
		assert(slot == 1);
		modelPolls = -1;
	}
	float speed = 0;
	float getCarSpeed(int) override { return speed; }
	void taskLeaveCar(int id, int vehicle) override {
		assert(id == 100 && vehicle == 1 && boarded);
		++exits;
	}
	void printText(const char* key, int, int) override {
		if (!strncmp(key, "INT2_B", 6)) ++lines;
	}
	void setPlayerControl(bool on) override { control = on; }
	bool playerControlOn() const override { return control; }
	int createCar(int model, float x, float y, float z) override {
		assert(model == 600 && x == 2473.53f && y == -1690.21f && z == 13.f);
		car = true;
		return 1;
	}
	int createChar(int, int model, float, float, float) override {
		assert(model == 290 && modelPolls >= 2);
		rider = true;
		return 100;
	}
	bool isCharDead(int id) override { return id == 100 && !rider; }
	bool isCarDead(int id) override { return !car || id != 1; }
	bool isPlayerInCar(int id) override { return driving && car && id == 1; }
	void taskEnterPassenger(int id, int vehicle, int, int seat) override {
		assert(id == 100 && vehicle == 1 && seat == 0);
		boarded = true;
	}
	int passengerCar(int id) override { return id == 100 && boarded ? 1 : 0; }
	void deleteChar(int id) override { if (id==102) foodModel=0; else if (id==101) barber=0; else rider = boarded = false; }
	void deleteCar(int) override { car = driving = false; }
	void onMissionCleanup() override { ++cleanups; control = true; }
} story;
scm::Host& host() { return story; }
bool controlOn() { return story.control; }
void clearMissionUi() { story.control = true; }
bool ready() { return vm().ready(); }
bool startCampaign() { ++starts; return vm().startThread(vm().header().mainEntry) >= 0; }
scm::Vm& vm() { static scm::Vm instance; return instance; }
bool resetForLoad(bool saved) {
	if (!vm().resetForLoad(saved)) return false;
	auto stock = story.pickups;
	story = {};
	story.pickups = stock;
	story.pickups.reset();
	return true;
}
}
namespace vigilante { bool update(bool) { return false; } void reset(const save::Progress*) {} void saveProgress(save::Progress&) {} }
namespace taxi { bool active() { return false; } bool update(bool) { return false; } void reset(unsigned) {} unsigned fares() { return 0; } }
namespace pedmodel { void discardUnused() {} }
namespace animstore { void trim(uint32_t) {} }
namespace player {
void clearWeapons() {}
void positionEntryCamera(float) {}
State g{};
void setBodyStats(float fat, float muscle) { g.fat = fat; g.muscle = muscle; }
void refillSprint() {}
unsigned g_clockH, g_clockM, g_clockDay, g_clockMonth;
void teleport(float x, float y, float z, float h, bool) { g.x = x; g.y = y; g.z = z; g.heading = h; }
void setClock(unsigned h, unsigned m) { g_clockH = h; g_clockM = m; }
void setWantedLevel(int level) { g.wantedLevel = level; }
void importWeapons(const int16_t*, const int16_t*, uint8_t) {}
void exportWeapons(int16_t*, int16_t*, uint8_t&) {}
bool driving() { return g.inVehicle; }
bool isBusted() { return false; }
bool canStartMission() { return g.health>0; }
int vehicleId() { return driving() ? 1 : -1; }
int meals;
void eatMeal(float health) {
	g.fitness.hoursHungry=0;
	g.health=g.health+health>g.maxHealth ? g.maxHealth : g.health+health;
	++meals;
}
void respawn() {}
void placeOnGround() {}
void leaveVehicleNow() { g.inVehicle = false; }
}
namespace world {
void setExitFloor(uint16_t) {}
bool preloadAreaStep(float, float, float, bool, bool) { return true; }
static int current;
void setArea(int a) { current = a; }
int area() { return current; }
}
namespace entryexits {
static int shop;
static const char* outside="";
static int entry;
int playerEntry() { return entry; }
void setPlayerEntry(int index) { entry=index; }
int nearest(float,float,float) { return -1; }
bool usableOnFoot(int index) { return index>=0; }
bool busy() { return false; }
void describe(int, char name[8], float[4]) { memcpy(name,outside,strlen(outside)+1); }
void setMissionEntrance(const char* name, float, float) {
	shop = !name ? 0 : !strcmp(name, "barbers") ? 2 : 5;
}
bool insideMissionEntrance() { return shop && shop == world::area(); }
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
bool placed(int id) { return get(id)!=nullptr; }
}
namespace vehdata {
bool ready() { return true; }
int findModel(int) { return 1; }
}
namespace timing { static uint32_t now; uint32_t vblanks() { return now; } }
namespace col {
bool nearPending() { return false; }
bool groundAt(float,float,float,float,Hit& hit,int) { hit={}; return true; }
void resetScene() {}
bool preloadAreaStep(float, float, float) { return true; }
}
namespace cutscene { bool enabled() { return true; } void triggerChain(const char*, const char*) {} }
namespace chud { void clearBanner() {} void showBanner(BannerKind, const char*, const char*, int, int, uint32_t) {} }
namespace aestream { bool play(uint32_t, float, bool, bool) { return true; } }
namespace sfx { void select_() {} void error() {} }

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
	assert(missions::completed() == 2 && scm_host::starts == 0 && player::g.money == 600);
	assert(!scm_host::vm().thread(0)->active && scm_host::vm().globalInt(0x700) == 1);
	assert(scm_host::vm().globalInt(0xc) == 1 && player::g.missionRespect == 2);
}

static void testRyder() {
	auto& vm = scm_host::vm();
	auto& story = scm_host::story;
	vm.setHost(&story);
	auto go = [&](float x, float y, bool driving) {
		player::g.x = x; player::g.y = y; player::g.z = 13.f;
		player::g.inVehicle = story.driving = driving;
		missions::update();
	};
	auto start = [&]() {
		go(2459.55f, -1687.75f, false);
		assert(!story.control && vm.thread(0)->active);
		for (int i = 0; i < 20 && !story.boarded; ++i) {
			vm.update(33, 128);
			missions::update();
		}
		assert(story.control && story.boarded && story.rider && story.car && !vm.thread(0)->active);
		assert(missions::objective() == 2 && vm.globalInt(0x0c) == 1);
	};
	// Start directly after the live bicycle route, before touching a save.
	start();
	assert(missions::loadSlot(0) && !vm.thread(0)->active && !story.car && !story.rider);
	assert(scm_host::starts == 0 && player::g.money == 600);
	start();
	story.car = false;
	missions::update();
	assert(story.control && !story.rider && !story.car && missions::completed() == 2);
	timing::now += 181;
	missions::update();
	start();
	assert(missions::saveSlot(3) && missions::loadSlot(3));
	assert(!story.car && !story.rider && !vm.globalInt(0x664) && missions::completed() == 2);
	start();
	go(2474, -1690, true);
	for (int i = 0; i < 7; ++i) { timing::now += 210; missions::update(); }
	assert(story.lines == 6);
	go(2078, -1793, true);
	assert(missions::objective() == 4);
	go(2072, -1794, false);
	assert(missions::objective() == 4 && entryexits::shop == 2);
	world::setArea(5); // wrong shop
	missions::update(true);
	assert(player::g.money == 600);
	world::setArea(2);
	missions::update();
	world::setArea(0);
	missions::update(); // left without buying
	assert(missions::objective() == 4);
	auto purchase = [&](int area, float x, float y, int cash) {
		world::setArea(area);
		missions::update();
		missions::update(true);
		assert(player::g.money == cash);
		if (area==2) {
			for (int i=0;i<6;i++) vm.update(33,128);
			assert(story.barber==156 && story.rider && story.control && !vm.isStreamedScriptLoaded(62));
			assert(vm.barber().chair[0]==414.3f && vm.barber().chair[1]==-19.9f);
		}
		player::teleport(x, y, 1000.5f, 0);
		missions::update(true);
		missions::update(true);
		assert(missions::objective() == (area == 2 ? 4 : 5));
		world::setArea(0);
		missions::update();
	};
	purchase(2, 413.64f, -19.94f, 600);
	assert(!story.barber && story.builds==1 && player::g.highFade && player::g.money == 450 && entryexits::shop == 5);
	go(2102, -1807, false);
	assert(missions::objective() == 5);
	purchase(5, 372.f, -120.1f, 450);
	assert(player::meals == 1 && missions::objective() == 6 && !entryexits::shop);
	for (int i = 0; i < 7; ++i) { timing::now += 210; missions::update(); }
	assert(story.lines == 6);
	go(2078, -1793, true);
	story.speed = 8.f;
	go(2474, -1693, true);
	assert(!story.exits && story.control);
	story.speed = 0.f;
	missions::update();
	missions::update();
	assert(story.exits == 1 && story.rider && story.car && !story.control && missions::completed() == 2);
	story.boarded = false;
	missions::update();
	assert(story.control && !story.car && !story.rider && story.cleanups == 1);
	for (int i = 0; i < 2; ++i) {
		assert(missions::completed() == 3 && player::g.missionRespect == 5);
		assert(player::g.highFade && player::g.money == 440 && vm.globalInt(0x700) == 2 && !vm.globalInt(0x664));
		player::g.highFade = false;
		assert(missions::loadSlot(0));
		go(2459.55f, -1687.75f, false);
		assert(!vm.thread(0)->active);
	}
	// The stock setup must not write BARB scratch variables to the save.
	vm.setGlobalInt(2824,123);
	vm.setGlobalInt(38976,456);
	auto visit=[&](int area,const char* door,int model,float x,float y) {
		world::setArea(area);
		entryexits::outside=door;
		missions::update();
		assert(vm.isStreamedScriptLoaded(62));
		for (int i=0;i<8;++i) vm.update(33,128);
		assert(story.barber==model && vm.barber().actor==101 && !vm.isStreamedScriptLoaded(62));
		assert(vm.globalInt(2824)==123 && vm.globalInt(38976)==456);
		assert(story.control && !vm.hasForegroundThreads());
		player::teleport(x,y,1000.8f,0);
	};
	auto exitShop=[&]() {
		world::setArea(0);
		missions::update();
		assert(!vm.barber().branch && !story.barber && !vm.isStreamedScriptLoaded(62));
	};
	visit(3,"barber2",177,421.29f,-81.3f);
	missions::update(true);
	missions::update(true);
	assert(!player::g.highFade && player::g.money==390 && story.builds==1);
	exitShop();
	visit(12,"barber3",176,414.67f,-51.32f);
	missions::update(true);
	assert(!vm.barber().served && player::g.money==390); // No HIGHFAD here.
	exitShop();
	visit(2,"barbers",156,414.3f,-19.9f);
	player::g.money=149;
	missions::update(true);
	assert(!vm.barber().served && player::g.money==149);
	player::g.money=150;
	missions::update(true);
	missions::update(true);
	assert(vm.barber().served && player::g.money==0 && player::g.highFade);
	exitShop();
	story.modelReady=false;
	world::setArea(2);
	missions::update();
	for (int i=0;i<6;++i) vm.update(33,128);
	assert(!story.barber && vm.isStreamedScriptLoaded(62));
	exitShop();
	vm.enterBarber(1);
	for (int i=0;i<55;++i) vm.update(100,128);
	assert(!vm.isStreamedScriptLoaded(62) && !story.barber);
	player::g.highFade=false;
	player::g.money=10;
	assert(vm.haircut(true,true) && !vm.haircut(true,true));
	assert(player::g.highFade && player::g.money==10);
	vm.leaveBarber();
	story.modelReady=true;
	visit(2,"barbers",156,414.3f,-19.9f);
	const int builds=story.builds;
	assert(vm.haircut(true,true) && story.builds==builds && player::g.money==10);
	assert(vm.startMission(12)>=0 && !vm.barber().branch && !story.barber);
	assert(missions::loadSlot(0));
	entryexits::outside="";
	puts("BARB branches, purchases, model timeout, Ryder sponsorship and mission preemption passed");
	puts("Ryder launch, failed car, retry, active save, shop purchases, completion and repeated reload passed");
}

static void testGyms() {
	auto& vm=scm_host::vm();
	auto& story=scm_host::story;
	assert(missions::entryAllowed("gym1",0,0) && !missions::entryAllowed("gym4",0,0));
	vm.cycleFightingStyle();
	assert(vm.rules().playerCombat.style==4);
	auto train=[&](int area, const char* door, float x, float y) {
		world::setArea(area);
		entryexits::outside=door;
		player::teleport(x,y,999.7f,0);
		missions::update();
		assert(!strcmp(missions::title(),"Weights"));
		const auto before=vm.stats().commandsExecuted;
		const auto muscle=player::g.muscle;
		const auto stamina=player::g.fitness.stamina;
		player::g.fat=20;
		const int initial=story.reps;
		for (int i=0;i<15;++i) {
			missions::update(true);
			missions::update(true);
			timing::now+=48;
			missions::update();
		}
		assert(story.reps==initial+15);
		assert(!strcmp(missions::title(),"STYLE LEARNED"));
		assert(player::g.fat==2 && player::g.muscle==muscle+10 && player::g.fitness.stamina==stamina+8);
		assert(vm.stats().commandsExecuted==before+15);
		assert(vm.rules().playerCombat.style==area && vm.rules().playerCombat.moves==6);
		assert(!vm.hasForegroundThreads());
		for (auto& o:story.objects.slots) assert(!o.used);
		world::setArea(0);
		missions::update();
	};
	// Area 5 also holds the pizzeria. A visit belongs to the outside door.
	world::setArea(5);
	player::teleport(767.15f,4.83f,999.72f,0);
	entryexits::outside="fdpiza";
	missions::update(true);
	assert(!story.reps);
	entryexits::outside="gym1";
	missions::update(true);
	assert(story.reps==1);
	player::g.x+=5;
	timing::now+=50;
	missions::update(true);
	for (auto& o:story.objects.slots) assert(!o.used);
	player::g.x-=5;
	missions::update(true);
	assert(vm.startMission(12)>=0);
	missions::update();
	assert(!vm.gymReward(scm::Vm::GymSet::Lesson,1));
	for (auto& o:story.objects.slots) assert(!o.used);
	assert(missions::loadSlot(0) && !vm.learnedStyles());
	// No occupied slot may be displaced to run a training reward.
	for (int id:{8,9,10,62}) assert(vm.loadStreamedScript(id));
	assert(!vm.gymReward(scm::Vm::GymSet::Weights,1));
	for (int id:{8,9,10,62}) {
		assert(vm.isStreamedScriptLoaded(id));
		vm.unloadStreamedScript(id);
	}
	// An incompatible archive must fail before the first stat change.
	const char* archive="game:/data/script/script.img";
	assert(std::filesystem::copy_file(archive,"changed.img"));
	FILE* changed=fopen("changed.img","r+b");
	// PC 1.0 gymdumb.scm starts at sector 153. Corrupt the stat-loss opcode.
	assert(changed && !fseek(changed,153*2048+6092,SEEK_SET));
	assert(fgetc(changed)==0x26 && !fseek(changed,-1,SEEK_CUR));
	assert(fputc(0,changed)==0);
	fclose(changed);
	assert(vm.openScriptImg("changed.img"));
	const auto before=vm.stats().commandsExecuted;
	assert(!vm.gymReward(scm::Vm::GymSet::Weights,1));
	assert(before==vm.stats().commandsExecuted);
	assert(vm.openScriptImg(archive));
	vm.setGlobalInt(0x8900,1234);
	train(5,"gym1",767.15f,4.83f);
	assert(vm.globalInt(0x8900)==1234 && vm.learnedStyles()==1);
	vm.cycleFightingStyle();
	assert(vm.rules().playerCombat.style==4);
	train(6,"gym2",768.48f,-37.17f);
	train(7,"gym3",766.6f,-65.29f);
	assert(vm.learnedStyles()==7);
	vm.cycleFightingStyle();
	assert(missions::saveSlot(3));
	vm.restoreStyles(0,0,0);
	assert(missions::loadSlot(3) && vm.learnedStyles()==7);
	vm.cycleFightingStyle();
	assert(vm.rules().playerCombat.style==5);
	entryexits::outside="";
	vm.setHost(nullptr);
	puts("Three gym circuits, stock stat opcodes, style grants and save reload passed");
}

static void testDining() {
	auto& vm=scm_host::vm();
	auto& host=scm_host::story;
	auto& g=player::g;
	vm.setHost(&host);
	assert(missions::loadSlot(0));
	auto tick=[&](int button=0,int stick=0) {
		host.button=button; host.stick=stick;
		vm.update(33,128);
		missions::update();
	};
	auto visit=[&](const char* door,int area,int model) {
		assert(missions::entryAllowed(door,0,0));
		entryexits::outside=door;
		world::setArea(area);
		g.money=100; g.health=40; g.fat=12; g.fitness.hoursHungry=50;
		player::teleport(360.f,-8.f,1000.f,0);
		missions::update();
		const auto& r=vm.dining();
		assert(host.foodModel==model && r.actor==102 && !vm.isStreamedScriptLoaded(29));
		assert(!vm.activePanel() && host.marked);
		player::teleport(r.counter[0],r.counter[1],r.counter[2],0);
		missions::update(true);
		assert(vm.activePanel() && vm.activePanel()->selected==0 && !host.marked);
		tick();
	};
	auto leave=[&]() {
		world::setArea(0);
		entryexits::outside="";
		missions::update();
		assert(!vm.dining().branch && !vm.activePanel() && !host.foodModel);
	};
	g.money=0;
	g.health=60;
	g.fitness.hoursHungry=50;
	assert(vm.ryderMeal() && g.health==100 && !g.fitness.hoursHungry && !g.money && !host.spent);
	visit("fdpiza",5,155);
	g.money=1;
	tick(16);
	assert(vm.dining().broke && g.money==1 && g.health==40 && g.fitness.hoursHungry==50 && g.fat==12);
	g.money=5;
	tick(0,128); tick(); tick(16); tick(16);
	assert(g.money==0 && g.health==80 && g.fitness.hoursHungry==0 && g.fat==52 && host.spent==5);
	assert(vm.dining().meals==1);
	tick(17);
	assert(!vm.activePanel());
	g.x+=3;
	missions::update();
	assert(host.marked);
	leave();
	assert(!host.marked);
	visit("fdchick",9,167);
	tick(0,-128); tick(); tick(16);
	assert(g.money==90 && g.health==80 && g.fat==12 && host.spent==15);
	assert(missions::saveSlot(6) && missions::loadSlot(6));
	assert(!vm.activePanel() && !host.foodModel && g.health==80 && g.fat==12 && !g.fitness.hoursHungry);
	leave();
	visit("fdburg",10,205);
	assert(vm.mealPrice(scm::Vm::Burger,3)==5);
	for (int i=0;i<11;++i) {
		for (int j=0;j<12;++j) vm.update(100,128);
		tick(); tick(16);
		assert(vm.dining().meals==i+1);
		if (i==9) assert(g.health==g.maxHealth && g.fat==212);
	}
	assert(vm.dining().full && !vm.activePanel() && g.health==30 && g.fat==12 && g.money==78);
	missions::update(true);
	assert(!vm.activePanel());
	leave();
	visit("fdpiza",5,155);
	assert(vm.startMission(12)>=0 && !vm.activePanel() && !host.foodModel);
	assert(missions::loadSlot(0));
	leave();
	vm.setHost(nullptr);
	puts("Restaurant vendors, menus, spending, nutrition, overeating and cleanup passed");
}

static void testAmmu() {
	auto& vm=scm_host::vm();
	auto& host=scm_host::story;
	auto& g=player::g;
	vm.setHost(&host);
	assert(missions::loadSlot(0));
	using Shop=scm::Vm::AmmuShop;
	auto tick=[&](int button=0,int y=0,int x=0) {
		host.button=button; host.stick=y; host.horizontal=x;
		vm.update(33,128);
		missions::update();
	};
	const auto& r=vm.ammu();
	assert(!missions::entryAllowed("ammun6",0,0));
	static const int areas[]={1,4,6,7,6};
	static const int counters[]={-38,-80,-109,-141,-165};
	char name[]="ammun1";
	for (int i=0;i<5;++i) {
		name[5]='1'+i;
		assert(missions::entryAllowed(name,0,0));
		entryexits::outside=name;
		world::setArea(areas[i]);
		player::teleport(286,-41,1000,0);
		missions::update();
		assert(r.branch==i+1 && r.actor==102 && r.model==179 && host.marked);
		assert(int(r.counter[1])==counters[i] && r.clerk[1]<r.counter[1]);
		player::teleport(r.counter[0],r.counter[1],r.counter[2],0);
		missions::update(true);
		assert(r.panel && !host.marked && !r.page && vm.ammuPrice(0)==200);
		tick();
		for (int j=0;j<8;++j) assert(vm.ammuItem(j));
		tick(0,0,128);
		assert(r.page==1 && vm.activePanel()->selected==0);
		for (int j=0;j<8;++j) assert(vm.ammuItem(j));
		tick();
		if (i==0) {
			const auto* item=vm.ammuItem(0);
			g.money=vm.ammuPrice(0);
			tick(16); tick();
			assert(r.feedback==Shop::Bought && host.amount==item->extra && !g.money);
			host.amount=0;
		}
		tick(0,0,-128); tick();
		assert(!r.page);
		if (i<4) {
			if (i==1) {
				assert(missions::loadSlot(0));
				assert(!r.actor && !r.branch && !host.foodModel);
			} else if (i==2) {
				player::teleport(286,-41,1000,0);
				tick();
				assert(host.marked);
			} else { tick(17); tick(); }
			assert(!r.panel && !vm.activePanel());
			world::setArea(0);
			missions::update();
			assert(!r.actor && !host.foodModel && !r.branch);
		}
	}
	g.money=199;
	tick(16);
	assert(r.feedback==Shop::Poor && g.money==199);
	tick(); g.money=800;
	host.reject=true; tick(16); tick();
	assert(r.feedback==Shop::Unavailable && g.money==800);
	host.reject=false;
	tick(16); tick(16);
	assert(r.feedback==Shop::Bought && g.money==600 && host.amount==30);
	tick(); tick(16); tick();
	assert(g.money==400 && host.amount==60);
	host.amount=99999;
	tick(16); tick();
	assert(r.feedback==Shop::Full && g.money==400);
	for (int j=0;j<5;++j) { tick(0,128); tick(); }
	g.armour=0;
	tick(16); tick();
	assert(g.armour==100 && g.money==200);
	tick(16); tick();
	assert(r.feedback==Shop::Full && g.money==200);
	assert(vm.startMission(12)>=0 && !r.branch && !vm.activePanel() && !host.foodModel);
	entryexits::outside="";
	world::setArea(0);
	assert(missions::loadSlot(0));
	vm.setHost(nullptr);
	puts("Ammu-Nation branches, pages, purchases, refusal, armour and cleanup passed");
}

static void checkRestored() {
	auto& vm = scm_host::vm();
	assert(vm.stats().activeThreads == 0 && !vm.thread(0)->active);
	assert(!vm.globalInt(0x664) && vm.globalInt(0xc) == 1 && vm.globalInt(0x720) == -77 && !vm.globalInt(0x724));
	assert(missions::entryAllowed("carls", 0, 0) && missions::completed() == 2);
	assert(player::g.money == 4567 && player::g.x == 2495 && player::g.y == -1670);
	assert(player::g.z == 13.5f && player::g.heading == 1.25f);
	assert(player::g_clockH == 17 && player::g_clockM == 23);
}

static void testFitness() {
	player::Fitness fitness{};
	float maximum = 100, health = 60;
	for (int i=0; i<1800; ++i) fitness.train(player::Fitness::Swim,6,maximum,health);
	for (int i=0; i<3000; ++i) fitness.train(player::Fitness::Cycle,6,maximum,health);
	for (int i=0; i<1200; ++i) fitness.train(player::Fitness::Run,6,maximum,health);
	assert(fitness.training == 0 && fitness.stamina == 200 && maximum == 104 && health == 64);
	for (int i=0; i<150000; ++i) fitness.train(player::Fitness::Run,6,maximum,health);
	assert(fitness.healthStat == 1000 && maximum == 176 && health == 136);
	health = 0;
	fitness.setHealthStat(569,maximum,health);
	assert(maximum == 100 && health == 0);
	assert(melee::muscleFactor(0) == 1 && melee::muscleFactor(1000) == 1.5f);
	for (int style=0; style<4; ++style)
		for (int m=0; m<melee::NUM_MOVES; ++m) {
			const auto& move = melee::move(style, m);
			assert(move.clip[5] == 'A' + style && melee::hitTicks(move) <= melee::chainTicks(move));
		}
}

int main(int argc, char** argv) {
	testFitness();
	namespace fs = std::filesystem;
	auto root = fs::current_path();
	char temp[] = "/tmp/sanopendreas-load-XXXXXX";
	if (!mkdtemp(temp)) return 1;
	fs::current_path(temp);
	fs::create_directory("fat:");
	fs::create_directory_symlink(root / "game", "game:");
	auto& vm = scm_host::vm();
	assert(vm.openFile("game:/data/script/main.scm"));
	assert(vm.openScriptImg("game:/data/script/script.img"));
	missions::init();
	assert(missions::newGame() && !vm.globalSpace() && player::g.money == 350);

	completePrologue();
	testRyder();
	testGyms();
	testDining();
	testAmmu();
	assert(vm.openFile("game:/data/script/main.scm") && !vm.globalSpace());
	save::Progress p{};
	p.missionsPassed = 2; p.money = 4567; p.hasState = true;
	p.x = 2495; p.y = -1670; p.z = 13.5f; p.heading = 1.25f;
	p.clockH = 17; p.clockM = 23; p.health = 100; p.outsideEntry = -1;
	p.numGlobals = 2; p.globals[0] = {0x664, 1}; p.globals[1] = {0x720, -77};
	uint8_t table[3500];
	vm.setHost(&scm_host::story);
	for (int i=0; i<11; ++i) assert(vm.indexEventBatch(i,table,sizeof table));
	assert(vm.events.indexed && vm.events.nameCount == 22 && vm.events.brainCount == 40);
	p.jumps[0]=1; p.jumps[8]=32;
	assert(vm.indexPickups(table, sizeof table));
	auto& pool = scm_host::host().pickups;
	assert(pool.points[153].kind == scm::Pickups::Sale && pool.price(153) == 30000);
	p.pickups[0] = 1;
	p.pickups[19] = 2;
	assert(save::write(p, 0) && save::write(p, 8));
	p.missionsPassed = 1; p.money = 8765; p.x = 2450; p.clockH = 14;
	p.numGlobals = 1; p.globals[0] = {0x724, 99};
	p.jumps[0]=p.jumps[8]=0;
	p.pickups[0] = p.pickups[19] = 0;
	assert(save::write(p, 7));
	missions::init();
	checkRestored();
	assert(vm.startThread(vm.header().mainEntry) >= 0);
	assert(missions::loadSlot(7));
	assert(!vm.events.done[0] && !vm.events.done[8]);
	assert(pool.points[0].live() && pool.points[153].live());
	assert(!vm.thread(0)->active && !vm.globalInt(0x664) && !vm.globalInt(0x720));
	assert(vm.globalInt(0x724) == 99 && player::g.money == 8765 && player::g.x == 2450);
	assert(!missions::entryAllowed("carls", 0, 0));
	for (int i = 0; i < 2; ++i) {
		assert(missions::loadSlot(8));
		assert(vm.events.done[0]==1 && vm.events.done[8]==32);
		assert(pool.points[0].collected && pool.points[153].collected);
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
		assert(missions::loadSlot(5) && player::g.money == record.money && !player::g.highFade);
		assert(!vm.globalInt(0x664) && !vm.globalInt(0x720));
		assert(missions::loadSlot(8));
		checkRestored();
	};
	legacy(v2);
	legacy(v3);
	save::RecordV4 v4{};
	v4.magic = save::MAGIC; v4.version = 4; v4.money = 340;
	v4.highFade = 1; // Reserved in v4, must be ignored.
	v4.crc = save::crc32(&v4, sizeof v4 - sizeof v4.crc);
	legacy(v4);
	save::RecordV6 v6{};
	v6.base = v4;
	v6.base.version = 6;
	v6.base.crc = save::crc32(&v6.base,sizeof v6.base-4);
	v6.pickups.bits[0] = 1;
	v6.crc = save::crc32(&v6,sizeof v6-4);
	FILE* old = save::openSlot(5,"wb");
	assert(old && fwrite(&v6,sizeof v6,1,old)==1);
	fclose(old);
	assert(missions::loadSlot(5) && pool.points[0].collected && !vm.events.done[0]);
	assert(missions::loadSlot(8) && vm.events.done[0]==1);
	save::RecordV7 v7{};
	v7.base = v4;
	v7.base.version = 7;
	v7.base.crc = save::crc32(&v7.base,sizeof v7.base-4);
	v7.jumps.bits[0] = 1;
	v7.crc = save::crc32(&v7,sizeof v7-4);
	old = save::openSlot(5,"wb");
	assert(old && fwrite(&v7,sizeof v7,1,old)==1);
	fclose(old);
	player::g.maxHealth = 154;
	assert(missions::loadSlot(5) && vm.events.done[0] && player::g.maxHealth == 100);
	assert(missions::loadSlot(8));
	auto& g = player::g;
	g.maxArmour = 150;
	g.maxHealth = 125;
	g.health = 80;
	g.muscle = 300;
	g.fat = 45;
	vm.setFightingStyle(6, 2);
	for (int i=0; i<5999; ++i) g.fitness.train(player::Fitness::Sprint,6,g.maxHealth,g.health);
	assert(g.maxHealth == 125 && g.fitness.stamina == 110);
	vm.enableGangWars(true);
	scm_host::story.turf[1].capture(2);
	scm_host::garages().stored[0]={562,750,-3200,7,12};
	auto& tuning=scm_host::garages().tuning[0];
	tuning.parts[2]=148;
	tuning.parts[8]=10;
	tuning.paint=2;
	tuning.charge=87;
	assert(missions::saveSlot(5));
	scm_host::garages().stored[0]={};
	tuning={};
	g.fitness = {};
	g.maxArmour = g.muscle = g.fat = 0;
	vm.setFightingStyle(4, 0);
	assert(missions::loadSlot(5));
	assert(vm.rules().gangWars && scm_host::story.turf[1].grove() && scm_host::story.turf[1].capturedFrom==2);
	const auto& parked=scm_host::garages().stored[0];
	assert(tuning.parts[2]==148 && tuning.parts[8]==10 && tuning.paint==2 && tuning.charge==87);
	assert(parked.model==562 && parked.health==750 && parked.heading==-3200 && parked.primary==7 && parked.secondary==12);
	assert(g.maxArmour == 150 && g.muscle == 300 && g.fat == 45);
	assert(vm.rules().playerCombat.style == 6 && vm.rules().playerCombat.moves == 2);
	assert(g.fitness.train(player::Fitness::Sprint,6,g.maxHealth,g.health));
	assert(g.fitness.stamina == 120 && g.maxHealth == 129 && g.health == 84);
	g.fitness.setHealthStat(1000,g.maxHealth,g.health);
	assert(g.maxHealth == 201 && g.health == 156);
	save::Progress restored{};
	assert(save::read(restored,5)==save::ReadStatus::OK && restored.jumps[8]==32);
	assert(restored.gangWars && restored.territory[0]==8);
	// A different regional pack must never inherit another district's ownership.
	restored.zoneHash^=1;
	assert(save::write(restored,5) && missions::loadSlot(5));
	assert(vm.rules().gangWars && !scm_host::story.turf[1].capturedFrom);
	save::RecordV13 invalid{};
	FILE* slot=save::openSlot(5,"rb");
	assert(slot && fread(&invalid,sizeof invalid,1,slot)==1);
	fclose(slot);
	save::RecordV12 v12{};
	memcpy(&v12,&invalid,sizeof v12-4);
	v12.base.version=12;
	v12.base.crc=save::crc32(&v12.base,sizeof v12.base-4);
	v12.crc=save::crc32(&v12,sizeof v12-4);
	slot=save::openSlot(5,"wb");
	assert(slot && fwrite(&v12,sizeof v12,1,slot)==1);
	fclose(slot);
	assert(missions::loadSlot(5) && parked.model==562 && !tuning.parts[2] && !tuning.paint);
	puts("Tuning roundtrip and v12 migration passed");
	save::RecordV11 v11{};
	memcpy(&v11,&invalid,sizeof v11-4);
	v11.base.version=11;
	v11.base.crc=save::crc32(&v11.base,sizeof v11.base-4);
	v11.crc=save::crc32(&v11,sizeof v11-4);
	slot=save::openSlot(5,"wb");
	assert(slot && fwrite(&v11,sizeof v11,1,slot)==1);
	fclose(slot);
	assert(missions::loadSlot(5) && !parked.model && vm.rules().gangWars);
	puts("Garage car save and v11 migration passed");
	invalid.turf.territory[0]=3;
	invalid.crc=save::crc32(&invalid,sizeof invalid-4);
	slot=save::openSlot(5,"wb");
	assert(slot && fwrite(&invalid,sizeof invalid,1,slot)==1);
	fclose(slot);
	assert(save::read(restored,5)==save::ReadStatus::INVALID);
	puts("Gang territory save, regional mismatch and invalid ownership passed");
	v4.version = 5;
	v4.highFade = 0;
	v4.crc = save::crc32(&v4, sizeof v4 - sizeof v4.crc);
	legacy(v4);
	assert(vm.openFile("game:/data/script/main.scm") && !vm.globalSpace());
	missions::setPendingLoadSlot(8);
	missions::init();
	checkRestored();
	assert(scm_host::starts == 0);
	vm.setGlobalInt(0x664, 1); // exercise priority independently of the campaign checkpoint
	for (int i = 0; i < save::MAX_SAVED_GLOBALS + 8; ++i) vm.setGlobalInt(8 + 4 * i, i + 1);
	assert(missions::saveSlot(4));
	save::Progress full{};
	assert(save::read(full, 4) == save::ReadStatus::OK);
	assert(full.numGlobals == save::MAX_SAVED_GLOBALS && full.globals[0].offset == 0x664);
	assert(full.globals[1].offset == 8 && full.globals[1].value == 1);
	vm.setFightingStyle(7, 3);
	vm.stopAllThreads();
	assert(vm.rules().playerCombat.style == 7 && vm.rules().playerCombat.moves == 3);
	assert(vm.resetForLoad(false) && !vm.rules().playerCombat.style);
	save::RecordV8 damaged{};
	FILE* current = save::openSlot(4,"rb");
	assert(current && fread(&damaged,sizeof damaged,1,current)==1);
	fclose(current);
	// Keep the shared prefix. v8 only knows the currently selected style.
	damaged.base.version=8;
	damaged.fitness.style=6;
	damaged.fitness.learnedStyles=0;
	damaged.base.crc=save::crc32(&damaged.base,sizeof damaged.base-4);
	damaged.crc=save::crc32(&damaged,sizeof damaged-4);
	current=save::openSlot(4,"wb");
	assert(current && fwrite(&damaged,sizeof damaged,1,current)==1);
	fclose(current);
	assert(missions::loadSlot(4) && vm.learnedStyles()==2);
	damaged.fitness.training = 36000;
	for (int i=0; i<2; ++i) {
		// Check both a bad checksum and a valid checksum with invalid timer data.
		if (i) damaged.crc = save::crc32(&damaged,sizeof damaged-4);
		current = save::openSlot(4,"wb");
		assert(current && fwrite(&damaged,sizeof damaged,1,current)==1);
		fclose(current);
		assert(save::read(full,4)==save::ReadStatus::INVALID);
	}
	vm.shutdown();
	fs::remove("game:"); // local symlink only
	missions::init();
	assert(!missions::newGame() && !missions::completed() && scm_host::starts == 0);
	fs::current_path(root);
	if (argc == 2 && std::string(argv[1]) == "--fixtures") printf("%s/fat:\n", temp);
	else fs::remove_all(temp);
	puts("SCM cold boot, slot switching, invalid globals and legacy saves passed");
}
