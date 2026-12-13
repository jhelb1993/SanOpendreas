#include "game/scm_vm.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <vector>

struct Builder {
	std::vector<uint8_t> buf;
	uint32_t pos() const { return (uint32_t)buf.size(); }
	void u8(uint8_t v) { buf.push_back(v); }
	void u16(uint16_t v) { u8((uint8_t)v); u8((uint8_t)(v >> 8)); }
	void u32(uint32_t v) { u16((uint16_t)v); u16((uint16_t)(v >> 16)); }
	void op(uint16_t code, bool neg = false) { u16((uint16_t)(code | (neg ? 0x8000u : 0u))); }
	void pI8(int8_t v) { u8(scm::PARAM_INT8); u8((uint8_t)v); }
	void pI16(int16_t v) { u8(scm::PARAM_INT16); u16((uint16_t)v); }
	void pI32(int32_t v) { u8(scm::PARAM_INT32); u32((uint32_t)v); }
	void pF32(float f) { u8(scm::PARAM_FLOAT); uint32_t b = 0; memcpy(&b, &f, 4); u32(b); }
	void pGlobal(uint16_t off) { u8(scm::PARAM_GLOBAL_VAR); u16(off); }
	void pLocal(uint16_t idx) { u8(scm::PARAM_LOCAL_VAR); u16(idx); }
	void pGlobalArr(uint16_t base, uint16_t idxVar, uint8_t size, uint8_t elemType, bool idxGlobal) {
		u8(scm::PARAM_GLOBAL_ARR);
		u16(base);
		u16(idxVar);
		u8(size);
		u8((uint8_t)((elemType & 0x7Fu) | (idxGlobal ? 0x80u : 0u)));
	}
	void pShortStr(const char* s) {
		u8(scm::PARAM_SHORT_STR);
		char tmp[8] = {};
		for (int i = 0; i < 8 && s[i]; i++) tmp[i] = s[i];
		for (int i = 0; i < 8; i++) u8((uint8_t)tmp[i]);
	}
	void pEnd() { u8(scm::PARAM_END); }
	void patchI32(uint32_t at, int32_t v) {
		uint32_t u = (uint32_t)v;
		buf[at] = (uint8_t)u;
		buf[at + 1] = (uint8_t)(u >> 8);
		buf[at + 2] = (uint8_t)(u >> 16);
		buf[at + 3] = (uint8_t)(u >> 24);
	}
};

struct MockHost : scm::Host {
	float px = 0, py = 0, pz = 0, phead = 0;
	int money = 0, clockH = 12, clockM = 0, weather = 0;
	int carCount = 0, lastCarModel = 0, blipCount = 0, removedBlips = 0;
	int unknownCount = 0;
	uint16_t lastUnknown = 0;
	char lastPrint[32] = {};
	char lastEntry[32] = {};
	bool lastEntryState = false;

	void setPlayerPos(float x, float y, float z) override { px = x; py = y; pz = z; }
	void getPlayerPos(float& x, float& y, float& z) override { x = px; y = py; z = pz; }
	void setPlayerHeading(float deg) override { phead = deg; }
	float getPlayerHeading() override { return phead; }
	void addMoney(int delta) override { money += delta; }
	int getMoney() override { return money; }
	int createCar(int modelId, float x, float y, float z) override {
		(void)x; (void)y; (void)z;
		lastCarModel = modelId;
		return ++carCount;
	}
	int addBlipForCoord(float x, float y, float z, int sprite) override {
		(void)x; (void)y; (void)z; (void)sprite;
		return ++blipCount;
	}
	void removeBlip(int h) override { if (h > 0) removedBlips++; }
	void setTimeOfDay(int h, int m) override { clockH = h; clockM = m; }
	void getTimeOfDay(int& h, int& m) override { h = clockH; m = clockM; }
	void forceWeather(int w, bool now) override { (void)now; weather = w; }
	void switchEntryExit(const char* name, bool en) override {
		snprintf(lastEntry, sizeof lastEntry, "%s", name);
		lastEntryState = en;
	}
	void printText(const char* key, int ms, int style) override {
		(void)ms; (void)style;
		snprintf(lastPrint, sizeof lastPrint, "%s", key);
	}
	void onUnknownOpcode(uint16_t op, uint32_t ip, const char* tn) override {
		(void)ip; (void)tn;
		unknownCount++;
		lastUnknown = op;
	}
};

static void testCoreLanguage() {
	// Tests arithmetic, casts, arrays, ANDOR (AND/OR/NOT), GOSUB/RETURN, WAIT, timers, SWITCH, threads.
	Builder b;
	// 0: SCRIPT_NAME "core"
	b.op(0x03A4); b.pShortStr("CORE");
	// $0 = 10; $4 = -3; $0 += $4 (7); $0 *= 6 (42)
	b.op(0x0004); b.pGlobal(0); b.pI8(10);
	b.op(0x0004); b.pGlobal(4); b.pI8(-3);
	b.op(0x0058); b.pGlobal(0); b.pGlobal(4);
	b.op(0x0010); b.pGlobal(0); b.pI8(6);
	// Cast float -> int -> global array[idx=2]
	b.op(0x0007); b.pLocal(0); b.pF32(12.75f);
	b.op(0x0090); b.pGlobal(8); b.pLocal(0);       // $8 = (int)12.75 = 12
	b.op(0x0006); b.pLocal(1); b.pI8(2);           // 1@ = 2
	b.op(0x0004); b.pGlobalArr(32, 1, 8, 0, false); b.pI16(1337); // $32[2] ($40) = 1337
	// Compound ANDOR (AND_2: $0 == 42 AND NOT ($8 > 20)) -> true -> skip else
	b.op(0x00D6); b.pI8(1); // ANDS_1 -> 2 conditions
	b.op(0x0038); b.pGlobal(0); b.pI8(42);
	b.op(0x0018, true); b.pGlobal(8); b.pI8(20);
	b.op(0x004D); uint32_t jf1 = b.pos() + 1; b.pI32(0);
	// GOSUB helper -> sets $12 = 99
	b.op(0x0050); uint32_t subCall = b.pos() + 1; b.pI32(0);
	// Spawn child thread with local arg 0@ = 77
	b.op(0x004F); uint32_t thrCall = b.pos() + 1; b.pI32(0); b.pI8(77); b.pEnd();
	// WAIT 100ms, then store timerA (32@) into $16, then SWITCH on $12 (99 -> sets $20 = 555)
	b.op(0x0001); b.pI16(100);
	b.op(0x008A); b.pGlobal(16); b.pLocal(32);
	b.op(0x0871); b.pGlobal(12); b.pI8(2); b.pI8(0); b.pI32(0);
	  b.pI8(10); uint32_t sw10 = b.pos() + 1; b.pI32(0);
	  b.pI8(99); uint32_t sw99 = b.pos() + 1; b.pI32(0);
	const uint32_t lblFail = b.pos();
	b.op(0x0004); b.pGlobal(20); b.pI16(-1);
	b.op(0x004E);
	const uint32_t lbl99 = b.pos();
	b.op(0x0004); b.pGlobal(20); b.pI16(555);
	b.op(0x004E);
	const uint32_t lblSub = b.pos();
	b.op(0x0004); b.pGlobal(12); b.pI8(99);
	b.op(0x0051);
	const uint32_t lblChild = b.pos();
	b.op(0x03A4); b.pShortStr("CHILD");
	b.op(0x008A); b.pGlobal(24); b.pLocal(0); // $24 = 0@ (77)
	b.op(0x004E);

	b.patchI32(jf1, (int32_t)lblFail);
	b.patchI32(subCall, (int32_t)lblSub);
	b.patchI32(thrCall, (int32_t)lblChild);
	b.patchI32(sw10, (int32_t)lblFail);
	b.patchI32(sw99, (int32_t)lbl99);

	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), (uint32_t)b.buf.size(), 1024, false));
	assert(vm.startThread(0, 0, "main") >= 0);

	vm.update(16);
	assert(vm.globalInt(0) == 42);
	assert(vm.globalInt(8) == 12);
	assert(vm.globalInt(40) == 1337);
	assert(vm.globalInt(12) == 99);
	assert(vm.globalInt(24) == 77); // child thread ran!
	assert(vm.globalInt(20) == 0);  // main still waiting 100ms

	vm.update(120);
	assert(vm.globalInt(16) >= 120);
	assert(vm.globalInt(20) == 555);
	assert(vm.stats().activeThreads == 0);
	assert(vm.stats().unknownOpcodes == 0);
	printf("  [PASS] testCoreLanguage (%u ops)\n", vm.stats().commandsExecuted);
}

static void testPassenger() {
	struct PassengerHost : MockHost {
		bool warped = false;
		void warpPassenger(int actor, int vehicle, int seat) override {
			assert(actor == 100 && vehicle == 3 && seat == 0);
			warped = true;
			car = vehicle;
		}
		int createChar(int, int, float, float, float) override { return 100; }
		int car = 0;
		void taskEnterPassenger(int actor, int vehicle, int timeout, int seat) override {
			assert(actor == 100 && vehicle == 3 && timeout == -1 && seat == 0);
			car = vehicle;
		}
		void taskLeaveCar(int actor, int vehicle) override {
			assert(actor == 100 && vehicle == car);
			car = 0;
		}
		int passengerCar(int actor) override { return actor == 100 ? car : 0; }
		bool isPlayerInCar(int vehicle) override { return vehicle == 2; }
	} host;
	Builder b;
	auto check = [&](int actor, int vehicle, int result, bool negate = false) {
		b.op(0x00DB, negate); b.pI8(actor); b.pI8(vehicle);
		b.op(0x004D); const auto skip = b.pos() + 1; b.pI32(0);
		b.op(0x0004); b.pGlobal(result); b.pI8(1);
		b.patchI32(skip, b.pos());
	};
	check(100, 3, 0);
	b.op(0x05CA); b.pI8(100); b.pI8(3); b.pI32(-1); b.pI8(0);
	check(100, 3, 4);
	check(100, 2, 8);
	check(101, 3, 12);
	check(1, 2, 16);
	check(1, 3, 20);
	b.op(0x00D9); b.pI8(100); b.pGlobal(24);
	b.op(0x05CD); b.pI8(100); b.pI8(3);
	check(100, 3, 28, true);
	b.op(0x03C0); b.pI8(100); b.pGlobal(32);
	b.op(0x01C8); b.pI8(3); b.pI8(4); b.pI8(7); b.pI8(0); b.pGlobal(36);
	check(100, 3, 40);
	b.op(0x05CD); b.pI8(100); b.pI8(3);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0, 0, "seat") >= 0);
	vm.update(16);
	assert(!vm.stats().activeThreads && !vm.stats().unknownOpcodes);
	assert(vm.globalInt(0) == 0 && vm.globalInt(4) == 1 && vm.globalInt(8) == 0 && vm.globalInt(12) == 0);
	assert(vm.globalInt(16) == 1 && vm.globalInt(20) == 0 && vm.globalInt(24) == 3);
	assert(vm.globalInt(28) == 1 && vm.globalInt(32) == 0 && host.car == 0);
	assert(host.warped && vm.globalInt(36) == 100 && vm.globalInt(40) == 1);
	puts("  [PASS] scripted passenger creation, entry, car checks and exit");
}

static void testMissionLocals() {
	Builder b;
	auto array = [&]() {
		b.u8(scm::PARAM_LOCAL_ARR); b.u16(100); b.u16(90); b.u8(3); b.u8(0);
	};
	b.op(0x0006); b.pLocal(90); b.pI8(2);
	b.op(0x0006); array(); b.pI16(1337);
	b.op(0x008A); b.pGlobal(12); b.pLocal(102);
	b.op(0x004F); const uint32_t child = b.pos() + 1; b.pI32(0); array(); b.pEnd();
	b.op(0x0001); b.pI16(100);
	b.patchI32(child, (int32_t)b.pos());
	b.op(0x008A); b.pGlobal(16); b.pLocal(0);
	b.op(0x0001); b.pI16(100);

	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), (uint32_t)b.buf.size(), 1024, false));
	assert(vm.startThread(0, 0, "mission", true) == 0);
	vm.update(16);
	assert(vm.globalInt(12) == 1337 && vm.globalInt(16) == 1337);
	assert(vm.thread(0)->locals[32].i == 16 && vm.thread(1)->localCount == 34);
	vm.terminateByName("mission");
	assert(!vm.thread(0)->locals && vm.thread(1)->locals[0].i == 1337);
	printf("  [PASS] testMissionLocals\n");
}

static void testVerticalMission() {
	// Vertical GTA SA mission: set clock/weather, spawn BMX, add blip, print prompt,
	// loop WAIT until player reaches (2495, -1670), then unlock house, award $350, finish.
	Builder b;
	b.op(0x03A4); b.pShortStr("TESTMSN");
	b.op(0x0180); b.pGlobal(0);                    // DECLARE_MISSION_FLAG $0
	b.op(0x0004); b.pGlobal(0); b.pI8(1);          // $ONMISSION = 1
	b.op(0x00C0); b.pI8(6); b.pI8(30);             // SET_TIME_OF_DAY 6 30
	b.op(0x01B6); b.pI8(2);                        // FORCE_WEATHER_NOW 2
	b.op(0x00A5); b.pI16(481); b.pF32(2246.0f); b.pF32(-1263.0f); b.pF32(23.5f); b.pLocal(0); // CREATE_CAR BMX -> 0@
	b.op(0x018A); b.pF32(2495.0f); b.pF32(-1670.0f); b.pF32(13.5f); b.pLocal(1);              // ADD_BLIP_FOR_COORD -> 1@
	b.op(0x00BC); b.pShortStr("INT_01"); b.pI16(5000); b.pI8(1);                              // PRINT_NOW
	const uint32_t loopIp = b.pos();
	b.op(0x0001); b.pI8(16);                       // WAIT 16
	b.op(0x00D6); b.pI8(0);
	b.op(0x00EC); b.pI8(1); b.pF32(2495.0f); b.pF32(-1670.0f); b.pF32(5.0f); b.pF32(5.0f); b.pI8(1);
	b.op(0x004D); b.pI32((int32_t)loopIp);         // GOTO_IF_FALSE loopIp
	b.op(0x0164); b.pLocal(1);                     // REMOVE_BLIP 1@
	b.op(0x07FB); b.pShortStr("CJHOUSE"); b.pI8(1);// SWITCH_ENTRY_EXIT "CJHOUSE" 1
	b.op(0x0109); b.pI8(0); b.pI16(350);           // ADD_SCORE 0 350
	b.op(0x00D8);                                  // MISSION_HAS_FINISHED
	b.op(0x004E);                                  // TERMINATE_THIS_SCRIPT

	MockHost host;
	scm::Vm vm;
	host.px = 2239.0f; host.py = -1262.0f; host.pz = 23.5f;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), (uint32_t)b.buf.size(), 1024, false));
	assert(vm.startThread(0, 0, "testmsn", true) >= 0);

	vm.update(16);
	assert(vm.globalInt(0) == 1);
	assert(host.clockH == 6 && host.clockM == 30);
	assert(host.weather == 2);
	assert(host.lastCarModel == 481 && host.carCount == 1);
	assert(host.blipCount == 1 && host.removedBlips == 0);
	assert(strcmp(host.lastPrint, "INT_01") == 0);
	assert(host.money == 0);

	// Still far away after another tick
	vm.update(32);
	assert(vm.globalInt(0) == 1);

	// Player arrives at Grove Street!
	host.px = 2494.5f; host.py = -1671.0f; host.pz = 13.5f;
	vm.update(32);
	assert(vm.globalInt(0) == 0);
	assert(host.removedBlips == 1);
	assert(strcmp(host.lastEntry, "CJHOUSE") == 0 && host.lastEntryState == true);
	assert(host.money == 350);
	assert(vm.stats().activeThreads == 0);
	printf("  [PASS] testVerticalMission ($%d, entry=%s, %u ops)\n", host.money, host.lastEntry, vm.stats().commandsExecuted);
}

static void testFaultIsolation() {
	Builder b;
	// Thread 0 executes unknown opcode 0x0FFF -> faults cleanly without breaking Thread 1
	b.op(0x03A4); b.pShortStr("BADTHR");
	b.op(0x0FFF);
	const uint32_t goodIp = b.pos();
	b.op(0x03A4); b.pShortStr("GOODTHR");
	b.op(0x0004); b.pGlobal(0); b.pI16(4242);
	b.op(0x004E);

	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), (uint32_t)b.buf.size(), 256, false));
	assert(vm.startThread(0, 0, "bad") >= 0);
	assert(vm.startThread(goodIp, 0, "good") >= 0);
	vm.update(16);
	assert(host.unknownCount == 1 && host.lastUnknown == 0x0FFF);
	assert(vm.globalInt(0) == 4242);
	assert(vm.stats().unknownOpcodes == 1 && vm.stats().lastUnknownOp == 0x0FFF);
	assert(strcmp(vm.stats().lastUnknownThread, "badthr") == 0);
	printf("  [PASS] testFaultIsolation (unknown=0x%04X in '%s')\n",
	       vm.stats().lastUnknownOp, vm.stats().lastUnknownThread);
}

static void testRealMainScm() {
	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	const char* path = "nitrofs/data/script/main.scm";
	if (!vm.openFile(path)) {
		printf("  [SKIP] testRealMainScm (%s not present)\n", path);
		return;
	}
	const scm::Header& h = vm.header();
	assert(h.valid);
	assert(h.globalBytes == 43808);
	assert(h.numMissions == 135);
	assert(h.numUsedObjects == 389);
	// Script builds can move the byte offsets. Check that each table entry
	// actually starts with the expected SCRIPT_NAME, before any mission logic.
	auto checkEntry = [&](uint16_t id, const char* expected) {
		const int tid = vm.startMission(id);
		assert(tid >= 0);
		vm.update(0, 1);
		const scm::Thread* t = vm.thread(tid);
		assert(t && !t->faulted && strcmp(t->name, expected) == 0);
		vm.stopAllThreads();
	};
	checkEntry(2, "intro");
	checkEntry(11, "intro1");
	checkEntry(12, "intro2");

	char objName[25] = {};
	assert(vm.usedObjectName(-1, objName) && objName[0] != '\0');

	// 1. Open script.img (79 real GTA SA streamed scripts)
	const bool hasImg = vm.openScriptImg("nitrofs/data/script/script.img");
	assert(hasImg && vm.header().scriptImgEntries == 79);
	assert(vm.loadStreamedScript(0) && vm.isStreamedScriptLoaded(0));

	// 2. Step REAL GTA SA MAIN startup script for 2,000+ ops with ZERO unknown-opcode faults!
	assert(vm.startThread(h.mainEntry, 0, "main") >= 0);
	for (int tick = 0; tick < 10; tick++) vm.update(16, 256);
	const uint32_t mainOps = vm.stats().commandsExecuted;
	const uint32_t mainUnk = vm.stats().unknownOpcodes;
	assert(mainOps >= 500);
	assert(mainUnk == 0);
	assert(strcmp(vm.thread(0)->name, "main") == 0);

	// 3. Step REAL GTA SA mission 2 (INTRO) with ZERO unknown-opcode faults!
	vm.stopAllThreads();
	assert(vm.startMission(2) >= 0);
	for (int tick = 0; tick < 10; tick++) vm.update(16, 256);
	const uint32_t introUnk = vm.stats().unknownOpcodes;
	assert(strcmp(vm.thread(0)->name, "intro") == 0);
	assert(vm.globalInt(0x0664) == 1);
	assert(introUnk == 0);

	// 4. Step REAL GTA SA mission 11 (INTRO1 - Big Smoke) with ZERO unknown-opcode faults!
	vm.stopAllThreads();
	assert(vm.startMission(11) >= 0);
	for (int tick = 0; tick < 10; tick++) vm.update(16, 256);
	assert(strcmp(vm.thread(0)->name, "intro1") == 0);
	assert(vm.stats().unknownOpcodes == 0);

	// 5. Launch and step a REAL streamed script from script.img!
	vm.stopAllThreads();
	const int stid = vm.startStreamedScript(0);
	assert(stid >= 0);
	vm.update(16, 64);
	assert(vm.stats().unknownOpcodes == 0);

	printf("  [PASS] testRealMainScm (missions=%u, scriptImg=%u, usedObj1='%s', totalOps=%u, stubbed=%u, unk=%u, pages hit=%u miss=%u)\n",
	       h.numMissions, h.scriptImgEntries, objName,
	       vm.stats().commandsExecuted, vm.stats().stubbedOpcodes, vm.stats().unknownOpcodes,
	       vm.stats().pageHits, vm.stats().pageMisses);
}

// Isolate each entry so MAIN cannot supply globals or leave threads behind.
// This diagnoses startup dependencies only. A stopped thread may have aborted.
struct MissionHost : MockHost {
	bool deadCar = false, deadPed = false;
	int chars = 0, cleanups = 0;
	bool ryderModel = false;
	void loadSpecialCharacter(int slot, const char* name) override {
		if (slot == 1) ryderModel = !strcmp(name, "RYDER2");
	}
	int createChar(int, int, float, float, float) override { return 100 + chars++; }
	bool isCharDead(int h) override {
		return h == 1 ? isPlayerDead() : deadPed || h < 100 || h >= 100 + chars;
	}
	bool isCarDead(int h) override { return deadCar || h <= 0 || h > carCount; }
	int addBlipForCar(int h) override { return isCarDead(h) ? 0 : ++blipCount; }
	void onMissionCleanup() override { ++cleanups; }
};

static void testRyderStartup(bool runMain, bool deadCar, bool deadPed) {
	MissionHost host;
	scm::Vm vm;
	vm.setHost(&host);
	if (!vm.openFile("nitrofs/data/script/main.scm")) return;
	assert(vm.openScriptImg("nitrofs/data/script/script.img"));
	if (runMain) {
		assert(vm.startThread(vm.header().mainEntry, 0, "main") >= 0);
		for (int i = 0; i < 120; ++i) vm.update(33, 128);
		assert(vm.globalFloat(0x238) == 2473.53f && vm.globalFloat(0x23c) == -1690.21f);
		assert(vm.globalFloat(0x240) == 13.f);
		vm.stopAllThreads(); // Keep MAIN globals, isolate the forced mission launch.
	}
	host.deadCar = deadCar;
	host.deadPed = deadPed;
	const int cleanups = host.cleanups;
	const int tid = vm.startMission(12);
	assert(tid >= 0);
	const scm::Thread* t = vm.thread(tid);
	assert(t->localCount == vm.header().missionLocals && t->localCount > 92);
	for (int i = 0; i < 10; ++i) vm.update(16, 256);
	assert(!t->faulted && !vm.stats().unknownOpcodes);
	if (deadCar || deadPed) {
		assert(!t->active && host.cleanups == cleanups + 1);
	} else {
		assert(t->active && host.cleanups == cleanups && host.ryderModel);
		assert(!host.isCarDead(vm.globalInt(0x224)) && !host.isCharDead(vm.globalInt(0x210)));
		assert(t->locals[90].f == 0.05f && t->locals[91].f == 0.12f);
		assert(t->locals[37].i > 0 && t->locals[34].i > 0);
		const int other = vm.startMission(11);
		assert(other >= 0 && vm.thread(other)->locals[90].i == 0 && t->locals[90].f == 0.05f);
		vm.stopAllThreads();
		assert(vm.startMission(12) == tid && t->locals[90].i == 0 && t->locals[37].i == 0);
	}
	printf("  [PASS] Ryder startup (MAIN=%d deadCar=%d deadPed=%d)\n", runMain, deadCar, deadPed);
}

static void traceStartup(int mission) {
	struct TraceHost : MissionHost {
		std::map<uint16_t, unsigned> calls;
		void onStubbedOpcode(uint16_t op) override { ++calls[op]; }
	} host;
	scm::Vm vm;
	vm.setHost(&host);
	if (!vm.openFile("nitrofs/data/script/main.scm") ||
	    !vm.openScriptImg("nitrofs/data/script/script.img")) {
		fprintf(stderr, "SCM trace requires main.scm and script.img in nitrofs/data/script/\n");
		exit(1);
	}
	const int tid = mission < 0 ? vm.startThread(vm.header().mainEntry, 0, "main") : vm.startMission(mission);
	assert(tid >= 0);
	for (int tick = 0; tick < 10; ++tick) vm.update(16, 256);
	const scm::Stats& stats = vm.stats();
	const scm::Thread& entry = *vm.thread(tid);
	printf("%s commands=%u stubbed=%u distinct=%zu unknown=%u active=%u entryFaulted=%d\n",
	       entry.name, stats.commandsExecuted, stats.stubbedOpcodes, host.calls.size(),
	       stats.unknownOpcodes, stats.activeThreads, entry.faulted);
	for (const auto& call : host.calls) printf("  0x%04X %u\n", (unsigned)call.first, call.second);
}

int main(int argc, char** argv) {
	if (argc == 2 && !strcmp(argv[1], "--trace")) {
		for (int mission : {-1, 2, 11, 12}) traceStartup(mission);
		return 0;
	}
	printf("Running SCM VM host tests...\n");
	testCoreLanguage();
	testPassenger();
	testMissionLocals();
	testVerticalMission();
	testFaultIsolation();
	testRealMainScm();
	testRyderStartup(false, false, false);
	testRyderStartup(true, false, false);
	testRyderStartup(false, true, false);
	testRyderStartup(false, false, true);
	printf("All SCM VM tests passed!\n");
	return 0;
}
